"""Checks the EtherNet/IP driver of the runtime against the Logix simulator of cpppo
(https://github.com/pjkundert/cpppo): an implementation of EtherNet/IP and CIP that was not
written with this runtime, so a misunderstanding on our side does not go unnoticed (the unit
tests talk to a fake PLC that we wrote ourselves).

    pip install cpppo
    python tools/enip_check.py [--runtime build/bin/hml_runtime.exe]

The script starts cpppo's server (python -m cpppo.server.enip) on a free local port with tags of
every type cpppo has, puts values into them with cpppo's own client, runs the runtime with a small
project (headless) whose script prints what the tags hold and then writes other values, and reads
the tags back with cpppo's client. A second run is against a server that takes only the route
"1/0" (a good and a wrong route).
Not part of ctest: it needs cpppo. (With "python -I" a package installed for the user only is not
found.) Exit code 0 = all passed, 2 = could not run. No process is left running.

What cpppo cannot show: the STRING structure of Logix (LEN + DATA[82], structure handle 0x0FCE;
cpppo has the CIP STRING and SHORT_STRING instead), Read Modify Write (0x4E, for a bit of an
integer), arrays of more than one dimension, real structures (cpppo takes "Line.Speed" as a tag
of that name), a route failure as a ControlLogix reports it (cpppo answers a wrong route, and a
service it does not know, with the encapsulation status 0x0008, which the specification does not
define, and then closes the connection), slow answers (its "--delay" has no effect in 5.8.0).
And a simulator is not a PLC: see the note at the driver.
"""
import argparse, json, os, re, shutil, socket, subprocess, sys, tempfile, time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)

try:
    import cpppo
    from cpppo.server.enip import client as enip_client
except Exception as e:
    print('cpppo is needed for this check and could not be loaded (%s: %s).' % (type(e).__name__, e))
    print('Install it with:  pip install cpppo   (and run this script without "python -I" if it is installed for the user only)')
    sys.exit(2)


def free_port():
    s = socket.socket()
    s.bind(('127.0.0.1', 0))
    port = s.getsockname()[1]
    s.close()
    return port


class Server:
    """cpppo's Logix simulator in a process of its own."""

    def __init__(self, tags, extra=()):
        self.port = free_port()
        # (its log goes to stderr: "--log" does not work on Windows, it needs SIGHUP)
        self.log = tempfile.NamedTemporaryFile(prefix='hml_cpppo_', suffix='.log', delete=False)
        cmd = [sys.executable, '-m', 'cpppo.server.enip', '--address', '127.0.0.1:%d' % self.port, '--no-udp',
               '-v'] + list(extra) + list(tags)
        self.proc = subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=self.log)
        deadline = time.time() + 20
        while time.time() < deadline:
            if self.proc.poll() is not None:
                why = self.log_text()[-2000:]
                self.stop()
                raise RuntimeError('cpppo\'s server ended at once: %s' % why)
            try:
                socket.create_connection(('127.0.0.1', self.port), timeout=0.5).close()
                return
            except OSError:
                time.sleep(0.2)
        self.stop()
        raise RuntimeError('cpppo\'s server did not listen within 20 s')

    def log_text(self):
        try:
            with open(self.log.name, encoding='utf-8', errors='replace') as f:
                return f.read()
        except OSError:
            return ''

    def ops(self, texts):
        """Reads / writes with cpppo's client, e.g. ["Level=(REAL)12.5", "Count"]. Returns {text: value or None}."""
        out = {}
        with enip_client.connector(host='127.0.0.1', port=self.port, timeout=5) as conn:
            operations = enip_client.parse_operations(texts)
            for i, (idx, dsc, op, rpy, sts, val) in enumerate(conn.pipeline(operations=operations, depth=1)):
                out[texts[i]] = val if sts in (0, None) or sts == (0, []) else None
        return out

    def stop(self):
        if self.proc.poll() is None:
            self.proc.terminate()
            try:
                self.proc.wait(10)
            except subprocess.TimeoutExpired:
                self.proc.kill()
                self.proc.wait(10)
        self.log.close()
        try:
            os.unlink(self.log.name)
        except OSError:
            pass


