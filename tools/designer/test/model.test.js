// Unit tests for the designer's DOM-free modules (util.js, schema.js, model.js + model_*.js).
// Run with:  node --test tools/designer/test/model.test.js   (Node 18+, no dependencies)
'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');

const JS_DIR = path.join(__dirname, '..', 'renderer', 'js');

// Objects created inside the vm context have their own Array/Object prototypes, which
// deepStrictEqual rejects; compare structurally through JSON instead.
const plain = v => (v === undefined ? undefined : JSON.parse(JSON.stringify(v)));
const deq = (actual, expected, msg) => assert.deepEqual(plain(actual), plain(expected), msg);

// The renderer files are classic scripts sharing globals (U, SCHEMA, M, App). Load them into a
// fresh context per test with a stub App so model mutations can be observed.
function load() {
  const ctx = vm.createContext({ console, refreshes: 0 });
  vm.runInContext('var App = { refresh() { refreshes++; } };', ctx);
  for (const f of ['util.js', 'schema.js', 'model.js', 'model_tags.js', 'model_design.js', 'model_texts.js', 'model_project.js', 'model_problems.js', 'model_connect.js']) {
    vm.runInContext(fs.readFileSync(path.join(JS_DIR, f), 'utf8'), ctx, { filename: f });
  }
  const g = vm.runInContext('({ U, SCHEMA, M })', ctx);
  g.refreshes = () => ctx.refreshes;
  return g;
}

// src/check_schema.inc (made from schema.js by tools/skill/gen_reference.js) as data: its pieces of text joined (MSVC
// takes a string literal of 16 KB at most, so the JSON is cut into several)
function readInc() {
  const inc = fs.readFileSync(path.join(__dirname, '..', '..', '..', 'src', 'check_schema.inc'), 'utf8');
  return JSON.parse([...inc.matchAll(/R"hmlschema\((.*?)\)hmlschema"/gs)].map(m => m[1]).join(''));
}

// ---------------------------------------------------------------- util.js

test('U.parseLooseJson accepts comments, a BOM and keeps // inside strings', () => {
  const { U } = load();
  deq(U.parseLooseJson('{"a": 1}'), { a: 1 });
  deq(U.parseLooseJson('\uFEFF{"a": 1}'), { a: 1 });
  deq(U.parseLooseJson('{\n // comment\n "a": 1, /* block */ "b": "x//y /* not a comment */"\n}'), { a: 1, b: 'x//y /* not a comment */' });
  deq(U.parseLooseJson('{"s": "quote \\" and // slash"}'), { s: 'quote " and // slash' });
  assert.throws(() => U.parseLooseJson('{ not json'));
});

test('U.toJson pretty prints with a trailing newline', () => {
  const { U } = load();
  assert.equal(U.toJson({ a: [1, 2] }), '{\n  "a": [\n    1,\n    2\n  ]\n}\n');
});

test('U.clone deep copies and keeps undefined', () => {
  const { U } = load();
  const o = { a: { b: [1] } };
  const c = U.clone(o);
  deq(c, o);
  assert.notEqual(c.a, o.a);
  assert.equal(U.clone(undefined), undefined);
});

test('U.cssColor / U.hex6 understand the runtime color spellings', () => {
  const { U } = load();
  assert.equal(U.cssColor('#abc', 'x'), '#abc');
  assert.equal(U.cssColor('#AABBCC', 'x'), '#AABBCC');
  assert.equal(U.cssColor('aabbcc', 'x'), '#aabbcc');
  assert.equal(U.cssColor('0xaabbcc', 'x'), '#aabbcc');
  assert.equal(U.cssColor(0xff0000, 'x'), '#ff0000');
  assert.equal(U.cssColor(0x0000ff, 'x'), '#0000ff');
  assert.equal(U.cssColor('Red', 'x'), '#F44336');
  assert.equal(U.cssColor('blue_grey', 'x'), '#607D8B');
  assert.equal(U.cssColor('gray', 'x'), U.cssColor('grey', 'x'));
  assert.equal(U.cssColor('', 'fallback'), 'fallback');
  assert.equal(U.cssColor(undefined, 'fallback'), 'fallback');
  assert.equal(U.cssColor('nope', 'fallback'), 'fallback');

  assert.equal(U.hex6('#abc'), '#aabbcc');
  assert.equal(U.hex6('#aabbccdd'), '#aabbcc');
  assert.equal(U.hex6('nope'), '#000000');
  assert.equal(U.hex6('nope', '#123456'), '#123456');
});

test('U.cssSize maps runtime sizes to CSS', () => {
  const { U } = load();
  assert.equal(U.cssSize(120), '120px');
  assert.equal(U.cssSize('50%'), '50%');
  assert.equal(U.cssSize('CONTENT'), 'auto');
  assert.equal(U.cssSize('full'), '100%');
  assert.equal(U.cssSize('12'), '12px');
  assert.equal(U.cssSize('abc'), null);
  assert.equal(U.cssSize(''), null);
  assert.equal(U.cssSize(undefined), null);
});

test('U.num, paths and file helpers', () => {
  const { U } = load();
  assert.equal(U.num(5, 1), 5);
  assert.equal(U.num('2.5', 1), 2.5);
  assert.equal(U.num('x', 1), 1);
  assert.equal(U.num(undefined, 7), 7);

  assert.equal(U.pathStr([0, 2, 1]), '0.2.1');
  assert.equal(U.pathStr(null), '');
  deq(U.pathArr('0.2.1'), [0, 2, 1]);
  deq(U.pathArr(''), []);
  deq(U.pathArr(null), []);
  assert.equal(U.samePath([1, 2], [1, 2]), true);
  assert.equal(U.samePath([1, 2], [1, 3]), false);
  assert.equal(U.samePath([1], [1, 2]), false);
  assert.equal(U.samePath(null, [1]), false);

  assert.equal(U.basename('C:\\a\\b\\c.json'), 'c.json');
  assert.equal(U.basename('/a/b/c.json'), 'c.json');
  assert.equal(U.dirname('/a/b/c.json'), '/a/b');
  assert.equal(U.dirname('c.json'), '.');
  assert.equal(U.joinPath('/a/b/', '/c.json'), '/a/b/c.json');
  assert.equal(U.joinPath('C:\\a\\', 'c.json'), 'C:\\a/c.json');
  assert.equal(U.fileUrl('C:\\x y\\p.json'), 'file:///C:/x%20y/p.json');
  assert.equal(U.fileUrl('/tmp/p.json'), 'file:///tmp/p.json');
  assert.equal(U.esc('<a href="x">&</a>'), '&lt;a href=&quot;x&quot;&gt;&amp;&lt;/a&gt;');
});

// ---------------------------------------------------------------- schema.js

test('SCHEMA is internally consistent', () => {
  const { SCHEMA } = load();
  for (const [type, t] of Object.entries(SCHEMA.types)) {
    assert.equal(typeof t.label, 'string', type + ' has a label');
    assert.equal(typeof t.def, 'object', type + ' has defaults');
    assert.ok(Array.isArray(t.props), type + ' has props');
    for (const p of t.props) assert.ok(p.k && p.t, type + ' prop has k and t');
  }
  for (const w of Object.keys(SCHEMA.naturalBind)) assert.ok(SCHEMA.types[w], 'naturalBind for known widget ' + w);
  deq(Object.keys(SCHEMA.driverDefaults).sort(), Object.keys(SCHEMA.drivers).sort());
  for (const [type, d] of Object.entries(SCHEMA.driverDefaults)) assert.equal(d.type, type);
  assert.ok(SCHEMA.fonts.includes(16));
  assert.ok(SCHEMA.events.includes('on_click'));
  assert.ok(SCHEMA.styleSelectors.includes('style_label'));
  assert.equal(SCHEMA.styleKeys.bg_color, 'color');
});

// ---------------------------------------------------------------- model.js

test('M.newProject creates a blank project with one screen', () => {
  const { M } = load();
  M.newProject('T', 480, 320);
  const st = M.st;
  assert.equal(st.project.title, 'T');
  deq(st.project.display, { width: 480, height: 320 });
  assert.equal(st.project.start_screen, 'main');
  deq(st.project.screens, ['screens/main.json']);
  assert.equal(st.screens.length, 1);
  assert.equal(st.screens[0].file, 'screens/main.json');
  assert.equal(st.screens[0].data.name, 'main');
  deq(st.screens[0].data.children, []);
  assert.equal(st.cur, 0);
  deq(st.sel, []);
  assert.equal(st.dirty, true);
  assert.equal(st.path, null);
  deq(M.display(), { w: 480, h: 320 });

  M.newProject();
  assert.equal(M.st.project.title, 'New HMI');
  deq(M.display(), { w: 800, h: 480 });
});

test('M.loadFromHost parses the project and screens from the host', () => {
  const { M } = load();
  M.loadFromHost({
    path: '/p/project.json', dir: '/p',
    project: '// comment\n{ "title": "X", "start_screen": "second", "tags": [{ "name": "a" }] }',
    screens: [
      { file: 'screens/first.json', text: '{ "name": "first", "children": [{ "type": "label" }] }' },
      { file: 'screens/second.json', text: '{ "children": "bad" }' },
      { file: 'screens/third.json', text: '' },
    ],
  });
  const st = M.st;
  assert.equal(st.path, '/p/project.json');
  assert.equal(st.dir, '/p');
  deq(st.project.screens, []);                   // missing array is created
  assert.equal(st.screens.length, 3);
  assert.equal(st.screens[0].data.children.length, 1);
  assert.equal(st.screens[1].data.name, 'second');            // name from file name
  deq(st.screens[1].data.children, []);          // non-array children replaced
  assert.equal(st.screens[2].data.name, 'third');             // empty text -> blank screen
  assert.equal(st.cur, 1);                                    // start_screen selects the current screen
  assert.equal(st.dirty, false);
  deq(M.screenNames(), ['first', 'second', 'third']);
  deq(M.tagNames(), ['a']);

  // files changed while the project is open (strict): a file that cannot be read keeps what is open
  assert.throws(() => M.loadFromHost({ path: 'p', dir: 'd', project: '{}', screens: [{ file: 'bad.json', text: '{ oops' }] }, { strict: true }), /bad\.json/);
  assert.throws(() => M.loadFromHost({ path: 'p', dir: 'd', project: '{}', screens: [{ file: 'cut.json', text: '' }] }, { strict: true }), /cut\.json: empty/);
});

// ---------------------------------------------------------------- review 5: a Save loses nothing (FR2, FR13)

test('screens: a screen written in place in project.json is a screen of the designer and is saved back in place (review 5 FR2)', () => {
  const { M } = load();
  const project = { title: 'T', start_screen: 'two', x_unknown: { keep: [1, 2] },
    screens: ['screens/one.json', { name: 'two', popup: true, _note: 'in place', children: [{ type: 'label', text: 'IN PLACE' }] }, 7, { children: [] }, null, 'screens/three.json', ['x']] };
  M.loadFromHost({ path: '/p/project.json', dir: '/p', project: JSON.stringify(project),
    screens: [{ file: 'screens/one.json', text: '{ "name": "one", "children": [] }' }, { inline: true }, { inline: true }, { inline: true }, { inline: true }, { file: 'screens/three.json', text: '{ "name": "three", "children": [] }' }, { inline: true }] });
  deq(M.screenNames(), ['one', 'two', 'screen3', 'three'], 'the screens in place are screens, in their places; one without a name gets one');
  assert.equal(M.st.cur, 1, 'the start screen is one written in place');
  deq(M.st.screens.map(s => !!s.inline), [false, true, true, false]);
  deq(M.screenFiles(), ['screens/one.json', 'screens/three.json'], 'the files on the disk');
  assert.equal(new Set(M.st.screens.map(s => s.file)).size, 4, 'every screen has a name of its own for the tabs');
  // nothing changed: the Save writes what was read
  let files = M.filesToWrite();
  deq(files.map(f => f.rel), ['project.json', 'screens/one.json', 'screens/three.json'], 'a screen in place is no file');
  const saved = JSON.parse(files[0].text);
  deq(saved.screens, ['screens/one.json', project.screens[1], { children: [], name: 'screen3' }, 'screens/three.json', 7, null, ['x']], 'in place again; what is no screen is kept, after the screens');
  deq(saved.x_unknown, { keep: [1, 2] }, 'a key the designer does not know is kept');
  assert.ok(M.problems().some(p => /3 entry\(ies\) that are neither a file name nor a screen/.test(p.text)), 'what is no screen is in the problem list');
  // a section a page of the designer makes when it is shown, left empty, is not written into a project that had none
  M.st.project.theme = M.st.project.theme || {}; M.st.project.display = M.st.project.display || {}; M.st.project.drivers = M.st.project.drivers || [];
  deq(Object.keys(JSON.parse(M.filesToWrite()[0].text)), ['title', 'start_screen', 'x_unknown', 'screens'], 'a Save adds no key');
  M.st.project.theme = { dark: false };
  deq(JSON.parse(M.filesToWrite()[0].text).theme, { dark: false }, 'one that got a value is written');
  delete M.st.project.theme;
  // it is edited like any screen
  M.st.cur = 1;
  M.addWidget('button', []);
  assert.ok(M.renameScreen(1, 'zwei'));
  M.moveScreen ? M.moveScreen(1, 0) : null;
  files = M.filesToWrite();
  const again = JSON.parse(files[0].text);
  const two = again.screens.find(s => s && typeof s === 'object' && s.name === 'zwei');
  assert.ok(two, 'renamed, still in place');
  deq([two.children.length, two.children[1].type, two.popup, two._note, again.start_screen], [2, 'button', true, 'in place', 'zwei']);
  // undo brings the screen back as one in place
  while (M.st.undo.length) M.undo();
  deq(JSON.parse(M.filesToWrite()[0].text).screens, saved.screens, 'after undo: as loaded');
  // a new screen and a copy of a screen in place are files
  M.addScreen('neu');
  M.duplicateScreen(1);
  deq(M.st.screens.filter(s => !s.inline).map(s => s.file), ['screens/one.json', 'screens/two_copy.json', 'screens/three.json', 'screens/neu.json']);
  // a screen in place nested without end is refused like a file
  let deep = { type: 'label' };
  for (let i = 0; i < 70; i++) deep = { type: 'panel', children: [deep] };
  assert.throws(() => M.loadFromHost({ path: 'p', dir: 'd', project: JSON.stringify({ screens: [{ name: 'd', children: [deep] }] }), screens: [{ inline: true }] }), /project\.json, screen 1: its widgets are nested deeper/);
});

test('screens: a file that is empty, missing or cut opens as an empty screen that says so, and is not written by a Save that leaves it alone (review 5 FR13)', () => {
  const { M } = load();
  const r = { path: '/p/project.json', dir: '/p', project: JSON.stringify({ title: 'T', screens: ['screens/ok.json', 'screens/empty.json', 'screens/gone.json', 'screens/cut.json', 'screens/list.json'] }),
    screens: [{ file: 'screens/ok.json', text: '{ "name": "ok", "children": [] }' }, { file: 'screens/empty.json', text: '' }, { file: 'screens/gone.json', text: '', missing: true },
      { file: 'screens/cut.json', text: '{ "name": "cut", "children": [ { "type": "lab' }, { file: 'screens/list.json', text: '[1, 2]' }] };
  M.loadFromHost(r);
  deq(M.st.screens.map(s => s.unread ? s.unread.replace(/:.*/, '') : ''), ['', 'empty', 'missing', 'broken', 'broken']);
  deq(M.screenNames(), ['ok', 'empty', 'gone', 'cut', 'list'], 'each is there, as an empty screen named after its file');
  const probs = M.problems().filter(p => /could not be read/.test(p.text));
  deq(probs.map(p => p.screen), [1, 2, 3, 4], 'each is in the problem list, with its screen');
  assert.match(probs[0].text, /screens\/empty\.json.*empty.*Save asks/);
  // the Save that leaves them alone writes the rest
  const skip = new Set(M.st.screens.filter(s => s.unread).map(s => s.file));
  deq(M.filesToWrite(skip).map(f => f.rel), ['project.json', 'screens/ok.json']);
  deq(JSON.parse(M.filesToWrite(skip)[0].text).screens, JSON.parse(r.project).screens, 'project.json still names them');
  deq(M.filesToWrite().map(f => f.rel).length, 6, 'released: written like the others');
  // the mark stays through undo / redo (it is part of the screen's entry)
  M.st.cur = 1; M.addWidget('label', []); M.undo();
  assert.equal(M.st.screens[1].unread, 'empty');
});

test('a Save writes back every form the README documents: all of its JSON examples as one project (review 5 FR2)', () => {
  const { M, U, SCHEMA } = load();
  const { compose } = require('./readme_forms.js');
  for (const name of ['README.md', 'README.ja.md']) {
    const made = compose(fs.readFileSync(path.join(__dirname, '..', '..', '..', name), 'utf8'), SCHEMA, t => U.parseLooseJson(t));
    assert.ok(made.blocks >= 50, name + ': the JSON examples were found: ' + made.blocks);
    deq(made.skipped, [], name + ': every example is read (one that is not would not be tested)');
    assert.ok(made.widgets >= 30 && made.drivers >= 9 && made.screens >= 3, name + ': widgets, drivers and screens: ' + made.widgets + ' / ' + made.drivers + ' / ' + made.screens);
    const text = rel => made.files.find(f => f.rel === rel).text;
    const project = JSON.parse(text('project.json'));
    for (const k of ['alarms', 'data_log', 'recipes', 'users', 'scripts', 'schedules', 'transfers', 'uploads', 'mail', 'sound', 'scanner', 'simulation', 'remote', 'locale', 'screen_saver', 'texts', 'languages'])
      assert.ok(project[k] !== undefined, name + ': the examples have the section "' + k + '"');
    assert.ok(project.screens.some(s => s && typeof s === 'object'), 'a screen written in place');
    M.loadFromHost({ path: '/p/project.json', dir: '/p', project: text('project.json'),
      screens: project.screens.map(s => typeof s === 'string' ? { file: s, text: text(s) } : { inline: true }) });
    // (what the pages of the designer call for every project: none of it changes the project)
    M.problems(); M.tagUses(); M.tagChoices(); M.navLinks();
    const out = M.filesToWrite();
    deq(out.map(f => f.rel), made.files.map(f => f.rel), name + ': the same files');
    // (every driver without "name" gets one - its type, a later one of the type <type>2 ... - #483)
    const want = f => { if (f.rel !== 'project.json') return f.text; const j = JSON.parse(f.text); M.nameDrivers(j); return JSON.stringify(j, null, 2) + '\n'; };
    for (const f of made.files) assert.equal(out.find(o => o.rel === f.rel).text, want(f), name + ': ' + f.rel + ' is written back as it was read, key for key');
  }
});

test('problems: "Add tag" makes a bool of a tag that is set to true / false, a text of one set to a text (review 5 FR13)', () => {
  const { M } = load();
  M.newProject('T');
  M.st.project.schedules = [{ name: 's', at: '08:00', do: [{ action: 'set', tag: 'from_schedule', value: false }] }];
  M.st.screens[0].data.children = [
    { type: 'button', on_click: { action: 'set', tag: 'lamp', value: true } },
    { type: 'button', on_click: [{ action: 'set', tag: 'count', value: 5 }, { action: 'set', tag: 'word', value: 'hello' }, { action: 'set', tag: 'text_true', value: 'TRUE' }, { action: 'set', tag: 'numtext', value: '12' }] },
    { type: 'button', on_click: { action: 'popup', screen: 'main', set: { in_popup: false, in_popup_n: 3 } } },
    { type: 'button', on_click: { action: 'inc', tag: 'counter' } },
    { type: 'button', on_click: [{ action: 'set', tag: 'both', value: true }, { action: 'inc', tag: 'both' }] },
  ];
  const type = {};
  for (const p of M.problems()) if (p.addTag) type[p.addTag.name] = p.addTag.type;
  deq(type, { lamp: 'bool', count: 'int', word: 'string', text_true: 'bool', numtext: 'int', in_popup: 'bool', in_popup_n: 'int', counter: 'int', both: 'bool', from_schedule: 'bool' });
  M.addNamedTag('lamp', type.lamp);
  deq(M.st.project.tags.find(t => t.name === 'lamp').type, 'bool');
});

test('U.unsafeNumbers: whole numbers of a file that the designer cannot keep exactly (review 5 FR22)', () => {
  const { U } = load();
  deq(U.unsafeNumbers('{ "a": 9007199254740993, "b": 18446744073709551615, "c": -9007199254740993, "ok": [9007199254740992, 1234567890123456, 123456789012345678.5, 1e30, 0.1234567890123456789], "s": "9007199254740993" }'),
    ['9007199254740993', '18446744073709551615', '-9007199254740993']);
  deq(U.unsafeNumbers(''), []);
  deq(U.unsafeNumbers('{ "n": 12 }'), []);
});

test('I18N: the texts of review 5 (#434: Save, unsaved work) have a Japanese form', () => {
  const ctx = vm.createContext({ console, navigator: { language: 'ja-JP' } });
  for (const f of ['i18n.js', 'i18n_ja.js']) vm.runInContext(fs.readFileSync(path.join(JS_DIR, f), 'utf8'), ctx, { filename: f });
  const I18N = vm.runInContext('I18N', ctx);
  I18N.init();
  // (every text App gives to I18N.t / I18N.f / a button in the parts of app_files.js this review added)
  const src = fs.readFileSync(path.join(JS_DIR, 'app_files.js'), 'utf8');
  const from = src.indexOf('openNoticeTexts(r, other)'), to = src.indexOf('// ---- what changed: this project as saved');
  assert.ok(from > 0 && to > from);
  const texts = new Set();
  for (const part of [src.slice(from, src.indexOf('// ---- changes made to the project')), src.slice(src.indexOf('// The files are looked at now'), src.indexOf('const r = await host.writeFiles')), src.slice(src.indexOf('// ---- unsaved work is kept aside'), to)]) {
    for (const m of part.matchAll(/I18N\.[tf]\('((?:[^'\\]|\\.)*)'/g)) texts.add(m[1]);
    for (const m of part.matchAll(/(?:label|title): '((?:[^'\\]|\\.)*)'/g)) texts.add(m[1]);
    for (const m of part.matchAll(/this\.choose\('((?:[^'\\]|\\.)*)'/g)) texts.add(m[1]);
  }
  assert.ok(texts.size >= 20, 'texts found: ' + texts.size);
  for (const raw of texts) {
    const t = raw.replace(/\\n/g, '\n').replace(/\\'/g, "'");
    if (t === 'OK' || t === 'Cancel' || t === 'Close') continue;
    assert.notEqual(I18N.t(t), t, 'no Japanese form: ' + t);
  }
  for (const t of ['screen file "screens/a.json" could not be read (empty): it is shown as an empty screen, and Save asks before it writes over the file',
    'screen file "screens/a.json" could not be read (not valid JSON): it is shown as an empty screen, and Save asks before it writes over the file',
    '"screens" of project.json has 2 entry(ies) that are neither a file name nor a screen: kept as they are, ignored by the runtime', '"tags" is not a list', 'no screens in it'])
    assert.notEqual(I18N.t(t), t, 'no Japanese form: ' + t);
});

test('the mark of the files a copy of unsaved work was made on: the same for the same project, another for another (review 5 FR13)', () => {
  const { M } = load();
  const r = title => ({ path: '/p/project.json', dir: '/p', project: JSON.stringify({ title, screens: ['screens/a.json', { name: 'b', children: [] }] }), screens: [{ file: 'screens/a.json', text: '{ "name": "a", "children": [] }' }, { inline: true }] });
  M.loadFromHost(r('One'));
  const one = M.baseMark();
  M.filesToWrite();
  assert.equal(M.baseMark(), one, 'writing the files does not change it');
  M.loadFromHost(r('One'));
  assert.equal(M.baseMark(), one, 'the same files read again: the same mark');
  assert.equal(M.baseMark(M.st.project, M.st.screens, M.st.other), one, 'of a copy: the same way');
  M.addWidget('label', []);
  assert.notEqual(M.baseMark(), one, 'a change is another mark');
  M.loadFromHost(r('Two'));
  assert.notEqual(M.baseMark(), one, 'another project at the same path is another mark');
});

test('M.filesToWrite syncs the screen list into project.json', () => {
  const { M, U } = load();
  M.newProject('T');
  M.addScreen('two');
  const files = M.filesToWrite();
  deq(files.map(f => f.rel), ['project.json', 'screens/main.json', 'screens/two.json']);
  deq(JSON.parse(files[0].text).screens, ['screens/main.json', 'screens/two.json']);
  assert.ok(files[1].text.endsWith('\n'));
  assert.equal(JSON.parse(files[2].text).name, 'two');
  assert.equal(files[0].text, U.toJson(M.st.project));
});

test('M.get / parent / selected / isContainer navigate widget paths', () => {
  const { M } = load();
  M.newProject('T');
  const scr = M.screen();
  scr.children = [{ type: 'panel', children: [{ type: 'label' }, { type: 'container', children: [] }] }, { type: 'button' }];
  assert.equal(M.get([]), scr);
  assert.equal(M.get([0, 1]).type, 'container');
  assert.equal(M.get([0, 5]), null);
  assert.equal(M.get([3]), null);
  assert.equal(M.get(null), null);
  assert.equal(M.parent([0, 1]), scr.children[0]);
  assert.equal(M.parent([]), null);
  M.st.sel = [1];
  assert.equal(M.selected().type, 'button');
  M.st.sel = null;
  assert.equal(M.selected(), null);
  assert.equal(M.isContainer({ type: 'panel' }), true);
  assert.equal(M.isContainer({ type: 'obj' }), true);
  assert.equal(M.isContainer({}), true);                      // no type = panel
  assert.equal(M.isContainer({ type: 'label' }), false);
  assert.equal(M.isContainer(null), false);
});

test('M.addWidget uses schema defaults, cascades positions and selects the new widget', () => {
  const { M, SCHEMA, refreshes } = load();
  M.newProject('T');
  const l = M.addWidget('label', []);
  assert.equal(l.type, 'label');
  assert.equal(l.text, SCHEMA.types.label.def.text);
  deq([l.x, l.y], [10, 10]);
  deq(M.st.sel, [0]);
  const b = M.addWidget('button', [0]);                       // a label is not a container: goes to its parent
  deq([b.x, b.y], [22, 22]);
  deq(M.st.sel, [1]);
  const p = M.addWidget('panel', null);
  assert.equal(p.w, 200);
  deq(M.st.sel, [2]);
  const inner = M.addWidget('slider', [2]);                   // into the panel
  deq(M.st.sel, [2, 0]);
  assert.equal(M.get([2]).children[0], inner);
  deq([inner.x, inner.y], [10, 10]);
  const k = M.addWidget('keyboard', []);
  assert.equal(k.x, undefined);                               // widgets with an align keep it
  assert.equal(k.align, 'bottom_mid');
  const unknown = M.addWidget('mystery', []);
  deq(Object.keys(unknown).sort(), ['type', 'x', 'y']);
  assert.equal(M.st.dirty, true);
  assert.ok(refreshes() >= 6);

  M.get([2]).flex = 'row';
  const f = M.addWidget('label', [2]);
  assert.equal(f.x, undefined);                               // flex containers position their children
});

test('a comm_badge from the palette goes into the header row, or the top right of the screen', () => {
  const { M } = load();
  M.newProject('T', 480, 320);
  // projects/lcd35 main: a 32 px header panel along the top - the badge was put at 120,136 over a text display
  const main = JSON.parse(fs.readFileSync(path.join(__dirname, '..', '..', '..', 'projects', 'lcd35', 'screens', 'main.json'), 'utf8'));
  M.screen().children = main.children;
  deq(M.commBadgeHome(), [0], 'the header panel');
  // what the canvas measures in the header's content box (464 x 32): the title, the alarm banner, the LED, "PLC"
  const obs = [{ l: 0, t: 8, r: 90, b: 24 }, { l: 112, t: 4, r: 352, b: 28 }, { l: 420, t: 10, r: 432, b: 22 }, { l: 440, t: 9, r: 464, b: 23 }];
  const b = M.addCommBadge([0], 464, 32, obs);
  deq(M.st.sel, [0, M.get([0]).children.length - 1], 'selected, in the header');
  assert.equal(b.align, 'top_right');
  assert.equal(b.h, 32, 'as high as the header');
  const left = 464 - 56 + b.x;
  assert.ok(left >= 356 && left + 56 <= 416, 'between the banner and the LED: ' + left);
  assert.equal(b.y, undefined);
  // no header: the top right of the screen, with a small inset, beside what is there
  M.screen().children = [{ type: 'button', x: 400, y: 0, w: 80, h: 40 }];
  deq(M.commBadgeHome(), []);
  const c = M.addCommBadge([], 480, 320, [{ l: 400, t: 0, r: 480, b: 40 }]);
  deq(M.st.sel, [1]);
  assert.equal(c.align, 'top_right');
  assert.ok(c.x <= -84 && c.x >= -100, 'left of the button: ' + c.x);
  assert.equal(c.y, 8);
  assert.equal(c.h, 44);
  // an empty screen: the corner itself, 8 px in
  M.screen().children = [];
  const d = M.addCommBadge([], 480, 320, []);
  deq([d.align, d.x, d.y, d.w, d.h], ['top_right', -8, 8, 56, 44]);
  // a narrow panel at the top, or one far down, is no header
  M.screen().children = [{ type: 'panel', x: 0, y: 0, w: 200, h: 32 }, { type: 'panel', x: 0, y: 100, w: '100%', h: 32 }];
  deq(M.commBadgeHome(), []);
  // a header row with too little room inside (h 30, pad 14: 2 px): the screen's top band, not a badge taller than the row
  M.screen().children = [{ type: 'panel', x: 0, y: 0, w: '100%', h: 30, style: { pad: 14 } }];
  deq(M.commBadgeHome(() => 2), []);
  deq(M.commBadgeHome(() => 30), [0]);
  // a header that comes from the template is not this screen's: the badge goes onto the screen, beside the template's
  // widgets (showcase35's frame: a button 348..476 x 2..50)
  M.st.screens.push({ file: 'screens/frame.json', data: { name: 'frame', children: [{ type: 'panel', x: 0, y: 0, w: '100%', h: 52,
    children: [{ type: 'button', align: 'right_mid', x: -4, w: 128, h: 48 }] }] } });
  M.screen().template = 'frame';
  M.screen().children = [];
  deq(M.commBadgeHome(), []);
  const e = M.addCommBadge([], 480, 320, [{ l: 348, t: 2, r: 476, b: 50 }]);
  deq(M.st.sel, [0], 'on the screen');
  assert.ok(e.x <= -132 && e.y === 8, 'left of the template button: ' + e.x);
});

test('M.deleteWidget / duplicateWidget / moveWidget', () => {
  const { M } = load();
  M.newProject('T');
  M.addWidget('label', []); M.addWidget('button', []); M.addWidget('switch', []);
  const names = () => M.screen().children.map(w => w.type);

  M.moveWidget([0], 1);
  deq(names(), ['button', 'label', 'switch']);
  deq(M.st.sel, [1]);
  M.moveWidget([2], 1);                                       // out of range: no change
  deq(names(), ['button', 'label', 'switch']);
  M.moveWidget([0], -1);
  deq(names(), ['button', 'label', 'switch']);
  M.moveWidget([], 1);
  M.moveWidget(null, 1);

  M.duplicateWidget([1]);
  deq(names(), ['button', 'label', 'label', 'switch']);
  assert.equal(M.get([2]).x, M.get([1]).x + 10);
  assert.equal(M.get([2]).y, M.get([1]).y + 10);
  deq(M.st.sel, [2]);
  M.duplicateWidget([]);
  assert.equal(names().length, 4);

  M.deleteWidget([2]);
  deq(names(), ['button', 'label', 'switch']);
  deq(M.st.sel, []);
  M.deleteWidget([]);
  M.deleteWidget(null);
  assert.equal(names().length, 3);
});

test('M.reparentWidget moves into the previous container or out to the grandparent', () => {
  const { M } = load();
  M.newProject('T');
  M.addWidget('panel', []);                                   // [0]
  M.addWidget('label', [1]);                                  // sibling at [1] (parent is the screen)
  assert.equal(M.screen().children.length, 2);

  M.reparentWidget([1], 'in');
  assert.equal(M.screen().children.length, 1);
  assert.equal(M.get([0, 0]).type, 'label');
  deq(M.st.sel, [0, 0]);

  M.reparentWidget([0, 0], 'out');
  assert.equal(M.screen().children.length, 2);
  assert.equal(M.get([1]).type, 'label');
  deq(M.st.sel, [1]);

  M.reparentWidget([0], 'in');                                // nothing before it: ignored
  assert.equal(M.screen().children.length, 2);
  M.reparentWidget([1], 'out');                               // already at top level: ignored
  assert.equal(M.screen().children.length, 2);
  M.addWidget('button', []);
  M.reparentWidget([2], 'in');                                // previous sibling is a label: ignored
  assert.equal(M.screen().children.length, 3);
});

test('M undo / redo restore snapshots and cap the history', () => {
  const { M } = load();
  M.newProject('T');
  M.addWidget('label', []);
  M.addWidget('button', []);
  assert.equal(M.screen().children.length, 2);
  M.undo();
  assert.equal(M.screen().children.length, 1);
  deq(M.st.sel, [0]);
  M.undo();
  assert.equal(M.screen().children.length, 0);
  M.undo();                                                   // nothing left: no-op
  assert.equal(M.screen().children.length, 0);
  M.redo();
  M.redo();
  assert.equal(M.screen().children.length, 2);
  M.redo();
  assert.equal(M.screen().children.length, 2);
  M.undo();
  M.addWidget('switch', []);                                  // a new mutation clears the redo stack
  assert.equal(M.st.redo.length, 0);
  M.redo();
  deq(M.screen().children.map(w => w.type), ['label', 'switch']);

  for (let i = 0; i < 120; i++) M.addTag();
  assert.equal(M.st.undo.length, 100);
});

// A name typed into the "new screen" / rename dialog is checked there (Japanese was refused only after the dialog had
// closed: the name and the screen were lost); a name that can be used is offered
test('M.screenNameProblem / M.freeScreenName: what is wrong with a screen name, and a name that is free', () => {
  const { M } = load();
  M.newProject('T');
  M.addScreen('screen2');
  M.selectScreen(0);
  assert.equal(M.screenNameProblem('tank_01-a'), '');
  assert.equal(M.screenNameProblem('  tank  '), '', 'spaces around are dropped (as addScreen does)');
  assert.equal(M.screenNameProblem('詳細'), 'chars');
  assert.equal(M.screenNameProblem('Set up'), 'chars');
  assert.equal(M.screenNameProblem('MAIN'), 'taken', 'also in other case letters');
  assert.equal(M.screenNameProblem('main', 0), '', 'its own name (a rename that keeps it)');
  assert.equal(M.screenNameProblem('   '), 'empty');
  assert.equal(M.freeScreenName(), 'screen3', 'the number after the count of screens');
  M.addScreen('screen3');
  assert.equal(M.freeScreenName(), 'screen4');
});

test('M screens: add, remove, rename, select', () => {
  const { M, refreshes } = load();
  M.newProject('T');
  assert.equal(M.addScreen('Set up/2!'), true);
  deq(M.screenNames(), ['main', 'Set_up_2_']);
  assert.equal(M.st.screens[1].file, 'screens/Set_up_2_.json');
  assert.equal(M.st.cur, 1);
  assert.equal(M.addScreen('main'), false);                   // duplicate
  assert.equal(M.addScreen('   '), false);
  assert.equal(M.st.screens.length, 2);

  M.addScreen('third');
  M.selectScreen(0);
  assert.equal(M.st.cur, 0);
  const before = refreshes();
  M.addWidget('button', []);
  M.get([0]).on_click = { action: 'goto', screen: 'third' };
  M.addWidget('button', []);
  M.get([1]).on_press = [{ action: 'goto', screen: 'third' }, { action: 'goto', screen: 'main' }];
  M.st.project.start_screen = 'third';
  assert.ok(refreshes() > before);

  M.renameScreen(2, 'last');
  deq(M.screenNames(), ['main', 'Set_up_2_', 'last']);
  assert.equal(M.st.project.start_screen, 'last');
  assert.equal(M.get([0]).on_click.screen, 'last');
  assert.equal(M.get([1]).on_press[0].screen, 'last');
  assert.equal(M.get([1]).on_press[1].screen, 'main');
  M.renameScreen(2, '   ');                                   // empty: ignored
  assert.equal(M.screenNames()[2], 'last');

  M.removeScreen(0);
  deq(M.screenNames(), ['Set_up_2_', 'last']);
  assert.equal(M.st.cur, 0);
  M.selectScreen(1);
  M.removeScreen(1);
  assert.equal(M.st.cur, 0);
  M.removeScreen(0);                                          // the last screen cannot be removed
  assert.equal(M.st.screens.length, 1);
});

test('M tags and drivers', () => {
  const { M, SCHEMA } = load();
  M.newProject('T');
  M.addTag(); M.addTag();
  deq(M.tagNames(), ['tag1', 'tag2']);
  deq(M.st.project.tags[0], { name: 'tag1', type: 'int', init: 0 });
  M.removeTag(0);
  deq(M.tagNames(), ['tag2']);
  M.addTag();
  deq(M.tagNames(), ['tag2', 'tag3']);          // unique against existing names
  M.st.project.tags.push({ type: 'int' });
  deq(M.tagNames(), ['tag2', 'tag3']);          // unnamed tags are ignored

  M.addDriver('modbus_tcp');
  M.addDriver('unknown');
  assert.equal(M.st.project.drivers.length, 2);
  // a new driver has its name at once (a driver's name is its ID, #483): its type
  deq(M.st.project.drivers[0], Object.assign({ type: 'modbus_tcp', name: 'modbus_tcp' }, SCHEMA.driverDefaults.modbus_tcp));
  assert.deepEqual(Object.keys(M.st.project.drivers[0]).slice(0, 2), ['type', 'name']);
  assert.equal(SCHEMA.driverDefaults.modbus_tcp.name, undefined);                 // (a copy: the table is not changed)
  deq(M.st.project.drivers[1], { type: 'unknown', name: 'unknown' });
  // a second one of a type: <type>2, then the first free number (a name written by hand counts)
  M.addDriver('modbus_tcp');
  assert.equal(M.st.project.drivers[2].name, 'modbus_tcp2');
  M.st.project.drivers.push({ type: 'slmp', name: 'modbus_tcp3' });
  M.addDriver('modbus_tcp');
  assert.equal(M.st.project.drivers[4].name, 'modbus_tcp4');
  M.st.project.drivers.splice(2);
  M.removeDriver(0);
  deq(M.st.project.drivers, [{ type: 'unknown', name: 'unknown' }]);
});

test('M scripts: add, rename (script actions follow), trigger keys, remove', () => {
  const { M, SCHEMA } = load();
  M.newProject('T');
  assert.equal(M.st.project.scripts, undefined);              // no empty "scripts" array in projects without scripts
  deq(M.scriptNames(), []);
  assert.equal(M.addScript(), 0);
  assert.equal(M.addScript(), 1);
  deq(M.st.project.scripts, [{ name: 'script1', trigger: 'manual', code: '' }, { name: 'script2', trigger: 'manual', code: '' }]);
  deq(M.scriptNames(), ['script1', 'script2']);

  M.screen().children.push({ type: 'button', on_click: [{ action: 'script', name: 'script1' }, { action: 'script', code: 'tag.x = 1' }],
    children: [{ type: 'button', on_press: { action: 'script', name: 'script1' } }] });
  assert.equal(M.renameScript(0, 'script2'), false);           // already used
  assert.equal(M.renameScript(0, '  '), false);
  assert.equal(M.renameScript(5, 'x'), false);
  assert.equal(M.renameScript(0, ' init '), true);
  deq(M.scriptNames(), ['init', 'script2']);
  const btn = M.screen().children[0];
  deq(btn.on_click, [{ action: 'script', name: 'init' }, { action: 'script', code: 'tag.x = 1' }]);
  assert.equal(btn.children[0].on_press.name, 'init');

  const s = M.st.project.scripts[1];
  M.setScriptTrigger(1, 'interval');
  deq(s, { name: 'script2', trigger: 'interval', code: '', interval_ms: 1000 });
  M.setScriptTrigger(1, 'tag');
  deq(s, { name: 'script2', trigger: 'tag', code: '', tags: [] });
  s.tags = ['a'];
  M.setScriptTrigger(1, 'screen_show');
  s.screen = 'main';
  deq(s, { name: 'script2', trigger: 'screen_show', code: '', screen: 'main' });
  M.renameScreen(0, 'home');                                  // screen triggers follow a screen rename
  assert.equal(s.screen, 'home');
  M.setScriptTrigger(1, 'manual');
  deq(s, { name: 'script2', code: '' });
  for (const t of ['startup', 'interval', 'tag', 'screen_show', 'screen_hide', 'manual']) assert.ok(SCHEMA.scriptTriggers.includes(t));
  assert.ok(SCHEMA.actions.script);

  M.addScript();
  deq(M.scriptNames(), ['init', 'script2', 'script3']);
  M.removeScript(0); M.removeScript(0);
  deq(M.scriptNames(), ['script3']);
  M.removeScript(0);
  assert.equal(M.st.project.scripts, undefined);
  M.undo();
  deq(M.scriptNames(), ['script3']);
  assert.ok(M.filesToWrite()[0].text.includes('"scripts"'));
});

test('M system log: section exists only while enabled or customised', () => {
  const { M } = load();
  M.newProject('T');
  assert.equal(M.st.project.system_log, undefined);              // off by default: no section
  assert.equal(M.systemLogOn(), false);
  M.setSystemLog(true);
  deq(M.st.project.system_log, {});
  assert.equal(M.systemLogOn(), true);
  assert.ok(M.filesToWrite()[0].text.includes('"system_log"'));
  M.setSystemLog(false);                                        // nothing customised: the section goes away
  assert.equal(M.st.project.system_log, undefined);
  M.setSystemLog(true);
  M.st.project.system_log.retention_days = 7;
  M.setSystemLog(false);                                        // settings are kept while switched off
  deq(M.st.project.system_log, { retention_days: 7, enabled: false });
  assert.equal(M.systemLogOn(), false);
  M.setSystemLog(true);
  deq(M.st.project.system_log, { retention_days: 7 });
  M.undo();
  assert.equal(M.systemLogOn(), false);
});

test('M logs: data log / alarms / operation log sections', () => {
  const { M, SCHEMA } = load();
  M.newProject('T');
  for (const key of ['data_log', 'alarms', 'operation_log']) {
    assert.equal(M.logOn(key), false);
    M.setLog(key, true);
    deq(M.st.project[key], {});
    assert.equal(M.logOn(key), true);
    M.setLog(key, false);
    assert.equal(M.st.project[key], undefined);
  }
  M.setLog('data_log', true);
  M.st.project.data_log.groups = [];                          // an empty table is not worth keeping
  M.setLog('data_log', false);
  assert.equal(M.st.project.data_log, undefined);
  M.setLog('alarms', true);
  M.st.project.alarms.items = [{ name: 'hot', tag: 'temp', condition: 'gt', value: '30' }];
  M.setLog('alarms', false);                                  // definitions are kept while switched off
  assert.equal(M.st.project.alarms.enabled, false);
  assert.equal(M.st.project.alarms.items.length, 1);
  assert.equal(M.logOn('alarms'), false);
  M.setLog('alarms', true);
  assert.equal(M.st.project.alarms.enabled, undefined);
  assert.ok(M.filesToWrite()[0].text.includes('"alarms"'));
  for (const t of ['interval', 'change', 'tag', 'manual']) assert.ok(SCHEMA.dataLogTriggers.includes(t));
  for (const c of ['true', 'false', 'eq', 'ne', 'gt', 'lt', 'ge', 'le']) assert.ok(SCHEMA.alarmConditions.includes(c));
});

// ---------------------------------------------------------------- users
test('U.sha256hex matches the reference values', () => {
  const { U } = load();
  assert.equal(U.sha256hex(''), 'e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855');
  assert.equal(U.sha256hex('abc'), 'ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad');
  assert.equal(U.sha256hex('abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq'), '248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1');
  const crypto = require('node:crypto');
  for (const t of ['s1:1234', 'x'.repeat(55), 'x'.repeat(56), 'x'.repeat(64), 'x'.repeat(1000), '日本語'])
    assert.equal(U.sha256hex(t), crypto.createHash('sha256').update(t, 'utf8').digest('hex'), t.slice(0, 10));
});

test('M users: section, PIN hashes, warnings', () => {
  const { M, U } = load();
  M.newProject('t', 480, 320);
  assert.equal(M.usersOn(), false);
  deq(M.userProblems(), []);
  M.setUsers(true);
  assert.equal(M.usersOn(), true);
  deq(M.st.project.users.levels, ['Operator', 'Maintenance', 'Admin']);
  deq(M.userProblems(), ['no user is defined: nobody can log in']);

  M.addUser(); M.addUser();
  deq(M.st.project.users.list.map(u => u.name), ['user1', 'user2']);
  assert.ok(M.userProblems().some(w => w.includes('"user1" has no PIN')));
  assert.equal(M.validPin('1234'), true);
  assert.equal(M.validPin('123'), false);
  assert.equal(M.validPin('12a4'), false);
  assert.equal(M.validPin('123456789'), false);
  assert.equal(M.setUserPin(0, '12'), false);
  assert.equal(M.setUserPin(0, '1234'), true);
  const u0 = M.st.project.users.list[0];
  assert.equal(u0.pin, undefined);
  // (review 4 SEC25: PBKDF2-HMAC-SHA256, the form and the rounds of the runtime - src/users.hpp)
  const [scheme, rounds, salt, hash] = u0.pin_hash.split('$');
  assert.equal(scheme, 'pbkdf2-sha256');
  assert.equal(rounds, '20000');
  assert.equal(salt.length, 16);
  assert.equal(hash, U.pbkdf2Sha256Hex('1234', salt, 20000));    // what the runtime checks
  assert.equal(hash, require('node:crypto').pbkdf2Sync('1234', salt, 20000, 32, 'sha256').toString('hex'));
  deq(Object.keys(u0).sort(), ['level', 'name', 'pin_hash']);    // nothing else is kept of the PIN (the hash is hex and may contain any digits)
  assert.equal(M.hashPin('1234', 'abcd'), 'pbkdf2-sha256$20000$abcd$' + require('node:crypto').pbkdf2Sync('1234', 'abcd', 20000, 32, 'sha256').toString('hex'));
  assert.notEqual(M.hashPin('1234'), M.hashPin('1234'));          // another salt each time
  // known answers (RFC 6070's passwords with SHA-256; RFC 7914 section 11), a long password, a salt that is not ASCII
  assert.equal(U.pbkdf2Sha256Hex('password', 'salt', 1), '120fb6cffcf8b32c43e7225256c4f837a86548c92ccc35480805987cb70be17b');
  assert.equal(U.pbkdf2Sha256Hex('password', 'salt', 4096), 'c5e478d59288c841aa530db6845c4c8d962893a001ce4e11a4963873aa98134a');
  assert.equal(U.pbkdf2Sha256Hex('passwd', 'salt', 1), '55ac046e56e3089fec1691c22544b605f94185216dde0465e68b9d57c20dacbc');
  for (const [pw, sl, n] of [['x'.repeat(100), 'salt', 3], ['', '', 2], ['パスワード', 'ソルト', 5], ['1234', 's'.repeat(70), 2]])
    assert.equal(U.pbkdf2Sha256Hex(pw, sl, n), require('node:crypto').pbkdf2Sync(pw, sl, n, 32, 'sha256').toString('hex'));
  assert.equal(U.sha256hex('abc'), 'ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad');
  assert.equal(U.sha256hex('x'.repeat(200)), require('node:crypto').createHash('sha256').update('x'.repeat(200)).digest('hex'));
  // a PIN kept in the form up to 0.8 still counts as a PIN, and the Users tab asks for it to be typed again
  M.mutate(() => { M.st.project.users.list[0].pin_hash = 'abcd$' + U.sha256hex('abcd:1234'); });
  assert.ok(M.userProblems().some(w => w.includes('"user1": the PIN is kept in the older, quick form')));
  assert.ok(!M.userProblems().some(w => w.includes('"user1" has no PIN')));
  assert.equal(M.setUserPin(0, '1234'), true);
  assert.ok(!M.userProblems().some(w => w.includes('older, quick form')));

  // nobody at the system level (default: the highest) yet
  M.setUserPin(1, '5678');
  assert.ok(M.userProblems().some(w => w.includes('no user has level 3')));
  M.mutate(() => { M.st.project.users.list[1].level = 3; });
  deq(M.userProblems(), []);
  M.mutate(() => { M.st.project.users.list[1].name = 'USER1'; });
  assert.ok(M.userProblems().some(w => w.includes('defined twice')));
  M.mutate(() => { M.st.project.users.list[1].name = 'bad$'; });
  assert.ok(M.userProblems().some(w => w.includes('a name is 1 to 16')));
  M.mutate(() => { M.st.project.users.list[1].name = 'admin'; M.st.project.users.system_level = 0; M.st.project.users.list[1].level = 1; });
  deq(M.userProblems(), []);                                     // system_level 0: no restriction, nobody needed

  // switching off keeps the users; switching on again brings them back
  M.setUsers(false);
  assert.equal(M.st.project.users.enabled, false);
  assert.equal(M.usersOn(), false);
  M.setUsers(true);
  assert.equal(M.st.project.users.enabled, undefined);
  assert.equal(M.st.project.users.list.length, 2);
  M.removeUser(0); M.removeUser(0);
  M.mutate(() => { delete M.st.project.users.system_level; });
  M.setUsers(false);
  assert.equal(M.st.project.users, undefined);                   // nothing worth keeping
});

test('schema: login / logout actions and the access properties exist', () => {
  const { SCHEMA } = load();
  deq(SCHEMA.actions.login, []);
  deq(SCHEMA.actions.logout, []);
  deq(SCHEMA.access.map(f => f.k), ['level', 'level_deny']);
});

// ---------------------------------------------------------------- local settings (per machine)
test('M.driverKey names drivers like the runtime does; local driver settings are set and pruned', () => {
  const { M } = load();
  M.newProject('t', 480, 320);
  M.mutate(() => { M.st.project.drivers = [{ type: 'sim' }, { type: 'modbus_rtu', name: 'PLC' }, { type: 'sim' }, { type: 'modbus_rtu' }, {}]; });
  deq([0, 1, 2, 3, 4].map(i => M.driverKey(i)), ['sim', 'PLC', 'sim', 'modbus_rtu', 'driver']);     // (not numbered: #483)

  let local = M.withLocalDriverSetting({}, 'PLC', 'device', 'COM4');
  deq(local, { drivers: { PLC: { device: 'COM4' } } });
  const before = JSON.stringify(local);
  let next = M.withLocalDriverSetting(local, 'modbus_rtu', 'device', 'COM7');
  assert.equal(JSON.stringify(local), before);                  // the input is not changed
  deq(next, { drivers: { PLC: { device: 'COM4' }, modbus_rtu: { device: 'COM7' } } });
  // other local settings (users edited on a device, other driver values) are kept
  next = M.withLocalDriverSetting({ users: { list: [] }, drivers: { PLC: { device: 'COM4', host: 'x' } } }, 'PLC', 'device', '');
  deq(next, { users: { list: [] }, drivers: { PLC: { host: 'x' } } });
  deq(M.withLocalDriverSetting({ drivers: { PLC: { device: 'COM4' } } }, 'PLC', 'device', ''), {});
  deq(M.withLocalDriverSetting(null, 'PLC', 'device', ''), {});
});

test('M.driverFields: the rarely changed settings of a driver are folded, so its map comes soon after the connection (round 6 L4)', () => {
  const { M, SCHEMA } = load();
  const keys = defs => defs.map(f => f.k);
  // modbus_tcp: the connection, what tells it is lost and the heartbeat (safety) in view; waits, request size folded
  const tcp = M.driverFields('modbus_tcp', {});
  deq(keys(tcp.main), ['host', 'port', 'unit_id', 'poll_ms', 'status_tag', 'comm_alarm', 'heartbeat_tag', 'heartbeat_ms', 'write_ranges']);
  deq(keys(tcp.more), ['timeout_ms', 'reconnect_ms', 'send_wait_ms', 'read_max', 'default_swap_words']);
  for (const k of ['heartbeat_tag', 'heartbeat_ms']) assert.ok(!SCHEMA.driverFold.includes(k), k + ' is never folded');
  // every field of every driver is in exactly one of the two, in the order of the schema
  for (const [type, sch] of Object.entries(SCHEMA.drivers)) {
    const g = M.driverFields(type, {}), all = keys(sch.fields || []);
    deq(keys(g.main).concat(keys(g.more)).sort(), all.slice().sort(), type);
    deq(keys(g.more), all.filter(k => keys(g.more).includes(k)), type + ': order kept');
  }
  // every folded key is a field of some driver (a typo would fold nothing)
  const known = new Set(Object.values(SCHEMA.drivers).flatMap(s => keys(s.fields || [])));
  for (const k of SCHEMA.driverFold) assert.ok(known.has(k), k);
  // the folded settings that hold a value are named on the fold (seen without opening it)
  deq(M.driverFields('modbus_tcp', { timeout_ms: 1000, send_wait_ms: '', read_max: 8, host: 'x' }).set, ['timeout_ms', 'read_max']);
  deq(M.driverFields('nothing', {}), { main: [], more: [], set: [] });
});

// ---------------------------------------------------------------- project as one file
test('project files: name helpers and where the files live', () => {
  const { U, M } = load();
  assert.equal(U.isProjectFile('D:/work/line1.hmlproj'), true);
  assert.equal(U.isProjectFile('D:\work\LINE1.HMLPROJ'), true);
  assert.equal(U.isProjectFile('D:/work/project.json'), false);
  assert.equal(U.isProjectFile(''), false);
  assert.equal(U.isProjectFile(null), false);
  assert.equal(U.safeName('My Test HMI'), 'my-test-hmi');
  assert.equal(U.safeName('  ライン 1 / Pump #2 '), '1-pump-2');
  assert.equal(U.safeName('日本語', 'hmi-project'), 'hmi-project');
  assert.equal(U.safeName('..hidden..'), 'hidden');

  M.newProject('t', 480, 320);
  assert.equal(M.runPath(), null);                               // not saved yet
  assert.equal(M.st.archive, false);
  // a folder project: the files are where project.json is
  M.loadFromHost({ path: 'D:/p/line1/project.json', dir: 'D:/p/line1', project: '{"screens":[]}', screens: [], archive: false, name: 'line1' });
  assert.equal(M.runPath(), 'D:/p/line1/project.json');
  assert.equal(M.st.name, 'line1');
  // a project file: the user's path is the file, the files are in its working folder
  M.loadFromHost({ path: 'D:/p/line1.hmlproj', dir: 'C:/Users/x/AppData/Local/hml/work/line1-0123456789/', project: '{"screens":[]}', screens: [], archive: true, name: 'line1' });
  assert.equal(M.st.path, 'D:/p/line1.hmlproj');
  assert.equal(M.st.archive, true);
  assert.equal(M.runPath(), 'C:/Users/x/AppData/Local/hml/work/line1-0123456789/project.json');
  M.newProject('t', 480, 320);
  assert.equal(M.st.archive, false);
  assert.equal(M.st.name, '');
});

// ---------------------------------------------------------------- language, display presets
test('I18N: property names and fixed texts in Japanese, everything as it is in English', () => {
  const ctx = vm.createContext({ console, navigator: { language: 'ja-JP' } });
  vm.runInContext(fs.readFileSync(path.join(JS_DIR, 'i18n.js'), 'utf8'), ctx, { filename: 'i18n.js' });
  const I18N = vm.runInContext('I18N', ctx);
  I18N.init();                                                   // nothing saved: the system's language
  assert.equal(I18N.lang, 'ja');
  assert.equal(I18N.label('bg_color'), '背景色');
  assert.equal(I18N.named('bg_color'), true);
  assert.equal(I18N.label('some_new_key'), 'some_new_key');      // no entry: shown as it is
  assert.equal(I18N.named('some_new_key'), false);
  assert.equal(I18N.t('Save'), '保存');
  assert.equal(I18N.t('A text nobody translated'), 'A text nobody translated');
  assert.equal(I18N.label('Display'), '表示');                   // a fixed text used as a label
  assert.equal(I18N.label('toString'), 'toString');              // not something inherited from Object
  I18N.init('en');                                               // what was chosen before wins
  assert.equal(I18N.lang, 'en');
  assert.equal(I18N.label('bg_color'), 'bg_color');
  assert.equal(I18N.named('bg_color'), false);
  assert.equal(I18N.t('Save'), 'Save');
  I18N.set('xx');
  assert.equal(I18N.lang, 'en');
  I18N.init('xx');                                               // an unknown saved value: back to the system's
  assert.equal(I18N.lang, 'ja');
});

test('every style property and widget property has a Japanese name', () => {
  const { SCHEMA } = load();
  const ctx = vm.createContext({ console });
  for (const f of ['i18n.js', 'i18n_ja.js']) vm.runInContext(fs.readFileSync(path.join(JS_DIR, f), 'utf8'), ctx, { filename: f });
  const KEYS = vm.runInContext('I18N.KEYS_JA', ctx), TEXT = vm.runInContext('I18N.TEXT_JA', ctx);
  const missing = [];
  for (const k of Object.keys(SCHEMA.styleKeys)) if (!(k in KEYS)) missing.push('style ' + k);
  for (const [type, t] of Object.entries(SCHEMA.types)) {
    for (const f of t.props || []) if (!(f.k in KEYS)) missing.push(type + '.' + f.k);
    if (!(t.label in TEXT)) missing.push('palette ' + t.label);
  }
  for (const f of [].concat(SCHEMA.common, SCHEMA.flags, SCHEMA.flex, SCHEMA.access)) if (!(f.k in KEYS)) missing.push(f.k);
  deq(missing, []);
});

test('M.nudgeSelection: presses one after another are one Undo; after a pause or another change, a new one', () => {
  const { M } = threeButtons();
  M.st.sel = [0]; M.st.more = [];
  const x0 = M.get([0]).x, undos = M.st.undo.length;
  for (let i = 0; i < 5; i++) M.nudgeSelection(1, 0);
  assert.equal(M.get([0]).x, x0 + 5);
  assert.equal(M.st.undo.length, undos + 1);
  M._nudge.t -= 2000;                                            // a pause
  M.nudgeSelection(1, 0);
  assert.equal(M.st.undo.length, undos + 2);
  M.undo(); assert.equal(M.get([0]).x, x0 + 5);
  M.undo(); assert.equal(M.get([0]).x, x0);
});

test('M display presets and touch calibration', () => {
  const { M, SCHEMA } = load();
  M.newProject('t', 800, 480);
  const lcd = SCHEMA.displayPresets.find(p => p.touch);
  M.applyDisplayPreset(lcd);
  deq(M.st.project.display, { width: 480, height: 320, touch: { swap_axes: true, calibration: [150, 3850, 3850, 220], jitter: 12, smooth: 3, settle: 1, release: 1, lift_ms: 60, scroll_limit: 8 } });
  M.st.project.display.touch.calibration[0] = 1;                 // the preset itself is not what the project holds
  assert.equal(lcd.touch.calibration[0], 150);
  M.setTouchCalibration(2, 3900);
  deq(M.st.project.display.touch.calibration, [1, 3850, 3900, 220]);
  M.setTouchCalibration(1, '');                                  // an empty field: no calibration at all
  assert.equal(M.st.project.display.touch.calibration, undefined);
  assert.equal(M.st.project.display.touch.swap_axes, true);
  M.setTouchCalibration(0, 100);                                 // starting again from the full range
  deq(M.st.project.display.touch.calibration, [100, 0, 4095, 4095]);
  M.applyDisplayPreset(SCHEMA.displayPresets.find(p => !p.touch));
  assert.equal(M.st.project.display.touch, undefined);           // a display that needs no correction
  assert.equal(M.st.project.display.width, 800);
});

// ---------------------------------------------------------------- several widgets, clipboard, problems
function threeButtons() {
  const { M, U } = load();
  M.newProject('T', 800, 480);
  M.screen().children = [
    { type: 'button', x: 10, y: 10, w: 100, h: 40 },
    { type: 'button', x: 200, y: 30, w: 60, h: 20 },
    { type: 'button', x: 500, y: 90, w: 80, h: 50 },
    { type: 'panel', x: 0, y: 200, children: [{ type: 'label', text: 'in' }] },
  ];
  return { M, U };
}
const rectsOf = (M, sels) => sels.map(p => { const w = M.get(p); return { path: p, x: w.x || 0, y: w.y || 0, w: w.w, h: w.h }; });

test('M selection: Ctrl+click adds and removes widgets of one parent', () => {
  const { M } = threeButtons();
  M.st.sel = [0]; M.st.more = [];
  assert.equal(M.toggleSelect([2]), undefined);
  deq(M.selection(), [[0], [2]]);
  assert.equal(M.toggleSelect([3, 0]), 'restarted');                       // another parent: a new selection, said
  deq(M.selection(), [[3, 0]]);
  M.st.sel = [0]; M.st.more = [];
  M.toggleSelect([1]); M.toggleSelect([0]);                      // taking the first one out
  deq(M.selection(), [[1]]);
  M.toggleSelect([1]);                                           // the last one stays
  deq(M.selection(), [[1]]);
  M.selectSiblings();
  assert.equal(M.selection().length, 4);
  M.st.sel = []; deq(M.selection(), []);                         // the screen itself is not part of it
});

test('a click on what is inside a button (an icon, a label) takes the button first, as a group; a second click the one inside', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.screen().children = [
    { type: 'panel', x: 0, y: 0, w: 400, h: 200, children: [
      { type: 'button', x: 20, y: 20, w: 200, h: 50, children: [{ type: 'image', src: 'a.png' }, { type: 'label', text: 'Manual operation' }] } ] },
    { type: 'button', x: 500, y: 20, w: 100, h: 40, text: 'Start' },
  ];
  M.st.sel = []; M.st.more = [];
  deq(M.clickTarget([0, 0, 1]), [0, 0]);                       // nothing selected: the button
  M.st.sel = [0];
  deq(M.clickTarget([0, 0, 1]), [0, 0]);                       // its panel selected: still the button
  M.st.sel = [0, 0];
  deq(M.clickTarget([0, 0, 1]), [0, 0, 1]);                    // the button selected: the label in it
  M.st.sel = [0, 0, 0];
  deq(M.clickTarget([0, 0, 1]), [0, 0, 1]);                    // a sibling in it selected: the label
  M.st.sel = [];
  deq(M.clickTarget([1]), [1]);                                // a button with only its own text: itself
  assert.ok(M.clickHolder(M.get([0, 0])) && !M.clickHolder(M.get([1])) && !M.clickHolder(M.get([0])));
  // a group round it: the group first, then the button, then the label
  M.screen().children[0].designer = { group: true };
  deq(M.clickTarget([0, 0, 1]), [0]);
  M.st.sel = [0];
  deq(M.clickTarget([0, 0, 1]), [0, 0]);
  // Ctrl / Shift: the button selected among others is the one meant (taken out again)
  M.st.sel = [0, 0]; M.st.more = [];
  deq(M.clickTarget([0, 0, 1], true), [0, 0]);
});

test('M arrange: align, distribute, same size - one undo step', () => {
  const { M } = threeButtons();
  const sels = [[0], [1], [2]];
  M.arrange('left', rectsOf(M, sels));
  deq(M.screen().children.slice(0, 3).map(w => w.x), [10, 10, 10]);
  M.undo();
  deq(M.screen().children.slice(0, 3).map(w => w.x), [10, 200, 500]);
  M.arrange('right', rectsOf(M, sels));
  deq(M.screen().children.slice(0, 3).map(w => w.x + w.w), [580, 580, 580]);
  M.undo();
  M.arrange('vcenter', rectsOf(M, sels));                        // box: y 10 .. 140, centre 75
  deq(M.screen().children.slice(0, 3).map(w => w.y + w.h / 2), [75, 75, 75]);
  M.undo();
  M.arrange('hdist', rectsOf(M, sels));                          // 10..580, widths 240 -> gaps of 165
  deq(M.screen().children.slice(0, 3).map(w => w.x), [10, 275, 500]);
  M.undo();
  M.arrange('samew', rectsOf(M, sels));
  deq(M.screen().children.slice(0, 3).map(w => w.w), [100, 100, 100]);
  const undos = M.st.undo.length;
  M.arrange('samew', rectsOf(M, sels));                          // nothing to do: no undo step
  M.arrange('left', rectsOf(M, [[0]]));
  assert.equal(M.st.undo.length, undos);
});

test('M copy and paste: several widgets, onto another screen, not on top of each other', () => {
  const { M } = threeButtons();
  M.st.sel = [1]; M.st.more = [[0]];
  const clip = M.copySelection();
  deq(clip.map(w => w.x), [10, 200]);                            // in the order on the screen
  M.paste(clip);                                                 // next to the selected widget: same container
  assert.equal(M.screen().children.length, 6);
  deq(M.screen().children.slice(4).map(w => [w.x, w.y]), [[20, 20], [210, 40]]);
  deq(M.selection(), [[4], [5]]);
  M.addScreen('second'); M.selectScreen(1);
  M.paste(clip);
  deq(M.screen().children.map(w => [w.x, w.y]), [[10, 10], [200, 30]]);
  clip[0].x = 999;                                               // the clipboard is a copy
  assert.equal(M.screen().children[0].x, 10);
  M.selectScreen(0); M.st.sel = [3];                             // a panel is selected: into it
  M.paste(clip.slice(1));
  assert.equal(M.get([3]).children.length, 2);
});

test('M.paste at a point (the right-click menu): the top left of the widgets goes there, kept inside the room', () => {
  const { M } = threeButtons();
  M.st.sel = [1]; M.st.more = [[0]];
  const clip = M.copySelection();                                // x 10 / 200, y 10 / 30
  M.st.sel = []; M.st.more = [];
  M.paste(clip, { w: 800, h: 480 }, null, { x: 300, y: 250 });
  deq(M.screen().children.slice(-2).map(w => [w.x, w.y]), [[300, 250], [490, 270]]);
  M.paste(clip, { w: 800, h: 480 }, null, { x: 780, y: 470 });   // near the corner: moved in, whole
  const [a, b] = M.screen().children.slice(-2);
  assert.ok(b.x + (b.w || 40) <= 800 && a.y + (a.h || 20) <= 480, JSON.stringify([a, b]));
});

test('M delete / duplicate / nudge work on the whole selection', () => {
  const { M } = threeButtons();
  M.st.sel = [0]; M.st.more = [[2]];
  M.nudgeSelection(5, -2);
  deq([M.get([0]).x, M.get([0]).y, M.get([2]).x, M.get([2]).y, M.get([1]).x], [15, 8, 505, 88, 200]);
  deq(M.selection(), [[0], [2]]);                                // still selected
  M.duplicateSelection();
  assert.equal(M.screen().children.length, 6);
  deq(M.selection(), [[3], [4]]);
  M.deleteSelection();
  assert.equal(M.screen().children.length, 4);
  M.undo(); M.undo();
  assert.equal(M.screen().children.length, 4);
  deq(M.selection(), [[0], [2]]);                                // undo brings the selection back
});

test('M problems: a project does not write the tags of the system settings pages (#417)', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.st.project.sound = { volume: 80 };
  M.screen().children = [
    { type: 'label', bind: { text: 'sys.network.ip' } },                                   // shown: fine
    { type: 'text_display', bind: 'sys.driver_plc.host' },                                 // shown: fine
    { type: 'text_display', input: true, bind: 'sys.driver_plc.host' },
    { type: 'textarea', bind: { value: 'sys.mail.to' } },
    { type: 'switch', bind: { checked: { tag: 'sys.remote.enabled' } } },
    { type: 'label', bind: { text: { tag: 'sys.network.status', two_way: false } } },
    { type: 'button', on_click: [{ action: 'set', tag: 'sys.network.method', value: 1 }, { action: 'toggle', tag: 'sys.sound.mute' }, { action: 'system' }] },
    { type: 'slider', bind: 'sys.sound.volume' },                                          // the two a project may write
  ];
  const texts = M.problems().map(p => p.text);
  const told = texts.filter(t => /belongs to a page of the system settings/.test(t)).map(t => t.split(' ')[0] + ' ' + t.split(' ')[1]);
  deq(told.sort(), ['"sys.driver_plc.host" (bind)', '"sys.mail.to" (value)', '"sys.network.method" (set)', '"sys.remote.enabled" (checked)']);
  assert.equal(texts.length, 4, texts.join(' | '));
  const p = M.problems().find(x => /sys\.mail\.to/.test(x.text));
  deq([p.screen, p.path], [0, [3]]);
});

test('M problems: names that do not exist', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  assert.equal(M.problems().length, 0);
  M.st.project.tags = [{ name: 'a', type: 'int' }, { name: 'a', type: 'int' }];
  M.screen().children = [
    { type: 'label', bind: { text: 'nope' } },
    { type: 'button', bind: { hidden: { tag: 'a', eq: { tag: 'gone' } } }, on_click: [{ action: 'set', tag: 'a', value: 1 }, { action: 'goto', screen: 'nowhere' }, { action: 'script', name: 'x' }] },
    { type: 'label', bind: { text: 'sys.user.name' }, level: 2 },
  ];
  const texts = M.problems().map(p => p.text);
  for (const t of ['tag "a" is defined twice', 'unknown tag "nope" (text)', 'unknown tag "gone" (hidden)', 'unknown screen "nowhere" (goto)', 'unknown script "x"',
    'a level is set, but user management is off (Users tab)']) assert.ok(texts.includes(t), t + ' / ' + texts.join(' | '));
  assert.equal(texts.length, 6);
  const p = M.problems().find(x => /nope/.test(x.text));
  deq([p.screen, p.path], [0, [0]]);
});

test('I18N: the place of an unknown tag, a corner and the data log triggers are said in Japanese (round 6 L2, L3)', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  const p = M.st.project;
  p.drivers = [{ type: 'modbus_tcp', name: 'plc', host: '1.2.3.4', map: [{ tag: 'g1', area: 'holding', addr: 0 }] },
    { type: 'mqtt', name: 'mq', host: 'h', publish: ['g2'], subscribe: ['g3'] }];
  p.data_log = { groups: [{ name: 'a', trigger: 'tag', tags: ['g4'], trigger_tag: 'g5' }] };
  p.alarms = { items: [{ name: 'x', tag: 'g6', condition: 'gt', value_tag: 'g7', suppress_tag: 'g8' }] };
  p.operation_log = { user_tag: 'g9' };
  p.scripts = [{ name: 's', trigger: 'tag', tags: ['g10'], code: '' }];
  p.simulation = { items: [{ tag: 'g11', mode: 'follow', when: 'g12', target: 'g13' }] };
  p.transfers = [{ name: 't', from: 'g14', to: 'g15' }];
  p.schedules = [{ name: 'sc', at: '08:00', do: { action: 'set', tag: 'g16', value: 1 } }];
  p.scanner = { tag: 'g17' };
  p.equipment = [{ name: 'e', tags: { run: 'g18' } }];
  M.screen().children = [{ type: 'button', on_click: [{ action: 'toggle', tag: 'g19' }, { action: 'inc', tag: 'g20' }, { action: 'popup', screen: 'main', set: { g21: 1 } }] },
    { type: 'trend', tags: ['g22'] }, { type: 'bar_chart', tag: 'g23' }, { type: 'xy_chart', x_tag: 'g24' }, { type: 'log_view', filter_tag: 'g25' },
    { type: 'table', rows: [[{ tag: 'g26' }]] }, { type: 'line_chart', series: [{ tag: 'g27' }] }];
  const all = M.findings().map(x => x.text);
  const unknown = all.filter(t => /^unknown tag "/.test(t));
  assert.ok(unknown.length >= 20, unknown.join(' | '));
  const ctx = vm.createContext({ console, navigator: { language: 'ja-JP' } });
  for (const f of ['i18n.js', 'i18n_ja.js']) vm.runInContext(fs.readFileSync(path.join(JS_DIR, f), 'utf8'), ctx, { filename: f });
  const I18N = vm.runInContext('I18N', ctx);
  I18N.init();
  // the word in parentheses (where the tag is used) is Japanese, never the key of the file
  for (const t of unknown) assert.match(I18N.t(t), /^未定義のタグ「g\d+」\([^a-z_]*\)$/, t + ' -> ' + I18N.t(t));
  assert.equal(I18N.t('unknown tag "x" (data_log)'), '未定義のタグ「x」(変数ロギングのグループ)');
  assert.equal(I18N.t('unknown tag "x" (map)'), '未定義のタグ「x」(ドライバーの割り付け)');
  // the corner that opens the system settings: 左上の角, not "top_left の角"
  const adv = all.find(t => /has no users/.test(t));
  assert.ok(adv, all.join(' | '));
  assert.match(I18N.t(adv), /左上の角を 3 秒/);
  assert.doesNotMatch(I18N.t(adv), /top_left/);
  // a data log group's trigger "tag" is a rising edge of trigger_tag; a script's "tag" is a change of its tags
  assert.equal(I18N.value('tag', 'data_log.trigger'), 'トリガータグがオンになったとき  (tag)');
  assert.notEqual(I18N.value('change', 'data_log.trigger'), I18N.value('tag', 'data_log.trigger'));
  assert.equal(I18N.value('tag'), 'タグの変化  (tag)');
  assert.equal(I18N.value('interval', 'nothing.here'), I18N.value('interval'));
});

test('I18N: texts with values in them, and every problem text has a Japanese form', () => {
  const ctx = vm.createContext({ console, navigator: { language: 'ja-JP' } });
  for (const f of ['i18n.js', 'i18n_ja.js']) vm.runInContext(fs.readFileSync(path.join(JS_DIR, f), 'utf8'), ctx, { filename: f });
  const I18N = vm.runInContext('I18N', ctx);
  I18N.init();
  assert.equal(I18N.t('saved D:/x/project.json'), '保存しました: D:/x/project.json');
  assert.equal(I18N.f('{0} problem(s)', 3), '問題 3 件');
  for (const t of ['tag "a" is defined twice', 'unknown tag "nope" (text)', 'unknown screen "nowhere" (goto)', 'unknown script "x"', 'plc: unknown tag "t"',
    'start screen "s" does not exist', 'script "s": unknown tag "t"', 'plc: no serial port (device) is set']) assert.notEqual(I18N.t(t), t, t);
  I18N.set('en');
  assert.equal(I18N.t('saved D:/x/project.json'), 'saved D:/x/project.json');
  assert.equal(I18N.f('{0} problem(s)', 3), '3 problem(s)');
});

test('M snap: edges and centres of the other widgets, within the tolerance', () => {
  const { M } = load();
  const others = [{ x: 0, y: 0, w: 800, h: 480 }, { x: 100, y: 50, w: 200, h: 40 }];
  deq(M.snap({ x: 103, y: 200, w: 50, h: 30 }, others, 5), { dx: -3, dy: 0, gx: 100, gy: null, ix: 1, iy: null });      // left edges
  deq(M.snap({ x: 252, y: 91, w: 50, h: 30 }, others, 5), { dx: -2, dy: -1, gx: 300, gy: 90, ix: 1, iy: 1 });         // right edge to right edge, top to bottom
  deq(M.snap({ x: 373, y: 223, w: 50, h: 30 }, others, 5), { dx: 2, dy: 2, gx: 400, gy: 240, ix: 0, iy: 0 });         // the middle of the screen
  deq(M.snap({ x: 500, y: 300, w: 50, h: 30 }, others, 5), { dx: 0, dy: 0, gx: null, gy: null, ix: null, iy: null });
});

test('M addWidget at a position (dropped from the palette); tag choices', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.addWidget('button', [], { x: 120.4, y: -3 });
  const w = M.screen().children[0];
  deq([w.type, w.x, w.y, w.align], ['button', 120, 0, undefined]);
  M.undo();
  assert.equal((M.screen().children || []).length, 0);
  M.st.project.tags = [{ name: 'temp', type: 'float' }, { type: 'int' }];
  deq(M.tagChoices().filter(t => !/^sys\./.test(t.name)), [{ name: 'temp', note: 'float' }]);
  assert.ok(M.tagChoices().some(t => t.name === 'sys.alarm.unacked'));      // made by the runtime, always there
  M.setUsers(true);
  assert.ok(M.tagChoices().some(t => t.name === 'sys.user.name'));
});

test('I18N: values of choices keep the value visible', () => {
  const ctx = vm.createContext({ console, navigator: { language: 'ja-JP' } });
  for (const f of ['i18n.js', 'i18n_ja.js']) vm.runInContext(fs.readFileSync(path.join(JS_DIR, f), 'utf8'), ctx, { filename: f });
  const I18N = vm.runInContext('I18N', ctx);
  I18N.init();
  assert.equal(I18N.value('center'), '中央  (center)');
  assert.equal(I18N.value('int16'), 'int16');
  assert.equal(I18N.action('goto'), '画面を切り替える  (goto)');
  I18N.set('en');
  assert.equal(I18N.value('center'), 'center');
  assert.equal(I18N.action('goto'), 'goto');
});

// ---------------------------------------------------------------- tag uses, rename, moving in the tree
function tagProject() {
  const { M } = load();
  M.newProject('T', 800, 480);
  const p = M.st.project;
  p.tags = [{ name: 'temp', type: 'float' }, { name: 'run', type: 'bool' }, { name: 'spare', type: 'int' }];
  M.screen().children = [
    { type: 'label', bind: { text: 'temp', hidden: { tag: 'run', eq: { tag: 'temp' } } } },
    { type: 'button', bind: 'run', on_click: [{ action: 'toggle', tag: 'run' }, { action: 'script', code: 'tag.temp = tag.temp + 1  -- tag.temperature stays' }] },
    { type: 'chart', series: [{ tag: 'temp' }] },
    { type: 'panel', children: [{ type: 'label', text: 'a' }, { type: 'label', text: 'b' }] },
  ];
  p.drivers = [{ type: 'modbus_tcp', status_tag: 'run', write_ranges: ['holding:0'], map: [{ tag: 'temp', addr: 0 }] }, { type: 'opcua_server', client_certs: ['certs/scada.der'], tags: ['temp'] }];
  p.scripts = [{ name: 's', trigger: 'tag', tags: ['run'], code: 'if tag.run then tag.temp = 0 end' }];
  p.data_log = { groups: [{ name: 'g', tags: ['temp', 'run'], trigger_tag: 'run' }] };
  p.alarms = { items: [{ name: 'a', tag: 'temp', value_tag: 'temp' }] };
  return { M, p };
}

test('M tagUses: every place that names a tag', () => {
  const { M } = tagProject();
  const uses = M.tagUses();
  assert.equal(uses.get('temp').length, 10);
  assert.equal(uses.get('run').length, 8);
  assert.equal(uses.has('spare'), false);
  deq(uses.get('temp')[0], { loc: { screen: 0, path: [0] }, what: 'text' });
  assert.equal(M.problems().length, 0);
  M.st.project.tags.pop(); M.st.project.tags.pop();                      // "run" is gone: reported, but not from Lua code
  const pr = M.problems().map(x => x.text);
  assert.equal(pr.length, 7, pr.join(' | '));
  assert.ok(pr.every(t => /unknown tag "run"/.test(t)));
});

test('M tagUses: each place names its item - the alarm, the log group, the row of a driver, the simulation item (round 6, L5)', () => {
  const { M, p } = tagProject();
  p.alarms.items.push({ name: 'temp_low', tag: 'temp', condition: 'lt', value: 5 });
  p.alarms.items.push({ message: 'too hot', tag: 'temp', condition: 'gt', value: 90 });
  p.simulation = { items: [{ tag: 'spare', mode: 'sine' }, { tag: 'temp', mode: 'follow', target: 'run' }] };
  p.transfers = [{ name: 'copy1', from: 'temp', to: 'spare' }];
  p.recipes = { books: [{ name: 'book1', items: ['temp'], recipes: [] }] };
  const items = M.tagUses().get('temp').filter(u => u.loc.screen === undefined && u.loc.view !== 'scripts').map(u => [u.loc.view, u.what, u.loc.item]);
  deq(items, [
    ['project', 'transfer', 'copy1'],
    ['drivers', 'map', '#1 0'], ['drivers', 'tags', '#1'],
    ['logs', 'data_log', 'g'],
    ['logs', 'alarms', 'a'], ['logs', 'value_tag', 'a'], ['logs', 'alarms', 'temp_low'], ['logs', 'alarms', 'too hot'],
    ['drivers', 'simulation', '#2 follow'],
    ['recipes', 'items', 'book1'],
  ]);
  deq(M.tagUses().get('run').find(u => u.what === 'trigger').loc, { view: 'scripts', index: 0 }, 'a script: its name is said by its index already');
  // a rename still reaches every one of them
  M.renameTag(0, 'temp_pv');
  deq([p.drivers[0].map[0].tag, p.drivers[1].tags[0], p.simulation.items[1].tag, p.alarms.items[2].tag, p.transfers[0].from, p.recipes.books[0].items[0]],
    ['temp_pv', 'temp_pv', 'temp_pv', 'temp_pv', 'temp_pv', 'temp_pv']);
});

test('M renameTag: everything that uses the tag follows, in one undo step', () => {
  const { M, p } = tagProject();
  const before = JSON.stringify(M.st.screens) + JSON.stringify(p);
  assert.equal(M.renameTag(0, 'temp_pv'), 10);
  const s = M.screen().children;
  deq(s[0].bind, { text: 'temp_pv', hidden: { tag: 'run', eq: { tag: 'temp_pv' } } });
  assert.equal(s[1].on_click[1].code, 'tag.temp_pv = tag.temp_pv + 1  -- tag.temperature stays');
  assert.equal(s[2].series[0].tag, 'temp_pv');
  deq([p.drivers[0].map[0].tag, p.drivers[1].tags[0], p.scripts[0].code], ['temp_pv', 'temp_pv', 'if tag.run then tag.temp_pv = 0 end']);
  deq([p.data_log.groups[0].tags, p.alarms.items[0].tag, p.alarms.items[0].value_tag], [['temp_pv', 'run'], 'temp_pv', 'temp_pv']);
  assert.equal(M.problems().length, 0);
  M.undo();
  assert.equal(JSON.stringify(M.st.screens) + JSON.stringify(M.st.project), before);   // (undo replaces the project object)
  assert.equal(M.renameTag(1, 'temp'), -2);                              // the name is taken: refused, nothing changes
  assert.equal(M.screen().children[1].bind, 'run');
  assert.equal(M.st.project.tags[1].name, 'run');
  assert.equal(M.renameTag(1, 'run'), 0);                                // unchanged: nothing happens
  assert.equal(M.st.undo.length, 0);
});

test('M renameTag: the "from" of the tags made from it follows (#950)', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.st.project.tags = [ { name: 'speed_sp', type: 'int' }, { name: 'sum', type: 'int', from: [ 'speed_sp', 'other' ] }, { name: 'other', type: 'int' } ];
  assert.equal(M.renameTag(0, 'speed_set'), 1);
  deq(M.st.project.tags[1].from, [ 'speed_set', 'other' ]);
  assert.equal(M.problems().filter(p => /from/.test(p.text)).length, 0, 'no problem left');
  M.st.project.tags[1].from = [ 'gone' ];
  assert.equal(M.problems().filter(p => /gone/.test(p.text)).length, 1, 'a name that is no tag: said once (by fromFindings), not again as an unknown tag');
  deq(M.tagUses().get('other'), undefined);
  M.st.project.tags[1].from = [ 'other' ];
  deq(M.tagUses().get('other'), [ { loc: { view: 'tags', index: 1 }, what: 'tag_from' } ], 'a tag another is made from is used');
  // find and replace over the project, "make the tags the new names need": a name only a "from" has is made too
  M.st.project.tags = [ { name: 'flow1', type: 'int' }, { name: 'sum', type: 'int', from: [ 'flow1' ] } ];
  const r = M.replaceApply({ what: 'tags', find: 'flow1', replace: 'flow9', whole: true, scope: 'project', createTags: true });
  assert.equal(r.created, 1);
  deq(M.st.project.tags.map(t => t.name), [ 'flow1', 'flow9', 'sum' ]);
  deq(M.st.project.tags[2].from, [ 'flow9' ]);
  assert.equal(r.newProblems.length, 0, r.newProblems.map(x => x.text).join(' | '));
});

test('M renameTag: the conditions of "animate" and script code written as lines follow too', () => {
  const { M, p } = tagProject();
  const s = M.screen().children;
  s[3].animate = [{ preset: 'blink', when: 'temp' }, { preset: 'pulse', when: { tag: 'run', gt: { tag: 'temp' } } }];
  p.scripts.push({ name: 'lines', trigger: 'interval', code: ['local t = tag.temp', 'tag.temp = t + 1'] });
  assert.equal(M.tagUses().get('temp').length, 14);
  M.renameTag(0, 'temp_pv');
  deq(M.screen().children[3].animate, [{ preset: 'blink', when: 'temp_pv' }, { preset: 'pulse', when: { tag: 'run', gt: { tag: 'temp_pv' } } }]);
  deq(M.st.project.scripts[1].code, ['local t = tag.temp_pv', 'tag.temp_pv = t + 1']);
  assert.equal(M.problems().length, 0);
});

// ---------------------------------------------------------------- find and replace, copies of screens, another size (issue #71)

function lineProject() {
  const { M, U, SCHEMA } = load();
  M.newProject('T', 800, 480);
  const p = M.st.project;
  p.tags = [{ name: 'line1_speed', type: 'int', min: 0, max: 100 }, { name: 'line1_run', type: 'bool' }, { name: 'line2_speed', type: 'int' }, { name: 'total', type: 'int' }];
  M.screen().name = 'line1';
  M.screen().children = [
    { type: 'label', x: 10, y: 20, text: 'Line 1 speed', bind: { text: { tag: 'line1_speed', format: '%d' }, visible: { tag: 'line1_run', eq: 1 } } },
    { type: 'button', x: 10, y: 60, w: 120, h: 48, text: 'Start line 1', bind: 'line1_run',
      on_click: [{ action: 'set', tag: 'line1_run', value: true }, { action: 'script', code: 'tag.total = tag.line1_speed + tag.line2_speed' }] },
    { type: 'dropdown', x: 10, y: 120, options: ['Line 1', 'Line 2', 'line 1 (slow)'], bind: 'total' },
    { type: 'panel', x: 200, y: 20, w: 300, h: 200, style: { pad: 8, radius: 6, font: 24 }, children: [
      { type: 'label', x: 0, y: 0, w: '50%', h: 'content', text: 'Line 1', style: { font: 16 } },
      { type: 'line', points: [[0, 0], [100, 50]] }] },
  ];
  M.addScreen('other');
  M.screen().children = [{ type: 'label', text: 'Line 1 again', bind: { text: 'line1_speed' } }];
  M.st.cur = 0;
  p.alarms = { items: [{ name: 'fast', tag: 'line1_speed', condition: 'gt', value: 90, message: 'Line 1 is too fast' }] };
  p.drivers = [{ type: 'sim', name: 'sim', items: [{ tag: 'line1_speed', wave: 'sine' }] }];
  return { M, U, SCHEMA, p };
}

test('M replace: the plan lists what would change and changes nothing; applying is one step that can be undone', () => {
  const { M, p } = lineProject();
  const snap = JSON.stringify([p, M.st.screens]);
  const plan = M.replacePlan({ what: 'tags', find: 'line1_', replace: 'line3_', scope: 'project' });
  assert.equal(JSON.stringify([p, M.st.screens]), snap, 'a plan changes nothing');
  assert.ok(plan.length >= 8, plan.map(c => c.what + ':' + c.before).join(' '));
  assert.ok(plan.every(c => /^line1_/.test(c.before) && /^line3_/.test(c.after)));
  assert.ok(plan.some(c => c.loc.screen === 1), 'the other screen');
  assert.ok(plan.some(c => c.loc.view === 'logs'), 'the alarm');
  assert.ok(plan.some(c => c.loc.view === 'drivers'), 'the driver');
  assert.ok(plan.some(c => c.what === 'lua'));
  const undoBefore = M.st.undo.length;
  const r = M.replaceApply({ what: 'tags', find: 'line1_', replace: 'line3_', scope: 'project' });
  assert.equal(r.changed, plan.length);
  assert.equal(M.st.undo.length, undoBefore + 1, 'one undo step');
  const w = M.screen().children;
  assert.equal(w[0].bind.text.tag, 'line3_speed');
  assert.equal(w[0].bind.visible.tag, 'line3_run');
  assert.equal(w[1].bind, 'line3_run');
  assert.equal(w[1].on_click[0].tag, 'line3_run');
  assert.equal(w[1].on_click[1].code, 'tag.total = tag.line3_speed + tag.line2_speed');
  assert.equal(M.st.project.alarms.items[0].tag, 'line3_speed');
  assert.equal(M.st.project.drivers[0].items[0].tag, 'line3_speed');
  assert.equal(M.st.screens[1].data.children[0].bind.text, 'line3_speed');
  // the tags line3_* do not exist: that is said
  assert.ok(r.newProblems.length >= 2, 'new problems: ' + r.newProblems.map(x => x.text).join(' | '));
  assert.ok(r.newProblems.every(x => /line3_/.test(x.text)), r.newProblems.map(x => x.text).join(' | '));
  M.undo();
  assert.equal(JSON.stringify([M.st.project, M.st.screens]), snap, 'undone');
});

test('M replace: this screen / all screens / the project; the whole name or a part; with or without case', () => {
  const n = opt => { const { M } = lineProject(); return M.replacePlan(Object.assign({ what: 'tags', find: 'line1_speed', replace: 'x' }, opt)).length; };
  const all = n({ scope: 'project' }), screens = n({ scope: 'screens' }), one = n({ scope: 'screen' });
  assert.equal(one, 2);                               // the label and the Lua code of the button
  assert.equal(screens, 3);                           // ... and the other screen
  assert.equal(all, 5);                               // ... the alarm and the driver
  assert.equal(n({}), all);
  assert.equal(n({ find: 'speed', whole: true }), 0);
  assert.equal(n({ find: 'speed' }), all + 1);        // line2_speed in the code too
  assert.equal(n({ find: 'LINE1_SPEED' }), 0);
  assert.equal(n({ find: 'LINE1_SPEED', matchCase: false }), all);
  assert.equal(n({ find: 'LINE1_SPEED', matchCase: false, whole: true }), all);
  assert.equal(n({ find: '' }), 0);
  assert.equal(n({ find: 'line1_speed', replace: 'line1_speed' }), 0);
  // what looks like a pattern is text; what looks like a replacement pattern is text
  const { M } = lineProject();
  M.st.project.tags.push({ name: 'a.b', type: 'int' }, { name: 'aXb', type: 'int' });
  M.screen().children.push({ type: 'label', bind: { text: 'a.b' } }, { type: 'label', bind: { text: 'aXb' } });
  const plan = M.replacePlan({ what: 'tags', find: 'a.b', replace: '$&$1\\n', scope: 'screen' });
  assert.equal(plan.length, 1);
  assert.equal(plan[0].after, '$&$1\\n');
  assert.equal(M.replacePlan({ what: 'tags', find: '.*', replace: 'x' }).length, 0);
  assert.equal(M.replacePlan({ what: 'tags', find: '(', replace: 'x' }).length, 0);
});

test('M replace: the tags the new names need are made as copies', () => {
  const { M, p } = lineProject();
  const base = M.problems().length;
  let r = M.replaceApply({ what: 'tags', find: 'line1_', replace: 'line4_', scope: 'screen', createTags: true });
  assert.equal(r.created, 2);
  assert.equal(r.newProblems.length, 0, r.newProblems.map(x => x.text).join(' | '));
  assert.equal(M.problems().length, base);
  assert.deepEqual(plain(p.tags.map(t => t.name)), ['line1_speed', 'line4_speed', 'line1_run', 'line4_run', 'line2_speed', 'total']);
  assert.deepEqual(plain(p.tags[1]), { name: 'line4_speed', type: 'int', min: 0, max: 100 }, 'a copy: type and limits');
  assert.equal(M.st.screens[1].data.children[0].bind.text, 'line1_speed', 'the other screen is left alone');
  // to names of which one exists: only the missing one is made
  r = M.replaceApply({ what: 'tags', find: 'line4_', replace: 'line2_', scope: 'screen', createTags: true });
  assert.equal(r.created, 1);
  assert.ok(p.tags.some(t => t.name === 'line2_run' && t.type === 'bool'));
  assert.equal(p.tags.filter(t => t.name === 'line2_speed').length, 1);
  // without the option nothing is made, and the missing tags are named
  r = M.replaceApply({ what: 'tags', find: 'line2_', replace: 'line8_', scope: 'screen' });
  assert.equal(r.created, 0);
  assert.ok(r.newProblems.some(x => /line8_run/.test(x.text)));
  // the runtime's own tags are never made
  M.replaceApply({ what: 'tags', find: 'line8_run', replace: 'sys.user.level', whole: true, scope: 'screen', createTags: true });
  assert.ok(!p.tags.some(t => /^sys\./.test(t.name)));
});

test('M replace: names in the tag list change only when asked, and only where no other tag has the name', () => {
  const { M, p } = lineProject();
  const base = M.problems().length;
  const plan = M.replacePlan({ what: 'tags', find: 'line1_', replace: 'press_', scope: 'project', definitions: true });
  let r = M.replaceApply({ what: 'tags', find: 'line1_', replace: 'press_', scope: 'project', definitions: true });
  assert.equal(r.changed, plan.length);
  assert.equal(r.skipped, 0);
  assert.equal(M.problems().length, base, 'everything follows: no new problem');
  assert.deepEqual(plain(p.tags.map(t => t.name)), ['press_speed', 'press_run', 'line2_speed', 'total']);
  // onto a name that is taken: the definition stays, and that is counted
  r = M.replaceApply({ what: 'tags', find: 'press_speed', replace: 'line2_speed', whole: true, scope: 'project', definitions: true });
  assert.equal(r.skipped, 1);
  assert.deepEqual(plain(p.tags.map(t => t.name)), ['press_speed', 'press_run', 'line2_speed', 'total']);
  // not asked for, or not the whole project: the list is not touched
  assert.ok(!M.replacePlan({ what: 'tags', find: 'press_', replace: 'x_', scope: 'project' }).some(c => c.loc.view === 'tags'));
  assert.ok(!M.replacePlan({ what: 'tags', find: 'press_', replace: 'x_', scope: 'screens', definitions: true }).some(c => c.loc.view === 'tags'));
});

test('M replace: Lua code - a new name that is another old name, and names Lua cannot write', () => {
  const { M, p } = lineProject();
  p.tags.push({ name: 'x1', type: 'int' }, { name: 'x11', type: 'int' });
  M.screen().children = [{ type: 'button', on_click: { action: 'script', code: 'tag.x1 = tag.x11 + tag.x1' } }];
  let r = M.replaceApply({ what: 'tags', find: 'x1', replace: 'x11', scope: 'screen' });
  assert.equal(M.screen().children[0].on_click.code, 'tag.x11 = tag.x111 + tag.x11', 'each name once');
  assert.equal(r.changed, 2);
  M.undo();
  r = M.replaceApply({ what: 'tags', find: 'x1', replace: 'a-b', whole: true, scope: 'screen' });
  assert.equal(r.skipped, 1);
  assert.equal(M.screen().children[0].on_click.code, 'tag.x1 = tag.x11 + tag.x1', 'left as it was');
  // code as a list of lines
  M.st.project.scripts = [{ name: 's', trigger: 'interval', interval_ms: 1000, code: ['tag.x1 = 1', '-- tag.x1 in a comment', 'tag.x11 = tag.x1'] }];
  r = M.replaceApply({ what: 'tags', find: 'x1', replace: 'y', whole: true, scope: 'project' });
  assert.deepEqual(plain(M.st.project.scripts[0].code), ['tag.y = 1', '-- tag.y in a comment', 'tag.x11 = tag.y']);
});

test('M replace: texts - labels, options, alarm messages and the text table; "@id" is a name and stays', () => {
  const { M, p } = lineProject();
  let plan = M.replacePlan({ what: 'texts', find: 'Line 1', replace: 'Press', scope: 'project' });
  assert.deepEqual(plain(plan.map(c => c.after).sort()), ['Press', 'Press', 'Press again', 'Press is too fast', 'Press speed'].sort());
  assert.equal(M.replacePlan({ what: 'texts', find: 'line 1', replace: 'Press', scope: 'project', matchCase: false }).length, 7);
  assert.equal(M.replacePlan({ what: 'texts', find: 'Line 1', replace: 'Press', scope: 'project', whole: true }).length, 2);
  assert.equal(M.replacePlan({ what: 'texts', find: 'Line 1', replace: 'Press', scope: 'screen' }).length, 3);
  let r = M.replaceApply({ what: 'texts', find: 'Line 1', replace: 'Press <b>1</b>', scope: 'project' });
  assert.equal(r.changed, 5);
  assert.equal(M.screen().children[0].text, 'Press <b>1</b> speed');
  assert.deepEqual(plain(M.screen().children[2].options), ['Press <b>1</b>', 'Line 2', 'line 1 (slow)']);
  assert.equal(p.alarms.items[0].message, 'Press <b>1</b> is too fast');
  assert.equal(M.screen().children[0].bind.text.tag, 'line1_speed', 'tags are not texts');
  // several languages: the texts are in the table
  p.languages = ['en', 'ja'];
  p.texts = { start: { en: 'Start line', ja: 'ライン開始' }, line: { en: 'line', ja: 'ライン' } };
  M.screen().children.push({ type: 'label', text: '@line' }, { type: 'label', text: 'a line here' }, { type: 'label', text: '@@line' });
  plan = M.replacePlan({ what: 'texts', find: 'line', replace: 'row', scope: 'project' });
  assert.ok(!plan.some(c => c.before === '@line'), '"@line" names a text');
  assert.ok(plan.some(c => c.before === 'Start line' && c.loc.view === 'texts'));
  assert.ok(plan.some(c => c.before === 'line' && c.what === 'line / en'));
  assert.ok(plan.some(c => c.before === 'a line here'));
  assert.ok(plan.some(c => c.before === '@@line'), '"@@..." is a text that begins with @');
  r = M.replaceApply({ what: 'texts', find: 'ライン', replace: 'プレス', scope: 'project' });
  assert.equal(p.texts.start.ja, 'プレス開始');
  assert.equal(p.texts.line.ja, 'プレス');
  assert.equal(M.replacePlan({ what: 'texts', find: 'Start', replace: 'x', scope: 'screens' }).some(c => c.loc.view === 'texts'), false, 'the table belongs to the project');
});

test('M duplicateScreen: a copy after the original, with a name and a file of its own', () => {
  const { M } = lineProject();
  const before = JSON.stringify(M.st.screens[0].data.children);
  assert.equal(M.duplicateScreen(0), 1);
  assert.deepEqual(plain(M.screenNames()), ['line1', 'line1_copy', 'other']);
  assert.equal(M.st.cur, 1);
  assert.equal(M.st.screens[1].file, 'screens/line1_copy.json');
  assert.equal(JSON.stringify(M.st.screens[1].data.children), before);
  M.screen().children[0].text = 'changed in the copy';
  assert.equal(JSON.stringify(M.st.screens[0].data.children), before, 'a copy, not the same object');
  assert.equal(M.duplicateScreen(0), 1);
  assert.equal(M.st.screens[1].data.name, 'line1_copy2');
  assert.equal(M.duplicateScreen(0, 'other'), 1);
  assert.equal(M.st.screens[1].data.name, 'other2', 'a name that is taken gets a number');
  assert.equal(M.duplicateScreen(0, '../../x <y>'), 1);
  assert.ok(/^[A-Za-z0-9_-]+$/.test(M.st.screens[1].data.name), M.st.screens[1].data.name);
  assert.equal(M.st.screens[1].file, 'screens/' + M.st.screens[1].data.name + '.json');
  assert.equal(M.duplicateScreen(99), -1);
  assert.equal(new Set(M.screenNames()).size, M.st.screens.length);
  assert.equal(new Set(M.st.screens.map(s => s.file)).size, M.st.screens.length);
  M.undo();
  assert.equal(M.st.screens.length, 5);
  // the usual use: a copy for the next line, its tags replaced and made
  const { M: M2, p } = lineProject();
  M2.duplicateScreen(0, 'line5');
  const r = M2.replaceApply({ what: 'tags', find: 'line1_', replace: 'line5_', scope: 'screen', createTags: true });
  assert.equal(r.newProblems.length, 0);
  assert.equal(M2.st.screens[0].data.children[0].bind.text.tag, 'line1_speed');
  assert.equal(M2.st.screens[1].data.children[0].bind.text.tag, 'line5_speed');
  assert.ok(p.tags.some(t => t.name === 'line5_run'));
});

test('M fontSizes: above 48 px only with a font file in the project (the built-in font ends at 48)', () => {
  const { M, p } = lineProject();
  delete p.font;
  assert.equal(Math.max(...M.fontSizes()), 48);
  p.font = { file: 'assets/fonts/x.otf' };
  deq(plain(M.fontSizes().slice(-5)), [48, 64, 80, 96, 128]);
  p.font = { file: '' };
  assert.equal(Math.max(...M.fontSizes()), 48);
});

test('M resizeProject: a large font stays large where the project has a font file, ends at 48 where it has none', () => {
  for (const [font, want] of [[{ file: 'assets/fonts/x.otf' }, 96], [undefined, 48]]) {
    const { M, p } = lineProject();
    if (font) p.font = font; else delete p.font;
    M.st.screens[0].data.children[3].children[0].style = { font: 48 };
    assert.equal(M.resizeProject(1600, 960), true);
    assert.equal(M.st.screens[0].data.children[3].children[0].style.font, want);
  }
});

test('M resizeProject: positions, sizes, fonts and spacings for another display; percentages stay', () => {
  const { M, p, SCHEMA } = lineProject();
  assert.equal(M.resizeProject(800, 480), false, 'the same size: nothing to do');
  assert.equal(M.resizeProject(10, 10), false);
  assert.equal(M.resizeProject('x', 320), false);
  assert.equal(M.resizeProject(400, 240), true);
  assert.equal(p.display.width, 400);
  assert.equal(p.display.height, 240);
  const w = M.st.screens[0].data.children;
  assert.deepEqual([w[0].x, w[0].y], [5, 10]);
  assert.deepEqual([w[1].x, w[1].y, w[1].w, w[1].h], [5, 30, 60, 24]);
  assert.deepEqual([w[3].x, w[3].y, w[3].w, w[3].h], [100, 10, 150, 100]);
  assert.deepEqual(plain(w[3].style), { pad: 4, radius: 3, font: 12 });
  assert.equal(w[3].children[0].w, '50%');
  assert.equal(w[3].children[0].h, 'content');
  assert.ok(SCHEMA.fonts.includes(w[3].children[0].style.font), 'a font size there is');
  assert.deepEqual(plain(w[3].children[1].points), [[0, 0], [50, 25]]);
  assert.ok(!('w' in w[0]) && !('h' in w[0]), 'no size where there was none');
  M.undo();
  assert.equal(M.st.project.display.width, 800);
  assert.equal(M.st.screens[0].data.children[1].w, 120);
  // 800x480 -> 480x320: not the same ratio; a pad of 1 does not become 0
  M.screen().children.push({ type: 'panel', x: 100, y: 100, w: 100, h: 100, style: { pad: 1, pad_left: 10, pad_top: 10, font: 48, border_width: 2 } });
  M.resizeProject(480, 320);
  const q = M.st.screens[0].data.children.at(-1);
  assert.deepEqual([q.x, q.y, q.w, q.h], [60, 67, 60, 67]);
  assert.deepEqual(plain(q.style), { pad: 1, pad_left: 6, pad_top: 7, font: 28, border_width: 2 });
});

test('M replace: 100 screens with 5000 widgets - the plan and the replacement take a moment, not minutes', () => {
  const { M } = lineProject();
  for (let s = 0; s < 100; s++) {
    if (s) M.addScreen('s' + s);
    M.st.cur = M.st.screens.length - 1;
    M.screen().children = Array.from({ length: 50 }, (_, i) => ({ type: 'label', x: i, y: i, text: 'Line 1 value ' + i, bind: { text: { tag: i % 2 ? 'line1_speed' : 'total' }, visible: 'line1_run' } }));
  }
  let t0 = Date.now();
  const plan = M.replacePlan({ what: 'tags', find: 'line1_', replace: 'line9_', scope: 'project' });
  const tPlan = Date.now() - t0;
  assert.ok(plan.length >= 7500, String(plan.length));
  t0 = Date.now();
  const r = M.replaceApply({ what: 'tags', find: 'line1_', replace: 'line9_', scope: 'project', createTags: true });
  const tApply = Date.now() - t0;
  assert.equal(r.changed, plan.length);
  assert.equal(r.newProblems.length, 0);
  t0 = Date.now();
  const rt = M.replaceApply({ what: 'texts', find: 'Line 1', replace: 'Press', scope: 'project' });
  const tText = Date.now() - t0;
  assert.ok(rt.changed >= 5000);
  t0 = Date.now();
  M.resizeProject(480, 320);
  const tSize = Date.now() - t0;
  console.log('    5000 widgets on 101 screens: plan ' + tPlan + ' ms, replace tags ' + tApply + ' ms, replace texts ' + tText + ' ms, another size ' + tSize + ' ms');
  assert.ok(tPlan < 2000 && tApply < 10000 && tText < 10000 && tSize < 5000);
});

// ---------------------------------------------------------------- template screens (issue #71)

function templateProject() {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.st.project.tags = [{ name: 'clock', type: 'int' }];
  M.screen().name = 'frame';
  M.st.project.start_screen = 'frame';
  Object.assign(M.screen(), { style: { bg_color: '#102030' }, children: [
    { type: 'label', x: 8, y: 4, text: 'Plant - ${title} (${screen})' },
    { type: 'panel', x: 0, y: 400, w: 800, h: 80, children: [{ type: 'button', text: 'Home', on_click: { action: 'goto', screen: 'home' } }, { type: 'label', bind: { text: { tag: 'clock', format: '${unit} %d' } } }] }] });
  M.addScreen('home', 'frame');
  M.screen().template_args = { title: 'Overview', unit: 's' };
  M.screen().children = [{ type: 'label', x: 8, y: 60, text: 'body ${title}' }];
  return { M };
}

test('M templates: a new screen on a template; its chain, its placeholders, its texts filled', () => {
  const { M } = templateProject();
  const home = M.screen();
  assert.equal(home.name, 'home');
  assert.equal(home.template, 'frame');
  assert.ok(!('style' in home) && !('scrollable' in home), 'what the template says about the screen itself is not said again');
  assert.equal(M.problems().length, 0, M.problems().map(p => p.text).join(' | '));
  const chain = M.templateChain(home);
  assert.equal(chain.problem, '');
  assert.deepEqual(plain(chain.layers.map(l => l.name)), ['frame']);
  assert.deepEqual(plain(M.templatePlaceholders(home)), ['title', 'unit']);
  const filled = M.templateFill(chain.layers[0].children, home);
  assert.equal(filled[0].text, 'Plant - Overview (home)');
  assert.equal(filled[1].children[1].bind.text.format, 's %d');
  assert.equal(M.st.screens[0].data.children[0].text, 'Plant - ${title} (${screen})', 'the template itself is not changed');
  assert.equal(M.templateFill('${title}${nope}${', home), 'Overview${');
  assert.equal(M.templateFill('${constructor}${__proto__}${toString}', home), '', 'only what the screen gives');
  // a plain screen: no chain; an unknown template name in addScreen: a plain screen
  assert.deepEqual(plain(M.templateChain(M.st.screens[0].data)), { layers: [], problem: '' });
  assert.ok(M.addScreen('plain', 'no_such_screen'));
  assert.equal(M.screen().template, undefined);
  assert.ok('style' in M.screen());
  // a template on a template
  assert.ok(M.addScreen('deep', 'home'));
  assert.deepEqual(plain(M.templateChain(M.screen()).layers.map(l => l.name)), ['frame', 'home']);
  assert.deepEqual(plain(M.templatePlaceholders(M.screen())), ['title', 'unit']);
});

test('M templates: a widget drawn from the template chain names the screen it comes from and its path there', () => {
  const { M } = templateProject();
  assert.ok(M.addScreen('deep', 'home'));
  const deep = M.screen();
  // layer 0: frame, layer 1: home
  assert.deepEqual(plain(M.templateOrigin(deep, 0, [1, 0])), { template: 'frame', index: 0, path: [1, 0] });
  assert.deepEqual(plain(M.templateOrigin(deep, 1, [0])), { template: 'home', index: 1, path: [0] });
  assert.equal(M.templateOrigin(deep, 0, [5]), null, 'no such widget there');
  assert.equal(M.templateOrigin(deep, 2, [0]), null, 'no such layer');
  assert.equal(M.templateOrigin(M.st.screens[0].data, 0, [0]), null, 'a screen without a template');
});

test('M templates: renaming the template is followed; what is wrong is a problem', () => {
  const { M } = templateProject();
  M.renameScreen(0, 'layout');
  assert.equal(M.st.screens[1].data.template, 'layout');
  assert.equal(M.problems().length, 0);
  const home = M.st.screens[1].data;
  const has = (change, re) => {
    const keep = JSON.stringify(home);
    change();
    const t = M.problems().map(p => p.text);
    assert.ok(t.some(x => re.test(x)), String(re) + ' in: ' + t.join(' | '));
    for (const k of Object.keys(home)) delete home[k];
    Object.assign(home, JSON.parse(keep));
  };
  has(() => { home.template = 'nowhere'; }, /screen "home": unknown template "nowhere"/);
  has(() => { home.template = 'home'; }, /not its own template/);
  has(() => { home.template = 5; }, /the name of a screen/);
  has(() => { M.st.screens[0].data.template = 'home'; }, /form a ring/);
  M.st.screens[0].data.template = undefined; delete M.st.screens[0].data.template;
  has(() => { M.st.screens[0].data.popup = true; }, /is a popup/);
  delete M.st.screens[0].data.popup;
  has(() => { delete home.template_args.unit; }, /the template has \$\{unit\}/);
  has(() => { home.template_args.extra = 1; }, /"extra" is not used by the template/);
  has(() => { home.template_args.title = ['x']; }, /"title" is a text, a number or true \/ false/);
  has(() => { home.template_args = 'x'; }, /template_args is \{/);
  has(() => { delete home.template; }, /template_args without a template/);
  assert.equal(M.problems().length, 0, 'put back: ' + M.problems().map(p => p.text).join(' | '));
  // the template is removed: the screens that used it say so
  M.removeScreen(0);
  assert.ok(M.problems().some(p => /unknown template "layout"/.test(p.text)));
});

// ---------------------------------------------------------------- the library of parts (issue #71)

test('M.changeType: place, size, styles, events and the binds the new type acts on stay; the rest goes and is said', () => {
  const { M } = threeButtons();
  M.mutate(() => { Object.assign(M.get([0]), { name: 'go', checkable: true, style: { bg_color: '#f00' }, on_click: { action: 'goto', screen: 'x' }, bind: { checked: 'run', options: 'o' } }); });
  const x = M.get([0]).x, n = M.st.undo.length;
  const dropped = M.changeType([0], 'switch');
  const w = M.get([0]);
  assert.equal(w.type, 'switch');
  deq([w.x, w.name, w.style, w.on_click], [x, 'go', { bg_color: '#f00' }, { action: 'goto', screen: 'x' }]);
  deq(w.bind, { checked: 'run' });
  assert.ok(dropped.includes('checkable') && dropped.includes('bind.options') && w.checkable === undefined && w.text === undefined, JSON.stringify(dropped));
  assert.equal(M.st.undo.length, n + 1);
  M.undo(); assert.equal(M.get([0]).type, 'button');
  M.mutate(() => { M.get([3]).children = [{ type: 'label' }]; });
  assert.equal(M.changeType([3], 'label'), null);              // (widgets in it: only a panel holds them)
});

test('M library: the selection becomes a part that begins at 0,0; a part is pasted like a copy', () => {
  const { M } = lineProject();
  M.st.sel = [0]; M.st.more = [[1]];
  const part = M.libraryPartFromSelection('  Line head  ');
  assert.equal(part.name, 'Line head');
  assert.equal(part.widgets.length, 2);
  assert.deepEqual([part.widgets[0].x, part.widgets[0].y, part.widgets[1].x, part.widgets[1].y], [0, 0, 0, 40]);
  assert.equal(M.screen().children[0].x, 10, 'the screen is not touched');
  assert.equal(part.widgets[1].on_click[1].code, 'tag.total = tag.line1_speed + tag.line2_speed', 'actions and code come along');
  // a panel with its children is one widget of the part
  M.st.sel = [3]; M.st.more = [];
  const panel = M.libraryPartFromSelection('box');
  assert.equal(panel.widgets.length, 1);
  assert.equal(panel.widgets[0].children.length, 2);
  assert.deepEqual([panel.widgets[0].x, panel.widgets[0].y], [0, 0]);
  // nothing selected, no name
  M.st.sel = []; M.st.more = [];
  assert.equal(M.libraryPartFromSelection('x'), null);
  M.st.sel = [0];
  assert.equal(M.libraryPartFromSelection('   '), null);
  // used on another screen: added, selected, one undo step
  M.st.cur = 1; M.st.sel = [];
  const n = M.screen().children.length, undos = M.st.undo.length;
  assert.equal(M.pastePart(part), 2);
  assert.equal(M.screen().children.length, n + 2);
  assert.equal(M.st.undo.length, undos + 1);
  assert.equal(M.screen().children[n].text, 'Line 1 speed');
  M.screen().children[n].text = 'changed on the screen';
  assert.equal(part.widgets[0].text, 'Line 1 speed', 'the part is not what is on the screen');
  M.pastePart(part);
  assert.notDeepEqual([M.screen().children[n + 2].x, M.screen().children[n + 2].y], [M.screen().children[n].x, M.screen().children[n].y], 'not exactly on top of the first');
  assert.equal(M.pastePart(null), 0);
  assert.equal(M.pastePart({ name: 'x', widgets: [] }), 0);
});

test('problems: max not above min on a bar or a numeric display', () => {
  const { M } = load();
  M.newProject('T');
  M.mutate(() => { M.screen().children = [{ type: 'bar', min: 100, max: 0 }, { type: 'numeric_display', min: 0, max: -5 }, { type: 'slider', min: 0, max: 10 }, { type: 'bar', min: 5 }]; });
  deq(M.problems().map(p => p.text).filter(x => /max has to be above min/.test(x)), ['max has to be above min (100 .. 0)', 'max has to be above min (0 .. -5)']);
});

test('M library: export and import; a part with a name that is there is replaced; what is no library is refused', () => {
  const { M } = lineProject();
  M.st.sel = [0];
  const a = M.libraryPartFromSelection('a');
  M.st.sel = [1];
  const b = M.libraryPartFromSelection('b');
  const text = M.libraryExport([a, b]);
  assert.equal(JSON.parse(text).hml_library, 1);
  let r = M.libraryImport(text, []);
  assert.deepEqual(plain(r.parts), plain([a, b]));
  assert.deepEqual([r.added, r.replaced, r.errors.length], [2, 0, 0]);
  // into a library that has "b" and "c": "b" is replaced in its place, "a" comes last
  const c = { name: 'c', widgets: [{ type: 'label', text: 'c' }] }, oldB = { name: 'b', widgets: [{ type: 'led' }] };
  r = M.libraryImport(text, [oldB, c]);
  assert.deepEqual(plain(r.parts.map(p => p.name)), ['b', 'c', 'a']);
  assert.equal(r.parts[0].widgets[0].type, 'button');
  assert.deepEqual([r.added, r.replaced], [1, 1]);
  // a bare list of parts, a BOM in front
  assert.equal(M.libraryImport('\uFEFF' + JSON.stringify([c]), []).added, 1);
  for (const bad of ['', 'hello', '{', '{}', '5', 'null', '{"parts": 5}', '{"parts": {}}', 'alert(1)', '({parts: []})', '// a comment\n{"parts": []}x']) {
    const x = M.libraryImport(bad, [c]);
    assert.equal(x.added + x.replaced, 0, bad);
    assert.ok(x.errors.length >= 1 || bad === '[]', bad);
    assert.equal(x.parts.length, 1, 'what was there stays');
  }
  // parts that are none are left out one by one; the others come in
  r = M.libraryImport(JSON.stringify({ parts: [5, null, {}, { name: 'no widgets' }, { name: 'empty', widgets: [] }, { name: '', widgets: [{ type: 'label' }] }, { name: 'only junk', widgets: [5, 'x', {}] }, c] }), []);
  assert.equal(r.added, 1);
  assert.equal(r.errors.length, 7, r.errors.join(' | '));
  // the library has room for 200
  const many = Array.from({ length: 205 }, (_, i) => ({ name: 'p' + i, widgets: [{ type: 'label' }] }));
  r = M.libraryImport(JSON.stringify(many), []);
  assert.equal(r.parts.length, 200);
  assert.equal(r.errors.length, 5);
});

test('M library: from outside nothing but data gets in - no prototypes, no paths out of the project, no bottomless nesting', () => {
  const { M } = lineProject();
  // (written as text: this is what a file somebody sends looks like)
  const hostile = '{ "hml_library": 1, "parts": [ { "name": "<img src=x onerror=alert(1)>", "__proto__": { "polluted": true }, "widgets": [' +
    '{ "type": "image", "src": "../../secret.png", "__proto__": { "polluted": 1 }, "constructor": { "prototype": { "polluted": 2 } }, "text": "<script>alert(1)</script>" },' +
    '{ "type": "image", "src": "C:\\\\Windows\\\\win.ini" }, { "type": "image", "src": "/etc/passwd" }, { "type": "image", "src": "file:///c:/x.png" }, { "type": "image", "src": "\\\\\\\\server\\\\share\\\\a.png" },' +
    '{ "type": "image", "src": "assets/..\\\\..\\\\x.png" }, { "type": "image", "src": "assets/logo.png" },' +
    '{ "type": "panel", "children": [ { "type": "image", "src": "../up.png" }, { "type": "label", "text": "ok" }, "junk", null ] },' +
    '{ "type": "button", "on_click": { "action": "script", "code": "os.execute(\\"rm -rf /\\")" } } ] } ] }';
  const r = M.libraryImport(hostile, []);
  assert.equal(r.added, 1);
  const p = r.parts[0];
  assert.equal(p.name, '<img src=x onerror=alert(1)>', 'a name is text; it is shown as text (the UI test looks at that)');
  assert.equal({}.polluted, undefined);
  assert.equal(Object.prototype.polluted, undefined);
  assert.equal(p.polluted, undefined);
  assert.equal(p.widgets[0].polluted, undefined);
  assert.ok(!Object.prototype.hasOwnProperty.call(p.widgets[0], 'constructor'));
  assert.deepEqual(plain(p.widgets.slice(0, 7).map(w => w.src)), [null, null, null, null, null, null, 'assets/logo.png']);
  assert.equal(p.widgets[0].text, '<script>alert(1)</script>', 'a text stays a text');
  assert.deepEqual(plain(p.widgets[7].children), [{ type: 'image' }, { type: 'label', text: 'ok' }]);
  assert.ok(r.dropped.filter(d => /image/.test(d)).length === 7, r.dropped.join(' | '));
  // Lua code in a part is data like in any screen: it comes in as it is (and runs on the device like any script of the project)
  assert.equal(p.widgets[8].on_click.code, 'os.execute("rm -rf /")');
  // what cannot be in a JSON file cannot be in a part either
  const c = M.libraryClean({ name: 'x', widgets: [{ type: 'label', f: () => 1, n: NaN, inf: Infinity, u: undefined, big: 'x'.repeat(30000), sym: Symbol('s') }] });
  assert.deepEqual(Object.keys(c.part.widgets[0]).sort(), ['big', 'type']);
  assert.equal(c.part.widgets[0].big.length, 20000);
  // nested without end, more widgets than any screen has
  let deep = { type: 'panel' };
  const top = deep;
  for (let i = 0; i < 500; i++) { deep.children = [{ type: 'panel' }]; deep = deep.children[0]; }
  const d = M.libraryClean({ name: 'deep', widgets: [top] });
  let depth = 0;
  for (let w = d.part.widgets[0]; w; w = (w.children || [])[0]) depth++;
  assert.ok(depth <= 22, 'cut at ' + depth);
  let val = 1;
  for (let i = 0; i < 200; i++) val = { v: val };
  assert.ok(JSON.stringify(M.libraryClean({ name: 'v', widgets: [{ type: 'label', data: val }] }).part).length < 2000);
  const wide = M.libraryClean({ name: 'wide', widgets: Array.from({ length: 2500 }, () => ({ type: 'label' })) });
  assert.equal(wide.part, null);
  assert.match(wide.error, /more than 2000/);
  // a name: one line, 64 characters
  assert.equal(M.libraryClean({ name: 'a\nb\tc\u0000d', widgets: [{ type: 'label' }] }).part.name, 'a b c d');
  assert.equal(M.libraryClean({ name: 'n'.repeat(300), widgets: [{ type: 'label' }] }).part.name.length, 64);
  assert.equal(M.libraryClean({ name: 5, widgets: [{ type: 'label' }] }).part.name, '5');
  for (const bad of [null, 5, 'x', [], { widgets: [{ type: 'label' }] }]) assert.equal(M.libraryClean(bad).part, null);
});

test('M uploads: a URL we can send to and logs there are; a password in the project file is a problem', () => {
  const { M, p } = tagProject();
  p.data_log = { groups: [{ name: 'line1', tags: ['temp'] }] };
  p.alarms = { items: [{ name: 'a', tag: 'run' }] };
  p.operation_log = {};
  p.system_log = {};
  const base = M.problems().length;
  for (const ok of [[{ name: 'nightly', url: 'https://files.example.com/hml/', logs: ['data:line1', 'alarms', 'operation', 'system'] }],
                    [{ name: 'api', url: 'https://10.0.0.5:8443/api/upload', method: 'post', logs: ['alarms'], username: 'u', enabled: false }, { name: 'b-2', url: 'https://[::1]/x/', logs: ['system'] }]]) {
    p.uploads = ok;
    assert.equal(M.problems().length, base, JSON.stringify(ok) + ': ' + M.problems().map(x => x.text).join(' | '));
  }
  const good = { name: 'n', url: 'https://h/dir/', logs: ['alarms'] };
  const bad = [[5, /a list is needed/], [[5], /not an upload/], [[Object.assign({}, good, { name: 'a b' })], /the name: letters/], [[good, good], /used twice/],
               [[Object.assign({}, good, { url: 'files.example.com' })], /"url" is/], [[Object.assign({}, good, { url: 'https://user:pw@h/' })], /"url" is/],
               [[Object.assign({}, good, { url: 'https://h/a/../b/' })], /"url" is/], [[Object.assign({}, good, { url: 'https://h/x?token=1' })], /"url" is/],
               [[Object.assign({}, good, { url: 'sftp://h/' })], /"url" is/], [[Object.assign({}, good, { url: 'http://h/dir/' })], /http:\/\/ is not secured/],
               [[Object.assign({}, good, { url: 'ftp://h/dir/' })], /ftp:\/\/ is not secured/], [[Object.assign({}, good, { url: 'ftp://h/dir/', method: 'post' })], /no meaning for ftp/],
               [[Object.assign({}, good, { method: 'delete' })], /"method" is/], [[Object.assign({}, good, { logs: [] })], /"logs" names/], [[Object.assign({}, good, { logs: ['everything'] })], /is not data:/],
               [[Object.assign({}, good, { logs: ['data:nope'] })], /no group "nope"/], [[Object.assign({}, good, { password: 'secret' })], /password is in the project file/],
               [[Object.assign({}, good, { verify: false })], /certificate of the server is not checked/]];
  for (const [up, re] of bad) {
    p.uploads = up;
    assert.ok(M.problems().some(x => re.test(x.text)), JSON.stringify(up).slice(0, 80) + ' -> ' + M.problems().map(x => x.text).join(' | '));
  }
  delete p.alarms;
  p.uploads = [good];
  assert.ok(M.problems().some(x => /the project has no alarms/.test(x.text)));
  delete p.uploads;
});

test('M mail: a server and addresses that are addresses; a password in the project file is a problem', () => {
  const { M, p } = tagProject();
  const base = M.problems().length;
  for (const ok of [{ host: 'smtp.example.com', from: 'hmi@example.com', to: ['a@example.com'] }, { host: '[::1]', port: 2525, security: 'tls', from: 'a@b.c', to: 'x@y.z, q@y.z', username: 'u', verify: true, ca_file: 'ca.pem' },
                    { host: '10.0.0.5', security: 'starttls', from: 'a_b-c+tag@d.example', to: ['x@y.z'], alarms: { events: ['raised'] } }]) {
    p.mail = ok;
    assert.equal(M.problems().length, base, JSON.stringify(ok) + ': ' + M.problems().map(x => x.text).join(' | '));
  }
  const good = { host: 'h', from: 'a@b.c', to: ['x@y.z'] };
  const bad = [[5, /an object/], [{}, /no mail server/], [Object.assign({}, good, { host: 'h; rm -rf /' }), /not the name of a server/], [Object.assign({}, good, { security: 'ssl' }), /"security" is/],
               [Object.assign({}, good, { port: 0 }), /"port" is/], [Object.assign({}, good, { port: 70000 }), /"port" is/], [Object.assign({}, good, { from: 'Name <a@b.c>' }), /"from" is/],
               [Object.assign({}, good, { from: 'a@b.c\r\nBcc: x@evil.example' }), /"from" is/], [Object.assign({}, good, { to: [] }), /no recipient/], [Object.assign({}, good, { to: ['x@y.z', 'nope'] }), /"to" is/],
               [Object.assign({}, good, { to: 'a@b..c' }), /"to" is/], [Object.assign({}, good, { to: 5 }), /"to" is/], [Object.assign({}, good, { to: Array(25).fill('x@y.z') }), /"to" is/],
               [Object.assign({}, good, { password: 'secret' }), /password is in the project file/], [Object.assign({}, good, { security: 'none' }), /can be read on the network/],
               [Object.assign({}, good, { verify: false }), /certificate of the server is not checked/]];
  for (const [mail, re] of bad) {
    p.mail = mail;
    assert.ok(M.problems().some(x => re.test(x.text)), JSON.stringify(mail).slice(0, 80) + ' -> ' + M.problems().map(x => x.text).join(' | '));
  }
  delete p.mail;
});

test('M transfers: the tags follow a rename; a ring, a wrong trigger and a destination of the runtime are problems', () => {
  const { M, p } = tagProject();
  const base = M.problems().length;
  p.transfers = [
    { name: 'a', from: 'temp', to: 'run' },
    { name: 'b', from: 'run', to: 'count', trigger: 'cyclic', every_ms: 500, scale: 2, offset: -1, out_of_range: 'clamp', enabled: false, when: { tag: 'temp', gt: 10 } },
    { name: 'c', from: 'temp', to: 'count', when: 'run' },
  ];
  if (!p.tags.some(t => t.name === 'count')) p.tags.push({ name: 'count', type: 'int' });
  assert.equal(M.problems().length, base, M.problems().map(x => x.text).join(' | '));
  M.renameTag(p.tags.findIndex(t => t.name === 'temp'), 'temp_pv');
  assert.equal(p.transfers[0].from, 'temp_pv');
  assert.equal(p.transfers[1].when.tag, 'temp_pv');
  assert.equal(p.transfers[2].from, 'temp_pv');
  assert.equal(M.problems().length, base);
  M.renameTag(p.tags.findIndex(t => t.name === 'run'), 'running');
  assert.equal(p.transfers[0].to, 'running');
  assert.equal(p.transfers[2].when, 'running');
  assert.equal(M.problems().length, base);
  const has = (list, re) => { p.transfers = list; const t = M.problems().map(x => x.text); assert.ok(t.some(x => re.test(x)), String(re) + ' in: ' + t.join(' | ')); };
  has([{ name: 'a', from: 'temp_pv', to: 'running' }, { name: 'b', from: 'running', to: 'count' }, { name: 'c', from: 'count', to: 'temp_pv' }], /transfer "b": part of a ring/);
  has([{ name: 'a', from: 'temp_pv', to: 'temp_pv' }], /the same tag/);
  has([{ name: 'a', from: 'temp_pv', to: 'sys.user.level' }], /tag of the runtime/);
  has([{ name: 'a', from: 'temp_pv', to: 'gone' }], /unknown tag "gone" \(transfer\)/);
  has([{ name: 'a', from: 'temp_pv', to: 'count', when: { tag: 'nope', eq: 1 } }], /unknown tag "nope"/);
  has([{ name: 'a', from: 'temp_pv', to: 'count' }, { name: 'a', from: 'temp_pv', to: 'running' }], /the name is used twice/);
  has([{ from: 'temp_pv', to: 'count' }], /a transfer has no name/);
  has([{ name: 'a', to: 'count' }], /no tag to take the value from/);
  has([{ name: 'a', from: 'temp_pv' }], /no tag to write the value to/);
  has([{ name: 'a', from: 'temp_pv', to: 'count', trigger: 'often' }], /"trigger" is/);
  has([{ name: 'a', from: 'temp_pv', to: 'count', trigger: 'cyclic', every_ms: 5 }], /"every_ms" is 100/);
  has([{ name: 'a', from: 'temp_pv', to: 'count', every_ms: 500 }], /no meaning without/);
  has([{ name: 'a', from: 'temp_pv', to: 'count', scale: '2' }], /"scale" is a number/);
  has([{ name: 'a', from: 'temp_pv', to: 'count', out_of_range: 'wrap' }], /"out_of_range" is/);
  has([{ name: 'a', from: 'temp_pv', to: 'count', when: { tag: 'running', eq: 1, gt: 0 } }], /"when" is a tag/);
  has([{ name: 'a', from: 'temp_pv', to: 'count', when: { tag: 'running', like: 1 } }], /"when" is a tag/);
  has([5], /transfer #1 is not a transfer/);
  has({ name: 'a' }, /transfers: a list is needed/);
  delete p.transfers;
});

test('M sound: a wrong output, volume, line or sound is a problem; the sys.sound tags are offered', () => {
  const { M, p } = tagProject();
  const base = M.problems().length;
  assert.ok(!M.tagChoices().some(t => t.name === 'sys.sound.mute'));
  for (const ok of [{}, { output: 'gpio', gpio: 18, gpio_active_low: true }, { output: 'none', volume: 0 }, { touch: false, alarm: 'beep', alarm_every_s: 0 },
                    { touch: 'assets/tap.wav', alarm: 'assets\\sub\\a.WAV', volume: 100, device: 'plughw:1,0' }, { touch: '', alarm: true }]) {
    p.sound = ok;
    assert.equal(M.problems().length, base, JSON.stringify(ok) + ': ' + M.problems().map(x => x.text).join(' | '));
  }
  assert.ok(M.tagChoices().some(t => t.name === 'sys.sound.mute'));
  const bad = [[5, /an object/], [[], /an object/], [{ output: 'speaker' }, /output "speaker"/], [{ output: 'gpio' }, /needs the GPIO line/], [{ gpio: 1.5 }, /gpio 1.5: 0 \.\. 511 \(a whole number\)/], [{ gpio: -1 }, /gpio -1: 0 \.\. 511/],
               [{ volume: 101 }, /volume 101: 0 \.\. 100/], [{ volume: '80' }, /volume "80" is not a number/], [{ alarm_every_s: -1 }, /alarm_every_s -1: 0 or more/], [{ touch: 'ding' }, /touch "ding" is no built-in/],
               [{ alarm: '../a.wav' }, /alarm "..\/a.wav"/], [{ touch: '/etc/a.wav' }, /touch/], [{ touch: 'C:/a.wav' }, /touch/], [{ alarm: 'a.mp3' }, /alarm/], [{ touch: 5 }, /touch/]];
  for (const [snd, re] of bad) {
    p.sound = snd;
    assert.ok(M.problems().some(x => re.test(x.text)), JSON.stringify(snd) + ' -> ' + M.problems().map(x => x.text).join(' | '));
  }
  delete p.sound;
});

test('M schedules: the tag of an action follows a rename; what is no schedule is a problem', () => {
  const { M, p } = tagProject();
  const base = M.problems().length;
  p.schedules = [
    { name: 'start', at: '08:00', days: ['mon', 'fri'], do: { action: 'set', tag: 'temp', value: 1 } },
    { name: 'night', at: '2026-12-01 22:30', do: [{ action: 'toggle', tag: 'run' }, { action: 'inc', tag: 'temp', by: 2 }] },
    { name: 'daily', at: '23:59', days: 'weekdays', do: { action: 'back' } },
  ];
  assert.equal(M.problems().length, base);
  M.renameTag(0, 'temp_pv');
  assert.equal(p.schedules[0].do.tag, 'temp_pv');
  assert.equal(p.schedules[1].do[1].tag, 'temp_pv');
  assert.equal(p.schedules[1].do[0].tag, 'run');
  assert.equal(M.problems().length, base);
  p.schedules = [
    { at: '08:00', do: { action: 'back' } },
    { name: 'a', at: '8:00', do: { action: 'back' } },
    { name: 'a', at: '24:00', do: { action: 'back' } },
    { name: 'b', at: '2026-13-01 08:00', do: { action: 'back' } },
    { name: 'c', at: '08:00', days: ['mon', 'someday'], do: { action: 'back' } },
    { name: 'd', at: '08:00', days: [], do: { action: 'back' } },
    { name: 'e', at: '08:00' },
    { name: 'f', at: '08:00', do: { action: 'launch' } },
    { name: 'g', at: '08:00', do: 'reboot' },
    { name: 'h', at: '08:00', do: { action: 'set', tag: 'gone', value: 1 } },
    { name: 'i', at: '08:00', do: [{ action: 'goto', screen: 'nowhere' }, { action: 'script', name: 'nothing' }] },
    5,
  ];
  const t = M.problems().map(x => x.text);
  const has = re => assert.ok(t.some(x => re.test(x)), String(re) + ' in: ' + t.join(' | '));
  has(/a schedule has no name/);
  has(/schedule "a": "at" is HH:MM/);
  has(/schedule "a" is defined twice/);
  has(/schedule "b": "at" is/);
  has(/schedule "c": "someday" is not a day/);
  has(/schedule "d": no day is named/);
  has(/schedule "e": "do" is an action/);
  has(/schedule "f": "do" is an action/);
  has(/schedule "g": "do" is an action/);
  has(/unknown tag "gone" \(schedule\)/);
  has(/schedule "i": unknown screen "nowhere"/);
  has(/schedule "i": unknown script "nothing"/);
  has(/schedule #12 is not a schedule/);
});

test('M table cells: a cell as a line of text and back', () => {
  const { M } = load();
  const pairs = [
    ['Loader', 'Loader'], ['', ''], [5, '5'], [2.5, '2.5'], [-1, '-1'],
    [{ tag: 'count' }, '{count}'],
    [{ tag: 'temp', format: '%.1f C' }, '{temp|%.1f C}'],
    [{ tag: 'state', map: { 0: 'Stop', 1: 'Run', default: '?' } }, '{state|0=Stop,1=Run,*=?}'],
    [{ tag: 'state', format: '%d', map: { 1: 'on' } }, '{state|%d|1=on}'],
    [{ tag: 'pct', format: '%d %%' }, '{pct|%d %%}'],
    ['{literal}', '\\{literal}'], ['\\{x', '\\\\{x'],
    ['a {b} c', 'a {b} c'], ['50%', '50%'], ['a=b', 'a=b'], ['@title', '@title'],
  ];
  for (const [cell, text] of pairs) {
    assert.equal(M.cellToText(cell), text, 'to text: ' + JSON.stringify(cell));
    deq(M.textToCell(text), cell, 'back: ' + text);
    assert.equal(M.cellEditable(cell), true, JSON.stringify(cell));
  }
  assert.equal(M.cellToText(null), '');
  assert.equal(M.cellToText(undefined), '');
  assert.equal(M.cellToText(true), 'true');
  deq(M.textToCell(' {count} '), { tag: 'count' });                  // spaces around a tag do not matter
  deq(M.textToCell('{ count |%d}'), { tag: 'count', format: '%d' });
  deq(M.textToCell('{count'), '{count');                             // not closed: a text
  deq(M.textToCell('{a}{b}'), '{a}{b}');
  deq(M.textToCell('007'), '007');                                   // not a number as the runtime would print it
  deq(M.textToCell('1e3'), '1e3');
  deq(M.textToCell(' 5 '), 5);                                       // (spaces around a number do not matter)
  // what the grid cannot write as a text is left alone
  assert.equal(M.cellEditable('5'), true);                           // ("5" and 5 show the same)
  assert.equal(M.cellEditable(null), true);
  assert.equal(M.cellEditable({ tag: 't', map: { 0: 'a,b' } }), false);
  assert.equal(M.cellEditable({ tag: 't', map: { 0: 'a|b' } }), false);
  assert.equal(M.cellEditable({ tag: 't', format: 'x=%d' }), false);
  assert.equal(M.cellEditable({ tag: 't', colour: 'red' }), false);
  assert.equal(M.cellEditable({ text: 'x' }), false);
  assert.equal(M.cellEditable(['a']), false);
  assert.equal(M.cellEditable({ tag: 'a|b' }), false);
  assert.equal(M.cellEditable({ tag: 't', map: { '': 'x' } }), false);
});

test('SCHEMA.logColumns: the columns a log view shows', () => {
  const { SCHEMA } = load();
  deq(SCHEMA.logColumns({}), ['time', 'level', 'source', 'message']);
  deq(SCHEMA.logColumns({ source: 'operation' }), ['time', 'user', 'kind', 'target', 'old', 'new']);
  deq(SCHEMA.logColumns({ source: 'system', columns: ['time', 'message'] }), ['time', 'message']);
  deq(SCHEMA.logColumns({ columns: 'time, count' }), ['time', 'count']);
  deq(SCHEMA.logColumns({ source: 'data', group: 'none' }), ['time']);
});

test('M renameTag: the cells of a table and the filter tag of a log view follow; unknown ones are problems', () => {
  const { M } = tagProject();
  const s = M.screen().children;
  s.push({ type: 'table', rows: [['Temp', { tag: 'temp', format: '%.1f' }], [{ tag: 'run', map: { 1: 'on' } }, 5, null, 'x']] });
  s.push({ type: 'log_view', source: 'operation', filter_tag: 'temp' });
  const before = M.problems().length;
  M.renameTag(0, 'temp_pv');
  const t = M.screen().children[M.screen().children.length - 2], lv = M.screen().children[M.screen().children.length - 1];
  assert.equal(t.rows[0][1].tag, 'temp_pv');
  assert.equal(t.rows[1][0].tag, 'run');
  assert.equal(lv.filter_tag, 'temp_pv');
  assert.equal(M.problems().length, before);
  t.rows[0][1].tag = 'gone'; lv.filter_tag = 'lost';
  const texts = M.problems().map(x => x.text);
  assert.ok(texts.some(x => /unknown tag "gone" \(table\)/.test(x)), texts.join('; '));
  assert.ok(texts.some(x => /unknown tag "lost" \(filter\)/.test(x)), texts.join('; '));
});

test('problems: a colour the device cannot draw (navy, #12) is named; a shape fill "none" is fine', () => {
  const { M } = load();
  M.newProject('T');
  M.mutate(() => { M.screen().children = [{ type: 'button', style: { bg_color: 'navy', pressed: { text_color: '#12' } } }, { type: 'shape', fill: 'none', stroke: 'red' }, { type: 'label', style: { text_color: '#ABC' } }]; });
  const t = M.problems().map(p => p.text).filter(x => /is not a colour/.test(x));
  deq(t, ['style.bg_color: "navy" is not a colour ("#rrggbb", "#rgb" or a palette name)', 'style.pressed.text_color: "#12" is not a colour ("#rrggbb", "#rgb" or a palette name)']);
});

test('M moveWidgets: reorder, into a panel and out again; never into itself', () => {
  const { M } = tagProject();
  const types = () => M.screen().children.map(w => w.type);
  assert.equal(M.moveWidgets([[0]], [], 3), true);                       // before the panel
  deq(types(), ['button', 'chart', 'label', 'panel']);
  deq(M.selection(), [[2]]);
  assert.equal(M.moveWidgets([[0], [1]], [3]), true);                    // two widgets into the panel, at the end
  deq(types(), ['label', 'panel']);
  deq(M.get([1]).children.map(w => w.type), ['label', 'label', 'button', 'chart']);
  deq(M.selection(), [[1, 2], [1, 3]]);
  assert.equal(M.moveWidgets([[1, 3]], [], 0), true);                    // out again, to the front of the list
  deq(types(), ['chart', 'label', 'panel']);
  assert.equal(M.moveWidgets([[2]], [2]), false);                        // a panel into itself
  assert.equal(M.moveWidgets([[0]], [1]), false);                        // into something that is not a panel
  M.st.sel = [0]; M.st.more = [];
  M.orderSelection('front');
  deq(types(), ['label', 'panel', 'chart']);
  M.orderSelection('back');
  deq(types(), ['chart', 'label', 'panel']);
});

test('M importTags / exportTags, pasteStyle, designer marks', () => {
  const { M } = tagProject();
  assert.equal(M.exportTags(), 'name,type,init,min,max\ntemp,float,,,\nrun,bool,,,\nspare,int,,,\n');
  let r = M.importTags('name\ttype\tinit\tmin\tmax\nlevel\tfloat\t1.5\t0\t10\ntemp,int\n"text",string,"a ""b"""\nflag\n');
  deq([r.added, r.updated, r.errors], [3, 1, []]);
  const tags = M.st.project.tags;
  deq(tags.find(t => t.name === 'level'), { name: 'level', type: 'float', init: 1.5, min: 0, max: 10 });
  deq([tags[0], tags.find(t => t.name === 'text').init, tags.find(t => t.name === 'flag').type], [{ name: 'temp', type: 'int' }, 'a "b"', 'int']);
  const n = tags.length, undo = M.st.undo.length;
  r = M.importTags('ok,int\n1bad,int\nx,word\ny,int,abc');
  assert.equal(r.errors.length, 3);
  deq([M.st.project.tags.length, M.st.undo.length], [n, undo]);            // nothing changed
  M.undo();
  assert.equal(M.st.project.tags.length, 3);

  const s = M.screen().children;
  s[0].style = { bg_color: '#111' }; s[0].style_pressed = { bg_color: '#222' }; s[1].style = { radius: 9 }; s[1].style_checked = { opa: 1 };
  const clip = M.styleOf(s[0]);
  M.st.sel = [1]; M.st.more = [[2]];
  M.pasteStyle(clip);
  for (const i of [1, 2]) deq(M.styleOf(M.screen().children[i]), { style: { bg_color: '#111' }, style_pressed: { bg_color: '#222' } });
  assert.equal(M.screen().children[1].bind, 'run');                        // nothing but the style

  M.setFlag('locked', true);
  deq([M.flag(M.get([1]), 'locked'), M.flag(M.get([2]), 'locked'), M.flag(M.get([0]), 'locked'), M.anyFlag('locked')], [true, true, false, true]);
  M.setFlag('hidden', true); M.setFlag('locked', false);
  deq(M.get([1]).designer, { hidden: true });
  M.clearFlag();
  deq([M.get([1]).designer, M.anyFlag('hidden')], [undefined, false]);
});

test('M recipes: books, values as the tag type, problems, renames, CSV both ways', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.st.project.tags = [{ name: 'sp', type: 'int', min: 0, max: 100 }, { name: 'on', type: 'bool' }, { name: 'txt', type: 'string' }];
  const name = M.addRecipeBook();
  assert.equal(name, 'book1');
  const b = M.recipeBooks()[0];
  deq(b.items, ['sp', 'on', 'txt']);
  M.addRecipe(0); M.addRecipe(0);
  deq(b.recipes.map(r => r.name), ['Recipe 1', 'Recipe 2']);
  M.setRecipeValue(0, 0, 'sp', '42'); M.setRecipeValue(0, 0, 'on', 'true'); M.setRecipeValue(0, 0, 'txt', '=x');
  deq(b.recipes[0].values, { sp: 42, on: true, txt: '=x' });
  M.setRecipeValue(0, 0, 'txt', '');
  deq(b.recipes[0].values, { sp: 42, on: true });
  assert.equal(M.problems().length, 0);

  M.setRecipeValue(0, 1, 'sp', '500');
  M.setRecipeValue(0, 1, 'on', 'x');
  M.st.project.recipes.level = 2;
  M.screen().children = [{ type: 'recipe_table', book: 'nope' }];
  const texts = M.problems().map(p => p.text);
  assert.ok(texts.includes('recipe "Recipe 2": sp = 500 is outside 0..100'), texts.join(' | '));
  assert.ok(texts.includes('recipes: a level is set, but user management is off (Users tab)'));
  assert.ok(texts.includes('recipe table: no recipe book "nope"'));
  M.st.project.recipes.level = 0;
  M.setRecipeValue(0, 1, 'sp', '50');

  // renaming the book: the tables follow; renaming a tag: items and values follow
  M.screen().children = [{ type: 'recipe_table', book: 'book1' }];
  assert.equal(M.renameRecipeBook(0, 'a/b'), false);
  assert.equal(M.renameRecipeBook(0, 'process'), true);
  assert.equal(M.screen().children[0].book, 'process');
  M.renameTag(0, 'speed');
  deq(b.items, ['speed', 'on', 'txt']);
  deq(b.recipes[0].values, { speed: 42, on: true });

  // CSV: formulas are escaped, numbers are not; the same text comes back
  M.setRecipeValue(0, 0, 'txt', '=HYPERLINK("x")');
  const csv = M.recipesCsv(0);
  assert.equal(csv.split('\n')[0], 'name,speed,on,txt');
  assert.ok(csv.includes(`Recipe 1,42,true,"'=HYPERLINK(""x"")"`), csv);
  let r = M.importRecipesCsv(0, csv);
  deq([r.count, r.errors], [2, []]);
  assert.equal(b.recipes[0].values.txt, '=HYPERLINK("x")');
  r = M.importRecipesCsv(0, 'name,secret\nA,1\n');
  assert.ok(r.errors.length && r.count === 0);
  r = M.importRecipesCsv(0, 'name\tspeed\nA\t1\nA\t2\n');
  assert.ok(r.errors.some(e => /twice/.test(e)));
  r = M.importRecipesCsv(0, 'name,speed\nA,fast\n');
  assert.ok(r.errors.some(e => /not a number/.test(e)));
  assert.equal(b.recipes.length, 2);                                       // nothing replaced by the bad ones
});

test('U.slmpAddress agrees with the runtime parser; M.problems names wrong SLMP addresses', () => {
  const { U, M } = load();
  const ok = s => !!U.slmpAddress(s);
  for (const s of ['D100', 'x1f', 'W 1A', 'SM400', 'SD0', 'SB0', 'DX10', 'ZR0FFFF', 'S5', 'TN3', 'D10.F', 'M0010', 'D16777215']) assert.ok(ok(s), s);
  for (const s of ['', 'Q10', 'D1A', 'D16777216', 'M10.1', 'D10.G', 'D10.10', 'D', 'D-1', 'D'.repeat(100), null, undefined]) assert.ok(!ok(s), String(s));
  deq(U.slmpAddress('d10.3'), { dev: 'D', number: 10, bit: 3 });
  deq(U.slmpAddress('X1F'), { dev: 'X', number: 31, bit: -1 });
  M.newProject('T', 800, 480);
  M.st.project.tags = [{ name: 'a', type: 'int' }, { name: 'c', type: 'int' }];
  M.st.project.drivers = [{ type: 'slmp', write_ranges: [], name: 'plc', map: [{ tag: 'a', addr: 'D100' }, { tag: 'c', addr: 'D1A' }, { tag: 'b', addr: 'M0' }] }];
  const texts = M.problems().map(p => p.text);
  deq(texts.sort(), ['plc: "D1A" is not a device address', 'plc: no host is set', 'unknown tag "b" (map)'].sort());
});

test('U.finsAddress agrees with the runtime parser; M.problems names wrong FINS addresses', () => {
  const { U, M } = load();
  const ok = s => !!U.finsAddress(s);
  for (const s of ['D100', 'dm 100', 'CIO10', '10', '10.5', 'W5', 'H7', 'A440', 'W5.15', 'E0_100', 'EC_0', 'ED_0', 'E18_0', 'E1_5.03', 'EM2_7', 'T3', 'C4', 'D65535']) assert.ok(ok(s), s);
  for (const s of ['', 'Q10', 'D1A', 'D65536', 'T32768', 'D10.16', 'D10.', 'T1.00', 'E19_0', 'E_0', 'D', 'D-1', '1'.repeat(40), null, undefined]) assert.ok(!ok(s), String(s));
  deq(U.finsAddress('d10.03'), { area: 'D', number: 10, bit: 3 });
  deq(U.finsAddress('10.15'), { area: 'CIO', number: 10, bit: 15 });
  deq(U.finsAddress('e1_050'), { area: 'E1', number: 50, bit: -1 });
  M.newProject('T', 800, 480);
  M.st.project.tags = [{ name: 'a', type: 'int' }, { name: 'c', type: 'int' }];
  M.st.project.drivers = [{ type: 'fins', write_ranges: [], name: 'plc', map: [{ tag: 'a', addr: 'D100' }, { tag: 'c', addr: 'Q5' }, { tag: 'b', addr: 'W0.00' }] }];
  const texts = M.problems().map(p => p.text);
  deq(texts.sort(), ['plc: "Q5" is not a device address', 'plc: no host is set', 'unknown tag "b" (map)'].sort());
});

test('U.s7Address agrees with the runtime parser; M.problems names wrong S7 addresses; the driver is offered', () => {
  const { U, M, SCHEMA: S } = load();
  const ok = s => !!U.s7Address(s);
  // (the same lists as tests/test_driver_s7.cpp)
  for (const s of ['DB1.DBX0.0', 'db12.dbx300.7', 'DB1.DBB2', 'DB1.DBW4', 'DB1.DBD6', 'DB65535.DBW0', ' %DB1.DBX0.0 ', 'M0.0', '%M10.3', 'MX10.3', 'MB1', 'MW2', 'MD4',
    'I0.0', 'IB0', 'IW0', 'ID0', 'Q0.1', 'QB0', 'QW2', 'QD4', 'E0.7', 'EW2', 'A1.1', 'AB0', 'AD4', 'MW65534', 'MB65535']) assert.ok(ok(s), s);
  for (const s of ['', '%', 'D100', 'T5', 'DB1', 'DB1.DBQ0', 'DB1.W4', 'DB1.DB4', 'DB0.DBW0', 'DB65536.DBW0', 'DBX.DBW0', 'DB1.DBX0', 'M0', 'M0.8', 'M0.', 'M0.10',
    'MW2.1', 'MW', 'M', 'MW1A', 'MW-1', 'MW65535', 'MD65533', 'MB65536', 'MB999999', '%%M0.0', 'M'.repeat(5000), null, undefined]) assert.ok(!ok(s), String(s));
  deq(U.s7Address('db1.dbx0.3'), { area: 'DB', db: 1, number: 0, bit: 3, size: 1 });
  deq(U.s7Address('%DB7.DBD12'), { area: 'DB', db: 7, number: 12, bit: -1, size: 4 });
  deq(U.s7Address('e0.7'), { area: 'I', db: 0, number: 0, bit: 7, size: 1 });
  deq(U.s7Address('AW6'), { area: 'Q', db: 0, number: 6, bit: -1, size: 2 });
  M.newProject('T', 800, 480);
  M.st.project.tags = [{ name: 'a', type: 'int' }, { name: 'c', type: 'int' }];
  M.st.project.drivers = [{ type: 's7', write_ranges: [], name: 'plc', map: [{ tag: 'a', addr: 'DB1.DBW4' }, { tag: 'c', addr: 'D100' }, { tag: 'b', addr: 'M0.0' }] }];
  const texts = M.problems().map(p => p.text);
  deq(texts.sort(), ['plc: "D100" is not a device address', 'plc: no host is set', 'unknown tag "b" (map)'].sort());
  // the form of the driver: its own keys, the same names as the other PLC drivers, and a default to start from
  const keys = S.drivers.s7.fields.map(f => f.k);
  for (const k of ['host', 'port', 'rack', 'slot', 'poll_ms', 'timeout_ms', 'status_tag', 'write_ranges', 'allow_system_write']) assert.ok(keys.includes(k), k);
  assert.ok(/PUT\/GET/.test(S.drivers.s7.fields.find(f => f.k === 'host').hint));
  deq(S.drivers.s7.table.columns.map(c => c.k), ['tag', 'addr', 'dtype', 'length', 'scale', 'offset', 'access']);
  deq([S.driverDefaults.s7.type, S.driverDefaults.s7.port, S.driverDefaults.s7.rack, S.driverDefaults.s7.slot], ['s7', 102, 0, 1]);
});

test('U.enipAddress agrees with the runtime parser; M.problems names wrong tag names; the driver is offered', () => {
  const { U, M, SCHEMA: S } = load();
  const ok = s => !!U.enipAddress(s);
  // (the same lists as tests/test_driver_enip.cpp)
  for (const s of ['Tank_Level', ' Program:Main.Count ', 'Line.Speed', 'Values[3]', 'Grid[1,2]', 'Cube[1,2,3]', 'Flags.5', 'Big.63', 'Lines[2].Motor.Speed',
    'Local:1:I.Data[0].3', '_hidden', 'Values[4294967295]', 'A'.repeat(128), 'D100', 'DB1.DBW4', 'Grid[ 01 , 2 ]']) assert.ok(ok(s), s);
  for (const s of ['', ' ', '1abc', 'Tank Level!', '.Speed', 'Line.', 'Line..Speed', 'Values[', 'Values[]', 'Values[3', 'Values[a]', 'Values[-1]', 'Values[4294967296]',
    'Values[1,2,3,4]', 'Flags.64', 'Flags.100', 'Flags.5.Speed', 'Flags.5[1]', '5', 'Program::Main.X', 'Program:.X', ':Main', 'Main:', 'Line.Program:Main', 'A$B',
    '%MW10', 'Values]3[', 'A'.repeat(129), 'A'.repeat(5000), null, undefined]) assert.ok(!ok(s), String(s));
  deq(U.enipAddress('Program:Main.Count'), { segments: [{ name: 'Program:Main', index: [] }, { name: 'Count', index: [] }], bit: -1 });
  deq(U.enipAddress('Grid[1,2].X.7'), { segments: [{ name: 'Grid', index: [1, 2] }, { name: 'X', index: [] }], bit: 7 });
  M.newProject('T', 800, 480);
  M.st.project.tags = [{ name: 'a', type: 'int' }, { name: 'c', type: 'int' }];
  M.st.project.drivers = [{ type: 'enip', write_ranges: [], name: 'plc', map: [{ tag: 'a', addr: 'Tank_Level' }, { tag: 'c', addr: 'Values[3' }, { tag: 'b', addr: 'Line.Speed' }] }];
  const texts = M.problems().map(p => p.text);
  deq(texts.sort(), ['plc: "Values[3" is not a tag name', 'plc: no host is set', 'unknown tag "b" (map)'].sort());
  // the form of the driver: its own keys, the same names as the other PLC drivers, and a default to start from
  const keys = S.drivers.enip.fields.map(f => f.k);
  for (const k of ['host', 'port', 'path', 'poll_ms', 'timeout_ms', 'status_tag', 'write_ranges']) assert.ok(keys.includes(k), k);
  assert.ok(/External Access/.test(S.drivers.enip.fields.find(f => f.k === 'host').hint));
  assert.ok(/none/.test(S.drivers.enip.fields.find(f => f.k === 'path').hint));
  deq(S.drivers.enip.table.columns.map(c => c.k), ['tag', 'addr', 'dtype', 'scale', 'offset', 'access']);
  deq([S.driverDefaults.enip.type, S.driverDefaults.enip.port, S.driverDefaults.enip.path], ['enip', 44818, '1,0']);
});

test('M trend widgets: a renamed text id is followed in the names of the lines and of the limits', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.st.project.texts = { hi: { en: 'High' } };
  M.screen().children = [{ type: 'trend', group: 'g', tags: ['a', { tag: 'b', label: '@hi' }], limits: [{ value: 8, label: '@hi' }, { value: 2 }] }];
  assert.equal(M.renameText('hi', 'upper'), true);
  deq(M.screen().children[0].tags, ['a', { tag: 'b', label: '@upper' }]);
  deq(M.screen().children[0].limits, [{ value: 8, label: '@upper' }, { value: 2 }]);
});

test('M trend widgets: group and tags are checked, tag renames follow', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.st.project.tags = [{ name: 'temp', type: 'float' }, { name: 'p', type: 'float' }];
  M.st.project.data_log = { groups: [{ name: 'g', trigger: 'interval', tags: ['temp', 'p'] }] };
  M.screen().children = [{ type: 'trend', group: 'g', tags: ['temp', { tag: 'p', color: '#f00' }] }, { type: 'trend', group: 'nope' }, { type: 'trend', group: 'g', tags: ['ghost'] }];
  const texts = M.problems().map(p => p.text).sort();
  deq(texts, ['trend: data log group "g" does not record "ghost"', 'trend: no data log group "nope"', 'unknown tag "ghost" (trend)'].sort());
  M.renameTag(0, 'temperature');
  deq(M.screen().children[0].tags, ['temperature', { tag: 'p', color: '#f00' }]);
  M.renameTag(1, 'pressure');
  assert.equal(M.screen().children[0].tags[1].tag, 'pressure');
  deq(M.st.project.data_log.groups[0].tags, ['temperature', 'pressure']);
});

test('M findings: "retain" of a tag - not on a tag of a device (a map row, an MQTT subscribe), true or false (as --check; #794)', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.st.project.tags = [{ name: 'pv', retain: true }, { name: 'msg', retain: true }, { name: 'sp', retain: true }, { name: 'n', retain: 'yes' }, { name: 'off', retain: false }];
  M.st.project.drivers = [{ type: 'modbus_tcp', host: '10.0.0.2', map: [{ tag: 'pv', area: 'holding', addr: 1 }, { tag: 'off', area: 'holding', addr: 2 }] },
    { type: 'mqtt', host: '10.0.0.3', subscribe: [{ tag: 'msg', topic: 'a/b' }] }];
  const probs = M.problems().filter(p => /"retain"/.test(p.text));
  deq(probs.map(p => [p.index, p.text]), [[0, 'tag "pv": "retain" on a tag of a device: the device keeps its value, the HMI does not'],
    [1, 'tag "msg": "retain" on a tag of a device: the device keeps its value, the HMI does not'], [3, 'tag "n": "retain" is true or false']]);
  const ctx = vm.createContext({ console, navigator: { language: 'ja-JP' } });
  for (const f of ['i18n.js', 'i18n_ja.js']) vm.runInContext(fs.readFileSync(path.join(JS_DIR, f), 'utf8'), ctx, { filename: f });
  const I18N = vm.runInContext('I18N', ctx);
  I18N.init();
  for (const p of probs) assert.notEqual(I18N.t(p.text), p.text, p.text);
});

test('M findings: "from" of a tag - no tag, itself, a ring, not a list; a script\'s result without it is advised (as --check; #718)', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.st.project.tags = [{ name: 'flow' }, { name: 'mode', type: 'bool' }, { name: 'total' }, { name: 'rate' }, { name: 'ok', from: ['flow'] },
    { name: 'bad', from: ['ghost', 'bad'] }, { name: 'r1', from: ['r2'] }, { name: 'r2', from: ['r1'] }, { name: 'one', from: 'flow' }];
  M.st.project.scripts = [{ name: 'sum', trigger: 'interval', code: 'tag.total = tag.flow * 60\ntag.ok = tag.flow\nif tag["mode"] then tag.rate = 1 end' },
    { name: 'own', code: 'tag.rate = tag.rate + 1' }];
  M.st.project.drivers = [{ type: 'modbus_tcp', host: '10.0.0.2', map: [{ tag: 'flow', area: 'holding', addr: 1 }, { tag: 'mode', area: 'coil', addr: 1 }] }];
  const probs = M.problems().filter(p => /"from"/.test(p.text)).map(p => p.text);
  deq(probs, ['tag "bad": "from": no tag "ghost"', 'tag "bad": "from" names the tag itself', 'tag "one": "from" is a list of tags: ["flow"]', 'tag "r1": "from" goes round: r1 <- r2 <- r1']);
  const adv = M.advice().filter(p => /"from"/.test(p.text));
  deq(adv.map(p => [p.index, p.text.slice(0, 95)]), [[3, 'tag "rate": the script "sum" writes it and reads flow, mode of a device: if its value is made f'],
    [2, 'tag "total": the script "sum" writes it and reads flow, mode of a device: if its value is made ']]);
  assert.ok(adv[1].text.includes('add "from": ["flow", "mode"]'));
  const ctx = vm.createContext({ console, navigator: { language: 'ja-JP' } });
  for (const f of ['i18n.js', 'i18n_ja.js']) vm.runInContext(fs.readFileSync(path.join(JS_DIR, f), 'utf8'), ctx, { filename: f });
  const I18N = vm.runInContext('I18N', ctx);
  I18N.init();
  for (const t of probs.concat(adv.map(p => p.text))) assert.notEqual(I18N.t(t), t, t);
});

test('M findings: an alarm value written as a text for a number tag ("true" is fine); enabled / ack not true or false (as --check; #720)', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.st.project.tags = [{ name: 'run', type: 'bool' }, { name: 'temp' }, { name: 'name', type: 'string' }];
  M.st.project.alarms = { items: [
    { name: 't1', tag: 'run', condition: 'eq', value: 'true' }, { name: 't2', tag: 'temp', condition: 'gt', value: 'x80' },
    { name: 't4', tag: 'temp', condition: 'gt', value: '80x' }, { name: 'ok1', tag: 'temp', condition: 'gt', value: '80' },
    { name: 'ok2', tag: 'run', condition: 'eq', value: true }, { name: 'ok3', tag: 'name', condition: 'eq', value: 'true' },
    { name: 's1', tag: 'temp', condition: 'gt', value: 80, suppress_tag: 'run', suppress_condition: 'eq', suppress_value: 'on' },
    { name: 'e1', tag: 'run', enabled: 'yes', ack: 1 }, { name: 'e2', tag: 'run', enabled: false }] };
  const probs = M.problems().filter(p => /^alarm "/.test(p.text)).map(p => p.text);
  deq(probs, [
    'alarm "t2": value "x80" is not a number: the tag "temp" is float, and it is read as 0 - write the number without quotes (half-width digits)',
    'alarm "t4": value "80x" is not a number: the tag "temp" is float, and it is read as 80 - write the number without quotes (half-width digits)',
    'alarm "e1": "enabled": "yes" is not true or false: it is taken as false',
    'alarm "e1": "ack": 1 is not true or false: it is taken as true']);
  const adv = M.advice().filter(p => /^alarm "/.test(p.text)).map(p => p.text);
  deq(adv, ['alarm "e2": "enabled": false - the alarm is switched off: it is never raised']);
  const ctx = vm.createContext({ console, navigator: { language: 'ja-JP' } });
  for (const f of ['i18n.js', 'i18n_ja.js']) vm.runInContext(fs.readFileSync(path.join(JS_DIR, f), 'utf8'), ctx, { filename: f });
  const I18N = vm.runInContext('I18N', ctx);
  I18N.init();
  for (const t of probs.concat(adv)) assert.notEqual(I18N.t(t), t, t);
});

test('M problems: "usability" of the project and of a widget - keys, values, rule names (as --check; #368)', () => {
  const { M } = load();
  M.newProject('T', 480, 320);
  M.st.project.usability = { touch_mm: 200, gloves: 'yes', skip: ['contrast', 'colours'] };
  M.st.screens[0].data.children = [
    { type: 'button', on_click: { action: 'back' }, usability: { danger: 'yes', skip: ['small', 'tiny'], dangerous: true } },
    { type: 'button', on_click: { action: 'back' }, usability: { danger: true, skip: ['small'] } }];
  const all = M.findings().map(p => p.text);
  for (const t of ['usability: gloves: true or false', 'usability: skip: "colours" is not a rule (small, close, danger, colour, contrast, text)',
                   'usability: "danger" is true or false', 'usability: skip: "tiny" is not a rule (small, close, danger, colour, contrast, text)',
                   'usability: unknown key "dangerous" (ignored by the runtime)'])
    assert.ok(all.includes(t), t + '\n' + all.join('\n'));
  assert.ok(all.some(t => /^usability: touch_mm/.test(t)), all.join('\n'));
  const ctx = vm.createContext({ console, navigator: { language: 'ja-JP' } });
  for (const f of ['i18n.js', 'i18n_ja.js']) vm.runInContext(fs.readFileSync(path.join(JS_DIR, f), 'utf8'), ctx, { filename: f });
  const I18N = vm.runInContext('I18N', ctx);
  I18N.init();
  for (const t of all.filter(t => /^usability: (gloves|skip|"danger"|unknown)/.test(t))) assert.notEqual(I18N.t(t), t, t);
});

test('M advice: "local_port" of SLMP / FINS - for UDP only; SLMP with it needs 4E (as --check; #715)', () => {
  const { M } = load();
  M.newProject('T', 480, 320);
  M.st.project.drivers = [
    { type: 'slmp', name: 'a', host: '10.0.0.2', transport: 'udp', local_port: 5010, map: [] },
    { type: 'slmp', name: 'b', host: '10.0.0.3', transport: 'udp', frame: '4e', local_port: 5010, map: [] },
    { type: 'fins', name: 'c', host: '10.0.0.4', local_port: 9601, map: [] }];
  const adv = M.advice().filter(p => /local_port/.test(p.text)).map(p => p.text);
  deq(adv, ['a: "local_port" with "frame": "3e": an answer that comes late can be taken for the next request - use "4e"',
            'c: "local_port" is for "transport": "udp" only: it is not used']);
  const ctx = vm.createContext({ console, navigator: { language: 'ja-JP' } });
  for (const f of ['i18n.js', 'i18n_ja.js']) vm.runInContext(fs.readFileSync(path.join(JS_DIR, f), 'utf8'), ctx, { filename: f });
  const I18N = vm.runInContext('I18N', ctx);
  I18N.init();
  for (const t of adv) assert.notEqual(I18N.t(t), t, t);
});

test('M advice: the sound off from the start (#719); a pressed widget under the corner sign of the runtime (#722) - as --check', () => {
  const { M } = load();
  M.newProject('T', 480, 320);
  M.st.project.sound = { mute: true };
  M.st.project.drivers = [{ type: 'modbus_tcp', host: '10.0.0.2', map: [] }];
  M.screen().children = [
    { type: 'button', x: 400, y: 0, w: 80, h: 40, on_click: { action: 'goto', screen: 'main' } },
    { type: 'button', x: 300, y: 0, w: 80, h: 40 },
    { type: 'button', align: 'top_right', x: -10, y: 5, w: 60, h: 30 },
    { type: 'label', x: 400, y: 0, w: 80, h: 40, text: 'x' }];
  const adv = M.advice();
  assert.ok(adv.some(p => p.text.startsWith('sound: "mute": true - the sound is off')));
  deq(adv.filter(p => /corner sign/.test(p.text)).map(p => p.path), [[0], [2]]);
  const ctx = vm.createContext({ console, navigator: { language: 'ja-JP' } });
  for (const f of ['i18n.js', 'i18n_ja.js']) vm.runInContext(fs.readFileSync(path.join(JS_DIR, f), 'utf8'), ctx, { filename: f });
  const I18N = vm.runInContext('I18N', ctx);
  I18N.init();
  for (const t of adv.filter(p => /corner sign|^sound/.test(p.text)).map(p => p.text)) assert.notEqual(I18N.t(t), t, t);
  // a place for the sign on the screen ("comm_badge", also in a panel or in the template): no advice there
  M.screen().children.push({ type: 'panel', w: 100, h: 50, children: [{ type: 'comm_badge' }] });
  assert.ok(!M.advice().some(p => /corner sign/.test(p.text)));
  M.screen().children.pop();
  // (a hidden one, or one too small for the symbol, is no place: badge.cpp, #969)
  for (const w of [{ type: 'panel', hidden: true, children: [{ type: 'comm_badge' }] }, { type: 'comm_badge', w: 56, h: 16 }]) {
    M.screen().children.push(w);
    assert.ok(M.advice().some(p => /corner sign/.test(p.text)), JSON.stringify(w));
    M.screen().children.pop();
  }
  M.addScreen('tpl');
  M.st.screens[1].data.children = [{ type: 'comm_badge' }];
  M.st.screens[0].data.template = 'tpl';
  assert.ok(!M.advice().some(p => /corner sign/.test(p.text)));
  // ... two templates down too: the template's template draws on the screen (#969)
  M.addScreen('mid');
  M.st.screens[2].data.template = 'tpl';
  M.st.screens[0].data.template = 'mid';
  assert.ok(!M.advice().some(p => /corner sign/.test(p.text)));
  M.st.screens[1].data.children = [];
  assert.ok(M.advice().some(p => /corner sign/.test(p.text)), 'no comm_badge anywhere in the chain: said again');
});

test('M advice: a tag set twice in one action list is no pulse (as --check; #452 P8)', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.st.project.tags = [{ name: 'go', type: 'bool' }, { name: 'sp', type: 'int' }];
  M.screen().children = [
    { type: 'button', on_click: [{ action: 'set', tag: 'go', value: true }, { action: 'set', tag: 'go', value: false }, { action: 'set', tag: 'go', value: true }] },
    { type: 'button', on_click: [{ action: 'set', tag: 'sp', value: 42 }, { action: 'set', tag: 'go', value: true }] },
    { type: 'button', on_click: [{ action: 'inc', tag: 'sp', by: 1 }, { action: 'inc', tag: 'sp', by: 1 }] },
    { type: 'button', on_press: { action: 'set', tag: 'go', value: true }, on_release: { action: 'set', tag: 'go', value: false } }];
  assert.ok(!M.problems().some(p => /set twice/.test(p.text)), 'advice, not a problem: the project runs');
  const twice = M.advice().filter(p => /set twice/.test(p.text));
  deq(twice.map(p => [p.text.slice(0, 50), p.path]), [['"go" is set twice in one action list (on_click): o', [0]]]);
  const ctx = vm.createContext({ console, navigator: { language: 'ja-JP' } });
  for (const f of ['i18n.js', 'i18n_ja.js']) vm.runInContext(fs.readFileSync(path.join(JS_DIR, f), 'utf8'), ctx, { filename: f });
  const I18N = vm.runInContext('I18N', ctx);
  I18N.init();
  assert.notEqual(I18N.t(twice[0].text), twice[0].text);
});

test('M popups: actions must name a popup screen, the start screen must not be one', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.addScreen('detail');
  M.st.screens[1].data.popup = true;
  M.st.cur = 0;
  M.screen().children = [{ type: 'button', on_click: [{ action: 'popup', screen: 'detail' }, { action: 'close' }, { action: 'popup', screen: 'main' },
    { action: 'popup', screen: 'gone' }, { action: 'popup' }, { action: 'close', screen: 'detail' }] }];
  const texts = M.problems().map(p => p.text).sort();
  deq(texts, ['popup without a screen', 'screen "main" is not a popup (popup)', 'unknown screen "gone" (popup)'].sort());
  M.st.project.start_screen = 'detail';
  assert.ok(M.problems().some(p => p.text === 'the start screen "detail" is a popup'));
});

test('M texts: @id in the preview language, checks, renames, CSV both ways', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  const p = M.st.project;
  p.languages = ['ja', 'en'];
  p.texts = { title: { ja: 'ポンプ場', en: 'Pump station' }, only_ja: { ja: '日本語' }, long: { ja: '停止', en: 'Emergency stop pressed' } };
  p.font = { file: 'assets/fonts/NotoSansJP-subset.otf' };
  assert.equal(M.resolveText('@title'), 'ポンプ場');
  M.st.previewLang = 'en';
  assert.equal(M.resolveText('@title'), 'Pump station');
  assert.equal(M.resolveText('@only_ja'), '日本語');                     // falls back to the first language
  assert.equal(M.resolveText('@nope'), '@nope');
  assert.equal(M.resolveText('@@x'), '@x');
  assert.equal(M.resolveText('plain'), 'plain');
  M.screen().children = [{ type: 'label', text: '@title' }, { type: 'button', text: '@missing' }, { type: 'dropdown', options: ['@title', 'x'] }];
  const texts = M.problems().map(x => x.text).sort();
  deq(texts, ['no text "missing" (shown as "@missing")', 'text "long" in en is much longer than in ja: it may not fit', 'text "only_ja" has no en'].sort());

  assert.equal(M.renameText('title', 'heading'), true);
  assert.equal(M.screen().children[0].text, '@heading');
  assert.equal(M.screen().children[2].options[0], '@heading');
  deq(Object.keys(p.texts), ['heading', 'only_ja', 'long']);           // the order is kept
  assert.equal(M.renameText('heading', 'only_ja'), false);
  assert.equal(M.addText('9bad'), false);
  assert.equal(M.addText('new.one'), true);

  const csv = M.textsCsv();
  assert.equal(csv.split('\n')[0], 'id,ja,en');
  let r = M.importTextsCsv(csv.replace('id,ja,en', 'id,ja,en,de') + 'x\t=1\tone\teins\n');
  deq([r.count, r.errors], [5, []]);
  deq(p.languages, ['ja', 'en', 'de']);
  assert.equal(p.texts.x.ja, '=1');
  r = M.importTextsCsv('nope,ja\n');
  assert.ok(r.errors.length);
  r = M.importTextsCsv('id,ja\na,1\na,2\n');
  assert.ok(r.errors.some(e => /twice/.test(e)));
  assert.equal(Object.keys(p.texts).length, 5);                        // nothing replaced by the bad ones
});

test('M texts: where each "@id" is used, and the filter of the Texts view (id or any language)', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  const p = M.st.project;
  p.languages = ['en', 'ja'];
  p.texts = { title: { en: 'Pump station', ja: 'ポンプ場' }, stop: { en: 'Stop', ja: '停止' }, unused: { en: 'Spare' } };
  M.screen().children = [{ type: 'label', text: '@title' },
    { type: 'panel', children: [{ type: 'dropdown', options: ['@stop', 'x', '@title'] }, { type: 'label', text: '@@title' }] },
    { type: 'label', text: { tag: 'state', map: { 0: '@stop', 1: 'Run' } } }];
  p.alarms = { items: [{ tag: 'a', message: '@stop' }] };
  const uses = M.textUses();
  assert.equal((uses.get('title') || []).length, 2, '"@@title" is a text that begins with @');
  assert.equal((uses.get('stop') || []).length, 3, 'an option, a map value, an alarm message');
  assert.equal(uses.has('unused'), false);
  deq(plain(uses.get('title').map(u => u.loc)), [{ screen: 0, path: [0] }, { screen: 0, path: [1, 0] }]);
  assert.ok(uses.get('stop').some(u => u.loc.view === 'logs' && u.what === 'alarms'));
  assert.ok(uses.get('stop').some(u => u.what === 'text' && u.loc.path && u.loc.path[0] === 2));
  // the count of the delete question is the same count
  assert.equal(M.textUseCount('stop'), 3);
  assert.equal(M.textUseCount('unused'), 0);
  // the filter: the id, or the text in any language, case does not matter
  deq(M.filterTexts(''), ['title', 'stop', 'unused']);
  deq(M.filterTexts('PUMP'), ['title']);
  deq(M.filterTexts('停止'), ['stop']);
  deq(M.filterTexts('st'), ['title', 'stop']);
  deq(M.filterTexts('nothing'), []);
  // a screen written inside project.json ("screens": [{...}]) is counted once, as a screen (not again as the project)
  M.st.project.screens = [M.st.screens[0].data];
  assert.equal(M.textUseCount('title'), 2);
  assert.ok(!M.textUses().get('title').some(u => u.loc.view), 'no "Project" entry');
});

test('M linkedText: "@id" in the table is edited as the text of the preview language, the widget keeps "@id" (one undo step)', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  const p = M.st.project;
  p.languages = ['en', 'ja', 'zh'];
  p.texts = { auto: { en: 'Auto', ja: '自動', zh: '自动' }, only_en: { en: 'Only' } };
  M.screen().children = [{ type: 'label', text: '@auto' }];
  M.st.previewLang = 'ja';
  deq(M.linkedText('@auto'), { id: 'auto', lang: 'ja', value: '自動' });
  deq(M.linkedText('@only_en'), { id: 'only_en', lang: 'ja', value: '' });      // (no ja yet: typed text becomes the ja)
  for (const s of ['@nope', '@@auto', 'auto', '', undefined, 5]) assert.equal(M.linkedText(s), null, String(s));
  const undo = M.st.undo.length;
  M.setLinkedText('auto', 'ja', 'オート');
  assert.equal(M.screen().children[0].text, '@auto');
  deq(p.texts.auto, { en: 'Auto', ja: 'オート', zh: '自动' });
  assert.equal(M.st.undo.length, undo + 1);
  M.undo();
  assert.equal(M.st.project.texts.auto.ja, '自動');
  M.setLinkedText('auto', 'ja', '');                                           // (empty: that language has no text)
  deq(M.st.project.texts.auto, { en: 'Auto', zh: '自动' });
});

test('M mqtt driver: missing host, no TLS, password in the project, wildcards; tag renames follow', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.st.project.tags = [{ name: 'temp', type: 'float' }, { name: 'sp', type: 'int' }];
  M.st.project.drivers = [{ type: 'mqtt', name: 'mq', tls: false, password: 'x',
    publish: ['temp', { tag: 'sp', topic: 'a/#' }], subscribe: [{ tag: 'sp', topic: 'cmd/sp' }, 'ghost'] }];
  deq(M.problems().map(p => p.text).sort(), [
    'mq: "a/#": wildcards (+ #) are not allowed', 'mq: no TLS: user name, password and values can be read on the network',
    'mq: no host is set', 'mq: the password is in project.json; better enter it on the device (System > Driver)',
    'unknown tag "ghost" (subscribe)'].sort());
  M.st.project.drivers = [{ type: 'mqtt', host: 'b', verify: false, publish: ['temp'], subscribe: [{ tag: 'sp' }] }];
  deq(M.problems().map(p => p.text), ["mqtt: the broker's certificate is not checked (verify off)"]);
  M.renameTag(0, 'temperature');
  M.renameTag(1, 'speed');
  deq(M.st.project.drivers[0].publish, ['temperature']);
  deq(M.st.project.drivers[0].subscribe, [{ tag: 'speed' }]);
});

test('M opcua_client driver: endpoint, no security, verify off, nothing to trust, password; tag renames follow', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.st.project.tags = [{ name: 'temp', type: 'float' }];
  M.st.project.drivers = [{ type: 'opcua_client', name: 'plc', endpoint: 'http://x', security: 'none', password: 'p', cert_file: 'c.der', map: [{ tag: 'temp', node: 'ns=2;s=T' }] }];
  deq(M.problems().map(p => p.text).sort(), [
    'plc: cert_file and key_file go together', 'plc: no security: values can be read and changed on the network',
    'plc: the endpoint is not opc.tcp://host:port', 'plc: the password is in project.json; better enter it on the device (System > Driver)'].sort());
  M.st.project.drivers = [{ type: 'opcua_client', endpoint: 'opc.tcp://a:4840', map: [{ tag: 'temp', node: 'ns=2;s=T' }] }];
  deq(M.problems().map(p => p.text), ['opcua_client: no server certificate to trust (server_cert); put one in pki/trusted/ on the device, or it does not connect']);
  M.st.project.drivers[0].verify = false;
  deq(M.problems().map(p => p.text), ["opcua_client: the server's certificate is not checked (verify off)"]);
  M.st.project.drivers[0].verify = undefined; M.st.project.drivers[0].server_cert = 'certs/s.der';
  deq(M.problems(), []);
  M.renameTag(0, 'temperature');
  assert.equal(M.st.project.drivers[0].map[0].tag, 'temperature');
});

// ---------------------------------------------------------------- the AI skill (tools/skill)

test('skill: the widget reference is what schema.js says, and the example uses only known keys', () => {
  const { execFileSync } = require('node:child_process');
  const skill = path.join(__dirname, '..', '..', 'skill');
  execFileSync(process.execPath, [path.join(skill, 'gen_reference.js'), '--check']);       // throws when out of date
  const { SCHEMA } = load();
  const known = new Set(['type', 'name', 'children', 'bind', 'text', 'series', 'popup', 'dim', 'animate']
    .concat(SCHEMA.common.map(f => f.k), SCHEMA.flags.map(f => f.k), SCHEMA.flex.map(f => f.k), SCHEMA.access.map(f => f.k), SCHEMA.styleSelectors, SCHEMA.events));
  const dir = path.join(skill, 'hml-screens', 'examples');
  const project = JSON.parse(fs.readFileSync(path.join(dir, 'project.json'), 'utf8'));
  const tags = new Set(project.tags.map(t => t.name));
  const screens = project.screens.map(f => JSON.parse(fs.readFileSync(path.join(dir, f), 'utf8')));
  const names = new Set(screens.map(s => s.name));
  const visit = (w, top) => {
    if (!top) assert.ok(SCHEMA.types[w.type], 'widget type ' + w.type);
    const own = top ? [] : SCHEMA.types[w.type].props.map(p => p.k);
    for (const k of Object.keys(w)) assert.ok(known.has(k) || own.includes(k), (w.type || 'screen') + ': key "' + k + '"');
    for (const sel of SCHEMA.styleSelectors) for (const k of Object.keys(w[sel] || {})) assert.ok(k in SCHEMA.styleKeys, 'style key "' + k + '"');
    const binds = typeof w.bind === 'string' ? { _: w.bind } : (w.bind || {});
    for (const [kind, b] of Object.entries(binds)) {
      if (kind !== '_') assert.ok(SCHEMA.bindKinds.includes(kind), 'bind kind "' + kind + '"');
      assert.ok(tags.has(typeof b === 'string' ? b : b.tag), 'tag of bind ' + JSON.stringify(b));
    }
    for (const ev of SCHEMA.events) for (const a of [].concat(w[ev] || [])) {
      assert.ok(SCHEMA.actions[a.action], 'action ' + a.action);
      if (a.tag) assert.ok(tags.has(a.tag), 'tag ' + a.tag);
      if (a.screen) assert.ok(names.has(a.screen), 'screen ' + a.screen);
    }
    (w.children || []).forEach(c => visit(c, false));
  };
  screens.forEach(s => visit(s, true));
});

test('M.screenRefs: the places that open a screen or build on it', () => {
  const { M } = load();
  M.newProject('T');
  M.addScreen('settings'); M.addScreen('other');
  M.mutate(() => {
    M.st.screens[0].data.children = [{ type: 'button', on_click: [{ action: 'popup', screen: 'settings' }] }, { type: 'button', on_click: { action: 'goto', screen: 'other' } }];
    M.st.screens[2].data.template = 'settings';
    M.st.project.schedules = [{ name: 's', at: '08:00', do: { action: 'goto', screen: 'settings' } }];
  });
  assert.equal(M.screenRefs('settings'), 3);
  assert.equal(M.screenRefs('other'), 1);
  assert.equal(M.screenRefs('main'), 0);
});

test('M animate: what is wrong in an animation is a problem', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.st.project.tags = [{ name: 'alarm', type: 'bool' }];
  M.screen().children = [
    { type: 'label', text: 'ok', animate: [{ preset: 'blink', when: 'alarm' }, 'spin', { prop: 'x', from: 0, to: 9, when: { tag: 'alarm', eq: 1 } }] },
    { type: 'label', text: 'bad', animate: [{ prop: 'colour', to: 1 }, { preset: 'wobble' }, { prop: 'y' }, { prop: 'opa', to: 0, time: 50, speed: 2 },
                                           { prop: 'frames', files: ['a.png'] }, { preset: 'pulse', when: 'ghost', path: 'bouncy' }, 5] },
    { type: 'image', animate: { prop: 'frames', files: ['a.png', 'b.png'], time: 400 } },
  ];
  deq(M.problems().map(p => p.text).sort(), [
    'animate: unknown prop "colour"', 'animate: unknown preset "wobble"', 'animate: "y" needs "to"', 'animate: unknown key "speed"',
    'animate: 50 ms flashes faster than 3 times a second (the runtime slows it down)', 'animate: "frames" is for image widgets',
    'animate: "frames" needs "files" with two pictures or more', 'animate: unknown tag "ghost" (when)', 'animate: unknown path "bouncy"',
    'animate: an animation is an object'].sort());
});

test('M pivot_x / pivot_y: a number or a percent, within the limits, on a widget that turns (as --check, #487)', () => {
  const { M, SCHEMA } = load();
  M.newProject('T', 800, 480);
  M.screen().children = [
    { type: 'image', src: 'needle.png', rotation: 45, pivot_x: '50%', pivot_y: 95 },          // fine
    { type: 'label', text: 'a', pivot_x: -20.5, pivot_y: '+12.5%', animate: 'spin' },          // fine (a preset that turns)
    { type: 'panel', pivot_x: 0, animate: { prop: 'zoom', to: 1.2 } },                         // fine
    { type: 'label', text: 'b', pivot_x: '50', pivot_y: true, animate: { prop: 'rotation', to: 90 } },
    { type: 'label', text: 'c', pivot_x: 20000, pivot_y: '-1500%', animate: 'spin' },
    { type: 'image', src: 'x.png', pivot_y: 10, animate: { prop: 'opa', to: 0, time: 500 } },
  ];
  const of = i => M.findings().filter(f => f.path && f.path[0] === i).map(f => (f.advice ? 'advice: ' : '') + f.text).filter(t => /pivot/.test(t));
  deq([0, 1, 2].map(of), [[], [], []]);
  deq(of(3), ['pivot_x: a number (px) or a percent ("50%") - the centre is used', 'pivot_y: a number (px) or a percent ("50%") - the centre is used']);
  deq(of(4), ['advice: pivot_x 20000 is outside -10000 .. 10000 px - the device uses 10000 px', 'advice: pivot_y "-1500%" is outside -1000 .. 1000 % - the device uses -1000 %']);
  deq(of(5), ['advice: pivot_x / pivot_y: the widget neither turns nor grows (no rotation or zoom of an image, no rotation or zoom of "animate"): the pivot does nothing']);
  // a key of every widget, with its field (the designer edits it in "Position & size")
  deq(SCHEMA.common.filter(f => /^pivot_/.test(f.k)).map(f => [f.k, f.t]), [['pivot_x', 'pivot'], ['pivot_y', 'pivot']]);
});

test('M font: Japanese text without a font in the project is a problem', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.screen().children = [{ type: 'label', text: 'Temperature' }];
  deq(M.problems(), []);
  M.screen().children = [{ type: 'label', text: '温度' }];
  deq(M.problems().map(p => p.text), ['Japanese or Chinese text is used (a screen), but the project has no font for it: it is shown as empty boxes. Project tab > Font']);
  M.screen().children = [{ type: 'label', text: '@temp' }];
  M.st.project.languages = ['ja'];
  M.st.project.texts = { temp: { ja: '温度' } };
  deq(M.problems().map(p => p.text), ['Japanese or Chinese text is used (the texts), but the project has no font for it: it is shown as empty boxes. Project tab > Font']);
  M.st.project.font = { file: 'assets/fonts/NotoSansJP-subset.otf' };
  deq(M.problems(), []);
});

test('M presets: a ready-made button comes with what it does', () => {
  const { M, SCHEMA } = load();
  M.newProject('T', 800, 480);
  // every preset is a known type plus known actions
  for (const [id, p] of Object.entries(SCHEMA.presets)) {
    assert.ok(SCHEMA.types[p.base], id + ': base type');
    if (p.props.on_click) assert.ok(SCHEMA.actions[p.props.on_click.action] !== undefined, id + ': action');   // (a vertical bar does nothing)
    assert.ok(!SCHEMA.types[id], id + ' must not hide a widget type');
  }
  const sys = M.addWidget('btn_system', []);
  assert.equal(sys.type, 'button');
  deq(sys.on_click, { action: 'system' });
  assert.equal(M.selected(), sys);                   // selected, like any widget just added
  deq(M.addWidget('btn_back', []).on_click, { action: 'back' });
  deq(M.addWidget('btn_login', []).on_click, { action: 'login' });
  // "go to a screen": another screen of the project when there is one
  M.addScreen ? M.addScreen('second') : M.st.screens.push({ file: 'screens/second.json', data: M.blankScreen('second') });
  const other = M.addWidget('btn_goto', []).on_click.screen;
  assert.notEqual(other, M.screen().name);            // (not the screen the button is on)
  assert.ok(['main', 'second'].includes(other));
  // the presets leave the widget types as they are
  assert.equal(M.newWidget('button').on_click, undefined);
  // and nothing of it is a problem
  deq(M.problems().filter(p => /on_click|button|goto/.test(JSON.stringify(p))), []);
});

// (round 6, M19: with one screen the button went to the screen it is on, and nothing said so)
test('M presets: "go to a screen" with no other screen has no screen yet, and that is a problem (as --check)', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  const w = M.addWidget('btn_goto', []);
  assert.equal(w.on_click.screen, '');
  assert.ok(M.problems().some(p => p.text === 'goto without a screen'), JSON.stringify(M.problems()));
});

// (round 6, M19: "Next" / "Back" in English on the HMI of a Japanese project)
test('M presets: the text of a ready-made button is in the language of the project', () => {
  const texts = M => ['btn_goto', 'btn_back', 'btn_system', 'btn_login'].map(id => M.addWidget(id, []).text);
  // a project without languages: the designer's language, when the project's font can show it
  let { M } = load();
  M.newProject('T', 800, 480);
  M.uiLang = () => 'ja';
  deq(texts(M), ['Next', 'Back', 'System', 'Login']);            // (no font: the built-in one has Latin letters only)
  M.st.project.font = { file: 'fonts/NotoSansJP.otf', size: 16 };
  deq(texts(M), ['次へ', '戻る', 'システム', 'ログイン']);
  M.uiLang = () => 'ja-JP';
  deq(texts(M), ['次へ', '戻る', 'システム', 'ログイン']);
  M.uiLang = () => 'en';
  deq(texts(M), ['Next', 'Back', 'System', 'Login']);
  // a project with languages: its start language, whatever the designer's language is
  ({ M } = load());
  M.newProject('T', 800, 480);
  M.uiLang = () => 'en';
  M.st.project.font = { file: 'fonts/NotoSansJP.otf', size: 16 };
  M.st.project.languages = ['ja', 'en'];
  deq(texts(M), ['次へ', '戻る', 'システム', 'ログイン']);
  M.st.project.language = 'de';
  M.st.project.languages = ['en', 'de'];
  deq(texts(M), ['Weiter', 'Zurück', 'System', 'Anmelden']);
  M.st.project.language = 'ja-JP';                             // (a code with a region: its language)
  M.st.project.languages = ['ja-JP', 'en'];
  deq(texts(M), ['次へ', '戻る', 'システム', 'ログイン']);
  M.st.project.language = 'fr';                                 // (a language without words here: English)
  M.st.project.languages = ['fr'];
  deq(texts(M), ['Next', 'Back', 'System', 'Login']);
  assert.equal(M.problems().filter(p => /font/.test(p.text)).length, 0);
});

test('M presets: "Numeric input" places a numeric display one can type into, and the palette finds it', () => {
  const { M, SCHEMA } = load();
  M.newProject('T', 800, 480);
  const w = M.addWidget('numeric_input', []);
  assert.equal(w.type, 'numeric_display');
  assert.equal(w.input, true);
  assert.equal(w.h, 48);                                                     // (a finger's height: --usability asks 48)
  assert.equal(SCHEMA.presets.numeric_input.after, 'numeric_display');      // (beside the numeric display in the palette)
  // the search words of the palette, in English and in Japanese
  const ctx = vm.createContext({ console, navigator: { language: 'ja-JP' } });
  vm.runInContext(fs.readFileSync(path.join(JS_DIR, 'i18n.js'), 'utf8'), ctx, { filename: 'i18n.js' });
  vm.runInContext(fs.readFileSync(path.join(JS_DIR, 'i18n_ja.js'), 'utf8'), ctx, { filename: 'i18n_ja.js' });
  const I18N = vm.runInContext('I18N', ctx);
  I18N.init();
  const find = SCHEMA.paletteFind('numeric_input', s => I18N.t(s));
  for (const q of ['numeric input', 'setpoint', '数値入力', '入力', '設定値']) assert.ok(find.includes(q), q + ' in ' + find);
  // a widget type is found by its name and its label, as before; the search words are no translation of other texts
  assert.equal(I18N.t('setpoint'), 'setpoint');
  assert.equal(I18N.t('entry'), 'entry');
  assert.ok(SCHEMA.paletteFind('numeric_display', s => I18N.t(s)).includes('数値表示'));
  deq(M.problems().filter(p => /numeric/.test(JSON.stringify(p))), []);
});

test('problems: letters the built-in font does not have, in a project without a font', () => {
  const { M } = load();
  M.newProject('t', 800, 480);
  M.screen().children = [{ type: 'label', text: 'Temperature 20 °C' }];       // (the degree sign is in the built-in font)
  deq(M.problems().filter(p => /built-in font/.test(p.text)), []);
  M.screen().children = [{ type: 'label', text: 'Übersicht' }, { type: 'label', text: 'Preis 5 €' }];
  const p = M.problems().filter(x => /built-in font/.test(x.text));
  assert.equal(p.length, 1);
  assert.ok(/Ü/.test(p[0].text) && /€/.test(p[0].text), p[0].text);
  M.st.project.font = { file: 'assets/fonts/NotoSans-subset.ttf' };
  deq(M.problems().filter(x => /built-in font/.test(x.text)), []);
});

test('M convertTheme: written colours turned over in lightness, accents kept, the theme switched; Undo takes it back', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  assert.equal(M.invertColor('#000000'), '#ffffff');
  assert.equal(M.invertColor('#fff'), '#000000');
  assert.equal(M.invertColor('#192538'), '#c7d3e6', 'a dark navy becomes a light blue-grey (same hue)');
  assert.equal(M.invertColor('#4caf50'), '#4caf50', 'a green lamp stays');
  assert.equal(M.invertColor('#f44336'), '#f44336', 'a red stays');
  assert.equal(M.invertColor('red'), 'red', 'a palette name stays');
  M.screen().style = { bg_color: '#101418' };
  M.screen().children = [
    { type: 'label', text: '#123456 is not a colour here', style: { text_color: '#ffffff' } },
    { type: 'panel', style: { bg_color: '#192538', border_color: '#4caf50' },
      bind: { bg_color: { tag: 'x', map: { '1': '#263238', default: '#f44336' } } },
      children: [ { type: 'meter', zones: [ { from: 0, to: 50, color: '#1b2631' } ] }, { type: 'alarm_list', colors: { history: '#263238' } } ] } ];
  assert.equal(M.convertTheme(true), false, 'already dark: nothing to do');
  const n = M.convertTheme(false);
  const sc = M.screen();
  assert.equal(n, 6);
  assert.equal(M.st.project.theme.dark, false);
  assert.equal(sc.style.bg_color, '#e7ebef');
  assert.equal(sc.children[0].text, '#123456 is not a colour here', 'a text that looks like a colour stays');
  assert.equal(sc.children[0].style.text_color, '#000000');
  assert.equal(sc.children[1].style.border_color, '#4caf50');
  assert.equal(sc.children[1].bind.bg_color.map['1'], '#c7d3d9');
  assert.equal(sc.children[1].bind.bg_color.map.default, '#f44336');
  assert.notEqual(sc.children[1].children[0].zones[0].color, '#1b2631');
  assert.equal(sc.children[1].children[1].colors.history, '#c7d3d9');
  M.undo();
  assert.equal(M.screen().style.bg_color, '#101418');
  assert.notEqual(M.st.project.theme && M.st.project.theme.dark, false);
});

test('M convertTheme: a button on a background that became light gets dark text, per state where a bind gives the background', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.screen().children = [
    { type: 'button', text: 'A', style: { bg_color: '#263238' } },
    { type: 'button', text: 'B', style: { bg_color: '#263238', text_color: '#ffeb3b' } },
    { type: 'button', text: 'C', style: { bg_color: '#1565c0' } },
    { type: 'button', text: 'D', bind: { bg_color: { tag: 'sys.screen', map: { main: '#1565c0', default: '#263238' } } } } ];
  M.convertTheme(false);
  const [a, b, c, d] = M.screen().children;
  assert.equal(a.style.text_color, '#1f2933');
  assert.equal(b.style.text_color, '#ffeb3b', 'a text colour that was written stays (it is turned over only if it is a dark or light grey)');
  assert.ok(!c.style.text_color, 'white text on a blue that stays: nothing to add');
  assert.deepEqual(JSON.parse(JSON.stringify(d.bind.text_color)), { tag: 'sys.screen', map: { main: '#ffffff', default: '#1f2933' } });
});

test('M problems: a widget placed partly outside the screen', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.screen().children = [
    { type: 'panel', x: 700, y: 10, w: 200, h: 100 },
    { type: 'panel', x: -10, y: 10, w: 100, h: 100 },
    { type: 'panel', x: 10, y: 10, w: 100, h: 100 },
    { type: 'panel', align: 'center', x: 700, y: 0, w: 200, h: 100 },
    { type: 'panel', x: 700, y: 10, w: '50%', h: 100 } ];
  const out = M.problems().filter(p => /outside the screen/.test(p.text));
  assert.deepEqual(JSON.parse(JSON.stringify(out.map(p => p.path[0]))), [0, 1], 'only what is placed by numbers, not aligned, not in %');
  assert.match(out[0].text, /\(700, 10, 200 x 100 on 800 x 480\)/);
});

test('M moveWidgetInto: into a panel at its own coordinates, out again, not into itself, a flex panel drops x / y', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.screen().children = [ { type: 'panel', x: 300, y: 100, w: 300, h: 220, children: [ { type: 'panel', x: 10, y: 10, w: 100, h: 80 } ] },
    { type: 'button', x: 60, y: 120, w: 120, h: 50, text: 'A' }, { type: 'panel', flex: 'row', w: 200, h: 60 } ];
  const b = M.screen().children[1];
  assert.equal(M.moveWidgetInto([1], [0], 5, 70), true);
  assert.deepEqual(JSON.parse(JSON.stringify(M.st.sel)), [0, 1]);
  assert.equal(M.screen().children.length, 2);
  assert.deepEqual([b.x, b.y], [5, 70]);
  assert.equal(M.moveWidgetInto([0], [0, 0], 0, 0), false, 'a panel does not go into what is inside it');
  assert.equal(M.moveWidgetInto([0, 1], [], 120, 385), true);
  assert.deepEqual(JSON.parse(JSON.stringify(M.st.sel)), [2]);
  assert.deepEqual([b.x, b.y], [120, 385]);
  assert.equal(M.moveWidgetInto([2], [1], 50, 50), true);
  assert.ok(!('x' in b) && !('y' in b), 'in a flex panel the order places it');
  assert.equal(M.moveWidgetInto([1, 0], [0], 0, 0), true);
  assert.ok(!('x' in b) && !('y' in b), 'x 0 / y 0 are left out, as elsewhere');
});

test('M rows as CSV: a driver map out and back, a spreadsheet paste (tabs, other column order), mistakes, unknown tags', () => {
  const { M, SCHEMA } = load();
  M.newProject('T', 800, 480);
  M.st.project.tags = [ { name: 'temp', type: 'float' }, { name: 'run', type: 'bool' } ];
  const cols = SCHEMA.drivers.s7.table.columns;
  const d = { type: 's7', map: [ { tag: 'temp', addr: 'DB1.DBD0', dtype: 'float', scale: 0.1 }, { tag: 'run', addr: 'M0.0', access: 'ro' } ] };
  const csv = M.exportRows(d.map, cols);
  assert.equal(csv.split('\n')[0], 'tag,addr,dtype,length,scale,offset,access');
  assert.equal(csv.split('\n')[1], 'temp,DB1.DBD0,float,,0.1,,');
  const back = M.parseRows(csv, cols);
  assert.deepEqual(JSON.parse(JSON.stringify(back.rows)), JSON.parse(JSON.stringify(d.map)), 'out and back: the same rows');
  // pasted from a spreadsheet: tabs, the columns in another order, a quoted comma
  const paste = 'addr\ttag\tdtype\nDB1.DBW4\ttemp\tint16\nDB2.DBW0\tlevel\tuint16\n';
  const r = M.parseRows(paste, cols);
  assert.deepEqual(JSON.parse(JSON.stringify(r.errors)), []);
  assert.deepEqual(JSON.parse(JSON.stringify(r.rows)), [ { addr: 'DB1.DBW4', tag: 'temp', dtype: 'int16' }, { addr: 'DB2.DBW0', tag: 'level', dtype: 'uint16' } ]);
  assert.deepEqual(JSON.parse(JSON.stringify(r.unknownTags)), ['level']);
  assert.equal(M.parseRows('tag,addr\n"a,b",MW2\n', cols).rows[0].tag, 'a,b');
  // mistakes: nothing is taken
  const bad = M.parseRows('temp,DB1.DBD0,double,,x\n', cols);
  assert.equal(bad.rows.length, 0);
  assert.equal(bad.errors.length, 2);
  assert.match(bad.errors[0], /line 1: dtype "double" is not one of/);
  assert.match(bad.errors[1], /line 1: scale "x" is not a number/);
  // import replaces the rows, one undo step
  const drv = { type: 's7', map: [ { tag: 'run', addr: 'M0.0' } ] };
  M.st.project.drivers = [drv];
  const imp = M.importRows(drv, 'map', cols, paste);
  assert.equal(imp.rows.length, 2);
  assert.equal(drv.map.length, 2);
  M.undo();
  assert.equal(M.st.project.drivers[0].map[0].addr, 'M0.0');
});

test('M importRows: the tags a pasted map names are made too, of the type its dtype says', () => {
  const { M, SCHEMA } = load();
  M.newProject('T', 800, 480);
  M.st.project.tags = [ { name: 'temp', type: 'float' } ];
  const drv = { type: 's7', map: [] };
  M.st.project.drivers = [drv];
  const r = M.importRows(drv, 'map', SCHEMA.drivers.s7.table.columns,
    'tag,addr,dtype\ntemp,DB1.DBD0,float\nlevel,DB1.DBD4,float\nrun,M0.0,bool\ncount,MW2,int16\nname,DB1.DBB20,string\n', true);
  assert.deepEqual(JSON.parse(JSON.stringify(r.made)), ['level', 'run', 'count', 'name']);
  assert.deepEqual(JSON.parse(JSON.stringify(M.st.project.tags.map(t => [t.name, t.type]))),
    [['temp', 'float'], ['level', 'float'], ['run', 'bool'], ['count', 'int'], ['name', 'string']]);
  M.undo();
  assert.equal(M.st.project.tags.length, 1, 'one undo takes the rows and the tags back');
  const r2 = M.importRows(drv, 'map', SCHEMA.drivers.s7.table.columns, 'tag,addr\nlevel,MW4\n', false);
  assert.deepEqual(JSON.parse(JSON.stringify(r2.made)), []);
  assert.equal(M.st.project.tags.length, 1);
});

test('M importRows: a tag made for a row with a scale or offset with a fraction is a float', () => {
  const { M, SCHEMA } = load();
  M.newProject('T', 800, 480);
  const drv = { type: 'modbus_tcp', map: [] };
  M.st.project.drivers = [drv];
  const r = M.importRows(drv, 'map', SCHEMA.drivers.modbus_tcp.table.columns,
    'tag,area,addr,dtype,scale,offset\nlevel,input,1,uint16,0.1,0\nspeed,input,0,uint16,1,0\ntemp,input,2,int16,1,-0.5\nhours,input,3,uint16,10,0\n', true);
  assert.equal(r.errors.length, 0, r.errors.join('; '));
  assert.deepEqual(JSON.parse(JSON.stringify(M.st.project.tags.map(t => [t.name, t.type]))),
    [['level', 'float'], ['speed', 'int'], ['temp', 'float'], ['hours', 'int']]);
});

test('M tagAddresses: where each tag is connected, from the rows of the drivers', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.st.project.drivers = [ { type: 'modbus_tcp', name: 'plc1', map: [ { tag: 'speed', area: 'holding', addr: 100 }, { tag: 'run', area: 'coil', addr: 0 } ] },
    { type: 's7', map: [ { tag: 'speed', addr: 'DB1.DBW0' } ] }, { type: 'opcua_client', name: 'ua', map: [ { tag: 'temp', node: 'ns=2;s=T' } ] },
    { type: 'sim', items: [ { tag: 'level', mode: 'ramp' } ] }, null, { type: 'mqtt' } ];
  const a = M.tagAddresses();
  deq(a.get('speed'), [ { driver: 0, text: 'plc1: holding:100' }, { driver: 1, text: 's7: DB1.DBW0' } ]);
  deq(a.get('temp'), [ { driver: 2, text: 'ua: ns=2;s=T' } ]);
  deq(a.get('level'), [ { driver: 3, text: 'sim: ramp' } ]);
  assert.equal(a.has('nothing'), false);
  M.st.project.tags = [ { name: 'x' }, { name: 'y' } ];
  M.st.project.drivers = [ { type: 'mqtt', name: 'mq', publish: [ { tag: 'x', topic: 'a/x' } ], subscribe: [ { tag: 'y', topic: 'a/y' } ], status_tag: 'ok' },
    { type: 'opcua_server', tags: [] }, { type: 'opcua_server', name: 'ua2', tags: ['y'] } ];
  const b = M.tagAddresses();
  deq(b.get('x'), [ { driver: 0, text: 'mq: a/x' }, { driver: 1, text: 'opcua_server', all: true } ]);
  deq(b.get('y'), [ { driver: 0, text: 'mq: a/y' }, { driver: 2, text: 'ua2' }, { driver: 1, text: 'opcua_server', all: true } ], 'the all-tags server after the rows naming it');
  deq(b.get('ok'), [ { driver: 0, text: 'mq: status', status: 'mq' } ]);
});

test('M navLinks: goto and popup actions of every screen, in panels and lists, a missing screen marked', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.st.screens.push({ file: 'screens/b.json', data: { name: 'b', children: [ { type: 'panel', children: [ { type: 'button', id: 'back_btn', on_click: [ { action: 'set', tag: 'x', value: 1 }, { action: 'goto', screen: 'main' } ] } ] } ] } });
  M.screen().children = [ { type: 'button', text: 'Next', on_click: { action: 'goto', screen: 'b' } }, { type: 'button', text: 'Help', on_long_press: { action: 'popup', screen: 'help' } } ];
  const l = JSON.parse(JSON.stringify(M.navLinks()));
  assert.deepEqual(l.map(x => [x.from, x.to, x.kind, x.path, x.ev, x.text, x.missing]), [
    [0, 'b', 'goto', [0], 'on_click', 'Next', false],
    [0, 'help', 'popup', [1], 'on_long_press', 'Help', true],
    [1, 'main', 'goto', [0, 0], 'on_click', 'back_btn', false],
  ]);
});

test('bug hunt: a tag rename reaches simulation, bar charts, sim driver conditions and recipe items written as objects', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  const p = M.st.project;
  p.tags = [ { name: 'cnt', type: 'int' }, { name: 'run', type: 'bool' }, { name: 'sp', type: 'int' } ];
  p.simulation = { items: [ { tag: 'cnt', mode: 'follow', target: 'sp', when: { tag: 'run', eq: true } } ] };
  p.drivers = [ { type: 'sim', items: [ { tag: 'cnt', mode: 'counter', when: 'run' } ] } ];
  p.recipes = { books: [ { name: 'b', items: [ { tag: 'sp', label: 'Setpoint', unit: 'rpm' }, 'run' ], recipes: [ { name: 'r', values: { sp: 5 } } ] } ] };
  M.screen().children = [ { type: 'bar_chart', group: 'g', tag: 'cnt' } ];
  M.renameTag(0, 'count'); M.renameTag(1, 'running'); M.renameTag(2, 'setpoint');
  assert.deepEqual(JSON.parse(JSON.stringify(p.simulation.items[0])), { tag: 'count', mode: 'follow', target: 'setpoint', when: { tag: 'running', eq: true } });
  assert.equal(p.drivers[0].items[0].when, 'running');
  assert.equal(M.screen().children[0].tag, 'count');
  assert.deepEqual(JSON.parse(JSON.stringify(p.recipes.books[0].items)), [ { tag: 'setpoint', label: 'Setpoint', unit: 'rpm' }, 'running' ]);
  assert.deepEqual(JSON.parse(JSON.stringify(p.recipes.books[0].recipes[0].values)), { setpoint: 5 });
  // recipe items as objects: their tags, CSV, and editing the list keeps label and unit
  assert.deepEqual(M.itemTags(p.recipes.books[0]), ['setpoint', 'running']);
  assert.equal(M.recipesCsv(0).split('\n')[0], 'name,setpoint,running');
  M.setRecipeItems(p.recipes.books[0], ['running', 'setpoint', 'count']);
  assert.deepEqual(JSON.parse(JSON.stringify(p.recipes.books[0].items)), [ 'running', { tag: 'setpoint', label: 'Setpoint', unit: 'rpm' }, 'count' ]);
});

test('bug hunt: a screen rename follows popup / close / schedule actions, refuses a name in use, cleans the name', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.st.screens.push({ file: 'screens/d.json', data: { name: 'detail', popup: true, children: [ { type: 'button', on_click: { action: 'close', screen: 'detail' } } ] } });
  M.st.screens.push({ file: 'screens/t.json', data: { name: 'trend', children: [] } });
  M.screen().children = [ { type: 'button', on_click: [ { action: 'popup', screen: 'detail' }, { action: 'goto', screen: 'trend' } ] } ];
  M.st.project.schedules = [ { name: 's', at: '08:00', do: { action: 'goto', screen: 'trend' } } ];
  assert.equal(M.renameScreen(1, 'more'), true);
  assert.equal(M.screen().children[0].on_click[0].screen, 'more');
  assert.equal(M.st.screens[1].data.children[0].on_click.screen, 'more');
  assert.equal(M.renameScreen(2, 'my trend/../x'), true);
  assert.equal(M.st.screens[2].data.name, 'my_trend____x');
  assert.equal(M.st.project.schedules[0].do.screen, 'my_trend____x');
  assert.equal(M.renameScreen(2, 'more'), false, 'another screen has that name');
  assert.equal(M.st.screens[2].data.name, 'my_trend____x');
});

test('bug hunt: CSV round trips - a quoted comma in a tag init, a leading apostrophe, the columns a table does not show', () => {
  const { M, SCHEMA } = load();
  M.newProject('T', 800, 480);
  M.st.project.tags = [ { name: 'msg', type: 'string', init: 'hello, world' }, { name: 'n', type: 'int', init: 3 } ];
  const r = M.importTags(M.exportTags());
  assert.deepEqual(JSON.parse(JSON.stringify(r.errors)), []);
  assert.equal(M.st.project.tags[0].init, 'hello, world');
  // a recipe name that starts with an apostrophe keeps it
  M.st.project.recipes = { books: [ { name: 'b', items: ['n'], recipes: [ { name: "'Special", values: { n: 1 } } ] } ] };
  const rr = M.importRecipesCsv(0, M.recipesCsv(0));
  assert.deepEqual(JSON.parse(JSON.stringify(rr.errors)), []);
  assert.equal(M.st.project.recipes.books[0].recipes[0].name, "'Special");
  // an alarm's delay / latch / sound are not columns of the table: they stay through an export and import
  const alarms = { items: [ { name: 'hi', tag: 'n', condition: 'gt', value: 5, severity: 'warning', delay_ms: 2000, latch: true, sound: 'beep' } ] };
  const cols = [ { k: 'name', t: 'text' }, { k: 'tag', t: 'tag' }, { k: 'condition', t: 'text' }, { k: 'value', t: 'text' }, { k: 'severity', t: 'text' } ];
  M.importRows(alarms, 'items', cols, M.exportRows(alarms.items, cols));
  assert.equal(alarms.items[0].delay_ms, 2000);
  assert.equal(alarms.items[0].latch, true);
  assert.equal(alarms.items[0].sound, 'beep');
});

test('bug hunt: renaming a data log group renames its trends, bar charts, log views, sample calls and uploads', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.st.project.uploads = [ { name: 'u', logs: ['data:process', 'alarms'] } ];
  M.screen().children = [ { type: 'trend', group: 'process' }, { type: 'bar_chart', group: 'process' }, { type: 'log_view', group: 'other' },
    { type: 'button', on_click: [ { action: 'call', fn: 'data_log.sample', arg: 'process' }, { action: 'call', fn: 'data_log.export', arg: 'process,out.csv' } ] } ];
  M.mutate(() => M.renameDataLogGroupRefs('process', 'line'));
  const c = M.screen().children;
  assert.deepEqual([c[0].group, c[1].group, c[2].group], ['line', 'line', 'other']);
  assert.equal(c[3].on_click[0].arg, 'line');
  assert.equal(c[3].on_click[1].arg, 'line,out.csv');
  assert.deepEqual(JSON.parse(JSON.stringify(M.st.project.uploads[0].logs)), ['data:line', 'alarms']);
});

test('tag names: no dot (a rename to one is refused); a type change converts the init', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.st.project.tags = [ { name: 'speed', type: 'int', init: 5, min: 0, max: 10 } ];
  assert.equal(M.renameTag(0, 'line1.speed'), -1);
  assert.equal(M.st.project.tags[0].name, 'speed');
  assert.equal(M.renameTag(0, 'line1 speed'), -1);
  assert.ok(M.renameTag(0, 'line1_speed') >= 0);
  assert.equal(M.st.project.tags[0].name, 'line1_speed');
  assert.equal(M.importTags('a.b,int\n').errors.length, 1);
  assert.ok(M.problems().every(p => !/a tag name is letters/.test(p.text)));
  M.st.project.tags.push({ name: 'old.name', type: 'int' });
  assert.ok(M.problems().some(p => /"old\.name": a tag name is letters/.test(p.text)));
  const t = M.st.project.tags[0];
  M.setTagType(t, 'string');
  assert.equal(t.init, '5'); assert.equal(t.min, undefined);
  M.setTagType(t, 'float');
  assert.equal(t.init, 5);
  t.init = 'x'; M.setTagType(t, 'int');
  assert.equal(t.init, undefined);
});

test('bug hunt 2: a new screen never takes the file of another, also in other case letters', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.st.screens.push({ file: 'screens/trend.json', data: { name: 'trend', children: [] } });
  assert.equal(M.renameScreen(1, 'trend_old'), true);              // its file stays screens/trend.json
  assert.equal(M.addScreen('trend'), true);
  const files = M.st.screens.map(s => s.file.toLowerCase());
  assert.equal(new Set(files).size, files.length, 'no file twice: ' + files.join(', '));
  assert.equal(M.addScreen('MAIN'), false, '"MAIN" next to "main" (one file on Windows)');
  assert.equal(M.renameScreen(1, 'Main'), false);
  const d = M.duplicateScreen(0, 'TREND');
  const files2 = M.st.screens.map(s => s.file.toLowerCase());
  assert.equal(new Set(files2).size, files2.length);
});

test('bug hunt 2: duplicate offsets widgets without x / y; paste into a flex panel drops x / y; reparent keeps the drawn place', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.screen().children = [ { type: 'label', text: 'zero' }, { type: 'panel', x: 300, y: 200, w: 200, h: 100, children: [] },
    { type: 'panel', flex: 'row', children: [] }, { type: 'label', x: 320, y: 230, text: 'in' } ];
  M.st.sel = [0]; M.st.more = [];
  M.duplicateSelection();
  assert.deepEqual([M.screen().children[1].x, M.screen().children[1].y], [10, 10]);
  M.st.sel = [3]; M.paste([ { type: 'label', x: 5, y: 6, text: 'p' } ]);
  const flexKid = M.screen().children[3].children[0];
  assert.equal(flexKid.x, undefined); assert.equal(flexKid.y, undefined);
  // "in" (index 4) into the panel before it (index 3 = the flex one) - use the plain panel: move "in" after it first
  M.screen().children = [ { type: 'panel', x: 300, y: 200, w: 200, h: 100, children: [] }, { type: 'label', x: 320, y: 230, text: 'in' } ];
  M.reparentWidget([1], 'in', { x: 6, y: 16 });
  assert.deepEqual(JSON.parse(JSON.stringify(M.screen().children[0].children[0])), { type: 'label', x: 6, y: 16, text: 'in' });
  M.reparentWidget([0, 0], 'out', { x: 320, y: 230 });
  assert.deepEqual([M.screen().children[1].x, M.screen().children[1].y], [320, 230]);
});

test('problems: "Add tag" once per tag, of the type its uses ask for', () => {
  // (a text field got int - "A123" could not be stored; the same tag was int on one row and bool on another)
  const { M } = load();
  M.st.project = { tags: [], screens: ['screens/a.json'] };
  M.st.screens = [{ file: 'screens/a.json', data: { name: 'a', children: [
    { type: 'textarea', bind: 'lot_no' },
    { type: 'switch', bind: 'pump_on' },
    { type: 'label', bind: { text: { tag: 'speed', format: '%d rpm' } } },
    { type: 'panel', bind: { bg_color: { tag: 'motor', map: { 0: '#000' } } } },
    { type: 'led', bind: 'motor' } ] } }];
  const offers = M.problems().filter(p => p.addTag).map(p => p.addTag.name + ':' + p.addTag.type);
  deq(offers, ['lot_no:string', 'pump_on:bool', 'speed:int', 'motor:bool']);
});

test('I18N: a reason after "Deploy failed: " is translated too, names in a message are not', () => {
  // (a screen "Alarm list" was shown as 「アラーム一覧」, a tag "running" as 「実行中」; the device's reason stayed English)
  const ctx = vm.createContext({ console, navigator: { language: 'ja-JP' } });
  for (const f of ['i18n.js', 'i18n_ja.js']) vm.runInContext(fs.readFileSync(path.join(JS_DIR, f), 'utf8'), ctx, { filename: f });
  const I18N = vm.runInContext('I18N', ctx);
  I18N.init();
  I18N.lang = 'ja';
  assert.match(I18N.t('Deploy failed: nobody accepted this designer at the device in time'), /^デプロイに失敗しました: 時間内に/);
  assert.equal(I18N.t('unknown screen "Alarm list" (goto)'), '存在しない画面「Alarm list」(goto)');
  assert.equal(I18N.t('unknown tag "running" (visible)'), '未定義のタグ「running」(表示)');   // (the place is said in Japanese: round 6 L3)
  assert.equal(I18N.t('schedule "night": set without a tag'), 'スケジュール "night": set にタグが選ばれていません');
});

test('problems: what --check finds in alarms and schedules, the designer finds too', () => {
  const { M } = load();
  M.st.project = { tags: [{ name: 'v', type: 'float' }], screens: [],
    alarms: { items: [{ name: 'hi', tag: 'v', condition: 'gt', value: 1, delay_ms: -1, deadband: -2 }] },
    schedules: [{ name: 's', at: '08:00', do: [{ action: 'set' }, { action: 'goto' }] }] };
  const texts = M.problems().map(p => p.text);
  assert.ok(texts.includes('alarm "hi": delay_ms -1: 0 or more'));
  assert.ok(texts.includes('alarm "hi": deadband -2: 0 or more'));
  assert.ok(texts.includes('schedule "s": set without a tag'));
  assert.ok(texts.includes('schedule "s": goto without a screen'));
  assert.ok(!texts.some(t => /undefined/.test(t)));
});

test('problems: set / toggle / inc / dec without a tag in a widget\'s event or the scanner\'s on_scan - as --check ("+ action" adds a set with an empty tag)', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.st.project.tags = [{ name: 'b', type: 'bool' }];
  M.st.project.scanner = { on_scan: [{ action: 'inc' }] };
  M.screen().children = [{ type: 'button', on_click: [{ action: 'set', tag: '', value: true }, { action: 'Toggle' }, { action: 'set', tag: 'b', value: true }],
    on_release: { action: 'dec', tag: '' } }];
  const found = M.problems().filter(p => /no tag$/.test(p.text));
  deq(found.map(p => p.text).sort(), ['on_click (set): no tag', 'on_click (toggle): no tag', 'on_release (dec): no tag', 'scanner: on_scan (inc): no tag']);
  const at = found.find(p => p.text === 'on_click (set): no tag');
  deq([at.screen, at.path], [0, [0]]);
  // in Japanese
  const ctx = vm.createContext({ console, navigator: { language: 'ja-JP' } });
  for (const f of ['i18n.js', 'i18n_ja.js']) vm.runInContext(fs.readFileSync(path.join(JS_DIR, f), 'utf8'), ctx, { filename: f });
  const I18N = vm.runInContext('I18N', ctx);
  I18N.init();
  assert.equal(I18N.t('on_click (set): no tag'), 'on_click (set): 書き込むタグが選ばれていません');
  assert.equal(I18N.t('scanner: on_scan (inc): no tag'), 'スキャナー: on_scan (inc): 書き込むタグが選ばれていません');
});

// ---------------------------------------------------------------- tags from a PLC file (plc_import.js)
function loadPlc() {
  const g = load();
  const ctx = vm.createContext({ console });
  for (const f of ['util.js', 'plc_import.js']) vm.runInContext(fs.readFileSync(path.join(JS_DIR, f), 'utf8'), ctx, { filename: f });
  g.PLCI = vm.runInContext('PLCI', ctx);
  return g;
}
const plcFile = f => fs.readFileSync(path.join(__dirname, 'plc', f), 'utf8');
const ok = r => r.items.filter(it => !it.reason);

test('PLCI.xml reads elements, attributes, CDATA and entities', () => {
  const { PLCI } = loadPlc();
  const r = PLCI.xml('<?xml version="1.0"?><!-- c --><a x="1 &amp; 2" y=\'q\'><b/><ns:c>t &lt;x&gt; <![CDATA[<raw>]]></ns:c></a>');
  assert.equal(r.name, 'a');
  deq(r.attrs, { x: '1 & 2', y: 'q' });
  assert.equal(r.children.length, 2);
  assert.equal(r.children[1].name, 'c');
  assert.equal(r.children[1].text, 't <x> <raw>');
  assert.throws(() => PLCI.xml('<a><b></a>'));
  assert.throws(() => PLCI.xml('<a>'));
  assert.equal(PLCI.tagName('Program:Main.Count'), 'Main_Count');
  assert.equal(PLCI.tagName('Values[1,2]'), 'Values_1_2');
  assert.equal(PLCI.tagName('Start button'), 'Start_button');
  assert.equal(PLCI.tagName('1st'), '_1st');
  assert.equal(PLCI.tagName('温度'), 'tag');
});

test('PLCI: an L5X gives enip rows - UDT members, TIMER, arrays, program tags; what it cannot read has a reason', () => {
  const { PLCI, U } = loadPlc();
  const r = PLCI.parse(plcFile('line1.L5X'), 'line1.L5X');
  assert.equal(r.format, 'l5x'); assert.equal(r.driver, 'enip'); assert.equal(r.error, '');
  const by = Object.fromEntries(r.items.map(it => [it.plc, it]));
  deq(by.Tank_Level, { name: 'Tank_Level', plc: 'Tank_Level', type: 'float', dtype: 'real', addr: 'Tank_Level', access: '', comment: 'Level of tank 1 (%)' });
  assert.equal(by.Max_Speed.access, 'ro');                       // a constant
  assert.equal(by['Motor1.Fault'].access, 'ro');                 // a member that is Read Only
  assert.equal(by['Motor1.Run'].type, 'bool');                   // a BIT member (the hidden SINT is not listed)
  assert.ok(!r.items.some(it => /ZZZZ/.test(it.plc)));
  assert.equal(by['Setpoints[2]'].name, 'Setpoints_2');
  assert.equal(by['Fill_Timer.PRE'].dtype, 'dint');
  assert.equal(by['Program:MainProgram.Count'].comment, 'Bottles & caps');
  assert.equal(by['Program:MainProgram.Count'].name, 'MainProgram_Count');
  for (const n of ['Secret', 'Start_PB', 'Axis1', 'History']) assert.ok(by[n].reason, n + ' has a reason');
  for (const it of ok(r)) assert.ok(U.enipAddress(it.addr), it.addr + ' is an enip address');
});

test('PLCI: a TIA Portal tag table (XML and the table as text) gives s7 rows', () => {
  const { PLCI, U } = loadPlc();
  const x = PLCI.parse(plcFile('tags_tia.xml'), 'tags.xml');
  assert.equal(x.format, 'tia'); assert.equal(x.driver, 's7');
  deq(ok(x).map(it => [it.name, it.type, it.dtype, it.addr, it.access]),
    [['Start_button', 'bool', 'bool', 'I0.0', ''], ['Speed', 'int', 'int16', 'MW10', 'ro'], ['Temperature', 'float', 'float', 'MD20', ''], ['Lamp', 'bool', 'bool', 'Q0.1', '']]);
  assert.equal(ok(x)[0].comment, 'Green button on the panel');
  assert.match(x.items.find(it => it.plc === 'Big').reason, /LReal/);
  assert.match(x.items.find(it => it.plc === 'Analog_In').reason, /I, Q, M/);
  assert.ok(!x.items.some(it => it.plc === 'MAX_ITEMS'));         // a user constant is not a tag
  const t = PLCI.parse(plcFile('tags_tia.txt'), '');
  assert.equal(t.format, 'tia');
  deq(ok(t).map(it => [it.name, it.dtype, it.addr, it.access, it.comment]), [['Motor_On', 'bool', 'Q0.0', '', 'Motor contactor'], ['Counter', 'int32', 'MD100', 'ro', '']]);
  for (const it of ok(x).concat(ok(t))) assert.ok(U.s7Address(it.addr), it.addr + ' is an s7 address');
});

test('PLCI: GX Works labels and device comments give slmp rows', () => {
  const { PLCI, U } = loadPlc();
  const g = PLCI.parse(plcFile('gx3_labels.csv'), 'labels.csv');
  assert.equal(g.format, 'gxworks'); assert.equal(g.driver, 'slmp');
  const by = Object.fromEntries(g.items.map(it => [it.plc, it]));
  deq([by.StartPB.type, by.StartPB.addr, by.StartPB.comment], ['bool', 'X0', 'Start push button']);
  deq([by.Total.dtype, by.Temp.dtype, by.Lot.dtype, by.Lot.length], ['int32', 'float', 'string', 16]);
  deq(['Levels[0]', 'Levels[1]', 'Levels[2]'].map(n => by[n].addr), ['D200', 'D201', 'D202']);
  deq([by.Alarm3.type, by.Alarm3.addr], ['bool', 'D10.3']);
  assert.equal(by.Out.addr, 'Y1F');                               // X / Y are hexadecimal
  assert.match(by.Work.reason, /no device/);
  const c = PLCI.parse(plcFile('gx2_comments.txt'), '');
  deq(c.items.map(it => [it.name, it.type, it.addr, it.comment]), [['M0', 'bool', 'M0', '運転'], ['D500', 'int', 'D500', '目標値'], ['X10', 'bool', 'X10', '非常停止']]);
  for (const it of ok(g).concat(ok(c))) assert.ok(U.slmpAddress(it.addr), it.addr + ' is an slmp address');
  assert.match(PLCI.parse('hello', '').error, /Not a file/);
  assert.match(PLCI.parse('<a><b></a>', 'x.l5x').error, /does not close/);
});

test('M.importPlc makes tags and map rows in one undo step; names that clash get _2; a second import updates', () => {
  const { M, PLCI } = loadPlc();
  M.newProject('T', 800, 480);
  M.st.project.tags = [{ name: 'Speed', type: 'float', init: 1.5 }, { name: 'Lamp', type: 'bool' }];
  M.st.project.drivers = [{ type: 'modbus_tcp', map: [{ tag: 'Lamp', area: 'coil', addr: 0 }] }];
  const items = PLCI.parse(plcFile('tags_tia.xml'), 'x.xml').items;
  const undo = M.st.undo.length;
  const r = M.importPlc('s7', -1, items);
  assert.equal(M.st.undo.length, undo + 1);
  deq([r.driver, r.added, r.updated, r.rows], [1, 3, 1, 4]);
  deq(r.renamed, [['Lamp', 'Lamp_2']]);                           // Lamp is read by the Modbus driver
  const d = M.st.project.drivers[1];
  assert.equal(d.type, 's7'); assert.equal(d.host, '192.168.0.1');
  deq(d.map, [{ tag: 'Start_button', addr: 'I0.0', dtype: 'bool' }, { tag: 'Speed', addr: 'MW10', dtype: 'int16', access: 'ro' },
    { tag: 'Temperature', addr: 'MD20', dtype: 'float' }, { tag: 'Lamp_2', addr: 'Q0.1', dtype: 'bool' }]);
  const speed = M.st.project.tags.find(t => t.name === 'Speed');
  deq(speed, { name: 'Speed', type: 'int', init: 1.5 });          // the type follows the PLC
  assert.equal(M.st.project.tags.find(t => t.name === 'Start_button').comment, 'Green button on the panel');
  // again into the same driver: rows replaced (a scale set by hand stays), nothing doubled
  d.map[1].scale = 0.1;
  const r2 = M.importPlc('s7', 1, items);
  deq([r2.added, r2.updated, r2.rows, d.map.length], [0, 4, 4, 4]);
  deq(d.map[1], { tag: 'Speed', addr: 'MW10', dtype: 'int16', access: 'ro', scale: 0.1 });
  M.undo(); M.undo();
  assert.equal(M.st.project.drivers.length, 1);
  assert.equal(M.st.project.tags.length, 2);
  // nothing importable: nothing changes
  const r3 = M.importPlc('s7', -1, items.filter(it => it.reason));
  assert.equal(r3.rows, 0); assert.equal(M.st.project.drivers.length, 1);
  // read only: every row ro
  M.importPlc('s7', -1, items, true);
  deq(M.st.project.drivers[1].map.map(r => r.access), ['ro', 'ro', 'ro', 'ro']);
});

test('PLCI: PLCopen XML (CODESYS) gives opcua_client rows - GVLs, structs, enums, arrays, programs; the node id from a pattern', () => {
  const { PLCI, M } = loadPlc();
  const r = PLCI.parse(plcFile('line2_codesys.xml'), 'line2.xml');
  assert.equal(r.format, 'plcopen'); assert.equal(r.driver, 'opcua_client'); assert.equal(r.error, '');
  const by = Object.fromEntries(r.items.map(it => [it.plc, it]));
  deq(by['GVL.Speed'], { name: 'GVL_Speed', plc: 'GVL.Speed', type: 'int', dtype: '', addr: 'ns=4;s=|var|CODESYS Control Win V3 x64.Application.GVL.Speed', access: '', comment: 'Line speed' });
  assert.equal(r.items.filter(it => it.plc === 'GVL.Speed').length, 1);   // the list is in the file twice
  deq(['GVL.Lot', 'GVL.Setpoints[3]', 'GVL.Motor.Run', 'GVL.Mode', 'PLC_PRG.Count'].map(n => by[n].type), ['string', 'float', 'bool', 'int', 'int']);
  assert.equal(by['GVL.Motor.Run'].comment, 'Running');
  assert.equal(by['GVL_Const.MaxSpeed'].access, 'ro');
  for (const n of ['GVL.History', 'GVL.Ptr', 'PLC_PRG.Timer1']) assert.ok(by[n].reason, n + ' has a reason');
  assert.ok(!r.items.some(it => /Inner/.test(it.plc)), 'a function block is not a place of variables');
  const k = PLCI.parse(plcFile('line2_codesys.xml'), '', { node: 'nsu=urn:x;s={name}' });
  assert.equal(k.items.find(it => it.plc === 'GVL.Setpoints[2]').addr, 'nsu=urn:x;s=Setpoints[2]');
  // into an OPC UA client: rows name the node; not read only = rw (its rows only read without access)
  M.newProject('T', 800, 480);
  M.importPlc('opcua_client', -1, r.items.filter(it => it.plc === 'GVL.Speed' || it.plc === 'GVL_Const.MaxSpeed'));
  deq(M.st.project.drivers[0].map, [{ tag: 'GVL_Speed', node: by['GVL.Speed'].addr, access: 'rw' }, { tag: 'GVL_Const_MaxSpeed', node: by['GVL_Const.MaxSpeed'].addr, access: 'ro' }]);
  M.importPlc('opcua_client', 0, [by['GVL.Speed']], true);     // (again: a row that is there keeps its access)
  assert.equal(M.st.project.drivers[0].map[0].access, 'rw');
});

test('M procedure of an alarm: steps added, moved, removed; empty fields dropped; the procedure goes with its last step', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  const a = { name: 'hot', tag: 't' };
  M.st.project.alarms = { items: [a] };
  assert.equal(M.procedureSteps(a), 0);
  M.addProcedureStep(a);
  M.setProcedureStep(a, 0, 'text', 'Open valve V-3\r\nslowly');
  M.addProcedureStep(a);
  M.setProcedureStep(a, 1, 'image', 'assets/f2.png');
  M.setProcedureContact(a, '  ext. 123 ');
  deq(a.procedure, { steps: [{ text: 'Open valve V-3\nslowly' }, { image: 'assets/f2.png' }], contact: 'ext. 123' });
  assert.equal(M.procedureSteps(a), 2);
  M.moveProcedureStep(a, 1, -1);
  deq(a.procedure.steps.map(s => s.image || s.text), ['assets/f2.png', 'Open valve V-3\nslowly']);
  M.moveProcedureStep(a, 0, -1);                                 // (nowhere to go: unchanged)
  assert.equal(a.procedure.steps[0].image, 'assets/f2.png');
  a.procedure.steps.push('a step written as a text');            // (the runtime takes a text as a step too)
  M.removeProcedureStep(a, 0);
  deq(a.procedure.steps, [{ text: 'Open valve V-3\nslowly' }, { text: 'a step written as a text' }]);
  M.removeProcedureStep(a, 0); M.removeProcedureStep(a, 0);
  deq(a.procedure, { contact: 'ext. 123' });
  M.setProcedureContact(a, '');
  assert.equal(a.procedure, undefined);
  const n = M.st.undo.length;
  M.undo();
  assert.equal(M.st.undo.length, n - 1);
  assert.equal(M.st.project.alarms.items[0].procedure.contact, 'ext. 123');
});

// ---------------------------------------------------------------- what changed (compare.js)
function loadCmp() {
  const ctx = vm.createContext({ console });
  for (const f of ['util.js', 'compare.js']) vm.runInContext(fs.readFileSync(path.join(JS_DIR, f), 'utf8'), ctx, { filename: f });
  return vm.runInContext('CMP', ctx);
}
const ver = (project, screens) => ({ project: JSON.stringify(project), screens: screens.map(([name, data, file]) => ({ name, file: file || 'screens/' + name + '.json', text: JSON.stringify(data), image: '' })) });

test('CMP.screens: changed by the screen, by its template, by a project setting that changes every look; added, removed; formatting is no change', () => {
  const CMP = loadCmp();
  const p = { theme: { dark: true }, tags: [{ name: 'a', type: 'int' }] };
  const frame = { name: 'frame', children: [{ type: 'label', text: 'Title' }] };
  const main = { name: 'main', template: 'frame', children: [{ type: 'button', x: 10, text: 'Go' }] };
  const old = ver(p, [['frame', frame], ['main', main], ['other', { name: 'other', children: [] }], ['gone', { name: 'gone' }]]);
  // the same screen written another way (key order, comments): no change
  const same = ver(p, [['frame', frame], ['main', main], ['other', { name: 'other', children: [] }], ['gone', { name: 'gone' }]]);
  same.screens[1].text = '{ "children": [ { "text": "Go", "x": 10, "type": "button" } ], // a comment\n "template": "frame", "name": "main" }';
  deq(CMP.screens(old, same).map(s => s.state), ['same', 'same', 'same', 'same']);
  // the template changed: main changes with it; a new screen; one gone; one moved button
  const nw = ver(p, [['frame', { name: 'frame', children: [{ type: 'label', text: 'Title 2' }] }], ['main', main],
    ['other', { name: 'other', children: [{ type: 'led' }] }], ['added', { name: 'added' }]]);
  deq(CMP.screens(old, nw).map(s => [s.name, s.state, s.why]),
    [['frame', 'changed', ['screen']], ['main', 'changed', ['template frame']], ['other', 'changed', ['screen']], ['added', 'added', []], ['gone', 'removed', []]]);
  // a theme or a tag's start value: every screen may look different
  const themed = ver(Object.assign({}, p, { theme: { dark: false } }), [['frame', frame], ['main', main], ['other', { name: 'other', children: [] }], ['gone', { name: 'gone' }]]);
  deq(CMP.screens(old, themed).map(s => s.why), [['theme'], ['theme'], ['theme'], ['theme']]);
  // a new tag changes no look; another start value of a tag may
  const moreTags = ver(Object.assign({}, p, { tags: p.tags.concat([{ name: 'b', type: 'bool' }]) }), [['frame', frame], ['main', main], ['other', { name: 'other', children: [] }], ['gone', { name: 'gone' }]]);
  deq(CMP.screens(old, moreTags).map(s => s.state), ['same', 'same', 'same', 'same']);
  const initChanged = ver(Object.assign({}, p, { tags: [{ name: 'a', type: 'int', init: 5 }] }), [['frame', frame], ['main', main], ['other', { name: 'other', children: [] }], ['gone', { name: 'gone' }]]);
  deq(CMP.screens(old, initChanged).map(s => s.why), [['tags'], ['tags'], ['tags'], ['tags']]);
});

test('CMP.changes: tags, alarms, drivers (settings and map rows), scripts, users without their secrets, other keys, texts', () => {
  const CMP = loadCmp();
  const a = { title: 'A', tags: [{ name: 't', type: 'int', init: 0 }, { name: 'gone', type: 'bool' }],
    alarms: { ack_level: 1, items: [{ name: 'hot', tag: 't', condition: 'gt', value: 80 }] },
    drivers: [{ type: 'slmp', host: '10.0.0.1', map: [{ tag: 't', addr: 'D100' }] }],
    scripts: [{ name: 's', code: 'x = 1' }], users: { list: [{ name: 'op', level: 1, pin: '1111' }] }, texts: { hi: { en: 'Hi' } } };
  const b = { title: 'B', tags: [{ name: 't', type: 'float', init: 0 }, { name: 'new', type: 'int' }],
    alarms: { ack_level: 2, items: [{ name: 'hot', tag: 't', condition: 'gt', value: 90 }, { name: 'cold', tag: 't' }] },
    drivers: [{ type: 'slmp', host: '10.0.0.2', map: [{ tag: 't', addr: 'D100' }, { tag: 'new', addr: 'D102' }] }, { type: 'mqtt', host: 'b' }],
    scripts: [{ name: 's', code: 'x = 2' }], users: { list: [{ name: 'op', level: 2, pin: '9999' }] }, texts: { hi: { en: 'Hello' }, bye: { en: 'Bye' } }, mail: { host: 'm' } };
  const c = CMP.changes(JSON.stringify(a), JSON.stringify(b));
  const has = (area, kind, name, detail) => c.some(x => x.area === area && x.kind === kind && x.name === name && (detail === undefined || x.detail === detail));
  assert.ok(has('tags', 'changed', 't', 'type: int → float'));
  assert.ok(has('tags', 'added', 'new'));
  assert.ok(has('tags', 'removed', 'gone'));
  assert.ok(has('alarms', 'changed', 'hot', 'value: 80 → 90'));
  assert.ok(has('alarms', 'added', 'cold'));
  assert.ok(has('alarms', 'changed', '(settings)', 'ack_level'));
  assert.ok(has('drivers', 'changed', 'slmp #1', 'host: 10.0.0.1 → 10.0.0.2, map: +1 rows'));
  assert.ok(has('drivers', 'added', 'mqtt #2'));
  assert.ok(has('scripts', 'changed', 's', 'code'));
  assert.ok(has('users', 'changed', 'op', 'level: 1 → 2, pin (changed)'));
  assert.ok(!JSON.stringify(c).includes('9999') && !JSON.stringify(c).includes('1111'), 'no PIN in the list');
  assert.ok(has('project', 'changed', 'title'));
  assert.ok(has('project', 'added', 'mail'));
  assert.ok(has('texts', 'changed', '2 id(s)', 'bye, hi'));
  deq(CMP.changes(JSON.stringify(a), JSON.stringify(a)), []);
});

test('CMP.boxes: the cells that differ, joined into rectangles; small differences in colour are none', () => {
  const CMP = loadCmp();
  const w = 64, h = 32, img = () => new Uint8ClampedArray(w * h * 4).fill(40);
  const a = img(), b = img();
  const put = (x, y, v) => { const i = (y * w + x) * 4; b[i] = v; b[i + 1] = v; b[i + 2] = v; };
  deq(CMP.boxes(a, b, w, h), []);
  put(3, 3, 50);                                            // within the tolerance
  deq(CMP.boxes(a, b, w, h), []);
  put(3, 3, 255); put(9, 4, 255);                           // two cells side by side: one rectangle
  put(60, 30, 0);                                           // another, apart
  deq(CMP.boxes(a, b, w, h), [{ x: 0, y: 0, w: 16, h: 8 }, { x: 56, y: 24, w: 8, h: 8 }]);
});

test('PLCI: a small file that names millions of tags (arrays in arrays) stops with what to do, without running out of memory', () => {
  const { PLCI } = loadPlc();
  const l5x = '<RSLogix5000Content><Controller Name="C"><DataTypes>'
    + '<DataType Name="A"><Members><Member Name="m" DataType="DINT" Dimension="1000" ExternalAccess="Read/Write"/></Members></DataType>'
    + '<DataType Name="B"><Members><Member Name="a" DataType="A" Dimension="1000" ExternalAccess="Read/Write"/></Members></DataType>'
    + '</DataTypes><Tags><Tag Name="t" TagType="Base" DataType="B" Dimensions="1000" ExternalAccess="Read/Write"/></Tags></Controller></RSLogix5000Content>';
  const t0 = Date.now();
  const r = PLCI.parse(l5x, 'bomb.L5X');
  assert.match(r.error, /more than 100000 tags/);
  assert.equal(r.items.length, 0);
  assert.ok(Date.now() - t0 < 5000, 'quickly');
});

test('M.problems: risky PLC driver settings - no write_ranges with writable rows, allow_system_write (review 3 SAF-4)', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.st.project.tags = [{ name: 'a', type: 'int' }];
  M.st.project.drivers = [{ type: 'slmp', name: 'plc', host: 'h', map: [{ tag: 'a', addr: 'D100' }] }];
  let texts = M.problems().map(p => p.text);
  assert.ok(texts.some(t => t.startsWith('plc: no write_ranges')));
  M.st.project.drivers[0].map[0].access = 'ro';                     // nothing written: nothing to say
  assert.ok(!M.problems().some(p => p.text.startsWith('plc: no write_ranges')));
  M.st.project.drivers[0].allow_system_write = true;
  assert.ok(M.problems().some(p => p.text.startsWith('plc: allow_system_write')));
});

test('M.problems: an OPC UA server that lets anybody write (security none + allow_insecure_write) is said; the fields are in the schema (review 4 SEC6, SAF4)', () => {
  const { M, SCHEMA } = load();
  M.newProject('T', 800, 480);
  M.st.project.tags = [{ name: 'a', type: 'int' }];
  M.st.project.drivers = [{ type: 'opcua_server', name: 'ua', security: 'none' }];
  assert.ok(!M.problems().some(p => p.text.startsWith('ua: allow_insecure_write')));     // read only: the hint and the runtime say it
  M.st.project.drivers[0].allow_insecure_write = true;
  const hit = M.problems().find(p => p.text.startsWith('ua: allow_insecure_write with "security": "none": anybody on the network can change the values'));
  assert.ok(hit);
  deq([hit.view, hit.index], ['drivers', 0]);
  const ctx = vm.createContext({ console, navigator: { language: 'ja-JP' } });
  for (const f of ['i18n.js', 'i18n_ja.js']) vm.runInContext(fs.readFileSync(path.join(JS_DIR, f), 'utf8'), ctx, { filename: f });
  const I18N = vm.runInContext('I18N', ctx);
  I18N.init();
  for (const t of [hit.text, 'OPC UA server on port 4840: anybody on the network can read the values (no security; writing is refused)',
    'the device is busy with another designer. Try again in a moment', 'the device is asking its operator about another designer. Try again afterwards',
    ...SCHEMA.drivers.opcua_server.fields.filter(f => f.k === 'allow_insecure_write' || f.k === 'security').map(f => f.hint),
    ...SCHEMA.drivers.mqtt.fields.filter(f => f.k === 'accept_retained').map(f => f.hint)]) assert.notEqual(I18N.t(t), t, t);
  assert.ok(I18N.named('accept_retained') && I18N.named('allow_insecure_write'));
  M.st.project.drivers[0].security = 'sign_encrypt';                                    // with security: the clients are known
  assert.ok(!M.problems().some(p => p.text.startsWith('ua: allow_insecure_write')));
  assert.ok(SCHEMA.drivers.opcua_server.fields.some(f => f.k === 'allow_insecure_write' && f.t === 'bool'));
  assert.ok(SCHEMA.drivers.mqtt.fields.some(f => f.k === 'accept_retained' && f.t === 'bool'));
  assert.ok(SCHEMA.drivers.mqtt.tables.find(t => t.key === 'subscribe').columns.some(c => c.k === 'accept_retained'));
});

test('M.addWidget at a place: a "100%" wide widget starts at the left edge; one its defaults align keeps that', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  const list = M.addWidget('alarm_list', [], { x: 340, y: 120 });
  deq([list.x, list.y, list.w], [0, 120, '100%']);
  const kb = M.addWidget('keyboard', [], { x: 356, y: 236 });
  deq([kb.align, kb.x, kb.y], ['bottom_mid', undefined, undefined]);
  const b = M.addWidget('button', [], { x: 50, y: 60 });
  deq([b.x, b.y], [50, 60]);
});

test('PLCI: a PLCopen node pattern without {path} or {name} is refused (every tag would get the same node)', () => {
  const { PLCI } = loadPlc();
  const r = PLCI.parse(plcFile('line2_codesys.xml'), 'x.xml', { node: 'ns=4;s=MyDevice' });
  assert.match(r.error, /needs \{path\} or \{name\}/);
  assert.equal(r.items.length, 0);
});

test('problems: a procedure without steps, a step without text or picture, a recipe table without a book', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.st.project.tags = [{ name: 't', type: 'int' }];
  M.st.project.alarms = { items: [{ name: 'a', tag: 't', procedure: { contact: 'x' } }, { name: 'b', tag: 't', procedure: { steps: [{ text: 'ok' }, {}] } }] };
  M.screen().children = [{ type: 'recipe_table' }];
  const texts = M.problems().map(p => p.text);
  assert.ok(texts.includes('alarm "a": the procedure has no steps (it is not shown)'));
  assert.ok(texts.includes('alarm "b": a step of the procedure has neither text nor picture'));
  assert.ok(texts.includes('recipe table: choose its recipe book (book)'));
});

test('M.importPlc again keeps the access chosen by hand for a row (read only or writable); new rows follow the choice', () => {
  const { M, PLCI } = loadPlc();
  M.newProject('T', 800, 480);
  const items = PLCI.parse(plcFile('gx3_labels.csv'), 'x.csv').items;
  M.importPlc('slmp', -1, items, true);
  const map = M.st.project.drivers[0].map, row = n => map.find(r => r.tag === n);
  assert.equal(row('Speed').access, 'ro');
  M.mutate(() => { row('Speed').access = 'rw'; });            // made writable by hand
  M.importPlc('slmp', 0, items, true);                         // again, "read only" ticked
  assert.equal(row('Speed').access, 'rw');
  M.mutate(() => { delete row('Speed').access; row('Out').access = 'ro'; });
  M.importPlc('slmp', 0, items, false);                        // again, not ticked: Out stays read only
  assert.equal(row('Out').access, 'ro');
  assert.equal(row('Speed').access, undefined);
});

// ---------------------------------------------------------------- review 3 (#393)
test('problems: keys a widget or a screen does not take (colour), unknown style properties - as hml_runtime --check (D-U11)', () => {
  const { M, SCHEMA } = load();
  M.newProject('T', 800, 480);
  const scr = M.screen();
  scr.colour = 'red';                                                    // a screen file: no such key
  scr.popup = false; scr._note = 'a comment'; scr['//'] = 'also one';    // known, and comments
  scr.children = [
    { type: 'label', text: 'a', colour: '#f00', style: { text_color: '#fff', colour: '#0f0' }, on_click: { action: 'back' } },
    { type: 'alarm_list', colors: { critical: '#f00' }, _id: 3, animate: 'blink' },   // colors: edited as JSON only
    { type: 'panel', children: [{ type: 'button', text: 'b', checkable: true, bind: 'x', level: 0, flex_grow: 1, scrollbar: 'off' }] },
    { type: 'gauge' },
  ];
  const texts = M.problems().filter(p => /unknown (key|style|widget)/.test(p.text)).map(p => [p.text, p.screen, p.path]);
  deq(texts, [
    ['unknown key "colour" (ignored by the runtime)', 0, []],
    ['unknown key "colour" (ignored by the runtime)', 0, [0]],
    ['style: unknown style property "colour"', 0, [0]],
    ['unknown widget type "gauge"', 0, [3]],
  ]);
  // one source: the lists are those of `hml_runtime --check` (src/check_schema.inc is made from schema.js)
  const S = readInc();
  deq(S.widget, SCHEMA.widgetKeys);
  deq(S.screen, SCHEMA.screenKeys);
  assert.ok(S.types.alarm_list.includes('colors'));
  assert.ok(S.actions.popup.includes('set'));
});

test('popup "set": tags with values, typed as the tag takes them; renamed and checked like the other tag uses (D-U15)', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.st.project.tags = [{ name: 'unit', type: 'int' }, { name: 'run', type: 'bool' }, { name: 'who', type: 'string' }, { name: 'sp', type: 'float' }];
  M.addScreen('detail');
  M.st.screens[1].data.popup = true;
  M.st.cur = 0;
  assert.equal(M.tagValue('unit', ' 2 '), 2);
  assert.equal(M.tagValue('sp', '1.5'), 1.5);
  assert.equal(M.tagValue('run', 'on'), true);
  assert.equal(M.tagValue('run', '0'), false);
  assert.equal(M.tagValue('who', ' 12 '), ' 12 ');                   // a string tag: the text as typed
  assert.equal(M.tagValue('nope', '3'), 3);                          // not defined: a number when it is one
  assert.equal(M.tagValue('nope', 'true'), true);
  assert.equal(M.tagValue('nope', 'abc'), 'abc');
  M.screen().children = [{ type: 'button', on_click: { action: 'popup', screen: 'detail', set: { unit: 2, ghost: 1, run: true } } }];
  assert.ok(M.problems().some(p => p.text === 'unknown tag "ghost" (popup set)'));
  M.renameTag(0, 'unit_no');
  deq(Object.keys(M.screen().children[0].on_click.set), ['unit_no', 'ghost', 'run']);   // renamed in its place
  deq(M.renameKey({ a: 1, b: 2, c: 3 }, 'b', 'x'), { a: 1, x: 2, c: 3 });
  deq(M.renameKey({ a: 1, b: 2 }, 'a', 'b'), { b: 1 });                // onto another key: that one goes
});

test('a trend or a bar chart makes its data log group from its tags, or adds the tags it misses (FR8)', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.st.project.tags = [{ name: 'temp', type: 'float' }, { name: 'press', type: 'float' }, { name: 'count', type: 'int' }];
  M.addWidget('trend', []);
  const tr = M.screen().children[0];
  assert.equal(M.recordWidgetTags([0]), '');                         // no tags yet: nothing to make
  assert.ok(M.problems().some(p => /^trend: choose a data log group/.test(p.text)));
  tr.tags = ['temp', { tag: 'press', color: '#e91e63' }];
  const undo = M.st.undo.length;
  assert.equal(M.recordWidgetTags([0]), 'trend');
  assert.equal(M.st.undo.length, undo + 1, 'one undo step');
  deq(M.st.project.data_log, { groups: [{ name: 'trend', trigger: 'interval', interval_ms: 1000, tags: ['temp', 'press'] }] });
  assert.equal(tr.group, 'trend');
  assert.ok(M.logOn('data_log'));
  assert.ok(!M.problems().some(p => /^trend:/.test(p.text)));
  tr.tags.push('count');                                             // a tag the group does not record yet: added
  assert.equal(M.recordWidgetTags([0]), 'trend');
  deq(M.st.project.data_log.groups[0].tags, ['temp', 'press', 'count']);
  // a second one gets a name of its own; a bar chart its one tag
  M.addWidget('trend', []);
  M.screen().children[1].tags = ['count'];
  assert.equal(M.recordWidgetTags([1]), 'trend2');
  M.addWidget('bar_chart', []);
  M.screen().children[2].tag = 'count';
  assert.equal(M.recordWidgetTags([2]), 'bars');
  deq(M.st.project.data_log.groups.map(g => [g.name, g.tags]), [['trend', ['temp', 'press', 'count']], ['trend2', ['count']], ['bars', ['count']]]);
  // a data log that was switched off is switched on again (its settings kept)
  M.st.project.data_log.enabled = false;
  M.screen().children[1].tags = ['temp'];
  M.recordWidgetTags([1]);
  assert.equal(M.st.project.data_log.enabled, undefined);
  M.undo();
  assert.equal(M.st.project.data_log.enabled, false);
});

test('I18N: the texts of review 3 (#393) have a Japanese form', () => {
  const ctx = vm.createContext({ console, navigator: { language: 'ja-JP' } });
  for (const f of ['i18n.js', 'i18n_ja.js']) vm.runInContext(fs.readFileSync(path.join(JS_DIR, f), 'utf8'), ctx, { filename: f });
  const I18N = vm.runInContext('I18N', ctx);
  I18N.init();
  assert.equal(I18N.t('unknown key "colour" (ignored by the runtime)'), '知らないキー「colour」（ランタイムは無視します）');
  assert.equal(I18N.t('style: unknown style property "colour"'), 'style: 知らないスタイル項目「colour」');
  assert.equal(I18N.t('unknown widget type "gauge"'), '知らない部品の種類「gauge」');
  assert.equal(I18N.t('unknown tag "ghost" (popup set)'), '未定義のタグ「ghost」(ポップアップを開く前に書き込む値)');
  assert.equal(I18N.f('Record {0} in "{1}"', 'temp', 'g'), 'temp も「g」で記録する');
  for (const t of ['New log group for these tags', '+ value', 'values written to tags before the popup opens (which unit the popup is for)',
    'trend: choose a data log group (group), or enter the tags and press "New log group for these tags": it records the tags the trend shows']) assert.notEqual(I18N.t(t), t, t);
  assert.equal(I18N.label('set'), '開く前に書き込む値');
});

// ---------------------------------------------------------------- review 4: SEC27 (images), SEC28 (what changed)
test('U.projectFileUrl: a picture is loaded from inside the project folder only - the list the runtime is tested with (review 4 SEC27)', () => {
  const { U, M } = load();
  const list = JSON.parse(fs.readFileSync(path.join(__dirname, '..', '..', '..', 'tests', 'assets', 'image_paths.json'), 'utf8'));
  assert.ok(list.outside.length >= 10 && list.inside.length >= 5);
  for (const dir of ['C:/work/line 1', '/home/me/line']) {
    for (const p of list.outside) {
      assert.equal(U.projectFileUrl(dir, p), '', 'outside: ' + p);
      assert.equal(M.pathLeavesProject(p), true, 'the library says the same: ' + p);
    }
    for (const p of list.inside) {
      const url = U.projectFileUrl(dir, p);
      assert.ok(url.startsWith(U.fileUrl(dir) + '/'), 'inside: ' + p + ' -> ' + url);
      assert.ok(!decodeURI(url).split('/').includes('..'), 'no step up in ' + url);
    }
  }
  // nothing to show: no project folder yet (a new project), no name, something that is no text
  for (const [dir, p] of [['', 'assets/x.png'], [null, 'assets/x.png'], ['C:/work', ''], ['C:/work', null], ['C:/work', { toString() { return '../x'; } }], ['C:/work', ['..', 'x']]])
    assert.equal(U.projectFileUrl(dir, p), '');
  // other ways to leave that a browser knows: an address with a scheme
  for (const p of ['file:///C:/Windows/win.ini', 'http://example.com/x.png', 'data:image/png;base64,AAAA', 'javascript:alert(1)', 'FILE://server/share/x.png'])
    assert.equal(U.projectFileUrl('C:/work', p), '', p);
});

test('the page makes the address of a file with U.projectFileUrl and nowhere else (review 4 SEC27)', () => {
  // every file of the page: U.fileUrl / "file://" is used by U.projectFileUrl only, so that no picture gets around the rule
  for (const f of fs.readdirSync(JS_DIR).filter(n => n.endsWith('.js'))) {
    const text = fs.readFileSync(path.join(JS_DIR, f), 'utf8');
    const uses = text.split('\n').filter(l => /fileUrl\(|file:\/\//.test(l) && !/^\s*\/\//.test(l)).map(l => l.trim().slice(0, 90));
    if (f === 'util.js') assert.equal(uses.length, 2, 'util.js: fileUrl itself and projectFileUrl: ' + uses.join(' | '));
    else assert.deepEqual(uses, [], f + ' makes a file address of its own');
  }
});

test('CMP.changes: a secret inside a setting that is an object or a list is not shown either (review 4 SEC28)', () => {
  const CMP = loadCmp();
  const a = { drivers: [{ type: 'mqtt', host: 'b', tls: { ca_file: 'ca.pem', key_password: 'old-SECRET-1' }, auth: [{ user: 'u', password: 'old-SECRET-2' }], will: { topic: 't', deep: { more: { token: 'old-SECRET-3' } } } }],
    tags: [{ name: 't', type: 'int', meta: { pin: 'old-SECRET-4', unit: 'bar' } }],
    alarms: { items: [{ name: 'hot', tag: 't', notify: { smtp: { pass: 'old-SECRET-5' }, to: 'a@example.com' } }] },
    users: { list: [{ name: 'op', level: 1, login: { card: 'old-SECRET-6', hint: 'blue' } }] } };
  const b = JSON.parse(JSON.stringify(a).replace(/old-SECRET/g, 'new-SECRET').replace('"bar"', '"psi"').replace('a@example.com', 'b@example.com').replace('"blue"', '"red"').replace('ca.pem', 'ca2.pem'));
  const c = CMP.changes(JSON.stringify(a), JSON.stringify(b));
  const text = JSON.stringify(c);
  assert.ok(!/SECRET/.test(text), 'no secret in: ' + text);
  // ... while what is no secret next to it is still shown, and that there is a secret is not hidden
  for (const shown of ['ca.pem', 'ca2.pem', 'bar', 'psi', 'a@example.com', 'b@example.com', '***']) assert.ok(text.includes(shown), shown + ' in: ' + text);
  assert.equal(c.length, 4, 'drivers, tags, alarms, users: ' + text);
  // a change of nothing but a nested secret is still a change
  const d = JSON.parse(JSON.stringify(a)); d.drivers[0].will.deep.more.token = 'another-SECRET';
  const only = CMP.changes(JSON.stringify(a), JSON.stringify(d));
  assert.equal(only.length, 1);
  assert.ok(!/SECRET/.test(JSON.stringify(only)) && /will/.test(only[0].detail), JSON.stringify(only));
});

test('M.problems: Modbus is a PLC driver that writes - no write_ranges is said for coils and holding registers (review 4 SEC18)', () => {
  const { M, SCHEMA } = load();
  M.newProject('T', 800, 480);
  M.st.project.tags = [{ name: 'a', type: 'int' }, { name: 'b', type: 'int' }];
  const said = () => M.problems().some(p => p.text.startsWith('plc: no write_ranges'));
  for (const type of ['modbus_tcp', 'modbus_rtu', 'modbus_ascii']) {
    M.st.project.drivers = [{ type, name: 'plc', host: 'h', map: [{ tag: 'a', area: 'holding', addr: 100 }] }];
    assert.ok(said(), type);
    M.st.project.drivers[0].map = [{ tag: 'a', addr: 100 }];                 // (no area: holding)
    assert.ok(said(), type);
    M.st.project.drivers[0].map = [{ tag: 'a', area: 'coil', addr: 1 }];
    assert.ok(said(), type);
    M.st.project.drivers[0].write_ranges = ['coil:0-15'];
    assert.ok(!said(), type);
    delete M.st.project.drivers[0].write_ranges;
    // what cannot be written is nothing to say: inputs, read-only rows
    M.st.project.drivers[0].map = [{ tag: 'a', area: 'input', addr: 1 }, { tag: 'b', area: 'Discrete', addr: 2 }, { tag: 'b', area: 'holding', addr: 3, access: 'ro' }];
    assert.ok(!said(), type);
  }
  const keys = type => SCHEMA.drivers[type].fields.map(f => f.k);
  for (const type of ['modbus_tcp', 'modbus_rtu', 'modbus_ascii']) assert.ok(keys(type).includes('write_ranges'), type);
});

// ---------------------------------------------------------------- review 4, the low findings (#417)

test('a file nested deeper than the runtime takes is refused with a message - no hang, no stack overflow (#417)', () => {
  const { U, M } = load();
  assert.equal(U.jsonDepth('{"a": [1, {"b": []}], "s": "[[[[{{{{ \\" [[["}'), 4);
  assert.equal(U.jsonDepth(''), 0);
  const nested = n => '['.repeat(n) + ']'.repeat(n);
  deq(U.parseLooseJson(nested(200)), JSON.parse(nested(200)));
  assert.throws(() => U.parseLooseJson(nested(201)), /nested deeper than 200 levels/);
  assert.throws(() => U.parseJson(nested(201)), /nested deeper than 200 levels/);
  assert.throws(() => U.parseLooseJson('// a comment\n' + nested(201)), /nested deeper than 200 levels/);
  // a megabyte of brackets: counted, not parsed
  assert.throws(() => U.parseLooseJson(nested(500000)), /nested deeper than 200 levels/);
  assert.throws(() => U.parseJson('{"children":[' .repeat(100000) + ']}'.repeat(100000)), /nested deeper than 200 levels/);

  // the widgets of a screen: 64 levels of "children", as the runtime
  const screen = depth => { const root = { name: 's', children: [] }; let at = root; for (let i = 0; i < depth; i++) { const w = { type: 'panel', children: [] }; at.children.push(w); at = w; } return root; };
  assert.equal(U.childrenDeeperThan(screen(64)), false);
  assert.equal(U.childrenDeeperThan(screen(65)), true);
  assert.equal(U.childrenDeeperThan({ name: 's' }), false);
  assert.equal(U.childrenDeeperThan(null), false);
  assert.equal(U.childrenDeeperThan(screen(200000)), true);          // (walked level by level: no call per level)
  const host = text => ({ path: 'p', dir: 'd', project: '{"screens":["screens/deep.json"]}', screens: [{ file: 'screens/deep.json', text }] });
  M.loadFromHost(host(JSON.stringify(screen(64))));
  assert.equal(M.st.screens.length, 1);
  assert.throws(() => M.loadFromHost(host(JSON.stringify(screen(65)))), /screens\/deep\.json: its widgets are nested deeper than 64 levels/);
  assert.throws(() => M.loadFromHost(host('{"name":"s","children":[' + '{"type":"panel","children":['.repeat(5000) + ']}'.repeat(5000) + ']}')), /screens\/deep\.json: nested deeper than 200 levels/);
  assert.throws(() => M.loadFromHost({ path: 'p', dir: 'd', project: '{"x":' + nested(300) + '}', screens: [] }), /nested deeper than 200 levels/);
  assert.equal(M.st.screens.length, 1);                              // what was open stays open

  // a library file
  const r = M.libraryImport('{"hml_library":1,"parts":' + nested(5000) + '}', []);
  assert.equal(r.added, 0);
  assert.match(r.errors[0], /not a library file: nested deeper than 200 levels/);
  assert.equal(M.libraryImport('﻿' + JSON.stringify({ hml_library: 1, parts: [{ name: 'a', widgets: [{ type: 'label', text: 'x' }] }] }), []).added, 1);
});

test('I18N: the texts of review 4, the low findings (#417) have a Japanese form', () => {
  const ctx = vm.createContext({ console, navigator: { language: 'ja-JP' } });
  for (const f of ['i18n.js', 'i18n_ja.js']) vm.runInContext(fs.readFileSync(path.join(JS_DIR, f), 'utf8'), ctx, { filename: f });
  const I18N = vm.runInContext('I18N', ctx);
  I18N.init();
  for (const t of ['Settings that came with the folder',
    '"op": the PIN is kept in the older, quick form. Type it again to keep it in the slow form (it still works as it is)',
    'parse error: screens/a.json: its widgets are nested deeper than 64 levels ("children"): the runtime does not build such a screen',
    'The files were changed, but cannot be read: screens/a.json: nested deeper than 200 levels',
    'JSON: its widgets are nested deeper than 64 levels ("children"): the runtime does not build such a screen',
    'JSON: nested deeper than 200 levels', 'parse error: nested deeper than 200 levels', 'not a library file: nested deeper than 200 levels',
    'project.local.json in the folder has remote viewing (VNC) allowed, with a password that this device did not set (the file came with the folder, or was edited by hand): not used until it is set at System > Remote. The rest of the file is used; it sets: remote, sound.']) {
    const ja = I18N.t(t);
    assert.notEqual(ja, t, t);
    assert.ok(!/nested deeper|older, quick|not used until/.test(ja), ja);
  }
  assert.equal(I18N.t('parse error: screens/a.json: nested deeper than 200 levels'), '読み込みエラー: screens/a.json: 入れ子が 200 段を超えています');
});

test('M.problems: a lost connection that nothing says - the badge is off and the driver has no alarm (review 4 SAF16)', () => {
  const { M, SCHEMA } = load();
  M.newProject('T', 800, 480);
  const said = () => M.problems().some(p => p.text.startsWith('plc: a lost connection is said nowhere'));
  M.st.project.drivers = [{ type: 'modbus_tcp', name: 'plc', write_ranges: [], map: [] }];
  assert.ok(!said());                                   // the badge is on (the default)
  M.st.project.comm_warning = false;
  assert.ok(said());                                    // no badge, no "alarms"
  M.st.project.alarms = { items: [] };
  assert.ok(!said());                                   // the alarm of the driver
  M.st.project.drivers[0].comm_alarm = false;
  assert.ok(said());
  M.st.project.drivers[0].enabled = false;
  assert.ok(!said());
  M.st.project.drivers = [{ type: 'sim', items: [] }];
  assert.ok(!said());                                   // nothing to lose
  for (const t of ['modbus_tcp', 'modbus_rtu', 'modbus_ascii', 'slmp', 'fins', 's7', 'enip', 'mqtt', 'opcua_client'])
    assert.ok(SCHEMA.drivers[t].fields.some(f => f.k === 'comm_alarm'), t);
  assert.ok(!SCHEMA.drivers.opcua_server.fields.some(f => f.k === 'comm_alarm'));
});

// ---------------------------------------------------------------- #423: constants the tag does not take as they are; device names
test('M problems: a constant of "set" outside the tag\'s limits, or with a fraction for an int tag - a widget, a popup\'s set, a schedule, the scanner (#423)', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.st.project.tags = [{ name: 'sp', type: 'int', min: 0, max: 100 }, { name: 'f', type: 'float', min: 0, max: 1 }, { name: 'i', type: 'int' }, 'plain', { name: 'b', type: 'bool' }];
  M.st.project.schedules = [{ name: 'night', at: '22:00', do: [{ action: 'set', tag: 'sp', value: 101 }, { action: 'set', tag: 'i', value: 3 }] }];
  M.st.project.scanner = { on_scan: [{ action: 'set', tag: 'i', value: '2.5' }] };
  M.screen().children = [{ type: 'button', on_click: [
    { action: 'set', tag: 'sp', value: 500 }, { action: 'set', tag: 'sp', value: -1 }, { action: 'set', tag: 'sp', value: 100 }, { action: 'set', tag: 'sp', value: 0 },
    { action: 'set', tag: 'sp', value: 12.7 }, { action: 'set', tag: 'f', value: 0.5 }, { action: 'set', tag: 'f', value: '1.5' }, { action: 'set', tag: 'i', value: 1e9 },
    { action: 'set', tag: 'plain', value: -12.5 }, { action: 'set', tag: 'b', value: true }, { action: 'set', tag: 'b', value: 5 }] }];
  const texts = M.problems().map(p => p.text);
  for (const t of ['set: 500 is outside the limits of "sp" (0 .. 100): it is not written', 'set: -1 is outside the limits of "sp" (0 .. 100): it is not written',
    'set: 12.7 has a fraction, "sp" is int: it is not written', 'set: "1.5" is outside the limits of "f" (0 .. 1): it is not written',
    'schedule "night": set: 101 is outside the limits of "sp" (0 .. 100): it is not written', 'scanner: set: "2.5" has a fraction, "i" is int: it is not written'])
    assert.ok(texts.includes(t), t + ' / ' + texts.join(' | '));
  assert.equal(texts.filter(t => /outside the limits|has a fraction/.test(t)).length, 6, texts.join(' | '));   // the limits themselves, a float's fraction, a tag without limits: fine
  const at = M.problems().find(x => /12\.7/.test(x.text));
  deq([at.screen, at.path], [0, [0]]);
  // in Japanese
  const ctx = vm.createContext({ console, navigator: { language: 'ja-JP' } });
  for (const f of ['i18n.js', 'i18n_ja.js']) vm.runInContext(fs.readFileSync(path.join(JS_DIR, f), 'utf8'), ctx, { filename: f });
  const I18N = vm.runInContext('I18N', ctx);
  I18N.init();
  for (const t of texts.filter(t => /outside the limits|has a fraction/.test(t))) assert.notEqual(I18N.t(t), t, t);
});

test('U.windowsDeviceName: CON, PRN, AUX, NUL, COM0-9, LPT0-9 - with an extension, in any case, with spaces before the dot (#423)', () => {
  const { U } = load();
  for (const n of ['con', 'CON', 'Con.json', 'nul.txt', 'NUL.tar.gz', 'prn', 'aux', 'aux .png', 'com1', 'COM9.log', 'lpt1', 'Lpt9.x', 'com0', 'conin$', 'CONOUT$', 'COM²'])
    assert.equal(U.windowsDeviceName(n), true, n);
  for (const n of ['', 'co', 'cons', 'com', 'com10', 'lpt', 'lpt10', 'nul1', 'auxiliary', 'x.con', 'a.nul.b', 'com1x', '_con'])
    assert.equal(U.windowsDeviceName(n), false, n);
  assert.equal(U.pathLeavesProject('assets/aux/x.png'), true);
  assert.equal(U.pathLeavesProject('assets\\NUL.png'), true);
  assert.equal(U.pathLeavesProject('assets/console.png'), false);
});

// A screen that works and is slow to open on a small device (issue 424): the list of problems says what
// `hml_runtime --check` says (tests/test_check.cpp has the same screens and the same numbers).
test('problems: a screen a Raspberry Pi 4 needs more than 2 s to open is said, as --check says it; so is one that is not built', () => {
  const { M, SCHEMA } = load();
  M.newProject('T', 800, 480);
  M.st.project.tags = [{ name: 'x', type: 'float' }];
  M.addScreen('other');
  const many = (w, n) => ({ type: 'panel', children: Array.from({ length: n }, () => Object.assign({}, w)) });
  const label = { type: 'label', text: 'a' }, field = { type: 'numeric_display', bind: 'x' }, meter = { type: 'meter', bind: 'x' };
  const said = () => M.problems().filter(p => /Raspberry Pi 4|widgets/.test(p.text));
  const tail = ' (a label, a bar, a button: about 0.1 ms each there; a data display, a text field, a meter: about 0.5 ms)';
  // 9900 labels: about 1 s there - nothing to say; 3900 data displays: just under
  M.st.screens[1].data.children = [many(label, 9900), label];
  deq(said(), []);
  M.st.screens[1].data.children = [many(field, 3900), label];
  deq(M.openCost(M.st.screens[1].data), { widgets: 3902, heavy: 3900, ms: 1950.2 });
  deq(said(), []);
  // 4100: said with the numbers, as a problem of that screen (a click goes to it)
  M.st.screens[1].data.children = [many(field, 4100), label];
  deq(said(), [{ text: 'the screen has 4102 widgets, 4100 of them data displays, text fields or meters: a Raspberry Pi 4 needs about 2.1 s to open it' + tail, screen: 1, path: [] }]);
  // meters count the same, labels add their part; nested widgets are counted, whatever the case of the type's letters
  M.st.screens[1].data.children = [many(meter, 3000), { type: 'panel', children: [many(label, 5999)] }];
  deq(said().map(p => p.text), ['the screen has 9002 widgets, 3000 of them data displays, text fields or meters: a Raspberry Pi 4 needs about 2.1 s to open it' + tail]);
  M.st.screens[1].data.children = [many({ type: 'TextArea' }, 4100)];
  assert.equal(M.openCost(M.st.screens[1].data).heavy, 4100);
  // what is no widget object counts as a widget and is not looked into (count_widgets of the runtime)
  deq(M.openCost({ children: [null, 5, [field], { type: 7, children: [field, 'x'] }] }), { widgets: 6, heavy: 1, ms: 1 });
  deq(M.openCost({ children: 'none' }), { widgets: 0, heavy: 0, ms: 0 });
  // more than the runtime builds: said instead (the time means nothing then)
  M.st.screens[1].data.children = [many(field, SCHEMA.openCost.max_widgets)];
  deq(said(), [{ text: 'the screen has more than 10000 widgets: it is not built', screen: 1, path: [] }]);
  // in Japanese
  const ctx = vm.createContext({ console, navigator: { language: 'ja-JP' } });
  for (const f of ['i18n.js', 'i18n_ja.js']) vm.runInContext(fs.readFileSync(path.join(JS_DIR, f), 'utf8'), ctx, { filename: f });
  const I18N = vm.runInContext('I18N', ctx);
  I18N.init();
  assert.match(I18N.t(said()[0].text), /10000 個を超えています/);
  M.st.screens[1].data.children = [many(field, 4100), label];
  assert.match(I18N.t(said()[0].text), /部品が 4102 個あり、うち 4100 個が.*約 2\.1 秒.*0\.1 ms.*0\.5 ms/);
  assert.match(I18N.t('the screen has 30000 widgets: a Raspberry Pi 4 needs about 3.0 s to open it' + tail), /部品が 30000 個あります。.*約 3\.0 秒/);
});

// A table is one widget and, at its documented limits, 64 000 texts: `--check` and this list said nothing (review 5 PCP5).
// tests/test_review5_mediums_b.cpp has the same tables and the same numbers.
test('problems: the cells of a table count in the time a screen takes to open, as --check counts them', () => {
  const { M, SCHEMA } = load();
  M.newProject('T', 800, 480);
  M.addScreen('other');
  const table = (rows, cols, more) => Object.assign({ type: 'table', rows: Array.from({ length: rows }, (_, r) => Array.from({ length: cols }, (_, c) => 'r' + r + 'c' + c)) }, more);
  const said = () => M.problems().filter(p => /Raspberry Pi 4/.test(p.text));
  const C = SCHEMA.openCost;
  assert.equal(C.table_rows, 2000);
  assert.equal(C.table_columns, 32);
  // the limits of the table of the runtime are these (src/table_view.cpp)
  const cpp = fs.readFileSync(path.join(__dirname, '..', '..', '..', 'src', 'table_view.cpp'), 'utf8');
  assert.equal(Number(/kMaxRows = (\d+)/.exec(cpp)[1]), C.table_rows);
  assert.equal(Number(/kMaxColumns = (\d+)/.exec(cpp)[1]), C.table_columns);

  // 2000 x 8: 16 008 cells with the titles - 0.6 s, nothing to say
  M.st.screens[1].data.children = [table(2000, 8)];
  deq(M.openCost(M.st.screens[1].data), { widgets: 1, heavy: 0, ms: 0.1 + 16008 * C.cell_ms, cells: 16008 });
  deq(said(), []);
  // 2000 x 32, the documented limits: said, with the cells
  M.st.screens[1].data.children = [table(2000, 32)];
  assert.equal(M.openCost(M.st.screens[1].data).cells, 64032);
  deq(said(), [{ text: 'the screen has 1 widgets and 64032 cells in its tables: a Raspberry Pi 4 needs about 2.6 s to open it (a cell of a table: about 0.04 ms there; a widget: 0.1 to 0.5 ms)', screen: 1, path: [] }]);
  // what the runtime does not show does not count: rows beyond 2000, columns beyond 32; without titles one row less
  M.st.screens[1].data.children = [table(2500, 40)];
  assert.equal(M.openCost(M.st.screens[1].data).cells, 64032);
  M.st.screens[1].data.children = [table(2000, 32, { header: false })];
  assert.equal(M.openCost(M.st.screens[1].data).cells, 64000);
  // the columns are those of the titles or of the longest row; a table in a panel, any case of the letters; two tables add up
  M.st.screens[1].data.children = [{ type: 'panel', children: [{ type: 'Table', columns: ['a', 'b', 'c'], rows: [['x'], ['x', 'y', 'z', 'w'], 'no row'] }] }, table(10, 2)];
  assert.equal(M.openCost(M.st.screens[1].data).cells, 4 * 4 + 11 * 2);
  deq(M.openCost({ children: [{ type: 'table', rows: 'none' }, { type: 'table' }] }), { widgets: 2, heavy: 0, ms: 0.2 });   // (no cells: no key)
  // the table of a template counts in the screen that uses it
  M.addScreen('tpl');
  M.st.screens[2].data.children = [table(2000, 32)];
  M.st.screens[1].data.children = [];
  M.st.screens[1].data.template = 'tpl';
  const texts = said().map(p => p.text);
  assert.ok(texts.includes('the screen has 1 widgets with those of its template "tpl" and 64032 cells in its tables: a Raspberry Pi 4 needs about 2.6 s to open it (a cell of a table: about 0.04 ms there; a widget: 0.1 to 0.5 ms)'), texts.join('\n'));
  // in Japanese
  const ctx = vm.createContext({ console, navigator: { language: 'ja-JP' } });
  for (const f of ['i18n.js', 'i18n_ja.js']) vm.runInContext(fs.readFileSync(path.join(JS_DIR, f), 'utf8'), ctx, { filename: f });
  const I18N = vm.runInContext('I18N', ctx);
  I18N.init();
  for (const t of texts) assert.match(I18N.t(t), /表のセルが 64032 個.*約 2\.6 秒.*0\.04 ms/);
});

test('one source: the runtime counts the time to open a screen with the numbers of schema.js; the limit of widgets is the same', () => {
  const { SCHEMA } = load();
  const root = path.join(__dirname, '..', '..', '..');
  // (src/check_schema.inc is made from schema.js - gen_reference.js --check fails in CI when it is old - and
  // src/check.cpp reads the numbers from it: it has none of its own)
  const S = readInc();
  const { max_widgets, ...cost } = SCHEMA.openCost;
  deq(S.open_cost, cost);
  const cpp = fs.readFileSync(path.join(root, 'src', 'check.cpp'), 'utf8');
  assert.match(cpp, /schema\(\)\["open_cost"\]/);
  assert.doesNotMatch(cpp, /kWidgetMs|kHeavyWidgetMs|kSlowScreenMs|"numeric_display"|"meter"/);
  const hpp = fs.readFileSync(path.join(root, 'src', 'jsonutil.hpp'), 'utf8');
  assert.equal(Number(/kMaxScreenWidgets\s*=\s*(\d+)/.exec(hpp)[1]), max_widgets);
});

// ---- review 5 (#434): who may operate the target; PINs written in the clear
test('users: a PIN or a card number written in the clear in project.json is said; typing the PIN again keeps only its hash (review 5 SEC6)', () => {
  const { M } = load();
  M.newProject();
  M.st.project.users = { list: [{ name: 'op', level: 1, pin: '1111', card: '04A1B2C3' }, { name: 'admin', level: 3, pin: '0000' }] };
  const said = () => M.userProblems();
  assert.ok(said().some(w => w.includes('"op": the PIN is written in the clear in project.json')));
  assert.ok(said().some(w => w.includes('"admin": the PIN is written in the clear in project.json')));
  assert.ok(said().some(w => w.includes('"op": the number of the card is written in the clear in project.json')));
  assert.ok(M.problems().some(x => x.view === 'users' && x.text.includes('written in the clear')));
  M.setUserPin(0, '1111');
  M.setUserPin(1, '0000');
  assert.ok(!said().some(w => w.includes('the PIN is written in the clear')));
  assert.equal(M.st.project.users.list[0].pin, undefined);
  assert.match(M.st.project.users.list[0].pin_hash, /^pbkdf2-sha256\$/);
  // the demo projects carry no PIN in the clear
  for (const name of ['demo', 'lcd35']) {
    const text = fs.readFileSync(path.join(__dirname, '..', '..', '..', 'projects', name, 'project.json'), 'utf8');
    const users = JSON.parse(text).users;
    assert.ok(users.list.length > 0);
    for (const u of users.list) { assert.equal(u.pin, undefined, name); assert.match(u.pin_hash, /^pbkdf2-sha256\$20000\$/, name); }
  }
});

test('Deploy dialog: who may operate the target comes from the runtime ("access"); every line has a Japanese form (review 5 SEC1)', () => {
  const src = fs.readFileSync(path.join(JS_DIR, 'app_run.js'), 'utf8');
  const App = {};
  // (the function alone: the dialog itself is drawn in the UI tests)
  const fn = /accessLines\(c\) \{[^\n]*\}/.exec(src)[0];
  vm.runInNewContext('App.' + fn.replace(/^accessLines\(c\)/, 'accessLines = function (c)'), { App });
  deq(App.accessLines(null), []);
  deq(App.accessLines({ ok: true }), []);                       // (a runtime from before it told)
  deq(App.accessLines({ ok: false, access: ['x'] }), []);
  deq(App.accessLines({ ok: true, access: ['User op: level 1, PIN', 7] }), ['User op: level 1, PIN']);
  assert.match(src, /fold\('Who may operate the target'/);
  const ctx = vm.createContext({ console, navigator: { language: 'ja-JP' } });
  for (const f of ['i18n.js', 'i18n_ja.js']) vm.runInContext(fs.readFileSync(path.join(JS_DIR, f), 'utf8'), ctx, { filename: f });
  const I18N = vm.runInContext('I18N', ctx);
  I18N.init();
  // the lines as src/access.cpp writes them (ProjectAccess::lines)
  const cpp = fs.readFileSync(path.join(__dirname, '..', '..', '..', 'src', 'access.cpp'), 'utf8');
  for (const part of ['"No users: everybody may operate everything and open the system settings"', '"User " + u.name + ": level "', '"System settings: from level "',
    '"A card alone logs in up to level "', '"Automatic logout: "', '"Locked for "', '"No corner opens the system settings"', ' corner, held "']) assert.ok(cpp.includes(part), part);
  for (const t of ['Who may operate the target', 'No users: everybody may operate everything and open the system settings', 'User op: level 1, PIN', 'User admin: level 3, PIN and card',
    'System settings: from level 3', 'System settings: for everybody, without a login', 'A card alone logs in up to level 2', 'Automatic logout: 300 s', 'Automatic logout: never',
    'Locked for 60 s after 5 wrong PINs', 'The top_left corner, held 3 s, opens the system settings', 'No corner opens the system settings', 'No user is defined: nobody can log in',
    '"op": the PIN is written in the clear in project.json ("pin"). Type it again here: only its hash is kept then',
    '"op": the number of the card is written in the clear in project.json ("card"). Register the card on the device (System > Users > Register card): only its hash is kept then']) {
    const ja = I18N.t(t);
    assert.notEqual(ja, t, t);
    assert.match(ja, /[぀-ヿ一-鿿]/, t);
  }
});

// ---- review 5 (#434 D-U): the boxes of the designer, Save, copies of unsaved work

test('U.dirname / U.isRootDir: the folder of a file at the root of a drive is "Q:/", not "Q:"; U.fileUrl keeps # and ? in a name (review 5 D-U8, D14)', () => {
  const { U } = load();
  deq(['Q:\\project.json', 'Q:/project.json', '/project.json', 'C:/a/b.json', 'C:\\a\\b\\c.json', 'x.json', '//server/share/p.json'].map(p => U.dirname(p)),
    ['Q:/', 'Q:/', '/', 'C:/a', 'C:/a/b', '.', '//server/share']);
  deq(['Q:/', 'Q:', 'q:\\', '/', '', '//server/share', '//server/share/', 'C:/a', '/home/x', '//server/share/dir', '.'].map(d => U.isRootDir(d)),
    [true, true, true, true, true, true, true, false, false, false, false]);
  assert.equal(U.fileUrl('C:/line #2/img?.png'), 'file:///C:/line%20%232/img%3F.png');
  assert.equal(U.projectFileUrl('C:/proj #1', 'assets/a b.png'), 'file:///C:/proj%20%231/assets/a%20b.png');
  assert.equal(new URL(U.fileUrl('C:/line #2/a&b (x) 100%.png')).hash, '', 'no part of the name is taken for a fragment');
});

test('M: the project is "not saved" after Undo / Redo unless it is what the files hold again (review 5 D19)', () => {
  const { M } = load();
  M.loadFromHost({ path: 'C:/p/project.json', dir: 'C:/p', project: JSON.stringify({ title: 'T', screens: ['screens/main.json'] }), screens: [{ file: 'screens/main.json', text: '{"name":"main","children":[]}' }] });
  assert.equal(M.st.dirty, false);
  M.mutate(() => { M.st.project.title = 'T2'; });
  assert.equal(M.st.dirty, true);
  M.undo();
  assert.equal(M.st.dirty, false, 'back to what was loaded');
  M.redo();
  assert.equal(M.st.dirty, true);
  M.markClean();                                    // (as a Save does)
  M.undo();
  assert.equal(M.st.dirty, true, 'Undo after Save');
  M.redo();
  assert.equal(M.st.dirty, false, 'Save, Undo, Redo: what was saved');
  // a section a page of the designer makes empty when it is shown is no change (a Save does not write it)
  M.st.project.theme = {};
  M.mutate(() => { M.st.project.title = 'T3'; });
  M.undo();
  assert.equal(M.st.dirty, false, 'an empty section made by a page is not "changed"');
  // a project without a file is never "saved"
  M.newProject('N', 480, 320);
  M.mutate(() => { M.st.project.title = 'N2'; });
  M.undo();
  assert.equal(M.st.dirty, true);
});

test('problems: "Add tag" for the text of a label makes a text tag; a number where the format asks for one (review 5 D23)', () => {
  const { M } = load();
  M.newProject('t', 480, 320);
  M.screen().children.push({ type: 'label', bind: { text: 'plain' } }, { type: 'label', bind: { text: { tag: 'with_s', format: 'Name: %s' } } },
    { type: 'label', bind: { text: { tag: 'with_d', format: '%d pcs' } } }, { type: 'label', bind: { text: { tag: 'with_f', format: '%.1f bar' } } },
    { type: 'label', bind: { text: { tag: 'no_format' } } }, { type: 'bar', bind: { value: 'bar_value' } });
  const type = name => M.problems().find(p => p.addTag && p.addTag.name === name).addTag.type;
  deq(['plain', 'with_s', 'with_d', 'with_f', 'no_format', 'bar_value'].map(type), ['string', 'string', 'int', 'int', 'string', 'int']);
});

test('I18N: the texts of the boxes of review 5 (#434 D-U) and the reasons the host gives have a Japanese form', () => {
  const ctx = vm.createContext({ console, navigator: { language: 'ja-JP' } });
  for (const f of ['i18n.js', 'i18n_ja.js']) vm.runInContext(fs.readFileSync(path.join(JS_DIR, f), 'utf8'), ctx, { filename: f });
  const I18N = vm.runInContext('I18N', ctx);
  I18N.init();
  for (const t of ['The project cannot be opened', 'A box is open with text typed into it that is not in the project yet:', 'Save failed', 'The Save is not complete', 'Try again',
    'The project was not saved. The changes are still here in the designer.', 'Unsaved work that was left behind', 'Open as a new project', 'Delete the copy', 'Keep it',
    '{0} is the root of a drive: a project is a folder with a name.', 'This copy is damaged and cannot be opened: {0}', 'Delete the copy of "{0}" ({1})? The changes in it are lost.',
    // what the host says when it cannot write, read or open
    'cannot write: C:/p/project.json (read-only; nothing was changed)', 'cannot write: C:/p/screens/main.json (nothing was changed)',
    'cannot write: C:/' + 'a'.repeat(300) + '/project.json (the path is too long: 318 characters, Windows takes 259) (nothing was changed)',
    'cannot write: "Q:" is not a folder (nothing was changed)', 'cannot write into C:/p (nothing was changed)',
    'cannot write: C:/p/screens/main.json (in use by another program? Save again to complete it)', 'cannot complete the save that was interrupted before (a file is in use?)',
    'cannot replace C:/p/x.hmlproj (in use by another program?)', 'cannot create C:/p/work', 'cannot copy assets/a.png: denied', 'cannot read C:/p/project.json',
    'project.json is not valid JSON', 'parse error: Unexpected token', 'unknown error']) {
    const ja = I18N.t(t);
    assert.notEqual(ja, t, 'no Japanese form: ' + t);
    assert.match(ja, /[぀-ヿ一-鿿]/, t);
  }
  // every title and button of a box in the files that make them
  const texts = new Set();
  for (const f of ['app.js', 'app_files.js']) {
    const src = fs.readFileSync(path.join(JS_DIR, f), 'utf8');
    for (const m of src.matchAll(/this\.(?:notice|choose)\('((?:[^'\\]|\\.)*)'/g)) texts.add(m[1]);
    for (const m of src.matchAll(/\{ label: '((?:[^'\\]|\\.)*)'/g)) texts.add(m[1]);
    for (const m of src.matchAll(/this\.modal\(\{ title: '((?:[^'\\]|\\.)*)'/g)) texts.add(m[1]);
  }
  assert.ok(texts.size >= 25, 'texts found: ' + texts.size);
  for (const t of texts) {
    if (t === 'OK' || /: $/.test(t)) continue;
    assert.notEqual(I18N.t(t.replace(/\\'/g, "'")), t, 'no Japanese form: ' + t);
  }
});

// ---- review 5 (#434), the medium findings: what is built counts (FR12), "swap_words" of a driver (FR10), the keys of
// project.json for `hml_runtime --check` (FR11), a PIN that is tried first (MD5)
// the texts in Japanese (i18n.js with i18n_ja.js)
function japanese() {
  const ctx = vm.createContext({ console, navigator: { language: 'ja-JP' } });
  for (const f of ['i18n.js', 'i18n_ja.js']) vm.runInContext(fs.readFileSync(path.join(JS_DIR, f), 'utf8'), ctx, { filename: f });
  const I18N = vm.runInContext('I18N', ctx);
  I18N.init();
  return I18N;
}

test('problems: the widgets of a template count with every screen that uses it, as --check counts them (review 5 FR12)', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.st.project.tags = [{ name: 'x', type: 'float' }];
  for (const n of ['tpl', 'user', 'plain', 'ring_a', 'ring_b', 'pop', 'on_pop']) M.addScreen(n);
  const at = n => M.st.screens.findIndex(s => s.data.name === n), scr = n => M.st.screens[at(n)].data;
  const many = (w, n) => Array.from({ length: n }, () => Object.assign({}, w));
  const label = { type: 'label', text: 'a' }, field = { type: 'numeric_display', bind: 'x' };
  const all = () => M.st.screens.map(s => s.data);
  const said = () => M.problems().filter(p => /Raspberry Pi 4|widgets/.test(p.text)).map(p => [p.screen, p.text]);
  // 6000 + 5000: neither is too big alone; the screen that is built from both is
  scr('tpl').children = many(label, 6000);
  scr('user').template = 'tpl';
  scr('user').children = many(label, 5000);
  deq(M.openCost(scr('user')), { widgets: 5000, heavy: 0, ms: 500 });                       // (without the other screens: its own)
  deq(M.openCost(scr('user'), all()), { widgets: 11000, heavy: 0, ms: 1100, template: 'tpl' });
  deq(M.openCost(scr('tpl'), all()), { widgets: 6000, heavy: 0, ms: 600 });
  deq(said(), [[at('user'), 'the screen has more than 10000 widgets with those of its template "tpl": it is not built']]);
  // slow to open only with the template: said with the numbers of what is built
  scr('tpl').children = many(field, 2500);
  scr('user').children = many(field, 2500);
  scr('plain').children = many(field, 2500);
  deq(said(), [[at('user'), 'the screen has 5000 widgets with those of its template "tpl", 5000 of them data displays, text fields or meters: a Raspberry Pi 4 needs about 2.5 s to open it'
    + ' (a label, a bar, a button: about 0.1 ms each there; a data display, a text field, a meter: about 0.5 ms)']]);
  // a ring of templates ends where it closes; a popup and a screen that is not there are no template (as the runtime builds)
  scr('tpl').children = []; scr('user').children = []; scr('plain').children = [];
  scr('ring_a').template = 'ring_b'; scr('ring_a').children = many(label, 6000);
  scr('ring_b').template = 'ring_a'; scr('ring_b').children = many(label, 3000);
  scr('pop').popup = true; scr('pop').children = many(label, 9000);
  scr('on_pop').template = 'pop'; scr('on_pop').children = many(label, 2000);
  assert.equal(M.openCost(scr('ring_a'), all()).widgets, 9000);
  assert.equal(M.openCost(scr('ring_b'), all()).widgets, 9000);
  assert.equal(M.openCost(scr('on_pop'), all()).widgets, 2000);
  assert.equal(M.openCost(Object.assign({}, scr('plain'), { template: 'nowhere' }), all()).widgets, 0);
  deq(said(), []);
  // every message has a Japanese form
  const I18N = japanese();
  for (const t of ['the screen has more than 10000 widgets with those of its template "tpl": it is not built',
    'the screen has 5000 widgets with those of its template "tpl", 5000 of them data displays, text fields or meters: a Raspberry Pi 4 needs about 2.5 s to open it (a label, a bar, a button: about 0.1 ms each there; a data display, a text field, a meter: about 0.5 ms)',
    'the screen has 25000 widgets with those of its template "tpl": a Raspberry Pi 4 needs about 2.5 s to open it (a label, a bar, a button: about 0.1 ms each there; a data display, a text field, a meter: about 0.5 ms)']) {
    assert.match(I18N.t(t), /[぀-ヿ一-鿿]/, t);
    assert.ok(I18N.t(t).includes('tpl'), t);
  }
});

test('schema: "default_swap_words" is a setting of every driver with 16-bit words, "swap_words" a column of its map - what the runtime reads (review 5 FR10, Q2)', () => {
  const { SCHEMA } = load();
  const inc = readInc();
  for (const type of ['modbus_tcp', 'modbus_rtu', 'modbus_ascii', 'slmp', 'fins']) {
    const d = SCHEMA.drivers[type];
    const f = d.fields.find(x => x.k === 'default_swap_words'), c = d.table.columns.find(x => x.k === 'swap_words');
    assert.ok(f && f.t === 'bool' && f.hint, type + ': the setting of the driver, with a hint');
    assert.ok(c && c.t === 'bool' && c.opt, type + ': the column of the map');
    // the driver's own "swap_words" is not a field any more (the designer of 0.9.1 offered it and no runtime used it):
    // read as the default, it turned the 32-bit rows of a project that had it ticked round at an update (Q2) ...
    assert.ok(!d.fields.some(x => x.k === 'swap_words'), type);
    // ... but `--check` still knows it (advice, not "unknown key": such a project is installed as before)
    assert.ok(inc.drivers[type].keys.includes('swap_words') && inc.drivers[type].keys.includes('default_swap_words'), type);
    // (the runtime: one function reads the default, src/driver.cpp; the rows say their own)
    const src = fs.readFileSync(path.join(__dirname, '..', '..', '..', 'src', 'driver_' + (type.startsWith('modbus') ? 'modbus' : type) + '.cpp'), 'utf8');
    assert.match(src, /driver_default_swap_words\(cfg, /, type);
    assert.doesNotMatch(src, /jbool\(cfg, "swap_words"/, type);
    assert.match(src, /jbool\(m, "swap_words", swap_words\)/, type);
  }
  assert.match(fs.readFileSync(path.join(__dirname, '..', '..', '..', 'src', 'driver.cpp'), 'utf8'), /return jbool\(cfg, "default_swap_words", false\)/);
  assert.equal(SCHEMA.driverKeys.unused.swap_words, 'default_swap_words');
  for (const type of ['s7', 'enip', 'mqtt', 'opcua_client', 'opcua_server', 'sim'])
    assert.ok(!SCHEMA.drivers[type].fields.some(x => /swap_words/.test(x.k)) && !inc.drivers[type].keys.includes('swap_words'), type);
});

test('problems: a driver\'s own "swap_words" is named as not used, in Japanese too; false or the new key is not (review 5 Q2)', () => {
  const { M } = load();
  const ctx = vm.createContext({ console, navigator: { language: 'ja-JP' } });
  for (const f of ['i18n.js', 'i18n_ja.js']) vm.runInContext(fs.readFileSync(path.join(JS_DIR, f), 'utf8'), ctx, { filename: f });
  const I18N = vm.runInContext('I18N', ctx);
  I18N.init();
  const p = (d) => { M.newProject(); M.st.project.drivers = [Object.assign({ type: 'modbus_tcp', name: 'plc', host: 'h', write_ranges: ['holding:0-9'], map: [] }, d)]; return Array.from(M.problems(), x => x.text).filter(t => /swap_words/.test(t)); };
  assert.deepEqual(p({ swap_words: true }), ['plc: "swap_words" among the settings of the driver is not used, and never was: the values the project reads are the ones it always read - remove it (that changes nothing)']);
  assert.deepEqual(p({ swap_words: false }), []);
  assert.deepEqual(p({ default_swap_words: true }), []);
  M.newProject();
  M.st.project.drivers = [{ type: 's7', name: 'cpu', swap_words: true, map: [] }];
  assert.deepEqual(Array.from(M.problems(), x => x.text).filter(t => /never was/.test(t)), []);     // (no such setting there: an unknown key)
  I18N.lang = 'ja';
  assert.match(I18N.t('plc: "swap_words" among the settings of the driver is not used, and never was: the values the project reads are the ones it always read - remove it (that changes nothing)'), /使われていません/);
  for (const t of ['not used (it never was): the values the project reads are the ones it always read. Remove it - that changes nothing', 'Swap the word order', 'Takes the setting out: nothing changes on the device']) assert.match(I18N.t(t), /[぀-ヿ一-鿿]/, t);
  assert.match(I18N.f('Use as {0}', 'default_swap_words'), /default_swap_words として使う/);
});

test('schema: the keys of project.json that hml_runtime --check knows are one table, and src/check_schema.inc is made of it (review 5 FR11)', () => {
  const { SCHEMA } = load();
  const data = readInc();
  deq(data.keys, SCHEMA.projectKeys);
  // every driver type: its fields and the columns of its tables, with what only project.json holds
  for (const [type, d] of Object.entries(SCHEMA.drivers)) {
    for (const f of d.fields) assert.ok(data.drivers[type].keys.includes(f.k), type + '.' + f.k);
    for (const k of SCHEMA.driverKeys.all) assert.ok(data.drivers[type].keys.includes(k), type + '.' + k);
    for (const t of d.tables || (d.table ? [d.table] : [])) {
      assert.ok(data.drivers[type].keys.includes(t.key), type + '.' + t.key);
      for (const c of t.columns) assert.ok(data.drivers[type].tables[t.key].includes(c.k), type + '.' + t.key + '.' + c.k);
    }
  }
  for (const [alias, type] of Object.entries(SCHEMA.driverKeys.alias)) deq(data.drivers[alias], data.drivers[type]);
  // no place is empty, no key is there twice
  for (const [place, keys] of Object.entries(SCHEMA.projectKeys)) {
    assert.ok(keys.length > 0, place);
    assert.equal(new Set(keys).size, keys.length, place);
  }
  // the source of the check has no list of keys of its own any more: it asks the table (known_keys / driver_known_keys)
  for (const f of ['check.cpp', 'check_sections.cpp', 'check_drivers.cpp']) {
    const src = fs.readFileSync(path.join(__dirname, '..', '..', '..', 'src', f), 'utf8');
    assert.ok(!/std::set<std::string> (known|keys|ak|modbus_keys|ca_keys|log_db)\{ "/.test(src), f + ' has a list of keys of its own');
    assert.match(src, /unknown_keys\(/, f);
  }
});

test('users: a PIN that is tried first is a problem unless its user says "pin_temporary"; typing a PIN takes the note away (review 5 MD5)', () => {
  const { M } = load();
  for (const weak of ['0000', '1111', '99999999', '1234', '0123', '4321', '9876', '7890', '0987', '123', '', '12']) assert.notEqual(M.weakPin(weak), '', weak);
  for (const fine of ['4827', '9053', '1357', '1123', '2580', '112233', '1235', '0001']) assert.equal(M.weakPin(fine), '', fine);
  assert.equal(M.weakPin(undefined), 'fewer than 4 digits');
  M.newProject();
  M.st.project.users = { list: [{ name: 'op', level: 1, pin: '1111' }, { name: 'mt', level: 2, pin: '1234', pin_temporary: true }, { name: 'admin', level: 3, pin: '4827' }] };
  const said = () => M.userProblems().filter(w => w.includes('tried first'));
  deq(said(), ['"op": the PIN is one that is tried first (the same digit throughout): type another one here']);
  assert.ok(M.problems().some(x => x.view === 'users' && x.text.includes('tried first')));
  // every reason has a Japanese form
  const I18N = japanese();
  for (const why of ['fewer than 4 digits', 'the same digit throughout', 'digits in a row'])
    assert.match(I18N.t('"op": the PIN is one that is tried first (' + why + '): type another one here'), /[぀-ヿ一-鿿]/, why);
  assert.match(I18N.t('This PIN is one that is tried first (0000, 1234 ...): better type another one'), /[぀-ヿ一-鿿]/);
  // a PIN typed in the designer: its hash, and the note that it was a first one is gone with it
  assert.equal(M.setUserPin(1, '9053'), true);
  assert.equal(M.st.project.users.list[1].pin_temporary, undefined);
  assert.equal(M.st.project.users.list[1].pin, undefined);
  // the example of the skill and of the README carries no PIN that is tried first without saying so
  for (const f of [['tools', 'skill', 'hml-screens', 'reference', 'project-features.md'], ['README.md'], ['README.ja.md']]) {
    const text = fs.readFileSync(path.join(__dirname, '..', '..', '..', ...f), 'utf8');
    for (const m of text.matchAll(/\{[^{}]*"pin": "(\d*)"[^{}]*\}/g))
      assert.ok(M.weakPin(m[1]) === '' || /"pin_temporary": true/.test(m[0]), f.join('/') + ': ' + m[0]);
  }
});

test('M held_feedback: problems as --check, the tag follows a rename, the shortest form is written (#452)', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.st.project.tags = [{ name: 'cmd', type: 'bool' }, { name: 'fb', type: 'bool' }];
  M.st.project.alarms = { items: [] };
  const held = (hf) => ({ type: 'button', held_feedback: hf, on_press: { action: 'set', tag: 'cmd', value: true }, on_release: { action: 'set', tag: 'cmd', value: false } });
  M.screen().children = [
    held('fb'),
    held('nope'),
    { type: 'button', held_feedback: 'fb', on_click: { action: 'toggle', tag: 'cmd' } },
    held({ tag: 'fb', after_ms: -1, enabled: 'yes', dealy: 1 }),
    held({ after_ms: 100 }),
    held(false),
  ];
  const texts = M.problems().map(p => p.text);
  deq(texts.sort(), [
    'held_feedback: "enabled" is true or false',
    'held_feedback: after_ms -1: 0 .. 3600000',
    'held_feedback: no "tag" (the tag that says the PLC\'s jog is active)',
    'held_feedback: the widget is not a held button (it needs on_press and on_release): nothing is checked',
    'held_feedback: unknown key "dealy" (ignored by the runtime)',
    'unknown tag "nope" (held_feedback)',
  ]);
  // without "alarms": said (the alarm cannot be raised)
  delete M.st.project.alarms;
  M.screen().children = [held('fb')];
  deq(M.problems().map(p => p.text), ['held_feedback: the project has no "alarms": the alarm "ON while nobody holds the button" cannot be raised']);
  M.st.project.alarms = { items: [] };
  // a rename of the tag: the string and the object form follow
  M.screen().children = [held('fb'), held({ tag: 'fb', after_ms: 3000 })];
  assert.equal(M.renameTag(1, 'jog_active'), 2);
  deq(M.screen().children.map(w => w.held_feedback), ['jog_active', { tag: 'jog_active', after_ms: 3000 }]);
  // the fields of the panel: the tag alone when the rest is the default; off keeps the tag
  const w = held(undefined);
  delete w.held_feedback;
  M.setHeldFeedback(w, 'tag', 'fb');
  assert.equal(w.held_feedback, 'fb');
  M.setHeldFeedback(w, 'after_ms', 3000);
  deq(w.held_feedback, { tag: 'fb', after_ms: 3000 });
  M.setHeldFeedback(w, 'after_ms', undefined);
  assert.equal(w.held_feedback, 'fb');
  M.setHeldFeedback(w, 'enabled', false);
  deq(w.held_feedback, { tag: 'fb', enabled: false });
  deq(M.heldFeedback(w), { tag: 'fb', enabled: false });
  M.setHeldFeedback(w, 'enabled', undefined);
  M.setHeldFeedback(w, 'tag', '');
  assert.equal('held_feedback' in w, false);
  deq(M.heldFeedback({ held_feedback: false }), { enabled: false });
  // the key is known: no "unknown key" for it (schema.js widgetKeys, src/check_schema.inc)
  assert.ok(M.unknownKeys(held('fb'), false).every(t => !/held_feedback/.test(t)));
  // a template parameter: not checked, said once (not as an unknown tag)
  M.screen().children = [held('${fb}')];
  deq(M.problems().map(p => p.text), ['held_feedback: not checked: held_feedback with a template parameter ("${fb}") - name the tag itself']);
});

test('M.problems: the heartbeat of a PLC driver - an int tag this driver writes; offered on the page of every PLC driver (README: Heartbeat)', () => {
  const { M, SCHEMA } = load();
  M.newProject('T', 800, 480);
  M.st.project.tags = [{ name: 'beat', type: 'int' }, { name: 'bit', type: 'bool' }, { name: 'from1', type: 'int', min: 1, max: 9 }];
  M.st.project.drivers = [{ type: 'modbus_tcp', name: 'plc', host: 'h', write_ranges: ['holding:0-9'], heartbeat_tag: 'beat', map: [{ tag: 'beat', area: 'holding', addr: 5 }] }];
  const hb = () => M.problems().map(p => p.text).filter(t => /heartbeat/.test(t));
  deq(hb(), []);
  M.st.project.drivers[0].map[0].access = 'ro';
  deq(hb(), ['plc: heartbeat_tag "beat": this driver does not write it - put it in the map of this driver, on a word that is written (access rw or wo)']);
  M.st.project.drivers[0].map[0].access = 'rw';
  M.st.project.drivers[0].map[0].area = 'input';
  assert.equal(hb().length, 1);
  M.st.project.drivers[0].map[0].area = 'holding';
  M.st.project.drivers[0].heartbeat_tag = 'bit';
  deq(hb(), ['plc: heartbeat_tag "bit" is a bool tag: the heartbeat counts 0, 1, 2 ... (an int tag)']);
  M.st.project.drivers[0].heartbeat_tag = 'from1';
  deq(hb(), ['plc: heartbeat_tag "from1": its limits (min / max) do not take 0 and 1 - the heartbeat counts 0, 1, 2 ...']);
  // an unknown tag is said as every unknown tag, and a rename of the tag follows it
  M.st.project.drivers[0].heartbeat_tag = 'ghost';
  assert.ok(M.problems().some(p => /unknown tag "ghost"/.test(p.text) && p.view === 'drivers'));
  M.st.project.drivers[0].heartbeat_tag = 'beat';
  // on a bit it never changes: every driver type whose map tells it (an OPC UA node's type is known from the server only)
  const bitMsg = 'plc: heartbeat_tag "beat": the heartbeat must be a word: a bit never changes - map it to a register / word, not a coil or a bit';
  const onBit = (type, row, word) => {
    M.st.project.drivers = [{ type, name: 'plc', host: 'h', heartbeat_tag: 'beat', map: [Object.assign({ tag: 'beat' }, row)] }];
    deq(hb(), [bitMsg], type + ' ' + JSON.stringify(row));
    M.st.project.drivers[0].map = [Object.assign({ tag: 'beat' }, word)];
    deq(hb(), [], type + ' ' + JSON.stringify(word));
  };
  onBit('modbus_tcp', { area: 'coil', addr: 3 }, { area: 'holding', addr: 3 });
  onBit('modbus_rtu', { area: 'coil', addr: 3 }, { area: 'holding', addr: 3, dtype: 'bool' });      // (Modbus: "bool" on a register is read as uint16)
  onBit('slmp', { addr: 'M100' }, { addr: 'D100' });
  onBit('slmp', { addr: 'Y1F' }, { addr: 'W1F' });
  onBit('fins', { addr: 'CIO100.05' }, { addr: 'DM100' });
  onBit('s7', { addr: 'DB1.DBX0.0' }, { addr: 'DB1.DBW0' });
  onBit('s7', { addr: 'M0.1' }, { addr: 'MW10' });
  onBit('enip', { addr: 'Flags.5' }, { addr: 'HmiBeat' });
  onBit('enip', { addr: 'HmiBeat', dtype: 'bool' }, { addr: 'HmiBeat', dtype: 'dint' });
  M.st.project.drivers = [{ type: 'modbus_tcp', name: 'plc', host: 'h', write_ranges: ['holding:0-9'], heartbeat_tag: 'beat', map: [{ tag: 'beat', area: 'holding', addr: 5 }] }];
  const refs = [];
  M.eachTagRef((name, set, loc, what) => { if (what === 'heartbeat_tag') refs.push(name); });
  deq(refs, ['beat']);
  // the fields: on every PLC driver and only there (--check reads the same table: check_schema.inc)
  for (const [type, d] of Object.entries(SCHEMA.drivers)) {
    const has = d.fields.some(f => f.k === 'heartbeat_tag' && f.t === 'tag') && d.fields.some(f => f.k === 'heartbeat_ms' && f.t === 'number');
    assert.equal(has, M.HEARTBEAT_TYPES.includes(type), type);
  }
  // the problems have a Japanese form
  const ctx = vm.createContext({ console, navigator: { language: 'ja-JP' } });
  for (const f of ['i18n.js', 'i18n_ja.js']) vm.runInContext(fs.readFileSync(path.join(JS_DIR, f), 'utf8'), ctx, { filename: f });
  const I18N = vm.runInContext('I18N', ctx);
  I18N.init();
  for (const t of ['plc: heartbeat_tag "bit" is a bool tag: the heartbeat counts 0, 1, 2 ... (an int tag)',
    'plc: heartbeat_tag "from1": its limits (min / max) do not take 0 and 1 - the heartbeat counts 0, 1, 2 ...',
    'plc: heartbeat_tag "beat": this driver does not write it - put it in the map of this driver, on a word that is written (access rw or wo)', bitMsg])
    assert.notEqual(I18N.t(t), t, 'no Japanese form: ' + t);
  for (const f of SCHEMA.drivers.modbus_tcp.fields.filter(x => /^heartbeat/.test(x.k))) assert.notEqual(I18N.t(f.hint), f.hint, 'no Japanese hint: ' + f.k);
});

// ---------------------------------------------------------------- the table of keys: defaults, ranges, values (#452, U1)
test('table: what a key takes - its default, range, values - and the line of its tooltip', () => {
  const { SCHEMA } = load();
  // a project place: its own entry and, for a log, those of every log (log_db)
  deq(SCHEMA.spec('mail', 'queue'), { d: 50, min: 1, max: 500, whole: true, out: 'advice' });
  deq(SCHEMA.spec('alarms', 'commit_s'), { min: 1, max: 60, whole: true, unit: 's', out: 'advice', d: 1 });
  assert.equal(SCHEMA.spec('data_log', 'commit_s').d, 5);
  assert.equal(SCHEMA.spec('system_log', 'commit_s').d, undefined);          // (the system log does not read it)
  // a widget's own key (D2: refresh_ms has five defaults and floors), a driver's setting and a column of its map
  deq([5, 'trend', 'bar_chart', 'xy_chart', 'log_view', 'alarm_summary'].slice(1).map(t => [SCHEMA.spec('widget:' + t, 'refresh_ms').d, SCHEMA.spec('widget:' + t, 'refresh_ms').min]),
    [[2000, 250], [10000, 1000], [250, 50], [2000, 500], [5000, 1000]]);
  deq(SCHEMA.spec('drv:s7', 'port'), { d: 102, min: 1, max: 65535, whole: true, address: true, out: 'problem' });
  assert.equal(SCHEMA.spec('drv:ethernet_ip', 'slot').max, 255);           // (another name of a driver type, a key the designer does not edit)
  assert.deepEqual(plain(SCHEMA.spec('drv:modbus_rtu.map', 'area').alias), { hr: 'holding', ir: 'input', di: 'discrete' });
  // the line of the tooltip
  assert.equal(SCHEMA.specText(SCHEMA.spec('mail', 'queue')), 'default 50 · 1 .. 500, a whole number');
  assert.equal(SCHEMA.specText(SCHEMA.spec('widget:log_view', 'refresh_ms')), 'default 2000 ms · ≥ 500 ms (or 0)');
  assert.equal(SCHEMA.specText(SCHEMA.spec('widget:alarm_list', 'shelve_on_hold'), w => ({ default: '既定', on: 'オン' })[w] || w), '既定 オン');
  assert.equal(SCHEMA.specText(SCHEMA.spec('key_management', 'enabled')), 'default true on the device (fbdev / drm), false on a PC (SDL)');
  assert.equal(SCHEMA.specText({}), '');
});

test('table: ONE check of range, whole number and values - the words of hml_runtime --check (Checker::check_values)', () => {
  const { SCHEMA } = load();
  const said = (place, o) => SCHEMA.valueProblems(place, o).map(p => (p.advice ? 'advice: ' : 'problem: ') + p.text);
  // a number the runtime takes the nearest of: advice that names it (D6)
  deq(said('mail', { queue: 1000, retries: -1, timeout_ms: 50, port: 99999 }),
    ['advice: queue 1000: 1 .. 500 (a whole number) - the device uses 500', 'advice: retries -1: 0 .. 100 (a whole number) - the device uses 0',
     'advice: timeout_ms 50: 1000 .. 120000 (a whole number) - the device uses 1000']);                 // (port: the mail section's own check)
  deq(said('uploads', { retry_s: 1.5, keep: 0 }), ['advice: retry_s 1.5: 5 .. 86400 (a whole number) - the device uses 5', 'advice: keep 0: 1 .. 500 (a whole number) - the device uses 1']);
  deq(said('recipes', { verify_ms: 70000 }), ['advice: verify_ms 70000: 0 .. 60000 - the device uses 60000']);
  deq(said('alarms', { commit_s: 0, flood_minutes: 5000 }), ['advice: commit_s 0: 1 .. 60 (a whole number) - the device uses 1', 'advice: flood_minutes 5000: 1 .. 1440 (a whole number) - the device uses 1440']);
  // what --check refused before the table stays a problem: below "ok", a text where a number is, a problem range
  deq(said('scanner', { gap_ms: 2, min_length: 0 }), ['advice: gap_ms 2: 5 .. 1000 (a whole number) - the device uses 5', 'problem: min_length 0: 1 or more']);
  deq(said('alarms.items', { delay_ms: -1, clear_delay_ms: 7200000, deadband: 'x' }),
    ['problem: delay_ms -1: 0 or more', 'advice: clear_delay_ms 7200000: 0 .. 3600000 - the device uses 3600000', 'problem: deadband "x" is not a number (0 or more)']);
  deq(said('sound', { volume: 120, gpio: 3.5, output: 'speaker' }),
    ['problem: volume 120: 0 .. 100', 'problem: gpio 3.5: 0 .. 511 (a whole number)', 'problem: output "speaker" is not one of auto, audio, gpio, none']);
  deq(said('widget:bar_chart', { bars: 100, bucket_s: 5, start: 'week' }), ['problem: bars 100: 1 .. 48', 'problem: bucket_s 5: 60 .. 86400', 'problem: start "week" is not one of now, day']);
  deq(said('widget:trend', { range_s: 10 }), ['problem: range_s 10: 60 or more']);
  // a text where a number is: a problem where --check refused it before; a "loose" key is read as the runtime reads it
  deq(said('widget:bar_chart', { bars: '100' }), ['problem: bars "100": 1 .. 48']);
  deq(said('widget:bar_chart', { bars: '12' }), []);
  deq(said('screen_saver', { after_s: '60' }), ['problem: after_s "60" is not a number (0 or more)']);
  deq(said('mail', { queue: '1000', retries: null }), ['advice: queue "1000": 1 .. 500 (a whole number) - the device uses 500', 'advice: retries null is not a number - the device uses 5']);
  deq(said('widget:trend', { range_s: 40000000 }), ['advice: range_s 40000000: 60 .. 31622400 - the device uses 31622400']);
  // only while another key says so (D3: a script's interval_ms counts with "trigger": "interval"; a data log group's too)
  deq(said('scripts', { trigger: 'interval', interval_ms: 5 }), ['problem: interval_ms 5: 10 or more']);
  deq(said('scripts', { trigger: 'tag', interval_ms: 5 }), []);
  deq(said('data_log.groups', { interval_ms: 50 }), ['advice: interval_ms 50: 100 or more - the device uses 100']);
  deq(said('data_log.groups', { trigger: 'change', interval_ms: 50 }), []);
  deq(said('drv:mqtt.publish', { interval_ms: 50, qos: 2 }), ['advice: interval_ms 50: 100 .. 86400000 - the device uses 100', 'advice: qos 2: 0 .. 1 (a whole number) - the device uses 1']);
  // another name or another case of a value: advice with the official one (D7, D10); unknown: a problem
  // (access is map_access's: checked with the rows of a driver, not by the table - M.problems)
  deq(said('drv:modbus_tcp.map', { area: 'hr', access: 'RO' }), ['advice: area "hr": write "holding" (another name of it)']);
  deq(said('drv:modbus_tcp.map', { area: 'hreg', access: 'r0' }),
    ['problem: area "hreg" is not one of holding, input, coil, discrete (it is taken as holding)']);
  deq(said('simulation.items', { mode: 'sawtooth' }), ['advice: mode "sawtooth": write "ramp" (another name of it)']);
  deq(said('simulation.items', { mode: 'Sine' }), ['advice: mode "Sine": write "sine" (the same for the device)']);
  deq(said('schedules', { days: 'all' }), ['advice: days "all": write "daily" (another name of it)']);
  deq(said('schedules', { days: ['Mon', 'fri'] }), ['advice: days "Mon": write "mon" (the same for the device)']);
  deq(said('drv:opcua_server', { security: 'maybe' }), ['problem: security "maybe" is not one of sign_encrypt, sign, none']);
  deq(said('locale', { date: 'german', decimal: ',' }), ['problem: date "german" is not one of ymd, dmy, mdy']);
  // no text at all: the runtime takes the default, as for a key that is not there - advice
  deq(said('locale', { date: 5 }), ['advice: date 5 is not one of ymd, dmy, mdy - the device uses "ymd"']);
  // what is right says nothing; a key the table says nothing of neither
  deq(said('mail', { queue: 500, retries: 0 }), []);
  deq(said('widget:log_view', { refresh_ms: 0, min_level: 'warn' }), []);
  deq(said('drv:modbus_tcp.map', { area: 'coil', access: '' }), []);
  deq(said('nowhere', { x: 1 }), []);
});

test('table: the numbers of a driver (D5) - the designer checks them as --check does: an address is a problem, a time advice', () => {
  const { SCHEMA } = load();
  const said = d => SCHEMA.driverNumberProblems(d).map(p => (p.advice ? 'advice: ' : 'problem: ') + (p.at ? p.at + ': ' : '') + p.text);
  deq(said({ type: 'modbus_tcp', port: 70000, unit_id: 300, poll_ms: 0, timeout_ms: 5000000000, map: [{ tag: 'x', unit_id: 256 }] }), [
    'problem: port 70000: 1 .. 65535 (a whole number) - the driver is not started (a number made to fit would be another device\'s)',
    'problem: unit_id 300: 0 .. 255 (a whole number) - the driver is not started (a number made to fit would be another device\'s)',
    'problem: poll_ms: more than 0 ms',
    'advice: timeout_ms 5000000000: 1 .. 4294967295 (a whole number) - 4294967295 is used',
    'problem: map[0]: unit_id 256: 0 .. 255 (a whole number) - the driver is not started (a number made to fit would be another device\'s)']);
  deq(said({ type: 'modbus_rtu', unit_id: 248, baud: 10, port: '502' }), [
    'problem: unit_id 248: 0 .. 247 (a whole number) - the driver is not started (a number made to fit would be another device\'s)',
    'advice: baud 10: 50 .. 4000000 (a whole number)',
    'advice: port "502" is a text: it is read as 502 - write it as a number']);
  deq(said({ type: 's7', rack: 8, slot: 1 }), ['problem: rack 8: 0 .. 7 (a whole number) - the driver is not started (a number made to fit would be another device\'s)']);
  deq(said({ type: 'mqtt', keepalive_s: 1, qos: 1, reconnect_ms: 60000 }),
    ['advice: keepalive_s 1: 5 .. 3600 (a whole number) - 5 is used', 'advice: reconnect_ms 60000: 100 .. 30000 (a whole number) - 30000 is used']);
  deq(said({ type: 'slmp', port: 5007, network: 0, pc: 255, io: 1023 }), []);
  // (#950: these two were said by --check only)
  deq(said({ type: 'modbus_tcp', read_max: 300, send_wait_ms: 2000 }),
    ['advice: read_max 300: 1 .. 125 (a whole number)', 'advice: send_wait_ms 2000: 0 .. 1000 (a whole number) - 1000 is used']);
  deq(said({ type: 'modbus_rtu', read_max: 0 }), ['advice: read_max 0: 1 .. 125 (a whole number)']);
  deq(said({ type: 'modbus_ascii', read_max: 2.5 }), ['advice: read_max 2.5: 1 .. 125 (a whole number)']);
  deq(said({ type: 'modbus_tcp', read_max: 125, send_wait_ms: 0 }), []);
});

test('problems: the designer says the table\'s ranges and values, with the drivers\' numbers; the advice is marked', () => {
  const { M } = load();
  M.newProject('t', 800, 480);
  const p = M.st.project;
  p.tags = [{ name: 'n', type: 'int' }];
  p.mail = { host: 'smtp.example.com', from: 'a@example.com', to: 'b@example.com', queue: 1000 };
  p.drivers = [{ type: 'modbus_tcp', name: 'plc', host: 'h', port: 0, write_ranges: ['holding:0-9'], map: [{ tag: 'n', area: 'hr', addr: 1 }] }];
  M.screen().children = [{ type: 'obj', w: 10, h: 10 }, { type: 'bar_chart', group: 'g', tag: 'n', bars: 100 }];
  const all = M.findings();                                     // (problems and advice: M.problems() and M.advice() split them)
  const find = re => all.find(x => re.test(x.text));
  assert.ok(find(/^mail: queue 1000: 1 \.\. 500 \(a whole number\) - the device uses 500$/).advice);
  assert.ok(!find(/^plc: port 0: 1 \.\. 65535/).advice);
  assert.ok(find(/^plc: map row 1: area "hr": write "holding" \(another name of it\)$/).advice);
  assert.ok(find(/^type "obj": write "panel" \(another name of it\)$/));
  assert.ok(!all.some(x => /unknown widget type "obj"/.test(x.text)));
  assert.ok(!find(/^bars 100: 1 \.\. 48$/).advice);
  assert.ok(M.advice().some(x => /^mail: queue 1000/.test(x.text)) && !M.problems().some(x => /^mail: queue 1000/.test(x.text)));
});

test('table: the designer\'s number fields and hints take the default and the range from the table, not from a hint text', () => {
  const { SCHEMA } = load();
  const src = ['schema.js', 'panels.js'].map(f => fs.readFileSync(path.join(JS_DIR, f), 'utf8')).join('\n');
  // (a hint of a key the table has a default of says no default of its own: tools/spec_drift.js "hint-default")
  for (const [type, d] of Object.entries(SCHEMA.drivers))
    for (const f of d.fields.concat(...(d.tables || (d.table ? [d.table] : [])).map(t => t.columns)))
      if (f.t === 'number' && f.d !== undefined) assert.ok(!/\bdefault\b/.test(f.hint || ''), type + '.' + f.k + ': ' + f.hint);
  // (left: the pages whose keys are not in the table yet - users, system_access)
  const left = src.split('\n').filter(l => /\(default \d+\)/.test(l.replace(/\/\/.*$/, '')) && !/k: '(max_failures|lock_s|hold_s)'/.test(l));
  deq(left, []);
});

// (#452: a project with a PLC driver; the texts of what is said, and their Japanese form)
function plcProject() {
  const g = load();
  g.M.newProject('T', 800, 480);
  const p = g.M.st.project;
  p.tags = [{ name: 'a', type: 'int' }, { name: 'b', type: 'int' }, { name: 'lot', type: 'string' }, { name: 'note', type: 'string' }];
  p.drivers = [{ type: 'slmp', name: 'plc', host: 'h', write_ranges: ['D0-D99'], map: [{ tag: 'a', addr: 'D1', access: 'r0' }, { tag: 'b', addr: 'D2', access: 'RW' }, { tag: 'lot', addr: 'D10', dtype: 'string', length: 10 }] },
    { type: 'opcua_server', name: 'srv', security: 'none', tags: [{ tag: 'a', access: 'writeonly' }, { tag: 'b', access: 'ro' }] }];
  return Object.assign(g, { p, texts: list => list.map(x => x.text) });
}
function inJapanese(texts) {
  const ctx = vm.createContext({ console, navigator: { language: 'ja-JP' } });
  for (const f of ['i18n.js', 'i18n_ja.js']) vm.runInContext(fs.readFileSync(path.join(JS_DIR, f), 'utf8'), ctx, { filename: f });
  const I18N = vm.runInContext('I18N', ctx);
  I18N.init();
  assert.ok(texts.length);
  for (const t of texts) assert.notEqual(I18N.t(t), t, 'no Japanese form: ' + t);
}

test('M.problems: an access of a map row the runtime does not know is a problem - read only now; "RW" is advice (#452)', () => {
  const { M, p, texts } = plcProject();
  assert.ok(texts(M.problems()).includes('plc: map row 1: access "r0" is not ro, rw or wo (it is taken as ro: the value is not written)'), texts(M.problems()).join(' | '));
  assert.ok(texts(M.problems()).includes('srv: tag 1: access "writeonly" is not ro, rw or wo (it is taken as ro: the value is not written)'));
  assert.ok(!texts(M.problems()).some(t => /map row 2|tag 2/.test(t)));
  assert.ok(texts(M.advice()).includes('plc: map row 2: access "RW": write it in small letters ("rw")'));
  deq([M.rowAccess({}), M.rowAccess({}, 'ro'), M.rowAccess({ access: 'Wo' }), M.rowAccess({ access: 'read' }), M.rowAccess({ access: 1 })], ['rw', 'ro', 'wo', 'ro', 'ro']);
  // (a heartbeat on a row with an unknown access is not written)
  p.tags.push({ name: 'beat', type: 'int' });
  p.drivers[0].heartbeat_tag = 'beat';
  p.drivers[0].map.push({ tag: 'beat', addr: 'D20', access: 'read' });
  assert.ok(texts(M.problems()).some(t => /heartbeat_tag "beat": this driver does not write it/.test(t)));
  inJapanese(texts(M.findings()).filter(x => /access/.test(x)));
});

test('M.problems: a corner of system_access the runtime does not know is a problem - no corner opens the settings now (#452)', () => {
  const { M, p, texts } = plcProject();
  p.system_access = { hold: 'middle' };
  assert.ok(texts(M.problems()).includes('system_access: hold "middle" is not top_left, top_right, bottom_left, bottom_right or none (it is taken as none: no corner opens the system settings)'));
  p.system_access = { hold: 'Top_Right' };
  assert.ok(!texts(M.problems()).some(t => /system_access/.test(t)));
  p.system_access = { hold: 'middle' };
  inJapanese(texts(M.problems()).filter(x => /system_access/.test(x)));
});

test('M.advice: a project with a PLC and without users is advised to add them - advice, not a problem (#452)', () => {
  const { M, p, texts } = plcProject();
  const users = /has no users/;
  assert.ok(texts(M.advice()).some(t => /^the project talks to a PLC and has no users: without users anybody who holds the top_left corner for 3 s opens the system settings/.test(t)));
  assert.ok(!texts(M.problems()).some(t => users.test(t)));
  deq(M.findings().length, M.problems().length + M.advice().length);
  p.system_access = { hold: 'bottom_right', hold_s: 5 };
  assert.ok(texts(M.advice()).some(t => /holds the bottom_right corner for 5 s/.test(t)));
  p.system_access = { hold: 'none' };
  assert.ok(texts(M.advice()).some(t => /presses a button with \{ "action": "system" \}/.test(t)));
  inJapanese(texts(M.advice()).filter(x => users.test(x)));
  M.setUsers(true);
  assert.ok(!texts(M.advice()).some(t => users.test(t)));
  M.setUsers(false);
  p.drivers[0].enabled = false;                                          // (switched off; the OPC UA server is no PLC)
  assert.ok(!texts(M.advice()).some(t => users.test(t)));
});

test('M.problems / M.advice: call - the internal functions are a problem, three are advice to use the action; the designer offers neither (#452)', () => {
  const { M, texts } = plcProject();
  M.st.screens[0].data.children = [
    { type: 'button', on_click: { action: 'call', fn: 'user.key', arg: '1' } },
    { type: 'button', on_click: { action: 'call', fn: 'system.refresh', arg: 'network' } },
    { type: 'button', on_click: { action: 'call', fn: 'lang.set', arg: 'ja' } },
    { type: 'button', on_click: { action: 'call', fn: 'user.logout' } },
    { type: 'button', on_click: { action: 'call', fn: 'alarm.ack_all' } }];
  const at = (list, i) => list.filter(x => x.screen === 0 && x.path && x.path[0] === i).map(x => x.text);
  deq(at(M.problems(), 0), ['call: user.key is an internal function: a project cannot use it']);
  deq(at(M.problems(), 1), ['call: system.refresh is an internal function: a project cannot use it']);
  deq(at(M.advice(), 2), ['call: lang.set is the same as the action { "action": "language", "lang": ... }: use the action']);
  deq(at(M.advice(), 3), ['call: user.logout is the same as the action { "action": "logout" }: use the action']);
  deq(at(M.advice(), 4).concat(at(M.problems(), 4)), []);
  // the list of functions the designer offers has neither kind (index.html)
  const html = fs.readFileSync(path.join(JS_DIR, '..', 'index.html'), 'utf8');
  const offered = [...html.match(/<datalist id="dl-fns">(.*?)<\/datalist>/)[1].matchAll(/value="([^"]+)"/g)].map(m => m[1]);
  assert.ok(offered.includes('alarm.ack_all') && offered.includes('system.apply'));
  for (const fn of M.INTERNAL_FNS.concat(Object.keys(M.FN_ACTIONS))) assert.ok(!offered.includes(fn), fn + ' is offered');
  inJapanese(texts(M.findings()).filter(x => /^call:/.test(x)));
});

test('M.advice: a textarea on a tag of a PLC is advised to be a data display with input - not one on a tag of the HMI (#452)', () => {
  const { M, texts } = plcProject();
  M.st.screens[0].data.children = [
    { type: 'textarea', bind: 'lot' }, { type: 'textarea', bind: { text: { tag: 'lot' } } }, { type: 'textarea', bind: 'note' },
    { type: 'text_display', input: true, bind: 'lot' }, { type: 'textarea', bind: { text: { tag: 'lot', two_way: false } } }];
  const at = (list, i) => list.filter(x => x.screen === 0 && x.path && x.path[0] === i).map(x => x.text);
  deq(at(M.advice(), 0), ['textarea on "lot", a tag of a PLC: use a data display with "input": true: a textarea writes the tag at every change']);
  assert.equal(at(M.advice(), 1).length, 1);
  for (const i of [2, 3, 4]) deq(at(M.advice(), i), [], 'widget ' + i);
  assert.ok(!texts(M.problems()).some(t => /textarea/.test(t)));
  inJapanese(texts(M.advice()).filter(x => /^textarea/.test(x)));
});

// ---------------------------------------------------------------- one name each (#452): "simulation", the official spellings
const ALIASES = path.join(__dirname, '..', '..', '..', 'tests', 'assets', 'aliases');
const aliasFiles = which => ({ project: fs.readFileSync(path.join(ALIASES, which, 'project.json'), 'utf8'), a: fs.readFileSync(path.join(ALIASES, which, 'screens', 'a.json'), 'utf8') });

test('Save: a value written with another name is written in its official spelling, nothing else changes (#452)', () => {
  const { M, U } = load();
  const before = aliasFiles('before'), saved = aliasFiles('saved');
  M.loadFromHost({ path: '/p/project.json', dir: '/p', project: before.project, screens: [{ file: 'screens/a.json', text: before.a }, { inline: true }] });
  const files = Object.fromEntries(M.filesToWrite().map(f => [f.rel, f.text]));
  // what the Save writes is tests/assets/aliases/saved (tests/test_check.cpp: --check gives no advice of another name for it)
  assert.equal(files['project.json'], saved.project);
  assert.equal(files['screens/a.json'], saved.a);
  // every value that differs, and nothing else: the same keys in the same order, the same forms
  const diffs = [];
  const walk = (a, b, at) => {
    if (a && b && typeof a === 'object' && typeof b === 'object') {
      assert.equal(Array.isArray(a), Array.isArray(b), at);
      const ka = Object.keys(a), kb = Object.keys(b);
      // (a driver named by its type keeps that name: "opcua" -> type opcua_server, name opcua; one without a name gets its
      // type as its name - #483)
      if (ka.join() !== kb.join()) { assert.deepEqual(kb.filter(k => !ka.includes(k)), ['name'], at); diffs.push(at + '.name=' + b.name); }
      for (const k of ka) walk(a[k], b[k], at + '.' + k);
    } else if (a !== b) diffs.push(at + ': ' + a + ' -> ' + b);
  };
  walk(U.parseLooseJson(before.project), JSON.parse(saved.project), 'project');
  walk(U.parseLooseJson(before.a), JSON.parse(saved.a), 'a');
  deq(diffs, [
    'project.schedules.0.days: all -> daily', 'project.schedules.1.days: ALL, Mon,fri -> daily, mon,fri',
    'project.schedules.2.days.0: all -> daily', 'project.schedules.2.days.1: Sat -> sat',
    'project.simulation.items.0.mode: sawtooth -> ramp', 'project.simulation.items.1.mode: Toggle -> square', 'project.simulation.items.2.mode: Sine -> sine',
    'project.drivers.0.map.0.area: hr -> holding', 'project.drivers.0.map.1.area: IR -> input', 'project.drivers.0.map.2.area: di -> discrete', 'project.drivers.0.map.3.area: Coil -> coil',
    'project.drivers.1.type: ethernet_ip -> enip', 'project.drivers.2.name=opcua', 'project.drivers.2.type: opcua -> opcua_server',
    'project.drivers.3.name=sim', 'project.drivers.3.items.0.mode: SAWTOOTH -> ramp', 'project.screens.1.children.0.type: container -> panel',
    'a.children.0.type: obj -> panel', 'a.children.0.children.0.type: container -> panel']);
  // ("obj" as a label's text, a data log group named "sawtooth", a driver named "hr", "_note": what is no such value stays)
  // the model is what was saved: the problems list has no advice of another name left
  assert.ok(!M.advice().some(x => /another name of it|the same for the device/.test(x.text)), M.advice().map(x => x.text).join(' | '));
  // a second Save writes the same
  deq(M.filesToWrite().map(f => f.text), [saved.project, saved.a]);
});

test('Save: the official spellings reach every place of the table that has another name of a value', () => {
  const { SCHEMA } = load();
  // the places of the table whose keys have `alias` or `nocase`: M.officialSpellings walks the sections of project.json
  // (projectKeys), the drivers ("drv:") and the widgets - a place elsewhere would be left out by a Save
  const places = new Set();
  const look = (place, fields) => { for (const f of fields) if (f.alias || f.nocase) places.add(place); };
  for (const [p, keys] of Object.entries(SCHEMA.values)) look(p, Object.values(keys));
  for (const [t, d] of Object.entries(SCHEMA.drivers)) { look('drv:' + t, d.fields); for (const tb of d.tables || (d.table ? [d.table] : [])) look('drv:' + t + '.' + tb.key, tb.columns); }
  for (const [t, d] of Object.entries(SCHEMA.types)) look('widget:' + t, d.props || []);
  look('widget', SCHEMA.common.concat(SCHEMA.flags, SCHEMA.flex, SCHEMA.access));
  look('held_feedback', SCHEMA.heldFeedback || []);
  for (const [a, f] of Object.entries(SCHEMA.actions)) look('action:' + a, f);
  assert.ok(places.size >= 4, [...places].join());
  for (const p of places) assert.ok(/^(drv:|widget|held_feedback$)/.test(p) || SCHEMA.projectKeys[p], p + ' is not walked by M.officialSpellings');
});

test('sim drivers: the designer offers to move their items into "simulation" when that changes nothing (#452)', () => {
  const { M } = load();
  const plan = p => { M.newProject('T', 800, 480); Object.assign(M.st.project, p); return M.simMove(); };
  assert.equal(plan({ drivers: [{ type: 'modbus_tcp' }] }), null);
  // no section: made, on as the first sim driver is; the items in their order
  deq(plan({ drivers: [{ type: 'modbus_tcp' }, { type: 'sim', items: [{ tag: 'a' }] }, { type: 'sim', name: 'two', items: [{ tag: 'b' }, { tag: 'c' }] }] }),
    { drivers: [1, 2], items: 3, make: true, off: false });
  M.moveSimDrivers();
  deq(M.st.project.simulation, { items: [{ tag: 'a' }, { tag: 'b' }, { tag: 'c' }] });
  deq(M.st.project.drivers, [{ type: 'modbus_tcp' }]);
  assert.equal(M.st.dirty, true);
  M.undo();
  assert.equal(M.st.project.simulation, undefined);
  assert.equal(M.st.project.drivers.length, 3);
  // a section: its items first; only the drivers that are on or off as it is go (an off driver into an on section would start)
  deq(plan({ simulation: { items: [{ tag: 'x' }] }, drivers: [{ type: 'sim', enabled: false, items: [{ tag: 'a' }] }, { type: 'sim', items: [{ tag: 'b' }] }] }),
    { drivers: [1], items: 1, make: false, off: false });
  M.moveSimDrivers();
  deq(M.st.project.simulation, { items: [{ tag: 'x' }, { tag: 'b' }] });
  deq(M.st.project.drivers, [{ type: 'sim', enabled: false, items: [{ tag: 'a' }] }]);
  assert.equal(M.simMove(), null, 'what is left cannot go');
  // all off: an off section
  deq(plan({ drivers: [{ type: 'sim', enabled: false, items: [{ tag: 'a' }] }] }), { drivers: [0], items: 1, make: true, off: true });
  M.moveSimDrivers();
  deq(M.st.project.simulation, { enabled: false, items: [{ tag: 'a' }] });
  // a driver that is on without items makes sys.sim.active 1 by itself: it goes only when the section moves values
  assert.equal(plan({ drivers: [{ type: 'sim', items: [] }] }), null);
  assert.equal(plan({ simulation: { items: [] }, drivers: [{ type: 'sim' }] }), null);
  deq(plan({ simulation: { items: [{ tag: 'x' }] }, drivers: [{ type: 'sim' }] }), { drivers: [0], items: 0, make: false, off: false });
  // a section the runtime does not read as one: left alone
  assert.equal(plan({ simulation: [], drivers: [{ type: 'sim', items: [{ tag: 'a' }] }] }), null);
  assert.equal(plan({ simulation: { items: 'x' }, drivers: [{ type: 'sim', items: [{ tag: 'a' }] }] }), null);
  // a Save moves nothing (that is asked when the project is opened): the driver stays, its values in their official spelling
  plan({ drivers: [{ type: 'sim', items: [{ tag: 'a', mode: 'sawtooth' }] }] });
  deq(JSON.parse(M.filesToWrite()[0].text).drivers, [{ type: 'sim', name: 'sim', items: [{ tag: 'a', mode: 'ramp' }] }]);
});

test('M.advice: a sim driver and a driver type of another name are advice, as --check says them; in Japanese too (#452)', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.st.project.drivers = [{ type: 'sim', items: [] }, { type: 'opcua' }, { type: 'ethernet_ip', name: 'line', host: 'h' }];
  const said = M.advice().map(x => x.text);
  for (const t of ['sim: a driver of type "sim": write its items under "simulation" (the same items)',
                   'opcua: type "opcua": write "opcua_server" (another name of it), with "name": "opcua" (the name it has now)',
                   'line: type "ethernet_ip": write "enip" (another name of it)'])
    assert.ok(said.includes(t), t + ' | ' + said.join(' | '));
  assert.ok(!M.problems().some(x => /a driver of type "sim"|another name/.test(x.text)));
  inJapanese(said.filter(t => /"sim"|another name/.test(t)));
});

test('M.problems: one tag, one device - two drivers, a reader and a writer, an MQTT subscribe and a PLC row, two rows of one map; a publish is fine; as --check says, in Japanese too (#483)', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.st.project.drivers = [
    { type: 'modbus_tcp', name: 'A', host: 'h', map: [{ tag: 'two', addr: 1 }, { tag: 'rw', addr: 2, access: 'ro' }, { tag: 'dup', addr: 3 }, { tag: 'dup', addr: 4 }, { tag: 'pub', addr: 5 }] },
    { type: 'slmp', name: 'B', host: 'h', map: [{ tag: 'two', addr: 'D1', access: 'ro' }, { tag: 'rw', addr: 'D2', access: 'wo' }, { tag: 'cmd', addr: 'D3' }] },
    { type: 'mqtt', name: 'mq', host: 'b', subscribe: [{ tag: 'cmd', topic: 'c' }, { topic: 'm', fields: { '/a': 'sub2' } }], publish: [{ tag: 'pub', topic: 'p' }] },
    { type: 'mqtt', name: 'mq2', host: 'b', subscribe: ['sub2'] },
    { type: 'fins', name: 'C', enabled: false, host: 'h', map: [{ tag: 'off', addr: 'DM1' }] },
    { type: 's7', name: 'D', host: 'h', map: [{ tag: 'off', addr: 'DB1.DBW0' }] }];
  const said = M.problems().filter(x => /one tag, one/.test(x.text));
  const tail = ' - one tag, one device: give each its own tag (a transfer or a script copies a value from one to the other)';
  deq(said.map(x => x.text).sort(), [
    'A: map[3]: tag "dup" is already in map[2] (one tag, one row: give the other row its own tag)',
    'B: map[0]: tag "two" is also in drivers[0] (A): map[0]' + tail,
    'B: map[1]: tag "rw" is also in drivers[0] (A): map[1]' + tail,
    'D: map[0]: tag "off" is also in drivers[4] (C): map[0]' + tail,            // (C is switched off: System > Driver switches it on)
    'mq2: subscribe[0]: tag "sub2" is also in drivers[2] (mq): subscribe[1]' + tail,
    'mq: subscribe[0]: tag "cmd" is also in drivers[1] (B): map[2]' + tail].sort());
  const two = said.find(x => /"two"/.test(x.text));
  assert.equal(two.view, 'drivers');
  assert.equal(two.index, 1);
  assert.equal(two.row, 0);
  assert.ok(!said.some(x => /"pub"/.test(x.text)));                          // a PLC tag published to MQTT: fine
  inJapanese(said.map(x => x.text));
});

test('M.problems: a driver\'s name is its ID - two of one name (two of a type without "name", a name written twice, one switched off) are a problem, as --check says; in Japanese too (#483)', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.st.project.drivers = [{ type: 'modbus_tcp', host: 'h' }, { type: 'modbus_tcp', host: 'h' }, { type: 'slmp', name: 'plc', host: 'h' },
                          { type: 'fins', name: 'plc', host: 'h', enabled: false }, { type: 's7', host: 'h' }];
  deq(M.driverNames(M.st.project.drivers), ['modbus_tcp', 'modbus_tcp', 'plc', 'plc', 's7']);     // (as src/driver.cpp: nothing is numbered)
  const said = M.problems().map(x => x.text).filter(t => /is also the name of/.test(t));
  deq(said, ['modbus_tcp: no "name", and its type is also the name of drivers[0] - a driver\'s name is its ID (its tags, its "No connection" alarm, sys.comm.lost.modbus_tcp, its settings on the device): give each driver its own "name"',
             'plc: "name": "plc" is also the name of drivers[2] - a driver\'s name is its ID (its tags, its "No connection" alarm, sys.comm.lost.plc, its settings on the device): give each driver its own "name"']);
  assert.ok(!M.advice().some(x => /is also the name of/.test(x.text)));
  inJapanese(said);
});

test('Save: a driver without "name", or of a name an earlier one has, gets the name 0.11.0 ran it under - its type, <name>#2, <name>#3 (every entry counted, a name taken skipped) - so an old project comes out valid and its device settings, sys.comm.lost.<name>#2 stay with the same driver (#483, Q5B-2)', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.st.project.drivers = [{ type: 'modbus_tcp', host: 'h' }, { type: 'modbus_tcp', host: 'h2' }, { type: 's7', host: 'h' }, { type: 'slmp', name: 'line' },
                          { host: 'x' }, { type: 'modbus_tcp', name: 'modbus_tcp#3' }, { type: 'modbus_tcp', host: 'h3' }, { type: 'slmp', name: 'fins' }, { type: 'fins' }];
  assert.equal(M.problems().filter(x => /is also the name of/.test(x.text)).length, 3);     // (before: drivers[1], [6] are modbus_tcp, [8] is fins)
  deq(M.runDriverNames(M.st.project.drivers), ['modbus_tcp', 'modbus_tcp#2', 's7', 'line', 'driver', 'modbus_tcp#3', 'modbus_tcp#4', 'fins', 'fins#2']);
  const saved = JSON.parse(M.filesToWrite()[0].text).drivers;
  deq(saved, [{ type: 'modbus_tcp', name: 'modbus_tcp', host: 'h' }, { type: 'modbus_tcp', name: 'modbus_tcp#2', host: 'h2' }, { type: 's7', name: 's7', host: 'h' },
              { type: 'slmp', name: 'line' }, { host: 'x' }, { type: 'modbus_tcp', name: 'modbus_tcp#3' }, { type: 'modbus_tcp', name: 'modbus_tcp#4', host: 'h3' },
              { type: 'slmp', name: 'fins' }, { type: 'fins', name: 'fins#2' }]);
  assert.deepEqual(Object.keys(saved[1]), ['type', 'name', 'host']);
  assert.ok(!M.problems().some(x => /is also the name of/.test(x.text)));                    // (after: valid)
  deq(M.driverNames(M.st.project.drivers), M.runDriverNames(M.st.project.drivers));        // (the names it ran under: nothing moves)
  // a second Save changes nothing
  const again = M.filesToWrite()[0].text;
  assert.equal(M.filesToWrite()[0].text, again);
  // a new driver: <type>2, as before (#486)
  M.addDriver('modbus_tcp');
  assert.equal(M.st.project.drivers[9].name, 'modbus_tcp2');
});

test('Save: review of #486 cases - two modbus_tcp without "name" (twoname), and one without "name" before one named "modbus_tcp" (nm2): the names 0.11.0 ran them under (Q5B-2)', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  // twoname: project.local.json of 0.11.0 has "modbus_tcp" and "modbus_tcp#2"
  M.st.project.drivers = [{ type: 'modbus_tcp', host: 'a', map: [{ tag: 'a_val', addr: 10 }] }, { type: 'modbus_tcp', host: 'b', map: [{ tag: 'b_val', addr: 20 }] }];
  deq(JSON.parse(M.filesToWrite()[0].text).drivers.map(d => d.name), ['modbus_tcp', 'modbus_tcp#2']);
  // nm2: the second was named "modbus_tcp" by hand - 0.11.0 ran it as "modbus_tcp#2" (#486's Save named the FIRST
  // "modbus_tcp2" and left the second "modbus_tcp": PLC A's settings went to PLC B's map, a write reached PLC A)
  M.st.project.drivers = [{ type: 'modbus_tcp', host: 'a' }, { type: 'modbus_tcp', name: 'modbus_tcp', host: 'b' }];
  deq(JSON.parse(M.filesToWrite()[0].text).drivers, [{ type: 'modbus_tcp', name: 'modbus_tcp', host: 'a' }, { type: 'modbus_tcp', name: 'modbus_tcp#2', host: 'b' }]);
  // a switched-off driver counts, as in 0.11.0
  M.st.project.drivers = [{ type: 's7', enabled: false }, { type: 's7' }, { type: 's7', name: 's7#2' }];
  deq(JSON.parse(M.filesToWrite()[0].text).drivers.map(d => d.name), ['s7', 's7#3', 's7#2']);
  assert.ok(!M.problems().some(x => /is also the name of/.test(x.text)));
});

test('panel overflow (#487): the field of a panel, its range as --check says it, and its words in Japanese', () => {
  const { SCHEMA, M } = load();
  const f = SCHEMA.types.panel.props.find(p => p.k === 'overflow');
  assert.ok(f && f.t === 'number' && f.hint, 'a number field with a hint');
  const said = o => SCHEMA.valueProblems('widget:panel', o).map(p => (p.advice ? 'advice: ' : 'problem: ') + p.text);
  deq(said({ overflow: 24 }), []);
  deq(said({ overflow: 0 }), []);                                         // off
  deq(said({ overflow: 2000 }), ['advice: overflow 2000: 1 .. 1024 (a whole number) - the device uses 1024']);
  deq(said({ overflow: 2.5 }), ['advice: overflow 2.5: 1 .. 1024 (a whole number) - the device uses 2']);
  // the same in src/check_schema.inc, which --check reads
  deq(readInc().values['widget:panel'].overflow, { min: 1, max: 1024, off: 0, whole: true, out: 'advice' });
  deq(readInc().types.panel, ['overflow']);
  // the problems list says it at the widget
  M.st.project = { tags: [], screens: ['screens/a.json'] };
  M.st.screens = [{ file: 'screens/a.json', data: { name: 'a', children: [{ type: 'panel', overflow: 5000 }] } }];
  assert.ok(M.advice().some(p => /overflow 5000: 1 \.\. 1024/.test(p.text)), 'advice in the list');
  const ctx = vm.createContext({ console, navigator: { language: 'ja-JP' } });
  for (const x of ['i18n.js', 'i18n_ja.js']) vm.runInContext(fs.readFileSync(path.join(JS_DIR, x), 'utf8'), ctx, { filename: x });
  const I18N = vm.runInContext('I18N', ctx);
  I18N.init();
  I18N.lang = 'ja';
  assert.equal(I18N.label('overflow'), 'はみ出し表示');
  assert.notEqual(I18N.t(f.hint), f.hint, 'no Japanese hint');
});

// ---------------------------------------------------------------- model_connect.js: how the parts are connected (#491)

// a project as the host gives it: { project, screens: { name: data }, files: { 'scripts/x.lua': code } }
function connProject(project, screens, files) {
  const g = load();
  g.M.loadFromHost({ path: 'p/project.json', dir: 'p', project: JSON.stringify(Object.assign({ screens: Object.keys(screens).map(n => 'screens/' + n + '.json') }, project)),
    screens: Object.entries(screens).map(([n, d]) => ({ file: 'screens/' + n + '.json', text: JSON.stringify(Object.assign({ name: n }, d)) })),
    script_files: Object.entries(files || {}).map(([file, text]) => ({ file, text })) });
  return g;
}
const connTexts = M => M.connectionFindings().map(x => x.text);

test('connections: a button that does nothing; a checkable bound button and a button with an action are fine - as --check, advice (#491)', () => {
  const { M } = connProject({ start_screen: 'a', tags: [{ name: 'run', type: 'bool' }], simulation: { items: [{ tag: 'run', mode: 'square' }] } },
    { a: { children: [{ type: 'button', name: 'idle', text: 'Start' }, { type: 'button', text: 'Run', checkable: true, bind: { checked: 'run' } },
      { type: 'button', text: 'Stop', on_click: { action: 'set', tag: 'run', value: false } }] } });
  const f = M.connectionFindings();
  deq(f, [{ advice: true, text: 'button "idle": pressing it does nothing - give it an action (on_click), or make it a label', screen: 0, path: [0] }]);
  assert.ok(M.advice().some(x => x.text === f[0].text) && !M.problems().some(x => x.text === f[0].text));
});

test('connections: a tag shown that nothing gives a value; a fixed init, a simulation, an action give one; a tag written and used nowhere (#491)', () => {
  const { M } = connProject({ start_screen: 'a', tags: [{ name: 'lost', type: 'int' }, { name: 'zero', type: 'int', init: 0 }, { name: 'limit', type: 'int', init: 80 },
    { name: 'simd', type: 'int' }, { name: 'setp', type: 'int' }, { name: 'orphan', type: 'bool' }], simulation: { items: [{ tag: 'simd', mode: 'sine' }] } },
  { a: { children: [{ type: 'label', bind: 'lost' }, { type: 'label', bind: 'zero' }, { type: 'label', bind: 'limit' }, { type: 'label', bind: 'simd' }, { type: 'label', bind: 'setp' },
    { type: 'button', text: '+', on_click: { action: 'inc', tag: 'setp', by: 1 } }, { type: 'button', text: 'x', on_click: { action: 'set', tag: 'orphan', value: true } }] } });
  const t = connTexts(M);
  deq(t.filter(x => /^tag/.test(x)).map(x => x.replace(/ - .*/, '')).sort(), [
    'tag "lost": it is shown (or used by an alarm), but nothing gives it a value',
    'tag "orphan": it is written, but nothing uses it',
    'tag "zero": it is shown (or used by an alarm), but nothing gives it a value']);
  assert.equal(M.connectionFindings().find(x => /"orphan"/.test(x.text)).index, 5);
});

test('connections: a screen that nothing opens; the start screen, goto, popup and a script (inline or a file) open theirs (#491)', () => {
  const back = { children: [{ type: 'button', text: 'A', on_click: { action: 'goto', screen: 'a' } }] };
  const { M } = connProject({ start_screen: 'a', tags: [], scripts: [{ name: 's', trigger: 'startup', code: 'goto_screen("d")' }, { name: 'f', trigger: 'startup', file: 'scripts/f.lua' }] },
    { a: { children: [{ type: 'button', text: 'B', on_click: { action: 'goto', screen: 'b' } }, { type: 'button', text: 'C', on_click: { action: 'popup', screen: 'c' } }] },
      b: back, c: { popup: true, children: [{ type: 'button', text: 'x', on_click: { action: 'close' } }] }, d: back, e: back, lone: back },
    { 'scripts/f.lua': 'if false then goto_screen("e") end' });
  deq(M.connectionFindings(), [{ advice: true, screen: 5, path: [], text: 'screen "lone": nothing opens it - make it the start screen, or open it with a goto or popup action (or from a script), or delete it' }]);
});

test('connections: a script that builds a name covers every name holding its quoted parts; tag[name] every tag (#491)', () => {
  const tags = [{ name: 'm1_state', type: 'int' }, { name: 'm2_state', type: 'int' }, { name: 'lost', type: 'int' }];
  const shown = { children: [{ type: 'label', bind: 'm1_state' }, { type: 'label', bind: 'm2_state' }, { type: 'label', bind: 'lost' }] };
  const back = { children: [{ type: 'button', text: 'A', on_click: { action: 'goto', screen: 'a' } }] };
  let { M } = connProject({ start_screen: 'a', tags, scripts: [{ name: 's', trigger: 'interval', interval_ms: 200, file: 'scripts/s.lua' }] },
    { a: shown, page2: back, lone: back }, { 'scripts/s.lua': 'for i = 1, 2 do tag["m" .. i .. "_state"] = i end\nif false then goto_screen("page" .. 2) end' });
  deq(connTexts(M).map(x => x.replace(/ - .*/, '')), ['tag "lost": it is shown (or used by an alarm), but nothing gives it a value', 'screen "lone": nothing opens it']);
  ({ M } = connProject({ start_screen: 'a', tags, scripts: [{ name: 's', trigger: 'interval', interval_ms: 200, code: "local n = 'x' tag[n] = 1" }] }, { a: shown, page2: back }));
  deq(connTexts(M).map(x => x.replace(/ - .*/, '')), ['screen "page2": nothing opens it']);
});

test('connections: the shipped projects get no connection advice, their script files read as the host reads them (#491)', () => {
  const root = path.join(__dirname, '..', '..', '..', 'projects');
  for (const name of fs.readdirSync(root)) {
    const dir = path.join(root, name), pj = path.join(dir, 'project.json');
    if (!fs.existsSync(pj)) continue;
    const { M, U } = load();
    const text = fs.readFileSync(pj, 'utf8'), project = U.parseLooseJson(text);
    const screens = (project.screens || []).map(s => typeof s === 'string' ? { file: s, text: fs.readFileSync(path.join(dir, s), 'utf8') } : { inline: true });
    const script_files = (project.scripts || []).filter(s => s && typeof s.file === 'string').map(s => ({ file: s.file, text: fs.readFileSync(path.join(dir, s.file), 'utf8') }));
    M.loadFromHost({ path: pj, dir, project: text, screens, script_files });
    deq(connTexts(M), [], name);
  }
});

test('connections: every text has a Japanese form (#491)', () => {
  const ctx = vm.createContext({ console, navigator: { language: 'ja-JP' } });
  for (const f of ['i18n.js', 'i18n_ja.js']) vm.runInContext(fs.readFileSync(path.join(JS_DIR, f), 'utf8'), ctx, { filename: f });
  const I18N = vm.runInContext('I18N', ctx);
  I18N.init();
  for (const t of ['button "idle": pressing it does nothing - give it an action (on_click), or make it a label', 'button: pressing it does nothing - give it an action (on_click), or make it a label',
    'image: pressing it does nothing - give it an action, or take its empty on_click out',
    'tag "x": it is shown (or used by an alarm), but nothing gives it a value - map it to a PLC address, add it to "simulation", or write it from an action, a script or a transfer',
    'tag "x": it is written, but nothing uses it - show it, use it in an alarm or a data log, map it to a PLC address, or delete it',
    'screen "s": nothing opens it - make it the start screen, or open it with a goto or popup action (or from a script), or delete it']) {
    const ja = I18N.t(t);
    assert.notEqual(ja, t, t);
    assert.ok(!/nothing|pressing/.test(ja), ja);
  }
});

test('a kind of widget at the start of a problem or an advice is named as the palette names it (#950)', () => {
  const ctx = vm.createContext({ console, navigator: { language: 'ja-JP' } });
  for (const f of ['schema.js', 'i18n.js', 'i18n_ja.js']) vm.runInContext(fs.readFileSync(path.join(JS_DIR, f), 'utf8'), ctx, { filename: f });
  const I18N = vm.runInContext('I18N', ctx);
  I18N.init();
  const label = k => I18N.t(vm.runInContext('SCHEMA', ctx).types[k].label);
  assert.ok(/^ボタン "idle": 押しても/.test(I18N.t('button "idle": pressing it does nothing - give it an action (on_click), or make it a label')));
  assert.ok(I18N.t('image: pressing it does nothing - give it an action, or take its empty on_click out').startsWith(label('image') + ': '));
  assert.ok(I18N.t('alarm_banner: the project has no "alarms" (Logs, Alarms: tick "record" and add them)').startsWith('アラームバナー: '));
  assert.equal(I18N.kind('no_such_kind'), 'no_such_kind');
});

// ---------------------------------------------------------------- "equipment" (#491 stage 3; as src/check_equipment.cpp)

const eqTags = [{ name: 'P1_RUN', type: 'bool' }, { name: 'P1_FLT', type: 'bool' }, { name: 'P1_OVL', type: 'bool' }, { name: 'P1_SPD', type: 'float' }, { name: 'P2_RUN', type: 'bool' }];
const eqSim = { items: eqTags.map(t => ({ tag: t.name, mode: 'square' })) };
const eqScreens = {
  a: { children: [{ type: 'led', bind: { on: 'P1_RUN' } }, { type: 'button', text: 'B', on_click: { action: 'goto', screen: 'b' } }] },
  b: { children: [{ type: 'button', text: 'A', on_click: { action: 'goto', screen: 'a' } }] },
};
const eqFindings = M => M.findings().filter(x => /equipment/.test(x.text));

test('equipment: a valid one - one fault, a list of faults, a role of its own, no name, no screens - is said nothing (#491 stage 3)', () => {
  const screens = { a: { children: eqScreens.a.children.concat([{ type: 'label', bind: { text: 'P1_SPD' } }, { type: 'led', bind: { on: 'P2_RUN' } }]) }, b: eqScreens.b };
  const { M } = connProject({ start_screen: 'a', tags: eqTags, simulation: eqSim,
    alarms: { items: [{ name: 'f', tag: 'P1_FLT', message: 'x' }, { name: 'o', tag: 'P1_OVL', message: 'y' }] },
    equipment: [{ id: 'pump1', name: 'Pump 1', screens: ['a'], tags: { running: 'P1_RUN', fault: ['P1_FLT', 'P1_OVL'], speed: 'P1_SPD' } }, { id: 'pump2', tags: { running: 'P2_RUN' } }] }, screens);
  deq(eqFindings(M), []);
});

test('equipment: what cannot be is a problem, as --check says it (#491 stage 3)', () => {
  const { M } = connProject({ start_screen: 'a', tags: eqTags, simulation: eqSim,
    equipment: [{ name: 'no id' }, { id: '' }, { id: 'pump1' }, { id: 'pump1' }, { id: 'pump 3' },
      { id: 'p4', tags: { running: 'NOPE', fault: ['P1_FLT', 'GONE'], speed: 5 } },
      { id: 'p5', screens: ['a', 'zz'], tags: ['P1_RUN'] },
      { id: 'p6', screens: 'a', tags: { fault: 1 }, name: 3, colour: 'red' }, 7] }, eqScreens);
  const t = M.problems().map(x => x.text);
  for (const want of ['equipment[0]: no "id" (letters, digits and _, not the id of other equipment)', 'equipment[1]: no "id" (letters, digits and _, not the id of other equipment)',
    'equipment[3] (pump1): id "pump1" is also the id of equipment[2]', 'equipment[4] (pump 3): id "pump 3": letters, digits and _ only (the name shown goes in "name")',
    'equipment[5] (p4): tags: speed: a tag name', 'unknown tag "NOPE" (equipment)', 'unknown tag "GONE" (equipment)',
    'equipment[6] (p5): screens: unknown screen "zz"', 'equipment[6] (p5): "tags" is an object { "role": "tag name" } ("fault" may be a list of tag names)',
    'equipment[7] (p6): "screens" is a list of screen names', 'equipment[7] (p6): tags: fault: a tag name or a list of tag names', 'equipment[7] (p6): "name" is a text',
    'equipment[7] (p6): unknown key "colour" (ignored by the runtime)', 'equipment[8]: an object { "id", "name", "screens", "tags" }'])
    assert.ok(t.includes(want), want + '\n' + t.join('\n'));
  assert.ok(!t.some(x => /P1_FLT|equipment\[2\]/.test(x) && !/also the id/.test(x)));
  assert.equal(M.problems().find(x => x.text === 'equipment[6] (p5): screens: unknown screen "zz"').index, 6);
  const g = connProject({ start_screen: 'a', tags: eqTags, simulation: eqSim, equipment: { id: 'x' } }, eqScreens);
  assert.ok(g.M.problems().some(x => x.text === 'equipment: a list of { "id", "name", "screens", "tags" }'));
});

test('equipment: advice - a tag no screen shows, a screen without its running tag, a fault no alarm watches (#491 stage 3)', () => {
  const { M } = connProject({ start_screen: 'a', tags: eqTags, simulation: eqSim, alarms: { items: [{ name: 'f', tag: 'P1_FLT', message: 'x', equipment: 'Pump 1' }] },
    equipment: [{ id: 'pump1', screens: ['a', 'b'], tags: { running: 'P1_RUN', fault: ['P1_FLT', 'P1_OVL'], speed: 'P1_SPD' } }] }, eqScreens);
  deq(M.advice().filter(x => /equipment/.test(x.text)).map(x => x.text), [
    'equipment "pump1": tag "P1_OVL" (fault) is shown on no screen - show it, or take it out of "tags"',
    'equipment "pump1": tag "P1_SPD" (speed) is shown on no screen - show it, or take it out of "tags"',
    'equipment "pump1": screen "b" does not show its running tag "P1_RUN" - show it there, or take the screen out of "screens"',
    'equipment "pump1": no alarm watches its fault tag "P1_OVL" - add an alarm with "tag": "P1_OVL"']);
});

test('equipment: a template shows its tags on the screens made on it; a script that names a tag may show it (#491 stage 3)', () => {
  const { M } = connProject({ start_screen: 'a', tags: eqTags, simulation: eqSim,
    scripts: [{ name: 's', trigger: 'interval', interval_ms: 500, code: "set_text('spd', tostring(tag.P1_SPD))" }],
    equipment: [{ id: 'pump1', screens: ['a'], tags: { running: 'P1_RUN', speed: 'P1_SPD' } }] },
  { frame: { children: [{ type: 'led', bind: { on: 'P1_RUN' } }, { type: 'button', text: 'A', on_click: { action: 'goto', screen: 'a' } }, { type: 'button', text: 'B', on_click: { action: 'goto', screen: 'b' } }] },
    a: { template: 'frame' }, b: { children: [{ type: 'label', name: 'spd' }] } });
  deq(eqFindings(M), []);
});

test('equipment: the advice of stage 1 is the same with it and without it; a Save keeps it; a rename of a tag or a screen follows (#491 stage 3)', () => {
  const screens = { a: { children: [{ type: 'button', text: 'x', on_click: { action: 'set', tag: 'orphan', value: true } }, { type: 'label', bind: 'lost' }] },
    lone: { children: [{ type: 'button', text: 'A', on_click: { action: 'goto', screen: 'a' } }] } };
  const base = { start_screen: 'a', tags: [{ name: 'orphan', type: 'bool' }, { name: 'lost', type: 'int' }] };
  const before = connTexts(connProject(base, screens).M);
  assert.equal(before.length, 3);
  const equipment = [{ id: 'm', name: 'Mixer', screens: ['lone'], tags: { cmd: 'orphan', value: 'lost', fault: ['lost'] }, _note: 'kept' }];
  const { M } = connProject(Object.assign({}, base, { equipment }), screens);
  deq(connTexts(M).filter(x => !/equipment/.test(x)), before);
  deq(JSON.parse(M.filesToWrite()[0].text).equipment, equipment);
  M.renameTag(M.st.project.tags.findIndex(t => t.name === 'lost'), 'lost2');
  M.renameScreen(1, 'lone2');
  deq(M.st.project.equipment[0].tags, { cmd: 'orphan', value: 'lost2', fault: ['lost2'] });
  deq(M.st.project.equipment[0].screens, ['lone2']);
});

test('equipment: every text has a Japanese form (#491 stage 3)', () => {
  const ctx = vm.createContext({ console, navigator: { language: 'ja-JP' } });
  for (const f of ['i18n.js', 'i18n_ja.js']) vm.runInContext(fs.readFileSync(path.join(JS_DIR, f), 'utf8'), ctx, { filename: f });
  const I18N = vm.runInContext('I18N', ctx);
  I18N.init();
  for (const t of ['equipment: a list of { "id", "name", "screens", "tags" }', 'equipment[8]: an object { "id", "name", "screens", "tags" }',
    'equipment[7] (p6): unknown key "colour" (ignored by the runtime)', 'equipment[0]: no "id" (letters, digits and _, not the id of other equipment)',
    'equipment[4] (pump 3): id "pump 3": letters, digits and _ only (the name shown goes in "name")', 'equipment[3] (pump1): id "pump1" is also the id of equipment[2]',
    'equipment[7] (p6): "name" is a text', 'equipment[6] (p5): "tags" is an object { "role": "tag name" } ("fault" may be a list of tag names)',
    'equipment[7] (p6): tags: fault: a tag name or a list of tag names', 'equipment[5] (p4): tags: speed: a tag name', 'equipment[7] (p6): "screens" is a list of screen names',
    'equipment[7] (p6): screens: a screen name', 'equipment[6] (p5): screens: unknown screen "zz"',
    'equipment "pump1": tag "P1_SPD" (speed) is shown on no screen - show it, or take it out of "tags"',
    'equipment "pump1": screen "b" does not show its running tag "P1_RUN" - show it there, or take the screen out of "screens"',
    'equipment "pump1": no alarm watches its fault tag "P1_OVL" - add an alarm with "tag": "P1_OVL"']) {
    const ja = I18N.t(t);
    assert.notEqual(ja, t, t);
    assert.ok(!/ is | a tag name| no alarm|shown on|letters/.test(ja), ja);
  }
});

test('I18N: the scripts and schedules that run by themselves are said in Japanese, inside the brackets too (#638)', () => {
  const ctx = vm.createContext({ console, navigator: { language: 'ja-JP' } });
  for (const f of ['i18n.js', 'i18n_ja.js']) vm.runInContext(fs.readFileSync(path.join(JS_DIR, f), 'utf8'), ctx, { filename: f });
  const I18N = vm.runInContext('I18N', ctx);
  I18N.init();
  // (the same texts and the same Japanese as the device: tests/test_system_i18n.cpp)
  const cases = [
    ['2 script(s) run by themselves and can write any tag: auto_speed (every 500 ms), pump (every 200 ms)', '2 本のスクリプトがひとりでに動き、どのタグにも書き込める: auto_speed（500 ms ごと）、pump（200 ms ごと）'],
    ['5 script(s) run by themselves and can write any tag: init (startup), watch (tag), a (every 10 ms), b (every 20 ms) ...', '5 本のスクリプトがひとりでに動き、どのタグにも書き込める: init（起動時）、watch（タグが変わったとき）、a（10 ms ごと）、b（20 ms ごと） …'],
    ['schedule auto_on_shift_start at 08:00 (weekdays): writes auto_mode', 'スケジュール auto_on_shift_start（平日 08:00）: auto_mode に書き込む'],
    ['schedule shift_end_sample at 17:00 (weekdays): calls data_log.sample', 'スケジュール shift_end_sample（平日 17:00）: data_log.sample を呼ぶ'],
    ['schedule s at 06:30 (mon wed fri): writes a, runs the script b, runs a script', 'スケジュール s（月水金 06:30）: a に書き込む、スクリプト b を動かす、スクリプトを動かす'],
    ['schedule x at 2026-12-24 18:00', 'スケジュール x（2026-12-24 18:00）'],
    ['schedule y at 07:00 (daily)', 'スケジュール y（毎日 07:00）'],
    ['schedule z at 07:00: calls alarm.ack', 'スケジュール z（07:00）: alarm.ack を呼ぶ'],
    ['schedule q at 07:00 (Mon): goto', 'スケジュール q（07:00 (Mon): goto）'],
  ];
  for (const [en, ja] of cases) assert.equal(I18N.t(en), ja);
});

// #622: the points of a line / polygon edited on the canvas
test('points: add, remove (not below 2 / 3), the box takes the points in, one undo step each', () => {
  const { M } = load();
  M.newProject('T');
  M.screen().children = [
    { type: 'line', x: 10, y: 20, points: [[0, 0], 'junk', [100, 50]] },
    { type: 'shape', shape: 'polygon', x: 5, y: 5, w: 40, h: 40, points: [[0, 0], [30, 0], [30, '30']] },
  ];
  assert.equal(M.addPoint([0], 0, [50.4, 24.6]), true);
  assert.deepEqual(JSON.parse(JSON.stringify(M.get([0]).points)), [[0, 0], [50, 25], 'junk', [100, 50]]);
  assert.equal(M.st.undo.length, 1);
  assert.equal(M.removePoint([0], 1), true);                      // the second drawn point
  assert.equal(M.removePoint([0], 0), false);                     // a line keeps 2
  assert.deepEqual(JSON.parse(JSON.stringify(M.get([0]).points)), [[0, 0], 'junk', [100, 50]]);
  assert.equal(M.removePoint([1], 0), false);                     // a polygon keeps 3
  // a point dragged above / left of the box and past w: the widget moves, the points move back, w grows
  const p = M.get([1]);
  p.points[0] = [-8, -3]; p.points[1] = [55, 0];
  M.fitPoints(p);
  assert.deepEqual([p.x, p.y, p.w, p.h], [-3, 2, 63, 40]);
  assert.deepEqual(JSON.parse(JSON.stringify(p.points)), [[0, 0], [63, 3], [38, 33]]);
  M.undo(); M.undo();
  assert.equal(M.get([0]).points.length, 3);
  assert.equal(M.hasPoints({ type: 'shape', shape: 'rect' }), false);
});

test('M.resizeDirs: a child of a flex panel gets the right / bottom handles only (they write w / h, the layout places it)', () => {
  const { M } = load();
  const dirs = (w, p) => plain(M.resizeDirs(w, p));
  const all = ['se', 'e', 's', 'ne', 'n', 'nw', 'w', 'sw'], rb = ['se', 'e', 's'];
  deq(dirs({ type: 'button' }, null), all);
  deq(dirs({ type: 'button', align: 'top_left' }, { type: 'panel' }), all);
  deq(dirs({ type: 'button', align: 'center' }, null), rb);
  assert.equal(M.resizeDirs({ type: 'button', designer: { locked: true } }, null), null);
  // in a flex panel: not the left / top ones (they would write x / y, which the layout does not read), even with an align
  deq(dirs({ type: 'button' }, { type: 'panel', flex: 'row' }), rb);
  deq(dirs({ type: 'button', align: 'center' }, { type: 'panel', flex: 'column_wrap' }), rb);
  assert.equal(M.resizeDirs({ type: 'button', designer: { locked: true } }, { type: 'panel', flex: 'row' }), null);
  // flex_grow sets the size along the row / the column: that side's handle (and the corner) would do nothing
  deq(dirs({ type: 'button', flex_grow: 1 }, { type: 'panel', flex: 'row' }), ['s']);
  deq(dirs({ type: 'button', flex_grow: 1 }, { type: 'panel', flex: 'row_reverse' }), ['s']);
  deq(dirs({ type: 'button', flex_grow: 2 }, { type: 'panel', flex: 'column' }), ['e']);
  // a keyboard in a flex panel is not in its flow (#962): resized as anywhere
  deq(dirs({ type: 'keyboard' }, { type: 'panel', flex: 'row' }), all);
});

test('M.paste: a widget with no h is kept inside the room by the size it was drawn at', () => {
  const { M } = load();
  M.newProject('T');
  const nd = { type: 'numeric_display', x: 600, y: 420, w: 150 };
  M.st.sel = [];
  M.paste([nd], { w: 480, h: 288 }, [{ w: 150, h: 39 }]);
  const w = M.screen().children[0];
  assert.ok(w.y + 39 <= 288, 'inside: y ' + w.y);
  assert.equal(w.h, undefined, 'the size is not written into it');
});

test('paste at a point: a line at 0, 0 is placed by its points', () => {
  const { M } = threeButtons();
  M.st.sel = [];
  M.paste([{ type: 'line', x: 0, y: 0, points: [[300, 240], [360, 240]] }], { w: 800, h: 480 }, null, { x: 100, y: 50 });
  const w = M.screen().children[M.screen().children.length - 1];
  deq([w.x + w.points[0][0], w.y + w.points[0][1]], [100, 50]);
  deq(M.pointsBox(w), { x: 300, y: 240, w: 60, h: 1 });
});

test('duplicate again after the copy was moved: the next copy goes as far again', () => {
  const { M } = threeButtons();
  M.st.sel = [0]; M.st.more = [];
  const x0 = M.get([0]).x, y0 = M.get([0]).y;
  M.duplicateSelection();
  const a = M.st.sel.slice();
  deq([M.get(a).x, M.get(a).y], [x0 + 10, y0 + 10]);
  M.mutate(() => { M.get(a).x = x0 + 120; M.get(a).y = y0; });   // moved into place beside the first
  M.duplicateSelection();
  deq([M.get(M.st.sel).x, M.get(M.st.sel).y], [x0 + 240, y0]);
  M.duplicateSelection();
  deq([M.get(M.st.sel).x, M.get(M.st.sel).y], [x0 + 360, y0]);
});

test('select a range (Shift + click in the tree): from the one selected to the one clicked, of one parent', () => {
  const { M } = threeButtons();
  M.mutate(() => { M.screen().children.push({ type: 'label' }, { type: 'label' }); });
  M.st.sel = [1]; M.st.more = [];
  M.selectRange([3]);
  deq(M.selection(), [[1], [2], [3]]);
  M.selectRange([0]);
  deq(M.selection(), [[1], [0]]);
});

test('duplicate with tag numbers + 1: binds, actions and conditions take the next tag; sys.* stays', () => {
  const { M } = threeButtons();
  M.mutate(() => { M.screen().children[0] = { type: 'panel', x: 10, y: 10, w: 100, h: 100, children: [
    { type: 'bar', bind: 'tank1_level' }, { type: 'led', bind: { on: { tag: 'valve1_open' }, visible: { tag: 'sys.online', eq: 1 } } },
    { type: 'button', on_click: { action: 'toggle', tag: 'pump09' } }] }; });
  M.st.sel = [0]; M.st.more = [];
  M.duplicateSelection(10, true);
  const c = M.get(M.st.sel).children;
  deq([c[0].bind, c[1].bind.on.tag, c[1].bind.visible.tag, c[2].on_click.tag], ['tank2_level', 'valve2_open', 'sys.online', 'pump10']);
  deq(M.get([0]).children[0].bind, 'tank1_level');
});

test('a set value is kept as its tag takes it; what the tag cannot hold is a problem', () => {
  const { M } = load();
  M.newProject('T');
  M.mutate(() => { M.st.project.tags = [{ name: 'run', type: 'bool' }, { name: 'sp', type: 'float' }, { name: 'msg', type: 'string' }]; });
  deq([M.valueForTag('run', 'false'), M.valueForTag('run', 'ON'), M.valueForTag('sp', ' 12.5'), M.valueForTag('sp', 'abc'), M.valueForTag('msg', '0'), M.valueForTag('nosuch', '1')],
      [false, true, 12.5, 'abc', '0', '1']);
  M.mutate(() => { M.screen().children = [{ type: 'button', on_click: [{ action: 'set', tag: 'sp', value: 'abc' }, { action: 'set', tag: 'run', value: 'maybe' }, { action: 'set', tag: 'run', value: 'false' }, { action: 'set', tag: 'sp', value: '3' }] }]; });
  deq(M.problems().map(p => p.text).filter(x => /^set: /.test(x)), ['set: "abc" is not a number ("sp" is float)', 'set: "maybe" is not true or false ("run" is bool)']);
});

test('M.duplicateSelection: after Undo the next duplicate is not placed by the undone one', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.mutate(() => { M.screen().children = [{ type: 'button', x: 10, y: 10, w: 50, h: 30 }, { type: 'label', x: 600, y: 400, w: 50, h: 20 }]; });
  M.st.sel = [0]; M.st.more = [];
  M.duplicateSelection();
  M.undo();
  M.st.sel = [1]; M.st.more = [];
  M.duplicateSelection();
  const c = M.get(M.st.sel);
  deq([c.type, c.x, c.y], ['label', 610, 410]);
});
test('M.problems: the designer marks (a group, locked, hidden) are not an unknown key', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.screen().children = [{ type: 'label', x: 10, y: 10, w: 40, h: 20, designer: { locked: true } }, { type: 'label', x: 100, y: 10, w: 40, h: 20 }];
  M.st.sel = [0]; M.st.more = [[1]];
  M.groupSelection();
  deq(M.problems().filter(p => /unknown key/.test(p.text)).map(p => p.text), []);
});
test('M.clearFlag(): "Show all / unlock all" keeps the groups', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.mutate(() => { M.screen().children = [{ type: 'panel', x: 0, y: 0, w: 100, h: 50, designer: { group: true, locked: true }, children: [{ type: 'label', x: 0, y: 0, w: 20, h: 20, designer: { hidden: true } }] }]; });
  M.clearFlag();
  deq(M.screen().children[0].designer, { group: true });
  assert.equal(M.screen().children[0].children[0].designer, undefined);
});

test('M groups: emptied, a group goes; with one widget left, the widget takes its place where it is seen', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  const grp = kids => ({ type: 'panel', x: 100, y: 50, w: 200, h: 60, scrollable: false, style: { bg_opa: 0, border_width: 0, pad: 0, radius: 0 }, designer: { group: true }, children: kids });
  M.mutate(() => { M.screen().children = [{ type: 'button', x: 0, y: 0, w: 50, h: 30 }, grp([{ type: 'label', x: 10, y: 5, w: 40, h: 20 }, { type: 'label', x: 120, y: 30, w: 40, h: 20 }])]; });
  M.st.sel = [1, 0]; M.st.more = [];
  M.deleteSelection();
  deq(M.screen().children.map(w => [w.type, w.x, w.y]), [['button', 0, 0], ['label', 220, 80]], 'the one left, on the screen where it was seen');
  deq(M.st.sel, [1], 'it is selected');
  M.undo();
  M.st.sel = [1, 0]; M.st.more = [[1, 1]];
  M.deleteSelection();
  deq(M.screen().children.map(w => w.type), ['button'], 'emptied: the group went');
  deq(M.st.sel, [], 'nothing selected');
  // a plain panel emptied stays
  M.mutate(() => { M.screen().children = [{ type: 'panel', x: 0, y: 0, w: 100, h: 100, children: [{ type: 'label' }] }]; });
  M.st.sel = [0, 0]; M.st.more = [];
  M.deleteSelection();
  deq(M.screen().children.map(w => [w.type, w.children.length]), [['panel', 0]], 'a panel stays');
  // an empty group changed to a label is no longer a group
  M.mutate(() => { M.screen().children = [grp([])]; });
  M.changeType([0], 'label');
  assert.equal(M.flag(M.get([0]), 'group'), false);
});

test('M.changeType: a line made another widget stays where its points were, of their size', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.mutate(() => { M.screen().children = [{ type: 'line', x: 10, y: 20, w: 400, h: 200, points: [[50, 30], [200, 80]] }]; });
  M.changeType([0], 'label');
  const w = M.get([0]);
  deq([w.type, w.x, w.y, w.w, w.h, w.points], ['label', 60, 50, 150, 50, undefined]);
});

test('M.changeType: a straight line gets no 1 px side; a line by align or in a flex panel is not moved', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.mutate(() => { M.screen().children = [{ type: 'line', x: 0, y: 0, w: 400, h: 200, points: [[20, 40], [170, 40]] },
    { type: 'line', align: 'center', x: 0, y: 0, w: 300, h: 100, points: [[50, 30], [200, 80]] },
    { type: 'panel', flex: 'row', children: [{ type: 'line', w: 100, h: 50, points: [[10, 10], [90, 40]] }] }]; });
  M.changeType([0], 'label');
  const a = M.get([0]);
  deq([a.x, a.y, a.w, a.h], [20, 40, 150, undefined], 'a straight line: its length, the height of a label');
  M.changeType([1], 'label');
  deq([M.get([1]).x, M.get([1]).y], [0, 0], 'by align: as it was');
  M.changeType([2, 0], 'bar');
  deq([M.get([2, 0]).x, M.get([2, 0]).y], [undefined, undefined], 'in a flex panel: no x / y written');
});
test('M problems: a widget that shows the alarms in a project without an alarms section (as --check)', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.screen().children = [ { type: 'alarm_banner' }, { type: 'alarm_list' }, { type: 'label', text: 'x' } ];
  const said = () => M.problems().filter(p => /the project has no "alarms"/.test(p.text));
  assert.equal(said().length, 2);
  deq(said()[0].path, [0]);
  const ctx = vm.createContext({ console, localStorage: { getItem: () => null, setItem() {} }, navigator: { language: 'ja' } });
  for (const f of ['i18n.js', 'i18n_ja.js']) vm.runInContext(fs.readFileSync(path.join(JS_DIR, f), 'utf8'), ctx, { filename: f });
  const I18N = vm.runInContext('I18N', ctx);
  I18N.set('ja');
  assert.match(I18N.t(said()[0].text), /^alarm_banner: プロジェクトにアラームがありません/);
  // a section without items: not said (the alarms of a lost connection come all the same)
  M.st.project.alarms = {};
  assert.equal(said().length, 0);
});

test('M groups: only a group the operation took from, and only as "Group into a panel" made it, is tidied', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  const z = { bg_opa: 0, border_width: 0, pad: 0, radius: 0 };
  const grp = (kids, more) => Object.assign({ type: 'panel', x: 100, y: 50, w: 200, h: 60, scrollable: false, style: Object.assign({}, z), designer: { group: true }, children: kids }, more || {});
  const two = () => [{ type: 'label', x: 10, y: 5, w: 40, h: 20 }, { type: 'label', x: 120, y: 30, w: 40, h: 20 }];
  // a group of one elsewhere is not touched by deleting something else
  M.mutate(() => { M.screen().children = [grp([{ type: 'label', x: 1, y: 1, w: 10, h: 10 }]), { type: 'button', x: 0, y: 300, w: 50, h: 30 }]; });
  M.st.sel = [1]; M.st.more = [];
  M.deleteSelection();
  assert.ok(M.flag(M.get([0]), 'group'), 'the other group stays');
  // a group with a name / a bind / a look of its own stays when one widget is left
  for (const more of [{ name: 'alarmSet' }, { bind: { visible: 'run1' } }, { on_click: { action: 'back' } }, { style: Object.assign({}, z, { bg_opa: 255 }) }, { designer: { group: true, locked: true } }]) {
    M.mutate(() => { M.screen().children = [grp(two(), more)]; });
    M.st.sel = [0, 0]; M.st.more = [];
    M.deleteSelection();
    assert.ok(M.flag(M.get([0]), 'group') && M.get([0]).children.length === 1, 'kept: ' + JSON.stringify(more));
  }
  // the zero style in another order (written by hand, or by the AI): still a plain group
  M.mutate(() => { M.screen().children = [grp(two(), { style: { pad: 0, radius: 0, bg_opa: 0, border_width: 0 } })]; });
  M.st.sel = [0, 0]; M.st.more = [];
  M.deleteSelection();
  assert.equal(M.get([0]).type, 'label', 'dissolved');
  // a widget placed by % or align: the group stays
  M.mutate(() => { M.screen().children = [grp([{ type: 'label', x: '50%', y: 5, w: '100%', h: 20 }, { type: 'label', x: 1, y: 1 }])]; });
  M.st.sel = [0, 1]; M.st.more = [];
  M.deleteSelection();
  assert.ok(M.flag(M.get([0]), 'group'), 'a % widget left: kept');
  // ordering to front / back in the screen does not touch groups
  M.mutate(() => { M.screen().children = [grp([{ type: 'label', x: 1, y: 1, w: 10, h: 10 }]), { type: 'button' }, { type: 'button' }]; });
  M.st.sel = [1]; M.st.more = [];
  M.orderSelection('front');
  assert.ok(M.flag(M.get([0]), 'group'), 'front: the group of one stays');
});

test('M.writeRangesFromMap: the problem "no write_ranges" of a Modbus driver offers the ranges its map writes, one click (round 6 L1)', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  M.st.project.tags = [{ name: 'a', type: 'int' }, { name: 'b', type: 'int' }, { name: 'f', type: 'float' }];
  M.st.project.drivers = [{ type: 'modbus_tcp', name: 'plc', host: 'h', map: [
    { tag: 'a', area: 'holding', addr: 100 }, { tag: 'b', addr: 101 },              // (no area: holding) - next to each other: one range
    { tag: 'f', area: 'HR', addr: 102, dtype: 'float' },                              // two registers: 102-103
    { tag: 'a', area: 'holding', addr: 200, access: 'ro' },                          // read only: not written
    { tag: 'a', area: 'input', addr: 5 }, { tag: 'b', area: 'discrete', addr: 6 },  // inputs: never written
    { tag: 'b', area: 'coil', addr: 3 }, { tag: 'b', area: 'coil', addr: 1, access: 'wo' }, { tag: 'a', area: 'holding', addr: 300 }] }];
  deq(M.writeRangesFromMap(M.st.project.drivers[0]), ['holding:100-103', 'holding:300', 'coil:1', 'coil:3']);
  const pr = M.problems().find(p => p.text.startsWith('plc: no write_ranges'));
  assert.ok(pr && pr.writeRangesFrom === 0, JSON.stringify(pr));
  M.fillWriteRanges(0);
  deq(M.st.project.drivers[0].write_ranges, ['holding:100-103', 'holding:300', 'coil:1', 'coil:3']);
  assert.ok(!M.problems().some(p => p.text.startsWith('plc: no write_ranges')));
  M.undo();                                                                           // one undo step
  assert.equal(M.st.project.drivers[0].write_ranges, undefined);
  // other drivers write their ranges in their own words: no offer there (only the problem)
  M.st.project.drivers = [{ type: 'slmp', name: 'plc', host: 'h', map: [{ tag: 'a', addr: 'D100' }] }];
  const s = M.problems().find(p => p.text.startsWith('plc: no write_ranges'));
  assert.ok(s && s.writeRangesFrom === undefined, JSON.stringify(s));
});

test('M.flexIgnores: the children a flex layout would place by order although they have a place of their own (round 6 L8)', () => {
  const { M } = load();
  const p = { type: 'panel', children: [{ type: 'led', x: -32, align: 'right_mid' }, { type: 'label', align: 'center' }, { type: 'label' }, { type: 'label', y: 4 }] };
  assert.equal(M.flexIgnores(p), 3);
  assert.equal(M.flexIgnores({ type: 'panel', children: [{ type: 'label' }] }), 0);
  assert.equal(M.flexIgnores({ type: 'panel', children: [{ type: 'keyboard', align: 'bottom_mid' }] }), 0);   // floating: not in the flow
  assert.equal(M.flexIgnores({ type: 'panel' }), 0);
  assert.equal(M.flexIgnores(null), 0);
});

test('"+" beside a tag of a driver map row makes the tag of the type the row says, not of its widget uses (round 6 M7)', () => {
  const { M } = load();
  M.newProject('T');
  // a widget that shows the tag as a number asks for an int: the row wins
  M.st.screens[0].data.children = [{ type: 'numeric_display', bind: 'c1' }, { type: 'switch', bind: 'f1' }];
  const t = (drv, row) => M.newTagType(row.tag, { driver: drv, row });
  deq(t('modbus_tcp', { tag: 'c1', area: 'coil', addr: 0 }), 'bool', 'a coil');
  deq(t('modbus_rtu', { tag: 'd1', area: 'DI', addr: 0 }), 'bool', 'a discrete input (alias, any case)');
  deq(t('modbus_tcp', { tag: 'f1', area: 'holding', addr: 0, dtype: 'float' }), 'float', 'a float holding register');
  deq(t('modbus_tcp', { tag: 'h1', addr: 0 }), 'int', 'a holding register');
  deq(t('modbus_tcp', { tag: 'h2', addr: 0, scale: 0.1 }), 'float', 'a scale with a fraction');
  deq(t('slmp', { tag: 's1', addr: 'M0' }), 'bool', 'SLMP bit device');
  deq(t('slmp', { tag: 's2', addr: 'D10.3' }), 'bool', 'SLMP bit of a word');
  deq(t('slmp', { tag: 's3', addr: 'D100', dtype: 'string', length: 8 }), 'string', 'SLMP string');
  deq(t('slmp', { tag: 's4', addr: 'D100', dtype: 'int32' }), 'int', 'SLMP int32');
  deq(t('fins', { tag: 'f2', addr: 'W0.00' }), 'bool', 'FINS bit');
  deq(t('fins', { tag: 'f3', addr: 'D100', dtype: 'bcd16' }), 'int', 'FINS bcd');
  deq(t('s7', { tag: 'p1', addr: 'DB1.DBX0.0' }), 'bool', 'S7 bit');
  deq(t('s7', { tag: 'p2', addr: 'DB1.DBD6', dtype: 'float' }), 'float', 'S7 float');
  deq(t('enip', { tag: 'e1', addr: 'Line.Speed', dtype: 'REAL' }), 'float', 'EtherNet/IP REAL');
  deq(t('enip', { tag: 'e2', addr: 'Run', dtype: 'bool' }), 'bool', 'EtherNet/IP BOOL');
  deq(t('enip', { tag: 'e3', addr: 'Name', dtype: 'string' }), 'string', 'EtherNet/IP STRING');
  deq(t('opcua_client', { tag: 'o1', node: 'ns=2;s=Temp' }), 'int', 'OPC UA: known from the server only');
  // a row that says nothing of the type: what the uses ask for (a text display, a switch)
  M.st.screens[0].data.children.push({ type: 'text_display', bind: 'o2' }, { type: 'switch', bind: 'h3' }, { type: 'led', bind: 'm1' });
  deq(t('opcua_client', { tag: 'o2', node: 'ns=2;s=Name' }), 'string', 'OPC UA node shown as a text');
  deq(t('modbus_tcp', { tag: 'h3', addr: 5 }), 'bool', 'a holding register with no dtype, bound to a switch');
  deq(t('mqtt', { tag: 'm1', topic: 'x' }), 'bool', 'an MQTT row');
  deq(t('slmp', { tag: 'h3', addr: 'D5', dtype: 'int16' }), 'int', 'a dtype says int: the row wins');
  // without a row: what the widget uses ask for (as the problems list)
  deq(M.newTagType('f1'), 'bool', 'no row: the switch asks for a bool');
  deq(M.newTagType('nothing'), 'int');
});

test('problems: a misspelled tag offers the close tag first ("use"), at that place only, one undo step', () => {
  // (round 6, H4: "Level_sp" in a data_log group offered only "Add tag", a second tag that never changes)
  const { M } = load();
  M.st.project = { tags: [{ name: 'level_sp', type: 'float' }, { name: 'motor_speed', type: 'int' }], screens: ['screens/a.json'],
    data_log: { groups: [{ name: 'g', tags: ['Level_sp', 'level_sp'] }] } };
  M.st.screens = [{ file: 'screens/a.json', data: { name: 'a', children: [
    { type: 'label', bind: 'motor_sped' }, { type: 'label', bind: 'Level_sp' }, { type: 'label', bind: 'xyz' }, { type: 'label', bind: 'abc' } ] } }];
  M.st.undo = []; M.st.redo = [];
  // (problems() runs after every edit: it does not look for the close tag - the dialog does, review of #974)
  const closeTag = M.closeTag;
  M.closeTag = () => { throw new Error('problems() called closeTag'); };
  const unknown = M.problems().filter(p => /^unknown tag/.test(p.text));
  M.closeTag = closeTag;
  const use = Object.fromEntries(unknown.map(p => [p.text, p.useTag ? M.closeTag(p.useTag.from) || null : null]));
  deq(use, { 'unknown tag "motor_sped" (bind)': 'motor_speed', 'unknown tag "Level_sp" (bind)': 'level_sp',
    'unknown tag "xyz" (bind)': null, 'unknown tag "abc" (bind)': null, 'unknown tag "Level_sp" (data_log)': 'level_sp' });
  // "Add tag" stays as the second choice
  assert.ok(unknown.find(p => p.text === 'unknown tag "motor_sped" (bind)').addTag);
  // using it changes that place only, in one undo step
  const pr = unknown.find(p => p.text === 'unknown tag "Level_sp" (data_log)');
  assert.equal(M.useTagAt(Object.assign({ to: 'level_sp' }, pr.useTag)), true);
  deq(M.st.project.data_log.groups[0].tags, ['level_sp', 'level_sp']);
  assert.equal(M.st.screens[0].data.children[1].bind, 'Level_sp', 'the other place is not changed');
  assert.equal(M.st.undo.length, 1);
  M.undo();
  deq(M.st.project.data_log.groups[0].tags, ['Level_sp', 'level_sp']);
  // a stale offer (the place changed since) changes nothing
  M.st.project.data_log.groups[0].tags[0] = 'other';
  assert.equal(M.useTagAt(Object.assign({ to: 'level_sp' }, pr.useTag)), false);
  deq(M.st.project.data_log.groups[0].tags, ['other', 'level_sp']);
  // a name that differs in its numbers is another machine, not a typo; a case-only match still wins
  M.st.project.tags = [{ name: 'pump2_run' }, { name: 'temp' }, { name: 'Pump1_Run' }, { name: 'tank_12' }];
  assert.equal(M.closeTag('pump1_run'), 'Pump1_Run');
  assert.equal(M.closeTag('pump3_run'), '');
  assert.equal(M.closeTag('temp1'), '');
  assert.equal(M.closeTag('tank_1'), '');
  assert.equal(M.closeTag('tnak_12'), 'tank_12');
});
test('M palette: every pressable widget comes large enough to press (usability "small" at the default dpi)', () => {
  const { M, SCHEMA } = load();
  M.newProject('T', 800, 480);
  const dpi = SCHEMA.values.display.dpi.d, u = SCHEMA.values.usability;
  const px = mm => Math.round(mm * dpi / 25.4);
  const touch = px(u.touch_mm.d), touchText = px(u.touch_text_mm.d);
  assert.deepEqual([touch, touchText], [48, 80]);
  // as pressable() of src/usability.cpp: these kinds, an input display, an adjustable arc, a widget with an event
  const kinds = ['button', 'switch', 'checkbox', 'slider', 'dropdown', 'roller', 'textarea', 'datetime_input'];
  const shortSide = ['switch', 'checkbox', 'slider', 'arc', 'roller'];     // (only their short side counts)
  const words = ['dropdown', 'textarea', 'datetime_input', 'numeric_display', 'text_display', 'password_display'];
  // drawn by what they hold, never small: a roller and a date input by their rows
  const content = { roller: ['h'], datetime_input: ['w', 'h'] };
  // known exceptions, left as they come: a slider 48 px high is a fat pill on the device (its track takes the whole
  // height; the check counting its knob / click area is for the runtime), a tall checkbox is drawn with its box and
  // text at its top on the device
  const known = ['slider', 'checkbox'];
  const pressable = w => kinds.includes(w.type) || (w.type === 'arc' && w.adjustable === true) ||
    (['numeric_display', 'text_display'].includes(w.type) && w.input === true) || (w.type === 'password_display' && w.input !== false) ||
    SCHEMA.events.some(e => w[e]) || w.clickable === true;
  let n = 0;
  for (const id of Object.keys(SCHEMA.types).concat(Object.keys(SCHEMA.presets))) {
    const w = M.newWidget(id);
    if (!pressable(w) || known.includes(w.type)) continue;
    n++;
    const free = content[w.type] || [];
    for (const k of ['w', 'h']) if (!free.includes(k)) assert.equal(typeof w[k], 'number', id + ': ' + k + ' in px (content-sized was too small)');
    const has = k => typeof w[k] === 'number';
    if (shortSide.includes(w.type)) {
      for (const k of ['w', 'h']) if (has(k)) assert.ok(w[k] >= touch, id + ': ' + k + ' ' + w[k] + ' < ' + touch);
    } else {
      if (has('h')) assert.ok(w.h >= touch, id + ': h ' + w.h + ' < ' + touch);
      const need = words.includes(w.type) || (typeof w.text === 'string' && w.text) ? touchText : touch;
      if (has('w')) assert.ok(w.w >= need, id + ': w ' + w.w + ' < ' + need);
    }
  }
  assert.ok(n >= 10, 'pressable palette entries: ' + n);
});
test('M.paste: a widget copied out of a flex panel (no x / y) goes where it was drawn, not to 0, 0', () => {
  const { M } = load();
  M.newProject('T');
  M.st.sel = [];
  M.mutate(() => { M.screen().children = [{ type: 'label', x: 0, y: 0, w: 800, h: 40, text: 'header' }]; });
  // drawn at 220, 130 by its flex panel; 120 x 40
  const b = { type: 'button', text: 'Start' };
  M.paste([b], { w: 800, h: 480 }, [{ w: 120, h: 40, x: 220, y: 130 }]);
  const w = M.screen().children[1];
  deq([w.x, w.y], [220, 130]);
  // near the edge of a smaller room: moved in, whole
  M.paste([b], { w: 300, h: 150 }, [{ w: 120, h: 40, x: 220, y: 130 }]);
  const v = M.screen().children[2];
  deq([v.x, v.y], [180, 110]);
  // pasted again at the same spot: moved off the first, as any paste
  M.paste([b], { w: 800, h: 480 }, [{ w: 120, h: 40, x: 220, y: 130 }]);
  deq([M.screen().children[3].x, M.screen().children[3].y], [230, 140]);
  // into a flex panel: still no x / y (the layout places it)
  M.mutate(() => { M.screen().children.push({ type: 'panel', x: 0, y: 200, w: 400, h: 200, flex: 'row', children: [] }); });
  M.paste([b], { w: 400, h: 200 }, [{ w: 120, h: 40, x: 220, y: 130 }], null, [4]);
  const f = M.get([4, 0]);
  assert.equal(f.x, undefined); assert.equal(f.y, undefined);
  // a widget that has its x / y: they are kept (the drawn position is not used)
  M.paste([{ type: 'button', x: 30, y: 300, w: 50, h: 20 }], { w: 800, h: 480 }, [{ w: 50, h: 20, x: 500, y: 10 }], null, []);
  const k = M.screen().children[5];
  deq([k.x, k.y], [30, 300]);
});

test('M.paste: a widget of a panel that does not lay out, with no y, keeps y 0 (no drawn position is recorded for it)', () => {
  const { M } = load();
  M.newProject('T');
  M.mutate(() => { M.screen().children = [
    { type: 'panel', x: 100, y: 200, w: 300, h: 150, children: [{ type: 'button', x: 20, w: 80, h: 30 }] },
    { type: 'panel', x: 0, y: 0, w: 400, h: 100, flex: 'row', children: [{ type: 'button', w: 80, h: 30 }] }] });
  assert.equal(M.layoutPlaced([0, 0]), false, 'not placed by a layout');
  assert.equal(M.layoutPlaced([1, 0]), true, 'placed by the flex panel');
  assert.equal(M.layoutPlaced([1]), false);
  // copied as App.copy does: a size, and no x / y (its panel does not lay out); pasted into the same panel
  M.st.sel = [0, 0]; M.st.more = [];
  const clip = M.copySelection();
  M.paste(clip, { w: 300, h: 150 }, [{ w: 80, h: 30 }], null, [0]);
  const w = M.get([0, 1]);
  deq([w.x, w.y], [30, 10]);                      // +10 off the first, as before (not y 200 pushed to the bottom)
  // a widget with no x / y and no drawn position: as it is
  assert.equal(M.withDrawnPos({ type: 'button', y: 40 }, { w: 80, h: 30 }).x, undefined);
});
test('M advice: a flex child that does not fit in its panel (round 6 M12) - designer only', () => {
  const { M } = load();
  M.newProject('T', 480, 320);
  // 200 px wide, pad 14 + 14, gaps 10: 172 px for three 80 px buttons (260) - the 3rd is cut
  M.screen().children = [{ type: 'panel', x: 10, y: 10, w: 200, h: 80, flex: 'row', scrollable: false, children: [
    { type: 'button', w: 80, h: 40 }, { type: 'button', w: 80, h: 40 }, { type: 'button', w: 80, h: 40 }] }];
  const fit = () => M.advice().filter(p => /do not fit in the panel/.test(p.text));
  let adv = fit();
  deq(adv.map(p => p.path), [[0]]);
  assert.match(adv[0].text, /^"flex": "row": the children need 260 px, the panel has 172 inside/);
  // the text has Japanese
  const ctx = vm.createContext({ console, navigator: { language: 'ja-JP' } });
  for (const f of ['i18n.js', 'i18n_ja.js']) vm.runInContext(fs.readFileSync(path.join(JS_DIR, f), 'utf8'), ctx, { filename: f });
  const I18N = vm.runInContext('I18N', ctx);
  I18N.init();
  assert.notEqual(I18N.t(adv[0].text), adv[0].text);
  // a panel that scrolls on purpose, a wrapping row, a panel wide enough, a column high enough: no advice
  const p = M.screen().children[0];
  p.scrollable = true; assert.equal(fit().length, 0);
  delete p.scrollable; assert.equal(fit().length, 1);          // (the default: it scrolls, a person may not see it)
  assert.match(fit()[0].text, /the panel scrolls/);
  p.overflow = 20; assert.match(fit()[0].text, /cut off and cannot be reached/);   // ("overflow": it never scrolls)
  p.overflow = 100; assert.equal(fit().length, 0);                                 // (88 px over: shown)
  delete p.overflow;
  p.flex = 'row_wrap'; assert.equal(fit().length, 0);
  p.flex = 'row'; p.flex_main = 'space_between'; assert.equal(fit().length, 0);   // (LVGL narrows the gaps: lv_flex.c)
  p.flex_main = 'center'; assert.equal(fit().length, 1);
  delete p.flex_main;
  p.flex = 'row'; p.w = 300; assert.equal(fit().length, 0);
  p.flex = 'column'; p.w = 200; assert.equal(fit().length, 1);  // 3 x 40 + 2 x 10 = 140 in 80 - 28
  p.h = 200; assert.equal(fit().length, 0);
  // a child of no fixed size, grown or hidden is not counted
  p.flex = 'row'; p.h = 80;
  p.children[2].hidden = true; assert.equal(fit().length, 0);
  delete p.children[2].hidden; p.w = 220; assert.equal(fit().length, 1);   // 260 in 192
  p.children[2].w = '50%'; assert.equal(fit().length, 0);                     // 80 + 80 + 2 gaps in 192
  p.children[2].w = 80; p.children[2].flex_grow = 1; assert.equal(fit().length, 0);
});
test('keyboard band: on top of the keys, outside h - clamped into the display as the runtime does (src/ui_input.cpp)', () => {
  const { M } = load();
  // lcd35: keys 212 high at the bottom of 320 - the band (64) above them, 276 px in all
  deq(M.keyboardBand(108, 212, 320, 'bottom_mid'), { keysTop: 108, keysH: 212, bandY: 44, bandH: 64 });
  // keys and band do not fit: the keys give up height (they keep their bottom edge), the band never
  deq(M.keyboardBand(20, 300, 320, 'bottom_mid'), { keysTop: 64, keysH: 256, bandY: 0, bandH: 64 });
  // a top keyboard: no room above, the band below the keys
  deq(M.keyboardBand(0, 150, 320, 'top_mid'), { keysTop: 0, keysH: 150, bandY: 150, bandH: 64 });
  // keys placed below the end of the display come in (#962), the band on top of them
  deq(M.keyboardBand(250, 100, 320, undefined), { keysTop: 220, keysH: 100, bandY: 156, bandH: 64 });
});
test('M.flexPlace: a child of a flex panel is placed by the layout, the n-th of its children (round 6 L6)', () => {
  const { M } = load();
  M.newProject('T');
  M.screen().children = [{ type: 'panel', flex: 'row', children: [{ type: 'label' }, { type: 'led' }, { type: 'button' }] },
    { type: 'panel', children: [{ type: 'label', x: 4, y: 5 }] }];
  deq(M.flexPlace([0, 2]), { n: 3, of: 3 });
  deq(M.flexPlace([0, 0]), { n: 1, of: 3 });
  assert.equal(M.flexPlace([1, 0]), null);                      // a plain panel: x / y place it
  assert.equal(M.flexPlace([0]), null);                         // the screen is no flex
  assert.equal(M.flexPlace([]), null);
  assert.equal(M.flexPlace(null), null);
  // a keyboard floats over a flex panel (the runtime): not placed by flex, and not counted in the flow
  M.screen().children[0].children.splice(1, 0, { type: 'keyboard', align: 'bottom_mid' });
  assert.equal(M.flexPlace([0, 1]), null);
  deq(M.flexPlace([0, 3]), { n: 3, of: 3 });
});
test('M advice: a keyboard on a screen with no field to type into (round 6 L7)', () => {
  const { M } = load();
  M.newProject('T', 800, 480);
  const said = () => M.advice().filter(p => /a keyboard on a screen with no field to type into/.test(p.text));
  M.screen().children = [{ type: 'trend' }, { type: 'numeric_display' }, { type: 'text_display', input: false }, { type: 'keyboard' }];
  assert.equal(said().length, 1, 'a display without "input": no field');
  deq([said()[0].screen, said()[0].path], [0, [3]]);
  assert.ok(!M.problems().some(p => /a keyboard on a screen/.test(p.text)), 'advice only');
  // a field: a textarea, a data display with "input": true, a password field (input by default), any case of the type
  for (const f of [{ type: 'textarea' }, { type: 'numeric_display', input: true }, { type: 'Text_Display', input: true }, { type: 'password_display' }]) {
    M.screen().children = [{ type: 'panel', children: [f] }, { type: 'keyboard' }];
    assert.equal(said().length, 0, JSON.stringify(f));
  }
  // "input" as the runtime's jbool reads it: 1 / "TRUE" are true, 0 / "false" / "yes" are false
  for (const f of [{ type: 'numeric_display', input: 1 }, { type: 'text_display', input: 'TRUE' }, { type: 'password_display', input: null }]) {
    M.screen().children = [f, { type: 'keyboard' }];
    assert.equal(said().length, 0, JSON.stringify(f));
  }
  for (const f of [{ type: 'password_display', input: false }, { type: 'password_display', input: 0 }, { type: 'password_display', input: 'false' }, { type: 'numeric_display', input: 'yes' }]) {
    M.screen().children = [f, { type: 'keyboard' }];
    assert.equal(said().length, 1, JSON.stringify(f));
  }
  // the field in the screen's template (built into the same screen) / the keyboard in the template, the field in the screen
  M.screen().children = [{ type: 'keyboard' }];
  M.screen().template = 'frame';
  M.st.screens.push({ data: { name: 'frame', children: [{ type: 'textarea' }] } });
  assert.equal(said().length, 0, 'the field in the template');
  M.st.screens[1].data.children = [{ type: 'keyboard' }];
  M.screen().children = [{ type: 'textarea' }];
  assert.equal(said().length, 0, 'a template whose keyboard serves the fields of the screens on it');
  M.st.screens[1].data.children = [];
  M.screen().children = [{ type: 'keyboard' }];
  assert.equal(said().length, 1, 'no field in the screen nor its template');
  const ctx = vm.createContext({ console, localStorage: { getItem: () => null, setItem() {} }, navigator: { language: 'ja' } });
  for (const f of ['i18n.js', 'i18n_ja.js']) vm.runInContext(fs.readFileSync(path.join(JS_DIR, f), 'utf8'), ctx, { filename: f });
  const I18N = vm.runInContext('I18N', ctx);
  I18N.set('ja');
  assert.match(I18N.t(said()[0].text), /キーボード/);
  // the shipped projects: no keyboard without a field
  const root = path.join(__dirname, '..', '..', '..', 'projects');
  for (const name of fs.readdirSync(root)) {
    const dir = path.join(root, name), pj = path.join(dir, 'project.json');
    if (!fs.existsSync(pj)) continue;
    const { M: P, U } = load();
    const text = fs.readFileSync(pj, 'utf8'), project = U.parseLooseJson(text);
    const screens = (project.screens || []).map(s => typeof s === 'string' ? { file: s, text: fs.readFileSync(path.join(dir, s), 'utf8') } : { inline: true });
    P.loadFromHost({ path: pj, dir, project: text, screens });
    deq(P.advice().filter(p => /a keyboard on a screen with no field/.test(p.text)).map(p => P.st.screens[p.screen].data.name), [], name);
  }
});
test('M advice: held buttons (on_press / on_release) and no PLC driver has a heartbeat - as --check (check.cpp)', () => {
  const { M } = load();
  M.newProject('T', 480, 320);
  M.st.project.tags = [{ name: 'jog', type: 'bool' }, { name: 'beat', type: 'int' }];
  M.st.project.drivers = [{ type: 'sim', name: 's' }, { type: 'modbus_tcp', name: 'plc', host: '10.0.0.2', map: [] }];
  const held = () => M.advice().filter(p => /held down/.test(p.text));
  // no held button: nothing
  M.screen().children = [{ type: 'button', x: 0, y: 0, w: 80, h: 40, on_click: { action: 'toggle', tag: 'jog' } }];
  deq(held(), []);
  // a jog button, in a panel: the advice, on the drivers page (the first PLC driver)
  M.screen().children = [{ type: 'panel', w: 200, h: 100, children: [{ type: 'button', w: 80, h: 40,
    on_press: { action: 'set', tag: 'jog', value: true }, on_release: { action: 'set', tag: 'jog', value: false } }] }];
  const a = held();
  deq(a.map(p => [p.text, p.view, p.index]), [['the screens have buttons that are held down (on_press / on_release) and no PLC driver has a heartbeat: if the HMI freezes '
    + 'or its connection goes while one is held, only the PLC can drop the output - give the driver a "heartbeat_tag" and let the PLC watch it (README: Heartbeat)', 'drivers', 1]]);
  assert.ok(!M.problems().some(p => /held down/.test(p.text)));
  const ctx = vm.createContext({ console, navigator: { language: 'ja-JP' } });
  for (const f of ['i18n.js', 'i18n_ja.js']) vm.runInContext(fs.readFileSync(path.join(JS_DIR, f), 'utf8'), ctx, { filename: f });
  const I18N = vm.runInContext('I18N', ctx);
  I18N.init();
  assert.notEqual(I18N.t(a[0].text), a[0].text);
  // a PLC driver with a heartbeat: nothing
  M.st.project.drivers[1].heartbeat_tag = 'beat';
  deq(held(), []);
  // the PLC driver switched off, or no PLC driver at all: nothing (--check counts enabled PLC drivers only)
  delete M.st.project.drivers[1].heartbeat_tag;
  M.st.project.drivers[1].enabled = false;
  deq(held(), []);
  M.st.project.drivers = [{ type: 'sim', name: 's' }];
  deq(held(), []);
});
test('problems: a float tag on a Modbus register read as a 16-bit integer is advice, like --check (round 6 H3)', () => {
  const { M } = load();
  M.newProject('T');
  M.st.project.tags = [{ name: 'level', type: 'float' }, { name: 'sp', type: 'float' }, { name: 'real', type: 'float' }, { name: 'tenths', type: 'float' }, { name: 'plain' }, { name: 'count', type: 'int' }];
  M.st.project.drivers = [{ type: 'modbus_tcp', host: 'h', write_ranges: ['holding:0-99'], map: [
    { tag: 'level', addr: 0 }, { tag: 'sp', addr: 2, dtype: 'int16' }, { tag: 'real', addr: 4, dtype: 'float' }, { tag: 'tenths', addr: 6, scale: 0.1 },
    { tag: 'plain', addr: 7 }, { tag: 'count', addr: 8 }, { tag: 'level', area: 'DI', addr: 1 }, { tag: 'sp', area: 'Coil', addr: 2 }, { tag: 'level', addr: 9, dtype: 16 }] }];
  assert.ok(!M.problems().some(p => /is float, the register/.test(p.text)));
  const said = M.advice().filter(p => /is float, the register is read as a 16-bit integer/.test(p.text));
  deq(said.map(p => p.row), [0, 1, 8]);   // (DI / Coil are bits; a dtype that is not a text is uint16, as the driver reads it)
  assert.ok(said.every(p => p.advice), 'advice, not a problem: the register may hold a whole number on purpose');
  assert.match(said[0].text, /map row 1: tag "level" is float, the register is read as a 16-bit integer \(no "dtype": uint16\)/);
  assert.match(said[1].text, /\("dtype": int16\)/);
  const ctx = vm.createContext({ console, navigator: { language: 'ja-JP' } });
  for (const f of ['i18n.js', 'i18n_ja.js']) vm.runInContext(fs.readFileSync(path.join(JS_DIR, f), 'utf8'), ctx, { filename: f });
  const I18N = vm.runInContext('I18N', ctx);
  I18N.init();
  assert.match(I18N.t(said[0].text), /16 ビットの整数/);
  assert.equal(I18N.t('uint16 (default)'), 'uint16（既定）');
});

test('problems: "Add tag" for a tag a row of a driver\'s map names takes the type of the row, and says that the row connects it (#1002)', () => {
  // (the "+" beside the row did; the list of problems made an int of a coil)
  const { M } = load();
  M.newProject('T');
  M.st.project.drivers = [{ type: 'modbus_tcp', map: [{ tag: 'c1', area: 'coil', addr: 0 }, { tag: 'f1', addr: 1, dtype: 'float' }, { tag: 'h1', addr: 5 }] },
    { type: 'slmp', map: [{ tag: 's1', addr: 'D100', dtype: 'string', length: 8 }] }];
  M.st.screens[0].data.children = [{ type: 'numeric_display', bind: 'c1' }, { type: 'switch', bind: 'h1' }, { type: 'switch', bind: 'free' }];
  const add = name => { const a = M.problems().find(p => p.addTag && p.addTag.name === name).addTag; return a.type + (a.mapped ? ' mapped' : ''); };
  deq(['c1', 'f1', 'h1', 's1', 'free'].map(add), ['bool mapped', 'float mapped', 'bool mapped', 'string mapped', 'bool']);
});

test('i18n_check: a text with two different Japanese forms is named (the later one wins, unseen)', () => {
  const { doubles } = require('../../i18n_check.js');
  deq(doubles("'A': 'あ', 'B': 'い',\n'A': 'あ',\n'B': 'う'"), [['B', 'い', 'う']]);
  deq(doubles(fs.readFileSync(path.join(JS_DIR, 'i18n_ja.js'), 'utf8')), []);
});

test('M.flexPlace: in a reversed row or column the number is the place on the screen, not in the file (#1002)', () => {
  const { M } = load();
  M.newProject('T');
  for (const flex of ['row_reverse', 'column_reverse']) {
    M.screen().children = [{ type: 'panel', flex, children: [{ type: 'label' }, { type: 'keyboard' }, { type: 'led' }, { type: 'button' }] }];
    deq(M.flexPlace([0, 0]), { n: 3, of: 3 }, flex);
    deq(M.flexPlace([0, 3]), { n: 1, of: 3 }, flex);
  }
});

test('M.foldedField: the folded setting of a driver that a problem is about, for the page to open (#1002)', () => {
  const { M } = load();
  M.newProject('T');
  M.st.project.drivers = [{ type: 'slmp', name: 'timeout_ms', host: '10.0.0.1', local_port: 5000, map: [] }];
  const pr = M.problems().concat(M.advice()).find(p => /"local_port" is for/.test(p.text));
  assert.equal(M.foldedField(pr), 'local_port');
  assert.equal(M.foldedField({ view: 'drivers', index: 0, text: 'timeout_ms: no host is set' }), '', 'the name of the driver is no setting');
  assert.equal(M.foldedField({ view: 'drivers', index: 0, row: 2, text: 'a: map row 3: network' }), '', 'a row of its map');
  assert.equal(M.foldedField({ view: 'tags', index: 0, text: 'network' }), '');
  assert.equal(M.foldedField({ view: 'drivers', index: 9, text: 'network' }), '');
});
