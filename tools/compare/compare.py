#!/usr/bin/env python3
"""Run the scenario projects of tests/compare/ on two runtimes - the previous release and the new build - against a fake
device (Modbus TCP / RTU, SLMP, FINS, S7, EtherNet/IP) that writes down every request, and compare what each did. Python standard library only.

    python tools/compare/compare.py --new build/bin/hml_runtime --old baseline/hml_runtime [--out compare-out]
                                    [--only mb_writes,mb_types] [--jobs 4] [--port-base 38000]   (ports port-base .. + jobs - 1)
    python tools/compare/compare.py --new A --old B --self-check    (each runtime twice: is a scenario deterministic?)

For every scenario it records, for each runtime:
  - the requests the device got: the writes in their order, the reads (and connections) between two writes as a sorted
    set, the steps of the device's plan (refuse, down, another station's value ...) where they came - a step at t s is
    taken t s after the runtime's clock of --click started, between two rounds of reads (plan_clock.py);
  - the values: the line the injected script logs every second, repeated lines once;
  - the CSV files the run wrote: name (digits as N), header, the rows with times replaced by T;
  - with "broker": true in scenario.json: what a fake MQTT broker (fake_mqtt.py) got, in its order - the project's MQTT
    drivers are pointed at it. "broker_send": [[seconds, topic, payload], ...] makes it a peer that sends those messages
    (seconds after the runtime subscribed; the topic with the project's topic_prefix). "broker_down": seconds - the
    broker goes away then (its process is ended: the runtime's connection is reset), and stays away. "broker_refuse":
    [topic, ...] - the broker refuses those subscriptions (SUBACK 0x80).
  - with "away": ["<driver>", ...] in scenario.json: those drivers are pointed at a port of their own that the tool holds
    bound without listening for the whole run - a device that is away, whatever runs on the machine (a simulator on 502).
A line that is in one record and not in the other is a difference. It fails the run unless tools/compare/expected/
<scenario>.txt lists it with a reason that names the changelog entry. The report (compare-out/report.md) has every
difference, the expected ones marked. Exit code: 0 no unexplained difference, 1 there are, 2 the comparison could not run.
"""
import argparse
import concurrent.futures
import copy
import csv
import difflib
import json
import os
import queue
import re
import shutil
import socket
import subprocess
import sys
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
SCEN = os.path.join(ROOT, 'tests', 'compare')
EXPECTED = os.path.join(HERE, 'expected')
DEVICES = {'modbus': 'fake_modbus.py', 'slmp': 'fake_slmp.py', 'fins': 'fake_fins.py', 's7': 'fake_s7.py',
           'enip': 'fake_enip.py'}


# ---------------------------------------------------------------- running one scenario on one runtime

def lua_watch(tags):
    """The script that logs the watched tags every second: numbers as whole numbers or with 17 digits (a float that
    differs in its last bit is seen), everything else as tostring. A tag the runtime does not have (a sys. tag newer than
    the baseline) is "(none)" - not an error that loses the whole line."""
    parts = ["' %s='..g(%s)" % (t, json.dumps(t)) for t in tags]
    return ("local function f(v) if type(v) == 'number' then "
            "if v == math.floor(v) and v > -1e15 and v < 1e15 then return string.format('%d', v) end "
            "return string.format('%.17g', v) end return tostring(v) end "
            "local function g(n) local ok, v = pcall(function() return tag[n] end) if not ok then return '(none)' end return f(v) end "
            "log('V'.." + "..".join(parts) + ")")


def away_ports(sc):
    """A socket for each "away" driver: bound, never listening, held until the run ends - a connection to its port is
    refused, and nothing else can take the port meanwhile."""
    out = {}
    for name in sc.get('away', []):
        s = socket.socket()
        s.bind(('127.0.0.1', 0))
        out[name] = s
    return out