def run_project(runtime, drivers, tags, expect, writes, seconds=9, later=None):
    """Runs the runtime with these drivers. Its script prints the tags named in `expect` after 3 s,
    then writes `writes`, and 2 s after that `later`. Returns ({tag: text printed}, the output of the runtime)."""
    d = tempfile.mkdtemp(prefix='hml_enip_')
    try:
        os.makedirs(os.path.join(d, 'screens'))
        lua = ['n = (n or 0) + 1', 'if n == 6 then']
        for name in expect:
            lua.append('  print("CHK %s=" .. tostring(tag["%s"]))' % (name, name))
        lua.append('end')
        lua.append('if n == 7 then')
        for name, value in writes.items():
            lua.append('  tag["%s"] = %s' % (name, json.dumps(value)))
        lua.append('end')
        lua.append('if n == 11 then')
        for name, value in (later or {}).items():
            lua.append('  tag["%s"] = %s' % (name, json.dumps(value)))
        lua.append('end')
        project = {'title': 'enip check', 'display': {'width': 320, 'height': 240}, 'start_screen': 's',
                   'tags': tags, 'drivers': drivers,
                   'scripts': [{'name': 'chk', 'trigger': 'interval', 'interval_ms': 500, 'code': lua}],
                   'screens': ['screens/s.json']}
        with open(os.path.join(d, 'project.json'), 'w', encoding='utf-8') as f:
            json.dump(project, f)
        with open(os.path.join(d, 'screens', 's.json'), 'w', encoding='utf-8') as f:
            json.dump({'name': 's', 'children': []}, f)
        env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy')
        r = subprocess.run([runtime, os.path.join(d, 'project.json'), '--exit-after', str(seconds * 1000)],
                           capture_output=True, env=env, timeout=seconds + 30)
        out = (r.stdout + r.stderr).decode('utf-8', 'replace')
        got = {}
        for line in out.splitlines():
            if 'CHK ' in line:
                k, _, v = line.split('CHK ', 1)[1].partition('=')
                got[k] = v.strip()
        return got, out
    finally:
        shutil.rmtree(d, ignore_errors=True)


class Report:
    def __init__(self):
        self.bad = 0
        self.n = 0

    def check(self, what, got, want, tol=None):
        self.n += 1
        try:
            ok = (abs(float(got) - float(want)) <= tol) if tol is not None else (got == want)
        except (TypeError, ValueError):
            ok = False
        if not ok:
            self.bad += 1
        print('  %-4s %-58s %s%s' % ('ok' if ok else 'FAIL', what, got, '' if ok else '   (expected %s)' % (want,)))
        return ok

    def warnings(self, out, allow=()):
        for line in out.splitlines():
            if ('WARN' in line or 'ERROR' in line) and not any(a in line for a in allow):
                self.n += 1
                self.bad += 1
                print('  FAIL the runtime said: ' + line.strip())


def T(name, typ): return {'name': name, 'type': typ, 'init': '' if typ == 'string' else (False if typ == 'bool' else 0)}


def lines_with(out, *parts):
    return [l for l in out.splitlines() if all(p in l for p in parts)]


def one(v):
    """cpppo's client answers a list of the elements read."""
    return v[0] if isinstance(v, list) and len(v) == 1 else v


MANY = 60          # scalar tags, more than one request of ~500 bytes holds


