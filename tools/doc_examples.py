#!/usr/bin/env python3
"""Every JSON example of the documents is run through `hml_runtime --check`, so that an example cannot rot.

    python tools/doc_examples.py <hml_runtime> <a folder for the projects> [--all] [--only <text>]

Each ```json block of README.md, README.ja.md and the skill (tools/skill/hml-screens) is completed into a minimal
project - the way tools/designer/test/readme_forms.js reads the README: an example is a whole value, the inside of an
object ("key": ..., "key": ...) or a list without its brackets; "..." stands for what is left out - and checked. What an
example names and does not define (a tag, a screen, a data log group, a script, a picture) is added, as a reader would
have it in the project already; what `--check` says beyond that is a mistake of the example.

Review 5 (MD7) found five examples of the README and one of the skill that failed the check as written (a Modbus map
without write_ranges, rows outside the driver's write_ranges, a date in the past, a colour map without a default):
nothing had run them since they were written. ctest runs this (tests/CMakeLists.txt: doc_examples).

An example that cannot pass on its own (it shows a mistake, or half of a thing) is listed in EXPECTED with the reason
and with what the check has to say about it - so that it cannot start to fail for another reason either.
Exit code 0: every example passes (or says exactly what is expected of it).
"""
import concurrent.futures
import json
import os
import re
import shutil
import subprocess
import sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SKILL = 'tools/skill/hml-screens'
DOCS = ['README.md', 'README.ja.md', SKILL + '/SKILL.md'] + [SKILL + '/reference/' + f for f in sorted(os.listdir(os.path.join(REPO, SKILL, 'reference')))]

# (document, the beginning of the first line of the example) -> what `--check` says of it, and why that is right.
# The same example in README.md and README.ja.md has one entry for both (the document is given as its beginning).
EXPECTED = [
    {'doc': 'README', 'first': '"bind": {', 'says': ['image_recolor is for image widgets', "unknown property 'fill'", "unknown property 'stroke'",
                                                     'bind.fill does nothing on a button', 'bind.stroke does nothing on a button'],
     'why': 'the example lists every property a "bind" can have; no one widget takes them all'},
    {'doc': SKILL + '/reference/binding-and-actions.md', 'first': '"bind": {', 'says': ['image_recolor is for image widgets'],
     'why': 'the example lists every property a "bind" can have; no one widget takes them all'},
]

# The examples that are no part of a project: the settings file of the runtime (hml_runtime.json), in README.md and README.ja.md.
NOT_PROJECTS = 2
# The scenarios of `--test` ({ "name", "steps" }): no part of a project either - their form is tested by
# tests/test_scenario.cpp. In README.md, README.ja.md and the skill.
SCENARIOS = 3

TOP = ['title', 'start_screen', 'tags', 'drivers', 'screens', 'font', 'theme', 'display', 'locale', 'alarms', 'data_log', 'operation_log', 'system_log',
       'users', 'mail', 'uploads', 'recipes', 'scanner', 'schedules', 'screen_saver', 'scripts', 'sound', 'system_access', 'simulation', 'transfers', 'remote', 'texts',
       'languages', 'language', 'system_language', 'key_management', 'comm_warning', 'comm_warning_reopen_min', 'equipment']


def schema():
    """What the designer knows (widget types, driver types, events, style objects): src/check_schema.inc - its pieces
    of text joined (MSVC takes a string literal of 16 KB at most: the JSON is cut into several)."""
    text = open(os.path.join(REPO, 'src', 'check_schema.inc'), encoding='utf-8').read()
    return json.loads(''.join(re.findall(r'R"hmlschema\((.*?)\)hmlschema"', text, re.S)))


S = schema()
WTYPES = set(S['types']) | {'container', 'obj'}
DTYPES = set(S['drivers'])
WONLY = set(S['events']) | {'bind', 'animate'} | set(S['selectors'])


