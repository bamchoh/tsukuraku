// A project made of every JSON example of README.md - each form of each section the README documents - for the tests
// that a Save loses nothing (review 5, FR2: a screen written in place in "screens", a form the README gives, was
// dropped by the designer's Save; the bundled projects did not use it, so no test saw it).
//   model.test.js   loads it into the model and writes it back
//   ui_tests.js     opens it in the designer, shows every page and every widget's properties, saves, compares the files
// (ui_test.py puts this file and the README's text into the page.)
//
// ReadmeForms.compose(readme, SCHEMA, parse) -> { files: [{ rel, text }], blocks, used, skipped: [first line of each] }
// parse: U.parseLooseJson. An example is a whole value, the inside of an object ("key": ..., "key": ...) or a list
// without its brackets ({ ... }, { ... }); "..." in it stands for what is left out.
'use strict';
(function (root) {
  // the keys of project.json (as src/check.cpp: `top`)
  const TOP = ['title', 'start_screen', 'tags', 'drivers', 'screens', 'font', 'theme', 'display', 'locale', 'alarms', 'data_log', 'operation_log', 'system_log',
    'users', 'mail', 'uploads', 'recipes', 'scanner', 'schedules', 'screen_saver', 'scripts', 'sound', 'system_access', 'simulation', 'transfers', 'remote', 'texts',
    'languages', 'language', 'system_language', 'key_management', 'comm_warning', 'comm_warning_reopen_min'];
  // Forms the README describes in words, without an example of their own
  const EXTRA = [
    { scripts: [{ name: 'lines', trigger: 'manual', code: ['-- the code as a list of lines', 'tag.count = tag.count + 1'] }, { name: 'from_file', trigger: 'startup', file: 'scripts/init.lua' }] },
    { type: 'trend', x: 0, y: 0, w: 300, h: 150, tags: ['temp', { tag: 'speed', color: '#ff9800', name: 'Speed' }] },
    { type: 'label', text: 'a note', _note: 'kept by the designer', '//': 'a comment key', x_custom: { any: [1, 2.5, 'three', null, true] } },
    { type: 'button', text: 'one action', on_click: { action: 'goto', screen: 'in_place' } },
    { type: 'button', text: 'a list of actions', on_click: [{ action: 'set', tag: 'run', value: true }, { action: 'goto', screen: 'in_place' }] },
    { type: 'label', bind: 'temp' },
    { name: 'in_place', children: [{ type: 'label', text: 'a screen written in project.json itself', x: 20, y: 20 }] },
  ];

  function values(text, parse) {
    const clean = String(text).replace(/,?\s*\.\.\.\s*(?=[\]}])/g, '').replace(/\[\s*\.\.\.\s*,/g, '[');
    // (objects one after the other without a comma, a comment before each: the objects are taken one by one)
    const chunks = [];
    for (let i = 0, depth = 0, start = -1, str = false; i < clean.length; i++) {
      const c = clean[i];
      if (str) { if (c === '\\') i++; else if (c === '"') str = false; continue; }
      if (depth === 0 && c === '/' && clean[i + 1] === '/') { while (i < clean.length && clean[i] !== '\n') i++; continue; }
      if (c === '"') str = true;
      else if (c === '{' || c === '[') { if (depth++ === 0) start = i; }
      else if ((c === '}' || c === ']') && --depth === 0) chunks.push(clean.slice(start, i + 1));
    }
    for (const t of [clean, '{' + clean + '}', '[' + clean + ']', '[' + chunks.join(',') + ']']) {
      try { const v = parse(t); if (v && typeof v === 'object') return Array.isArray(v) ? v : [v]; } catch (_) { /* the next way to read it */ }
    }
    return null;
  }

  function compose(readme, SCHEMA, parse) {
    const widgets = [], drivers = [], screens = [], rest = [], skipped = [];
    const project = { title: 'README forms', display: { width: 800, height: 480 }, start_screen: 'forms', tags: [] };
    const obj = v => !!v && typeof v === 'object' && !Array.isArray(v);
    const widgetOnly = new Set([].concat(SCHEMA.events, ['bind', 'animate'], SCHEMA.styleSelectors));
    const take = v => {
      if (!obj(v)) { rest.push(v); return; }
      const keys = Object.keys(v);
      if (typeof v.type === 'string' && (SCHEMA.types[v.type] || v.type === 'container' || v.type === 'obj')) widgets.push(v);
      else if (typeof v.type === 'string' && SCHEMA.drivers[v.type]) drivers.push(v);
      else if (Array.isArray(v.children) && v.type === undefined && !keys.includes('title')) screens.push(v);
      else if (keys.length && keys.every(k => TOP.includes(k))) {
        for (const k of keys) {
          if (k === 'screens' || k === 'title' || k === 'start_screen') continue;
          if (k === 'drivers' && Array.isArray(v[k])) { for (const d of v[k]) if (obj(d)) drivers.push(d); continue; }
          if (project[k] === undefined || (k === 'display' || k === 'tags') && !project['x_' + k]) { if (project[k] !== undefined) project['x_' + k] = true; project[k] = v[k]; }
          else if (Array.isArray(project[k]) && Array.isArray(v[k])) project[k] = project[k].concat(v[k]);
          else rest.push({ [k]: v[k] });
        }
      }
      else if (keys.length && keys.every(k => widgetOnly.has(k))) widgets.push(Object.assign({ type: 'button', text: 'x' }, v));
      else rest.push(v);
    };
    let blocks = 0, used = 0;
    const re = /```json\r?\n([\s\S]*?)```/g;
    for (let m; (m = re.exec(readme));) {
      blocks++;
      const vs = values(m[1], parse);
      if (!vs) { skipped.push(m[1].trim().split('\n')[0].slice(0, 70)); continue; }
      used++;
      vs.forEach(take);
    }
    EXTRA.forEach(take);
    delete project.x_display; delete project.x_tags;
    if (drivers.length) project.drivers = drivers;
    if (rest.length) project.x_readme = rest;                    // (what is no section: kept under a key the designer does not know)
    // the screens: each once as a file and once written in place, under names of their own
    const names = new Set(['forms']);
    const named = (s, tail) => {
      let n = String(s.name || 'screen').replace(/[^A-Za-z0-9_-]/g, '_') + tail;
      for (let i = 2; names.has(n.toLowerCase()); i++) n = String(s.name || 'screen') + tail + i;
      names.add(n.toLowerCase());
      return Object.assign({}, s, { name: n });
    };
    const files = [], list = ['screens/forms.json'];
    files.push({ rel: 'screens/forms.json', text: JSON.stringify({ name: 'forms', children: widgets }, null, 2) + '\n' });
    screens.forEach((s, i) => {
      const f = named(s, '');
      list.push('screens/r' + i + '.json');
      files.push({ rel: 'screens/r' + i + '.json', text: JSON.stringify(f, null, 2) + '\n' });
    });
    for (const s of screens) list.push(named(JSON.parse(JSON.stringify(s)), '_in_place'));
    project.screens = list;
    files.unshift({ rel: 'project.json', text: JSON.stringify(project, null, 2) + '\n' });
    return { files, blocks, used, skipped, widgets: widgets.length, drivers: drivers.length, screens: screens.length };
  }

  const api = { compose, TOP };
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  else root.ReadmeForms = api;
})(typeof window !== 'undefined' ? window : globalThis);