def check_types(runtime, rep):
    tags_cpppo = ['B=BOOL', 'S8=SINT', 'I16=INT', 'D32=DINT', 'L64=LINT', 'U8=USINT', 'U16=UINT', 'U32=UDINT', 'UL64=ULINT',
                  'R=REAL', 'LR=LREAL', 'SS=SSTRING', 'CS=STRING', 'Arr=DINT[100]', 'Line.Speed=REAL', 'Program:Main.Count=DINT',
                  'Flags=DINT',
                  'WB=BOOL', 'WS8=SINT', 'WI16=INT', 'WD32=DINT', 'WL64=LINT', 'WU8=USINT', 'WU16=UINT', 'WU32=UDINT',
                  'WR=REAL', 'WLR=LREAL', 'WArr=INT[10]', 'WLine.Speed=REAL', 'WFlags=DINT', 'WSS=SSTRING', 'WX=INT'] + \
                 ['Tag_%02d=DINT' % i for i in range(MANY)]
    srv = Server(tags_cpppo)
    try:
        print('enip against the Logix simulator of cpppo %s (port %d)' % (getattr(cpppo, '__version__', '?'), srv.port))
        put = ['B=(BOOL)1', 'S8=(SINT)-56', 'I16=(INT)-1234', 'D32=(DINT)-100000', 'L64=(LINT)-5000000000',
               'U8=(USINT)200', 'U16=(UINT)40000', 'U32=(UDINT)3000000000', 'UL64=(ULINT)12345678901234',
               'R=(REAL)12.5', 'LR=(LREAL)0.1', 'SS=(SSTRING)HELLO', 'CS=(STRING)Hi there',
               'Arr[0]=(DINT)10', 'Arr[7]=(DINT)17', 'Arr[8]=(DINT)18', 'Arr[99]=(DINT)99', 'Line.Speed=(REAL)2.5',
               'Program:Main.Count=(DINT)42', 'Flags=(DINT)40', 'WFlags=(DINT)1', 'WSS=(SSTRING)OLD'] + \
              ['Tag_%02d=(DINT)%d' % (i, 1000 + i) for i in range(MANY)]
        res = srv.ops(put)
        bad = [k for k, v in res.items() if v is None]
        if bad:
            raise RuntimeError('cpppo\'s client could not put the values in: %s' % bad)

        tags = [T(n, 'bool') for n in ('online', 'online2', 'b', 'f3', 'f4', 'f5', 'wb', 'wf3')] + \
               [T(n, 'int') for n in ('s8', 'i16', 'd32', 'l64', 'u8', 'u16', 'u32', 'ul64', 'a0', 'a7', 'a8', 'a99',
                                      'count', 'nope', 'ws8', 'wi16', 'wd32', 'wl64', 'wu8', 'wu16', 'wu32', 'warr3', 'wx', 'd32b')] + \
               [T(n, 'float') for n in ('r', 'lr', 'speed', 'wr', 'wlr', 'wspeed')] + \
               [T(n, 'string') for n in ('ss', 'cs', 'wss')] + [T('t%02d' % i, 'int') for i in range(MANY)]
        rows = [
            {'tag': 'b', 'addr': 'B'}, {'tag': 's8', 'addr': 'S8'}, {'tag': 'i16', 'addr': 'I16'}, {'tag': 'd32', 'addr': 'D32'},
            {'tag': 'l64', 'addr': 'L64'}, {'tag': 'u8', 'addr': 'U8'}, {'tag': 'u16', 'addr': 'U16'}, {'tag': 'u32', 'addr': 'U32'},
            {'tag': 'ul64', 'addr': 'UL64'}, {'tag': 'r', 'addr': 'R'}, {'tag': 'lr', 'addr': 'LR'},
            {'tag': 'ss', 'addr': 'SS'}, {'tag': 'cs', 'addr': 'CS'},
            {'tag': 'a0', 'addr': 'Arr[0]'}, {'tag': 'a7', 'addr': 'Arr[7]'}, {'tag': 'a8', 'addr': 'Arr[8]'}, {'tag': 'a99', 'addr': 'Arr[99]'},
            {'tag': 'speed', 'addr': 'Line.Speed'}, {'tag': 'count', 'addr': 'Program:Main.Count'},
            {'tag': 'f3', 'addr': 'Flags.3'}, {'tag': 'f4', 'addr': 'Flags.4'}, {'tag': 'f5', 'addr': 'Flags.5'},
            {'tag': 'nope', 'addr': 'Nope', 'access': 'ro'},
            {'tag': 'wb', 'addr': 'WB'}, {'tag': 'ws8', 'addr': 'WS8'}, {'tag': 'wi16', 'addr': 'WI16'}, {'tag': 'wd32', 'addr': 'WD32'},
            {'tag': 'wl64', 'addr': 'WL64'}, {'tag': 'wu8', 'addr': 'WU8'}, {'tag': 'wu16', 'addr': 'WU16'}, {'tag': 'wu32', 'addr': 'WU32'},
            {'tag': 'wr', 'addr': 'WR'}, {'tag': 'wlr', 'addr': 'WLR'}, {'tag': 'warr3', 'addr': 'WArr[3]'},
            {'tag': 'wspeed', 'addr': 'WLine.Speed'}, {'tag': 'wf3', 'addr': 'WFlags.3'}, {'tag': 'wss', 'addr': 'WSS'},
            {'tag': 'wx', 'addr': 'WX', 'access': 'wo', 'dtype': 'dint'},          # an INT in the PLC: the write is of the wrong type
        ] + [{'tag': 't%02d' % i, 'addr': 'Tag_%02d' % i, 'access': 'ro'} for i in range(MANY)]
        drivers = [
            {'type': 'enip', 'name': 'routed', 'host': '127.0.0.1', 'port': srv.port, 'status_tag': 'online',
             'poll_ms': 100, 'timeout_ms': 1000, 'map': rows},
            # the same PLC without a route (as for a CompactLogix 5380 or an Omron NJ): straight to its Message Router
            {'type': 'enip', 'name': 'direct', 'host': '127.0.0.1', 'port': srv.port, 'path': '', 'status_tag': 'online2',
             'poll_ms': 100, 'timeout_ms': 1000, 'map': [{'tag': 'd32b', 'addr': 'D32', 'access': 'ro'}]},
            # one round only (poll_ms of a minute), the types given: how many requests the 60 tags take
            {'type': 'enip', 'name': 'once', 'host': '127.0.0.1', 'port': srv.port, 'poll_ms': 60000, 'timeout_ms': 1000,
             'map': [{'tag': 'm%02d' % i, 'addr': 'Tag_%02d' % i, 'access': 'ro', 'dtype': 'dint'} for i in range(MANY)]},
        ]
        tags += [T('m%02d' % i, 'int') for i in range(MANY)]
        writes = {'wb': True, 'ws8': -2, 'wi16': -1234, 'wd32': -70000, 'wl64': -5000000000, 'wu8': 200, 'wu16': 40000,
                  'wu32': 3000000000, 'wr': 1.5, 'wlr': 0.1, 'warr3': 77, 'wspeed': 2.25, 'wss': 'NEW', 'wx': 5}
        # (after the others: cpppo closes the connection after refusing it, and a write that meets a
        # closed connection is not sent again later)
        later = {'wf3': True}
        expect = ['m%02d' % (MANY - 1), 'online', 'online2', 'b', 's8', 'i16', 'd32', 'l64', 'u8', 'u16', 'u32', 'ul64', 'r', 'lr', 'ss', 'cs',
                  'a0', 'a7', 'a8', 'a99', 'speed', 'count', 'f3', 'f4', 'f5', 'nope', 'd32b', 't00', 't%02d' % (MANY - 1)]
        log_before = len(srv.log_text())
        got, out = run_project(runtime, drivers, tags, expect, writes, later=later)
        time.sleep(1.5)                     # (cpppo logs a connection that ended a moment later)

        print('reading')
        rep.check('online (route 1,0, the default)', got.get('online'), 'true')
        rep.check('online2 (no route: the Message Router itself)', got.get('online2'), 'true')
        rep.check('BOOL B -> b', got.get('b'), 'true')
        rep.check('SINT S8 -> s8', got.get('s8'), -56, 0)
        rep.check('INT I16 -> i16', got.get('i16'), -1234, 0)
        rep.check('DINT D32 -> d32', got.get('d32'), -100000, 0)
        rep.check('LINT L64 -> l64', got.get('l64'), -5000000000, 0)
        rep.check('USINT U8 -> u8', got.get('u8'), 200, 0)
        rep.check('UINT U16 -> u16', got.get('u16'), 40000, 0)
        rep.check('UDINT U32 -> u32', got.get('u32'), 3000000000, 0)
        rep.check('ULINT UL64 -> ul64', got.get('ul64'), 12345678901234, 0)
        rep.check('REAL R -> r', got.get('r'), 12.5, 1e-6)
        rep.check('LREAL LR -> lr (0.1 exactly as a double)', got.get('lr'), 0.1, 1e-15)
        rep.check('SHORT_STRING SS -> ss', got.get('ss'), 'HELLO')
        rep.check('CIP STRING CS -> cs', got.get('cs'), 'Hi there')
        rep.check('Arr[0] (elements read together)', got.get('a0'), 10, 0)
        rep.check('Arr[7]', got.get('a7'), 17, 0)
        rep.check('Arr[8]', got.get('a8'), 18, 0)
        rep.check('Arr[99] (far away: a Read Tag of its own)', got.get('a99'), 99, 0)
        rep.check('Line.Speed (two symbolic segments)', got.get('speed'), 2.5, 1e-6)
        rep.check('Program:Main.Count', got.get('count'), 42, 0)
        rep.check('Flags.3 (Flags = 40 = bits 3 and 5)', got.get('f3'), 'true')
        rep.check('Flags.4', got.get('f4'), 'false')
        rep.check('Flags.5', got.get('f5'), 'true')
        rep.check('Nope (no such tag): the tag stays', got.get('nope'), 0, 0)
        rep.check('the second driver (no route) reads D32', got.get('d32b'), -100000, 0)
        rep.check('Tag_00 (%d tags in Multiple Service Packets)' % MANY, got.get('t00'), 1000, 0)
        rep.check('Tag_%02d' % (MANY - 1), got.get('t%02d' % (MANY - 1)), 1000 + MANY - 1, 0)
        nope = lines_with(out, 'Nope', 'the PLC refused')
        rep.check('Nope: the refusal is in the log, once', len(nope), 1)
        if nope:
            print('       (%s)' % nope[0].split('enip:', 1)[-1].strip())
        rep.check('one round of %d tags: m%02d' % (MANY, MANY - 1), got.get('m%02d' % (MANY - 1)), 1000 + MANY - 1, 0)
        # cpppo logs the requests of each connection when it ends: the one of "once" is the smallest
        # (RegisterSession, the reads of one round, UnRegisterSession)
        counts = [int(n) for n in re.findall(r'processed\s+(\d+) requests', srv.log_text()[log_before:])]
        least = min(counts) if counts else None
        print("       (requests per connection, as cpppo counted them: %s)" % counts)
        rep.check('one round of %d tags in few requests (cpppo counted %s, with the session)' % (MANY, least), least is not None and least <= 5, True)

        print('writing (read back with cpppo\'s client)')
        back = srv.ops(['WB', 'WS8', 'WI16', 'WD32', 'WL64', 'WU8', 'WU16', 'WU32', 'WR', 'WLR', 'WArr[3]', 'WArr[2]', 'WArr[4]',
                        'WLine.Speed', 'WFlags', 'WSS', 'WX'])
        rep.check('wb -> WB', one(back['WB']), True)
        rep.check('ws8 -> WS8', one(back['WS8']), -2)
        rep.check('wi16 -> WI16', one(back['WI16']), -1234)
        rep.check('wd32 -> WD32', one(back['WD32']), -70000)
        rep.check('wl64 -> WL64', one(back['WL64']), -5000000000)
        rep.check('wu8 -> WU8', one(back['WU8']), 200)
        rep.check('wu16 -> WU16', one(back['WU16']), 40000)
        rep.check('wu32 -> WU32', one(back['WU32']), 3000000000)
        rep.check('wr -> WR', one(back['WR']), 1.5)
        rep.check('wlr -> WLR (0.1 exactly)', one(back['WLR']), 0.1)
        rep.check('warr3 -> WArr[3]', one(back['WArr[3]']), 77)
        rep.check('WArr[2] and WArr[4] untouched', (one(back['WArr[2]']), one(back['WArr[4]'])), (0, 0))
        rep.check('wspeed -> WLine.Speed', one(back['WLine.Speed']), 2.25)
        rep.check('wss -> WSS: not written (a SHORT_STRING)', one(back['WSS']), 'OLD')
        rep.check('wx (dtype dint into an INT): not written', one(back['WX']), 0)
        wx = lines_with(out, "writing 'wx'", 'the PLC refused')
        rep.check('wx: the PLC\'s refusal is in the log', len(wx), 1)
        if wx:
            print('       (%s)' % wx[0].split('refused:', 1)[-1].strip())
        # Read Modify Write (a bit alone): cpppo does not have it. It answers what it cannot parse with
        # the encapsulation status 0x0008, which the specification does not define (a CIP status
        # "service not supported" in the reply would be the right answer).
        wf = lines_with(out, "writing 'wf3'", 'the PLC refused')
        rmw = one(back['WFlags'])
        if rmw == 9:
            rep.check('wf3 -> WFlags.3 (Read Modify Write)', rmw, 9)
        else:
            rep.check('wf3 -> WFlags.3: cpppo refuses Read Modify Write; said, WFlags as it was', len(wf) == 1 and rmw == 1, True)
            if wf:
                print('       (%s)' % wf[0].split('refused:', 1)[-1].strip())
        # cpppo then closes the TCP connection: one reconnect, after that one only
        rep.check('after cpppo closed the connection: one reconnect', len(lines_with(out, 'reconnecting')), 1)
        wss = lines_with(out, "writing 'wss'")
        rep.check('wss: "not supported" is said', len(wss) == 1 and 'not supported' in wss[0], True)
        rep.warnings(out, allow=('Nope', "writing 'wx'", "writing 'wf3'", "writing 'wss'", 'connection closed'))
        if rep.bad:
            print(out[-4000:])
    finally:
        srv.stop()