def strip_comments(t):
    out, i, s = [], 0, False
    while i < len(t):
        c = t[i]
        if s:
            out.append(c)
            if c == '\\' and i + 1 < len(t):
                out.append(t[i + 1])
                i += 1
            elif c == '"':
                s = False
        elif c == '"':
            s = True
            out.append(c)
        elif t[i:i + 2] == '//':
            while i < len(t) and t[i] != '\n':
                i += 1
            continue
        elif t[i:i + 2] == '/*':
            j = t.find('*/', i)
            i = len(t) if j < 0 else j + 2
            continue
        else:
            out.append(c)
        i += 1
    return ''.join(out)


def loose(t):
    """The values of an example: (how it was read, [values]) or (None, None)."""
    t = strip_comments(t)
    t = re.sub(r',?\s*\.\.\.\s*(?=[\]}])', '', t)
    t = re.sub(r'\[\s*\.\.\.\s*,', '[', t)
    t = re.sub(r'\{\s*\.\.\.\s*,', '{', t)
    t = re.sub(r',\s*\.\.\.\s*,', ',', t)
    t = re.sub(r'^\s*\.\.\.\s*,?\s*$', '', t, flags=re.M)
    t = re.sub(r',(\s*[\]}])', r'\1', t)
    chunks, depth, start, s, i = [], 0, -1, False, 0
    while i < len(t):
        c = t[i]
        if s:
            if c == '\\':
                i += 1
            elif c == '"':
                s = False
        elif c == '"':
            s = True
        elif c in '{[':
            if depth == 0:
                start = i
            depth += 1
        elif c in '}]':
            depth -= 1
            if depth == 0:
                chunks.append(t[start:i + 1])
        i += 1
    body = t.strip().rstrip(',')
    for how, cand in (('whole', t), ('inside-object', '{' + body + '}'), ('inside-list', '[' + body + ']'), ('chunks', '[' + ','.join(chunks) + ']')):
        try:
            v = json.loads(cand)
        except ValueError:
            continue
        if isinstance(v, (dict, list)):
            return how, (v if isinstance(v, list) else [v])
    return None, None


def compose(values):
    """A project that holds the values of an example where they belong."""
    p = {'title': 'x', 'display': {'width': 800, 'height': 480}, 'start_screen': 'main_', 'tags': [], 'screens': []}
    main = {'name': 'main_', 'children': []}
    screens, loose_values = [main], []

    def take(v):
        if not isinstance(v, dict):
            loose_values.append(v)
            return
        keys, ty = list(v.keys()), v.get('type')
        if isinstance(ty, str) and ty in WTYPES:
            main['children'].append(v)
        elif isinstance(ty, str) and ty in DTYPES:
            p.setdefault('drivers', []).append(v)
        elif isinstance(v.get('children'), list) and ty is None and 'title' not in keys and 'screens' not in keys:
            screens.append(v if v.get('name') else dict(v, name='s%d' % len(screens)))
        elif keys and all(k in TOP for k in keys):
            for k in keys:
                if k == 'screens':
                    for sc in v[k]:
                        if isinstance(sc, dict):
                            screens.append(sc)
                        elif isinstance(sc, str):                    # ("screens/main.json": a screen of that name)
                            screens.append({'name': os.path.splitext(os.path.basename(sc))[0], 'children': []})
                elif k == 'start_screen':
                    p['want_start'] = v[k]
                elif k == 'tags' and isinstance(v[k], list):
                    p['tags'] += v[k]
                elif k == 'drivers' and isinstance(v[k], list):
                    p.setdefault('drivers', [])
                    p['drivers'] += v[k]
                else:
                    p[k] = v[k]
        elif keys and all(k in WONLY for k in keys):
            main['children'].append(dict({'type': 'button', 'text': 'x'}, **v))
        elif 'action' in keys:
            main['children'].append({'type': 'button', 'text': 'x', 'on_click': v})
        elif 'name' in keys and isinstance(ty, str) and ty in ('bool', 'int', 'float', 'string'):
            p['tags'].append(v)
        # rows shown on their own: of the simulation, of the alarms; the tables of an MQTT driver
        elif 'tag' in keys and 'mode' in keys:
            p.setdefault('simulation', {'items': []})['items'].append(v)
        elif 'name' in keys and 'tag' in keys and 'message' in keys:
            p.setdefault('alarms', {}).setdefault('items', []).append(v)
        elif keys and all(k in ('publish', 'subscribe') for k in keys):
            p.setdefault('drivers', []).append(dict({'type': 'mqtt', 'host': 'broker.example'}, **v))
        else:
            loose_values.append(v)
            return
        p['took'] = True

    for v in values:
        take(v)
    took = p.pop('took', False)
    names = []
    for s in screens:                                                # (a name twice: the first one)
        if s.get('name') in names:
            continue
        names.append(s.get('name'))
        p['screens'].append(s)
    ws = p.pop('want_start', None)
    if ws in names:
        p['start_screen'] = ws
    return (p if took else None), loose_values