def prepare(name, sc, work, port, broker_port=None, away=None):
    """Copy the scenario's project to work/project, the drivers on our port (MQTT on the fake broker's), with the
    watching script."""
    src = os.path.join(SCEN, name)
    dst = os.path.join(work, 'project')
    shutil.copytree(src, dst, ignore=shutil.ignore_patterns('scenario.json', 'logs'))
    pj = os.path.join(dst, 'project.json')
    with open(pj, encoding='utf-8') as f:
        p = json.load(f)
    for d in p.get('drivers', []):
        if away and d.get('name') in away:
            d.update(host='127.0.0.1', port=away[d['name']].getsockname()[1])
        elif 'port' in d and d.get('type') in ('modbus_tcp', 'modbus_rtu', 'slmp', 'fins', 's7', 'enip', 'ethernet_ip'):      # (modbus_rtu: "host" / "port", fake_modbus.py --framing rtu)
            d['port'] = port
        if d.get('type') == 'mqtt' and broker_port:
            d.update(host='127.0.0.1', port=broker_port, tls=False)
    missing = set(away or ()) - {d.get('name') for d in p.get('drivers', [])}
    if missing:
        raise RuntimeError('"away" names no driver of the project: %s' % ', '.join(sorted(missing)))
    p.setdefault('scripts', []).append({'name': 'compare_values', 'trigger': 'interval', 'interval_ms': 1000,
                                        'code': lua_watch(sc['watch'])})
    with open(pj, 'w', encoding='utf-8') as f:
        json.dump(p, f, indent=1)
    return pj, p.get('display', {})


def free_port(port):
    s = socket.socket()
    try:
        s.bind(('127.0.0.1', port))
        return True
    except OSError:
        return False
    finally:
        s.close()


def fakefb(out):
    """The LD_PRELOAD shim that lets an fbdev build run without a framebuffer (Linux only)."""
    so = os.path.join(out, 'fakefb.so')
    if not os.path.exists(so):
        subprocess.run(['gcc', '-shared', '-fPIC', '-O2', '-o', so, os.path.join(HERE, 'fakefb.c'), '-ldl'], check=True)
    return so