def check_route(runtime, rep):
    srv = Server(['D32=DINT'], extra=['--route-path', '"1/0"'])
    try:
        print('the route: a server that takes only "1/0" (port %d)' % srv.port)
        srv.ops(['D32=(DINT)-77'])
        tags = [T('online', 'bool'), T('online2', 'bool'), T('v', 'int'), T('w', 'int')]
        drivers = [
            {'type': 'enip', 'name': 'good', 'host': '127.0.0.1', 'port': srv.port, 'slot': 0, 'status_tag': 'online',
             'poll_ms': 100, 'map': [{'tag': 'v', 'addr': 'D32', 'access': 'ro'}]},
            {'type': 'enip', 'name': 'wrong', 'host': '127.0.0.1', 'port': srv.port, 'path': '1,3', 'status_tag': 'online2',
             'poll_ms': 100, 'map': [{'tag': 'w', 'addr': 'D32', 'access': 'ro'}]},
        ]
        got, out = run_project(runtime, drivers, tags, ['online', 'online2', 'v', 'w'], {}, seconds=7)
        rep.check('"slot": 0 (the route 1,0): online', got.get('online'), 'true')
        rep.check('"slot": 0: D32 read', got.get('v'), -77, 0)
        rep.check('"path": "1,3" (refused): nothing read', got.get('w'), 0, 0)
        # A ControlLogix answers a route to an empty slot with an Unconnected Send reply (0xD2, status
        # 0x01, extended 0x0312 or 0x0204): the driver goes offline and says "the route ... failed" (the
        # unit tests show it). cpppo answers with the encapsulation status 0x0008 instead.
        said = lines_with(out, 'D32', 'the PLC refused')
        route = lines_with(out, 'the route "1,3"')
        rep.check('"path": "1,3": the refusal is said, once', len(said) + len(route), 1)
        for l in said + route:
            print('       (%s)' % l.split('enip:', 1)[-1].strip())
        rep.warnings(out, allow=('D32', 'the route "1,3"', 'communication error'))
        if rep.bad:
            print(out[-3000:])
    finally:
        srv.stop()


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--runtime', default=os.path.join(ROOT, 'build', 'bin', 'hml_runtime.exe' if os.name == 'nt' else 'hml_runtime'))
    a = ap.parse_args()
    if not os.path.exists(a.runtime):
        print('no runtime at %s (build it, or name it with --runtime)' % a.runtime)
        return 2
    rep = Report()
    try:
        check_types(a.runtime, rep)
        check_route(a.runtime, rep)
    except Exception as e:
        print('cpppo\'s server could not be used (%s: %s)' % (type(e).__name__, e))
        return 2
    print('%d checks, %d failed' % (rep.n, rep.bad))
    return 1 if rep.bad else 0


if __name__ == '__main__':
    sys.exit(main())