def check(runtime, folder):
    r = subprocess.run([runtime, os.path.join(folder, 'project.json'), '--check'], capture_output=True, text=True, encoding='utf-8', errors='replace', timeout=300)
    out = [l for l in (r.stdout + r.stderr).strip().splitlines() if not l.startswith('[hml ')]
    return r.returncode, out


def run_block(runtime, out_dir, doc, line, text):
    how, vals = loose(text)
    if vals is None:
        return {'status': 'UNPARSED', 'out': []}
    if len(vals) == 1 and isinstance(vals[0], dict) and isinstance(vals[0].get('steps'), list):
        return {'status': 'SCENARIO', 'out': []}
    p, loose_values = compose(vals)
    if p is None:
        # nothing of a project in it (the settings file of the runtime)
        return {'status': 'NOT A PROJECT', 'out': [], 'loose': loose_values}
    folder = os.path.join(out_dir, re.sub(r'[^A-Za-z0-9]', '_', doc) + '_%d' % line)
    os.makedirs(folder, exist_ok=True)
    added = []
    rc, out = 1, []
    for _ in range(12):
        with open(os.path.join(folder, 'project.json'), 'w', encoding='utf-8') as f:
            json.dump(p, f, ensure_ascii=False, indent=1)
        rc, out = check(runtime, folder)
        more = False
        have = {t.get('name'): t for t in p['tags'] if isinstance(t, dict)}
        for t in p['tags']:
            if isinstance(t, str):
                have[t] = None

        def tag(name, ty):
            nonlocal more
            if name.startswith('sys.'):
                return
            if name not in have:
                t = {'name': name, 'type': ty}
                p['tags'].append(t)
                have[name] = t
                added.append('tag ' + name)
                more = True
            elif 'tag ' + name in added and have[name]['type'] != ty and ty != 'float':
                have[name]['type'] = ty
                more = True

        for l in out:
            m = re.search(r"unknown (?:user_|status_|value_|trigger_|suppress_|filter_|clear_)?tag [\"']([^\"']+)[\"']", l)
            if m:
                tag(m.group(1), 'float')
            m = re.search(r'status_tag "([^"]+)" is float', l) or re.search(r'tag "([^"]+)" is float, a (?:coil|discrete)', l) or re.search(r'(?:true|false) is not a number \("([^"]+)" is float', l)
            if m:
                tag(m.group(1), 'bool')
            m = (re.search(r'tag "([^"]+)" is float, the address holds a text', l) or re.search(r'"[^"]*" is not a number \("([^"]+)" is float', l)
                 or re.search(r"tag '([^']+)': \"[^\"]*\" is not a number", l))
            if m:
                tag(m.group(1), 'string')
            m = re.search(r'unknown screen "([^"]+)"', l)
            if m and m.group(1) not in [s_.get('name') for s_ in p['screens']]:
                p['screens'].append({'name': m.group(1), 'children': []})
                added.append('screen ' + m.group(1))
                more = True
            m = re.search(r'screen "([^"]+)" is not a popup', l)
            if m:
                for s_ in p['screens']:
                    if s_.get('name') == m.group(1) and 'screen ' + m.group(1) in added and not s_.get('popup'):
                        s_['popup'] = True
                        more = True
            m = re.search(r'no file "([^"]+)"', l)
            if m:
                dst = os.path.join(folder, m.group(1))
                if not os.path.exists(dst):
                    os.makedirs(os.path.dirname(dst), exist_ok=True)
                    ext = dst.lower().rsplit('.', 1)[-1]
                    if ext == 'png':
                        shutil.copy(os.path.join(REPO, 'projects/demo/assets/logo.png'), dst)
                    elif ext in ('otf', 'ttf'):
                        shutil.copy(os.path.join(REPO, 'projects/demo/assets/fonts/NotoSansJP-subset.otf'), dst)
                    else:
                        open(dst, 'w').close()
                    added.append('file ' + m.group(1))
                    more = True
            m = re.search(r"cannot read '([^']+\.lua)'", l)
            if m and not os.path.exists(m.group(1)):
                os.makedirs(os.path.dirname(m.group(1)), exist_ok=True)
                open(m.group(1), 'w').close()
                added.append('lua')
                more = True
            m = re.search(r'(?:unknown data log group|data log has no group|sample: unknown data log group) "([^"]+)"', l)
            if m:
                g = p.setdefault('data_log', {}).setdefault('groups', [])
                if not any(x.get('name') == m.group(1) for x in g):
                    tag('stub_v', 'float')
                    g.append({'name': m.group(1), 'trigger': 'manual', 'tags': ['stub_v']})
                    added.append('group ' + m.group(1))
                    more = True
            # (a group that was added for the example: it records what the example shows of it)
            m = re.search(r'data log group "([^"]+)" does not record "([^"]+)"', l)
            if m and 'group ' + m.group(1) in added:
                for g in p['data_log']['groups']:
                    if g.get('name') == m.group(1) and m.group(2) not in g['tags']:
                        tag(m.group(2), 'float')
                        g['tags'].append(m.group(2))
                        more = True
            m = re.search(r'unknown recipe book "([^"]+)"', l)
            if m and 'recipes' not in p:
                tag('stub_v', 'float')
                p['recipes'] = {'books': [{'name': m.group(1), 'items': ['stub_v'], 'recipes': [{'name': 'A', 'values': {'stub_v': 1}}]}]}
                added.append('book')
                more = True
            m = re.search(r'unknown script .([A-Za-z0-9_]+).', l)
            if m and not any(x.get('name') == m.group(1) for x in p.get('scripts', [])):
                p.setdefault('scripts', []).append({'name': m.group(1), 'trigger': 'manual', 'code': '-- stub'})
                added.append('script ' + m.group(1))
                more = True
            if 'has no "alarms"' in l and 'alarms' not in p:
                p['alarms'] = {}
                added.append('alarms')
                more = True
            for sec in ('system_log', 'operation_log'):
                if 'has no "%s"' % sec in l and sec not in p:
                    p[sec] = {}
                    added.append(sec)
                    more = True
            # (a widget of an example has a "level": the project of the reader has users)
            if '"level" does nothing: the project has no "users"' in l and 'users' not in p:
                p['users'] = {'list': [{'name': 'reader', 'level': 3, 'pin': '4827'}]}
                added.append('users')
                more = True
        if not more:
            break
    # (not the example's: what is not a problem, the count, and a letter the built-in font does not have - an example
    # with Japanese words in it is not the project with its font)
    said = [l for l in out if not l.startswith('advice: ') and not l.startswith('rendered: ') and not re.match(r'^\d+ problem\(s\)$', l) and l != 'no problems'
            and 'no glyph' not in l]
    return {'status': 'FAIL' if said else 'OK', 'how': how, 'out': said, 'added': added, 'folder': folder}