def start_broker(work, send=(), refuse=()):
    """The fake MQTT broker of a scenario with "broker": true - on a port the system gives (it says which)."""
    b = subprocess.Popen([sys.executable, '-I', os.path.join(HERE, 'fake_mqtt.py'), '--port', '0',
                          '--log', os.path.join(work, 'broker.jsonl'), '--send', json.dumps(list(send)),
                          '--refuse', json.dumps(list(refuse))],
                         stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    line = b.stdout.readline().split()
    if len(line) != 2 or line[0] != b'ready':
        b.kill()
        raise RuntimeError('the fake broker did not start: ' + b.stdout.read().decode('utf-8', 'replace'))
    return b, int(line[1])


def run_one(exe, name, sc, work, port, out):
    os.makedirs(work)
    broker, broker_port = start_broker(work, sc.get('broker_send', ()), sc.get('broker_refuse', ())) if sc.get('broker') else (None, None)
    if broker and sc.get('broker_down') is not None:
        threading.Timer(float(sc['broker_down']), broker.kill).start()
    away = away_ports(sc)
    if not free_port(port):
        # (something else has it - on a CI runner often the local end of another program's connection: one the system
        # gives instead, so that a busy port is not a difference)
        s = socket.socket()
        s.bind(('127.0.0.1', 0))
        port = s.getsockname()[1]
        s.close()
    pj, disp = prepare(name, sc, work, port, broker_port, away)
    req = os.path.join(work, 'requests.jsonl')
    dev_args = [sys.executable, '-I', os.path.join(HERE, DEVICES[sc.get('device', 'modbus')]),
                '--port', str(port), '--log', req, '--start-log', os.path.join(work, 'runtime.log')]
    dev_args += [str(a) for a in sc.get('device_args', [])]   # (--start-log: the plan's clock is the runtime's clock of --click)
    if sc.get('plan'):
        dev_args += ['--plan', sc['plan']]
    dev = subprocess.Popen(dev_args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    if dev.stdout.readline().strip() != b'ready':
        dev.kill()
        raise RuntimeError('the fake device did not start: ' + dev.stdout.read().decode('utf-8', 'replace'))
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', TZ='UTC')
    if sys.platform.startswith('linux'):
        w, h = int(disp.get('width', 800)), int(disp.get('height', 480))
        fb = os.path.join(work, 'fb.raw')
        with open(fb, 'wb') as f:
            f.truncate(w * h * 4)
        env.update(HML_FBDEV=fb, HML_FAKEFB_SIZE='%dx%d' % (w, h), LD_PRELOAD=fakefb(out),
                   HML_INPUT='/dev/null', HML_CONSOLE='/dev/null')
    args = [os.path.abspath(exe), pj, '--ignore-active', '--data-dir', os.path.join(work, 'data'),
            '--exit-after', str(sc['run_ms'])]
    for c in sc.get('clicks', []):
        args += ['--click', c]
    for s in sc.get('set', []):
        args += ['--set', s]
    with open(os.path.join(work, 'runtime.log'), 'wb') as lf:
        rc = subprocess.run(args, stdout=lf, stderr=subprocess.STDOUT, env=env, cwd=work,
                            timeout=sc['run_ms'] / 1000 + 60).returncode
    time.sleep(0.2)
    dev.kill()
    dev.wait()
    for s in away.values():
        s.close()
    if broker:
        broker.kill()
        broker.wait()
    if os.path.exists(os.path.join(work, 'fb.raw')):
        os.remove(os.path.join(work, 'fb.raw'))   # (the picture; the report does not need it)
    return record(work, rc, sc['watch'])


# ---------------------------------------------------------------- the record: what a run did, normalised

def fmt_event(e):
    k = e[0]
    if k in ('R', 'W'):
        if k == 'W' and isinstance(e[3], list):
            return 'W %s %s %s %s %s' % (e[1], e[2], json.dumps(e[3]), *[str(x) for x in e[4:6]])
        return '%s %s %s x%s %s' % (k, e[1], e[2], e[3], ' '.join(str(x) for x in e[4:]))
    return ' '.join(str(x) for x in e)


def requests_section(path):
    out = []
    reads = set()

    def flush():
        for r in sorted(reads):
            out.append('  ' + r)
        reads.clear()
    if not os.path.exists(path):
        return ['(the device got nothing)']
    with open(path, encoding='utf-8') as f:
        events = [json.loads(l) for l in f if l.strip()]
    for e in events:
        if e[0] == 'plan':
            flush()
            out.append('== plan ' + e[1])
        elif e[0] == 'W':
            flush()
            out.append(fmt_event(e))
        else:
            reads.add(fmt_event(e))
    flush()
    return out


VLINE = re.compile(r'\[script\] V((?: \S+=.*)*)$')


def values_section(log, watch):
    """Each watched tag with the values it went through (one sample a second, a repeated value once)."""
    seq = {t: [] for t in watch}
    pat = re.compile(''.join(r' %s=(.*?)' % re.escape(t) for t in watch) + '$')
    with open(log, encoding='utf-8', errors='replace') as f:
        for l in f:
            m = VLINE.search(l.rstrip())
            m = m and pat.match(m.group(1))
            if not m:
                continue
            for t, v in zip(watch, m.groups()):
                if not seq[t] or seq[t][-1] != v:
                    seq[t].append(v)
    return ['%s: %s' % (t, ' -> '.join(seq[t]) or '(never logged)') for t in watch]


TIME = re.compile(r'\d{4}-\d\d-\d\d[ T]\d\d:\d\d(:\d\d(\.\d+)?)?Z?|\d\d:\d\d:\d\d(\.\d+)?')


def files_section(work):
    out = []
    found = []
    for base, _, files in os.walk(work):
        for fn in files:
            if fn.lower().endswith(('.csv', '.part')):
                found.append(os.path.join(base, fn))
    for p in sorted(found, key=lambda x: re.sub(r'\d+', 'N', os.path.relpath(x, work).replace(os.sep, '/'))):
        rel = re.sub(r'\d+', 'N', os.path.relpath(p, work).replace(os.sep, '/'))
        out.append('file ' + rel)
        try:
            with open(p, encoding='utf-8-sig', errors='replace', newline='') as f:
                rows = list(csv.reader(f))
        except OSError as e:
            out.append('  cannot read: %s' % e)
            continue
        if rows:
            out.append('  header: ' + ','.join(rows[0]))
        out.append('  rows: %d' % max(0, len(rows) - 1))
        for r in rows[1:]:
            out.append('  row: ' + ','.join(TIME.sub('T', c) for c in r))
    return out


def broker_section(path):
    """What the fake broker got, in its order (times in a payload as T)."""
    with open(path, encoding='utf-8') as f:
        events = [json.loads(l) for l in f if l.strip()]
    return [' '.join(TIME.sub('T', str(x)) for x in e) for e in events]


def record(work, rc, watch):
    lines = ['## exit code %d' % rc, '## requests']
    lines += requests_section(os.path.join(work, 'requests.jsonl'))
    lines += ['## values'] + values_section(os.path.join(work, 'runtime.log'), watch)
    lines += ['## files'] + files_section(work)
    if os.path.exists(os.path.join(work, 'broker.jsonl')):
        lines += ['## broker'] + broker_section(os.path.join(work, 'broker.jsonl'))
    return lines


# ---------------------------------------------------------------- expected differences

def load_expected(name):
    """tools/compare/expected/<scenario>.txt: lines '<sign> <text> | <reason>' - sign '-' only in the baseline, '+' only
    in the new build; text may use * for any characters; the reason names the changelog entry (changelog.d/<file> or
    CHANGELOG.md <version>). Empty lines and lines starting with # are ignored."""
    out, errors = [], []
    p = os.path.join(EXPECTED, '%s.txt' % name)
    if name is None or not os.path.exists(p):
        return out, errors
    with open(p, encoding='utf-8') as f:
        for i, l in enumerate(f, 1):
            l = l.rstrip('\n')
            if not l.strip() or l.startswith('#'):
                continue
            m = re.match(r'^([+-]) (.*?) \| (.*)$', l)
            if not m or not m.group(3).strip():
                errors.append('%s:%d: want "<+|-> <line> | <reason>": %s' % (os.path.relpath(p, ROOT), i, l))
                continue
            if not re.search(r'changelog\.d/[\w.-]+\.md|CHANGELOG\.md', m.group(3)):
                errors.append('%s:%d: the reason names no changelog entry (changelog.d/<file>.md or CHANGELOG.md): %s'
                              % (os.path.relpath(p, ROOT), i, l))
                continue
            out.append({'sign': m.group(1), 'pat': m.group(2), 'reason': m.group(3).strip(), 'used': 0, 'line': i,
                        're': re.compile('^' + re.escape(m.group(2).strip()).replace(r'\*', '.*') + '$')})
    # (an entry that is "BEING REVERTED" stands for a change that a pull request on its way takes out again: the
    # difference is let through meanwhile, marked as such in the report, and the line goes when the revert is merged)
    return out, errors


def compare(name, old, new):
    """The differences between the two records, each with the expected entry that explains it (or None)."""
    exp, errors = load_expected(name)
    diffs = []
    for l in difflib.unified_diff(old, new, 'baseline', 'new', n=2, lineterm=''):
        if l.startswith(('---', '+++', '@@')):
            diffs.append((l, None, True))
            continue
        if l[:1] in '+-':
            hit = None
            for e in exp:
                if e['sign'] == l[0] and e['re'].match(l[1:].strip()):
                    hit = e
                    e['used'] += 1
                    break
            diffs.append((l, hit, False))
        else:
            diffs.append((l, None, True))
    unexplained = [d for d in diffs if not d[2] and d[1] is None]
    stale = [e for e in exp if not e['used']]
    return diffs, unexplained, stale, errors


# ---------------------------------------------------------------- main

def scenarios(only):
    names = sorted(d for d in os.listdir(SCEN) if os.path.exists(os.path.join(SCEN, d, 'scenario.json')))
    if only:
        want = set(only.split(','))
        names = [n for n in names if n in want]
    out = {}
    for n in names:
        with open(os.path.join(SCEN, n, 'scenario.json'), encoding='utf-8') as f:
            out[n] = json.load(f)
    return out


def version(exe):
    try:
        r = subprocess.run([os.path.abspath(exe), '--version'], capture_output=True, timeout=20)
        return (r.stdout + r.stderr).decode('utf-8', 'replace').strip().splitlines()[0]
    except (OSError, subprocess.TimeoutExpired, IndexError) as e:
        return '(no version: %s)' % e


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--new', required=True, help='the runtime of this build')
    ap.add_argument('--old', required=True, help='the runtime of the baseline release (tools/compare/BASELINE)')
    ap.add_argument('--out', default='compare-out')
    ap.add_argument('--only', help='scenarios, comma separated')
    ap.add_argument('--jobs', type=int, default=3)
    ap.add_argument('--port-base', type=int, default=38000)
    ap.add_argument('--self-check', action='store_true', help='run each runtime twice and compare it with itself')
    a = ap.parse_args()

    out = os.path.abspath(a.out)
    if os.path.exists(out):
        shutil.rmtree(out)
    os.makedirs(out)
    scs = scenarios(a.only)
    if not scs:
        print('no scenarios')
        return 2
    with open(os.path.join(HERE, 'BASELINE'), encoding='utf-8') as f:
        baseline = f.read().strip()
    labels = [('old', a.old), ('new', a.new)]
    if a.self_check:
        labels = [('old', a.old), ('old2', a.old), ('new', a.new), ('new2', a.new)]
    jobs = [(n, lab, exe) for n in scs for lab, exe in labels]
    # (a port for each of the runs at the same time: --port-base .. --port-base + --jobs - 1, taken back when a run ends)
    ports = queue.Queue()
    for i in range(a.jobs):
        ports.put(a.port_base + i)

    def run_on_a_port(exe, n, lab):
        port = ports.get()
        try:
            return run_one(exe, n, scs[n], os.path.join(out, 'runs', n, lab), port, out)
        finally:
            ports.put(port)
    t0 = time.time()
    recs = {}
    with concurrent.futures.ThreadPoolExecutor(max_workers=a.jobs) as pool:
        futs = {pool.submit(run_on_a_port, exe, n, lab): (n, lab) for n, lab, exe in jobs}
        for f in concurrent.futures.as_completed(futs):
            n, lab = futs[f]
            try:
                recs[(n, lab)] = f.result()
            except Exception as e:   # noqa: BLE001 - every failure is reported, the run goes on
                recs[(n, lab)] = ['## the run failed: %s' % e]
            with open(os.path.join(out, 'runs', n, lab + '.txt'), 'w', encoding='utf-8') as fo:
                fo.write('\n'.join(recs[(n, lab)]) + '\n')

    rep = ['# Comparison with the previous release', '',
           '- baseline (%s): `%s`' % (baseline, version(a.old)), '- new: `%s`' % version(a.new),
           '- %d scenarios, %.0f s' % (len(scs), time.time() - t0), '']
    bad = 0
    summary = []
    for n, sc in scs.items():
        pairs = [('old', 'new')] if not a.self_check else [('old', 'old2'), ('new', 'new2')]
        for x, y in pairs:
            # (the self check compares a runtime with itself: any difference is one, the expected files do not count)
            diffs, unexplained, stale, errors = compare(None if a.self_check else n, recs[(n, x)], recs[(n, y)])
            title = n if not a.self_check else '%s (%s twice)' % (n, x)
            hits = [d[1] for d in diffs if d[1]]
            state = 'differs - NOT EXPECTED' if unexplained or errors else (
                'differs as expected, partly by what is being reverted' if any(h['reason'].startswith('BEING REVERTED') for h in hits)
                else 'differs as expected' if hits else 'same')
            if unexplained or errors:
                bad += 1
            summary.append('| %s | %s | %s |' % (title, state, sc.get('description', '')))
            if not diffs and not stale and not errors:
                continue
            rep += ['## %s: %s' % (title, state), '', sc.get('description', ''), '']
            for e in errors:
                rep.append('- expected file: ' + e)
            if diffs:
                rep.append('```diff')
                for l, hit, ctx in diffs:
                    if ctx:
                        rep.append(l)
                    elif hit and hit['reason'].startswith('BEING REVERTED'):
                        rep.append('%s    <- being reverted (expected/%s.txt:%d)' % (l, n, hit['line']))
                    elif hit:
                        rep.append('%s    <- expected: %s' % (l, hit['reason']))
                    else:
                        rep.append('%s    <- NOT EXPECTED' % l)
                rep.append('```')
            for e in stale:
                rep.append('- note: expected/%s.txt line %d matched nothing (the difference is gone - remove it): %s %s'
                           % (n, e['line'], e['sign'], e['pat']))
            rep.append('')
    rep[6:6] = ['| scenario | result | what it covers |', '| --- | --- | --- |'] + summary + ['']
    if bad:
        rep += ['---', '',
                '%d scenario(s) differ in a way no entry of tools/compare/expected/ explains. If the difference is '
                'intended, add each line to tools/compare/expected/<scenario>.txt as `<+|-> <line> | <reason naming '
                'the changelog entry>`; if not, it is a regression. The records and the runtime logs of each run are '
                'in runs/<scenario>/.' % bad]
    text = '\n'.join(rep) + '\n'
    with open(os.path.join(out, 'report.md'), 'w', encoding='utf-8') as f:
        f.write(text)
    sys.stdout.write(text)
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