def expected(doc, first):
    for e in EXPECTED:
        if doc.startswith(e['doc']) and first.startswith(e['first']):
            return e
    return None


def main():
    args = sys.argv[1:]
    show_all = '--all' in args
    only = args[args.index('--only') + 1] if '--only' in args else None
    args = [a for a in args if not a.startswith('--') and a != only]
    if len(args) != 2:
        print(__doc__)
        return 2
    runtime, out_dir = os.path.abspath(args[0]), os.path.abspath(args[1])
    shutil.rmtree(out_dir, ignore_errors=True)
    os.makedirs(out_dir, exist_ok=True)
    blocks = []
    for doc in DOCS:
        lines = open(os.path.join(REPO, doc), encoding='utf-8').read().replace('\r\n', '\n').split('\n')
        i = 0
        while i < len(lines):
            if re.match(r'^\s*```+\s*json[a-z0-9]*\s*$', lines[i]):
                j = i + 1
                while j < len(lines) and not re.match(r'^\s*```+\s*$', lines[j]):
                    j += 1
                text = '\n'.join(lines[i + 1:j])
                first = next((l.strip() for l in lines[i + 1:j] if l.strip()), '')
                if only is None or only in doc + ':' + str(i + 1) + ' ' + first:
                    blocks.append((doc, i + 1, first, text))
                i = j
            i += 1
    with concurrent.futures.ThreadPoolExecutor(max_workers=min(4, os.cpu_count() or 2)) as pool:
        results = list(pool.map(lambda b: run_block(runtime, out_dir, b[0], b[1], b[3]), blocks))
    bad, counts, used = 0, {}, set()
    for (doc, line, first, _), r in zip(blocks, results):
        e = expected(doc, first)
        status = r['status']
        if e:
            used.add(id(e))
            missing = [w for w in e['says'] if not any(w in l for l in r['out'])]
            extra = [l for l in r['out'] if not any(w in l for w in e['says'])]
            status = 'AS EXPECTED' if status == 'FAIL' and not missing and not extra else 'NOT AS EXPECTED'
        counts[status] = counts.get(status, 0) + 1
        wrong = status in ('FAIL', 'UNPARSED', 'NOT AS EXPECTED')
        bad += wrong
        if wrong or show_all:
            print('%s:%d  %s%s' % (doc, line, status, ('  (' + r.get('how', '') + '; added: ' + (', '.join(r.get('added', [])) or 'nothing') + ')') if 'how' in r else ''))
            print('    ' + first[:110])
            if e:
                print('    expected (%s): %s' % (e['why'], ' | '.join(e['says'])))
            for l in r['out'] if wrong else []:
                print('    | ' + l)
            if wrong and 'folder' in r:
                print('    the project: ' + r['folder'])
    if only is None and counts.get('NOT A PROJECT', 0) != NOT_PROJECTS:
        bad += 1
        print('%d examples are not read as a part of a project, %d are known (NOT_PROJECTS): an example this tool does not understand is not checked - teach compose() its form'
              % (counts.get('NOT A PROJECT', 0), NOT_PROJECTS))
    if only is None and counts.get('SCENARIO', 0) != SCENARIOS:
        bad += 1
        print('%d examples are scenarios, %d are known (SCENARIOS)' % (counts.get('SCENARIO', 0), SCENARIOS))
    for e in EXPECTED:
        if only is None and id(e) not in used:
            bad += 1
            print('EXPECTED names an example that is not there any more: %s / %s' % (e['doc'], e['first']))
    print('%d examples: %s' % (len(blocks), ', '.join('%d %s' % (n, s) for s, n in sorted(counts.items()))))
    if bad:
        print('%d example(s) of the documents do not pass `hml_runtime --check` as written: correct the example (or, when it cannot pass alone, list it in EXPECTED of tools/doc_examples.py with the reason)' % bad)
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
