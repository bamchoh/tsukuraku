// Project model: project.json + screens, selection, undo/redo. Global `M`.
// This file: the state, loading and saving, selection, copy and paste, undo / redo, widgets and
// screens. The rest of `M` is added by the model_*.js files, which are loaded after this one:
//   model_tags.js      where tags are used, renames, find and replace, CSV, PLC import
//   model_design.js    theme conversion, the library, templates, style, designer-only marks
//   model_texts.js     languages and texts, table cells, recipes
//   model_project.js   alarm procedures, drivers, display, users, logs, scripts
//   model_problems.js  the problem list
//   model_connect.js   the problem list's advice on how the parts are connected (as --check)
'use strict';

const M = {
  st: { path: null, dir: null, project: null, screens: [], cur: 0, sel: null, dirty: false, zoom: 1, undo: [], redo: [] },

  blankProject(title, w, h) {
    return {
      title: title || 'New HMI',
      display: { width: w || 800, height: h || 480 },
      theme: { dark: true, primary: '#1976d2', secondary: '#ff9800', font: 16 },
      start_screen: 'main',
      tags: [],
      drivers: [],
      screens: ['screens/main.json'],
    };
  },
  blankScreen(name) {
    return { name, scrollable: false, style: { pad: 0 }, children: [] };
  },

  newProject(title, w, h) {
    const st = this.st;
    st.path = null; st.dir = null; st.archive = false; st.name = ''; st.other = []; st.absent = []; st.scriptFiles = {};
    st.project = this.blankProject(title, w, h);
    st.screens = [{ file: 'screens/main.json', data: this.blankScreen('main') }];
    st.cur = 0; st.sel = []; st.more = []; st.dirty = true; st.undo = []; st.redo = []; st.clean = '';
    st.trusted = true;                               // made here: the user's own (App.mayStart)
  },

  // The project can be a folder (path = .../project.json, dir = that folder) or one file
  // (path = .../name.hmlproj, dir = the working folder it is unpacked into). Everything that
  // needs files on disk - Run, Preview, Deploy, images - uses dir; path is what the user sees.
  runPath() { return this.st.dir ? this.st.dir.replace(/[\\/]+$/, '') + '/project.json' : null; },
  // r = { path, dir, project: text, screens, archive, name } from the host. r.screens has one entry per entry of
  // "screens" in project.json, in its order: { file, text } for a file ({ missing: true }: it cannot be read), or
  // { inline: true } for a screen object written in place - that one is taken from project.json itself.
  //
  // What the designer keeps of "screens" (review 5, FR2: a screen written in place was dropped by the next Save):
  //   a file path          -> { file, data }                       saved into its file
  //   a screen in place    -> { file: 'project.json#1', inline: true, data }   edited like any screen, saved back in place
  //   anything else        -> st.other: kept as it is, after the screens (the runtime skips it; a Save must not lose
  //                           what the designer does not understand)
  // A screen file that is empty, missing or not readable JSON is opened as an empty screen marked `unread` (why): the
  // user is told, and a Save does not write over that file without asking (App.save). opt.strict: such a file throws
  // instead (files changed from outside while the project is open: what is open stays).
  loadFromHost(r, opt) {
    const st = this.st, strict = !!(opt && opt.strict);
    const project = U.parseLooseJson(r.project);
    if (!project || typeof project !== 'object' || Array.isArray(project)) throw new Error('project.json is not an object');
    if (!Array.isArray(project.screens)) project.screens = [];
    const given = Array.isArray(r.screens) ? r.screens : [], used = new Set();
    const screens = [], other = [];
    const names = new Set();
    const fileScreen = h => {
      const base = U.basename(h.file).replace(/\.json$/i, '');
      let data = null, why = '';
      if (h.missing) why = 'missing';
      else if (!String(h.text || '').trim()) why = 'empty';
      else {
        // (a file from somewhere else, nested without end: refused - see U.MAX_WIDGET_DEPTH, U.MAX_JSON_DEPTH)
        if (U.jsonDepth(String(h.text)) > U.MAX_JSON_DEPTH) throw new Error(h.file + ': nested deeper than ' + U.MAX_JSON_DEPTH + ' levels');
        try { data = U.parseLooseJson(h.text); } catch (e) { why = 'broken: ' + e.message; }
        if (!why && (!data || typeof data !== 'object' || Array.isArray(data))) { data = null; why = 'broken: not a screen object'; }
      }
      if (why && strict) throw new Error(h.file + ': ' + why);
      if (!data) data = this.blankScreen(base);
      if (!data.name) data.name = base;
      if (!Array.isArray(data.children)) data.children = [];
      const deep = U.widgetDepthProblem(data);
      if (deep) throw new Error(h.file + ': ' + deep);
      const s = { file: h.file, data };
      if (why) s.unread = why;
      return s;
    };
    project.screens.forEach((entry, i) => {
      if (typeof entry === 'string') {
        let h = given[i] && given[i].file === entry && !used.has(i) ? (used.add(i), given[i]) : null;
        if (!h) { const k = given.findIndex((g, gi) => g && g.file === entry && !used.has(gi)); if (k >= 0) { used.add(k); h = given[k]; } }
        screens.push(fileScreen(h || { file: entry, text: '', missing: true }));
      } else if (entry && typeof entry === 'object' && !Array.isArray(entry)) {
        if (given[i] && given[i].inline) used.add(i);
        const data = entry;
        if (!Array.isArray(data.children)) data.children = [];
        const deep = U.widgetDepthProblem(data);
        if (deep) throw new Error('project.json, screen ' + (i + 1) + ': ' + deep);
        screens.push({ file: 'project.json#' + (i + 1), inline: true, data });
      } else other.push(entry);
    });
    // (a host that lists files "screens" does not name: loaded as before)
    given.forEach((g, gi) => { if (g && typeof g.file === 'string' && !used.has(gi)) screens.push(fileScreen(g)); });
    // a screen in place without a name gets one (every screen of the designer has a name)
    for (const s of screens) if (s.data.name) names.add(String(s.data.name).toLowerCase());
    for (const s of screens) {
      if (s.data.name) continue;
      let n = 'screen' + (screens.indexOf(s) + 1);
      while (names.has(n.toLowerCase())) n += '_';
      s.data.name = n; names.add(n.toLowerCase());
    }
    st.path = r.path; st.dir = r.dir; st.project = project; st.screens = screens; st.other = other;
    // the code of the script files, as the host read it (read only: what the connection advice reads - model_connect.js)
    st.scriptFiles = {};
    for (const f of Array.isArray(r.script_files) ? r.script_files : []) if (f && typeof f.file === 'string' && typeof f.text === 'string') st.scriptFiles[f.file] = f.text;
    // (sections the pages of the designer make when they are shown, empty: not written into a project that had none)
    st.absent = this.MADE_EMPTY.filter(k => project[k] === undefined);
    st.archive = !!r.archive; st.name = r.name || U.basename(r.dir || '');
    st.cur = 0; st.sel = []; st.more = []; st.undo = []; st.redo = [];
    this.markClean();
    const start = screens.findIndex(s => s.data.name === project.start_screen);
    if (start >= 0) st.cur = start;
  },

  // "screens" of project.json as it is saved: the file of each screen, a screen written in place as the object it is,
  // then what was there and is no screen (see loadFromHost)
  screensList() { const st = this.st; return st.screens.map(s => s.inline ? s.data : s.file).concat(st.other || []); },
  // The files of a Save. A screen in place is part of project.json. skip: files that are not written (a Set of
  // names: the screens that could not be read and were not released - see App.save).
  MADE_EMPTY: ['theme', 'display', 'drivers', 'tags'],
  filesToWrite(skip) {
    const st = this.st;
    st.project.screens = this.screensList();
    // (a Save adds no key to a project that did not have it: an empty "theme": {} or "drivers": [] made by a page)
    for (const k of st.absent || []) { const v = st.project[k]; if (v && typeof v === 'object' && !Object.keys(v).length) delete st.project[k]; }
    // (a value written with another name - "hr", "obj", "sawtooth", "ethernet_ip" - in its official spelling: #452)
    if (typeof this.officialSpellings === 'function') this.officialSpellings(st.project, st.screens);
    // (every driver without "name", or of a name an earlier one has, gets the name 0.11.0 ran it under: #483, Q5B-2)
    if (typeof this.nameDrivers === 'function') this.nameDrivers(st.project);
    const files = [{ rel: 'project.json', text: U.toJson(st.project) }];
    for (const s of st.screens) if (!s.inline && !(skip && skip.has(s.file))) files.push({ rel: s.file, text: U.toJson(s.data) });
    return files;
  },
  // the screens that are files (what is on the disk beside project.json)
  screenFiles() { return this.st.screens.filter(s => !s.inline).map(s => s.file); },
  // What identifies the project as it is in the files: a short text made of project.json and the screens as the
  // designer reads them. Taken when the project is loaded and when it is saved; a copy of unsaved work says which
  // files it was made on (App.offerRecovery: a copy is not put over other files than its own).
  baseMark(project, screens, other) {
    const st = this.st;
    if (project === undefined) { project = st.project; screens = st.screens; other = st.other; }
    if (!project) return '';
    const text = JSON.stringify([Object.assign({}, project, { screens: null }), (screens || []).map(s => [s.file, s.data]), other || []]);
    let h1 = 0x811c9dc5, h2 = 0x1b873593;
    for (let i = 0; i < text.length; i++) { const c = text.charCodeAt(i); h1 = Math.imul(h1 ^ c, 0x01000193); h2 = Math.imul(h2 + c, 0x5bd1e995) ^ (h2 >>> 13); }
    return (h1 >>> 0).toString(16) + '-' + (h2 >>> 0).toString(16) + '-' + text.length;
  },

  screen() { const s = this.st.screens[this.st.cur]; return s ? s.data : null; },
  // The font sizes to choose from: the built-in font ends at 48 px, a font file of the project has every size.
  fontSizes() {
    const f = this.st.project && this.st.project.font;
    return f && typeof f.file === 'string' && f.file ? SCHEMA.fonts.concat(SCHEMA.bigFonts) : SCHEMA.fonts;
  },
  screenNames() { return this.st.screens.map(s => s.data.name); },
  // The ways from one screen to another: every goto / popup action of every widget.
  // -> [{ from: index of the screen, to: name, kind: 'goto' | 'popup', path, ev, text, missing }]
  navLinks() {
    const out = [], names = new Set(this.screenNames());
    this.st.screens.forEach((s, from) => {
      const walk = (w, path) => {
        for (const ev of SCHEMA.events) {
          const a = w[ev];
          for (const act of Array.isArray(a) ? a : a ? [a] : []) {
            if (!act || typeof act !== 'object' || !['goto', 'popup'].includes(act.action) || !act.screen) continue;
            out.push({ from, to: act.screen, kind: act.action, path, ev, text: w.id || (w.text !== undefined && w.text !== '' ? String(this.resolveText(w.text)) : (typeof Tree !== 'undefined' ? Tree.typeName(w.type || 'panel') : w.type || 'panel')), missing: !names.has(act.screen) });
          }
        }
        (w.children || []).forEach((c, i) => walk(c, path.concat(i)));
      };
      (s.data.children || []).forEach((c, i) => walk(c, [i]));
    });
    return out;
  },
  scriptNames() { return ((this.st.project && this.st.project.scripts) || []).map(s => s && s.name).filter(Boolean); },
  tagNames() { return ((this.st.project && this.st.project.tags) || []).map(t => t.name).filter(Boolean); },
  // A first "set" action: a bool tag gets true, any other tag 0 (true into a float tag was 1 by surprise)
  // A new action: "set" with no tag yet - the one to write is the user's to choose. (It took the first bool tag of the
  // project, else the first tag: a new button on a tank screen wrote 0 to the measured level, unseen.)
  // guess: a tag of the project all the same (a new schedule, valid at once, as before)
  firstSetAction(guess) {
    if (!guess) return { action: 'set', tag: '', value: true };
    const tags = ((this.st.project && this.st.project.tags) || []).filter(t => t && t.name);
    const t = tags.find(x => (x.type || '') === 'bool') || tags[0];
    return { action: 'set', tag: t ? t.name : '', value: !t || (t.type || '') === 'bool' ? true : 0 };
  },
  // an object with one key renamed, in the same place (the order is what the user sees)
  renameKey(o, from, to) {
    if (from === to || !Object.prototype.hasOwnProperty.call(o, from)) return o;
    const out = {};
    for (const [k, v] of Object.entries(o)) { if (k === to) continue; out[k === from ? to : k] = v; }
    return out;
  },
  // What is typed for the value of a tag, as the tag takes it: a bool tag true / false (on, 1 ...), a number tag a number,
  // a string tag the text. A tag that is not defined: a number when it reads as one, else true / false, else the text.
  tagValue(tag, text) {
    const t = ((this.st.project && this.st.project.tags) || []).find(x => x && x.name === tag), type = t ? (t.type || 'float') : '';
    const s = String(text).trim();
    const bool = /^(true|on|yes|1)$/i.test(s) ? true : /^(false|off|no|0)$/i.test(s) ? false : undefined;
    if (type === 'string') return String(text);
    if (type === 'bool') return bool === undefined ? s : bool;
    if (s !== '' && Number.isFinite(Number(s))) return Number(s);
    if (!type && /^(true|false)$/i.test(s)) return /^true$/i.test(s);
    return s;
  },
  // The keys of a widget (or of a screen file) that the runtime does not know: they do nothing. The same lists as
  // `hml_runtime --check` (schema.js -> src/check_schema.inc). -> [text]
  unknownKeys(w, screen) {
    const out = [];
    if (!w || typeof w !== 'object' || Array.isArray(w)) return out;
    // (another name of a type that the runtime builds - obj, container: a panel - is that type, and said: SCHEMA.typeAlias)
    const type = screen ? '' : (Object.prototype.hasOwnProperty.call(SCHEMA.typeAlias, w.type) ? SCHEMA.typeAlias[w.type] : w.type);
    const t = SCHEMA.types[type];
    if (!screen && !t) { out.push(w.type ? 'unknown widget type "' + w.type + '"' : 'a widget without "type"'); return out; }
    if (!screen && type !== w.type) out.push('type "' + w.type + '": write "' + type + '" (another name of it)');
    const known = new Set([].concat(SCHEMA.common, SCHEMA.flags, SCHEMA.flex, SCHEMA.access).map(f => f.k)
      .concat(screen ? SCHEMA.screenKeys : SCHEMA.widgetKeys.concat(t.props.map(f => f.k), t.series ? ['series'] : [], SCHEMA.typeExtraKeys[type] || [], SCHEMA.events)));
    for (const k of Object.keys(w)) {
      if (!k || k[0] === '_' || k[0] === '/') continue;                 // "_note", "//": comments
      if (SCHEMA.styleSelectors.includes(k)) {
        const st = w[k];
        if (st && typeof st === 'object' && !Array.isArray(st))
          for (const sk of Object.keys(st)) if (sk && sk[0] !== '_' && !Object.prototype.hasOwnProperty.call(SCHEMA.styleKeys, sk)) out.push(k + ': unknown style property "' + sk + '"');
      } else if (!known.has(k)) out.push('unknown key "' + k + '" (ignored by the runtime)');
    }
    return out;
  },
  // The data log group of a trend or a bar chart, made or completed from what the widget shows (FR8: a trend was
  // 8 to 10 steps through the Logs tab). No group yet: a new one records the widget's tags every second and the
  // widget is set to it; a group that misses some of the tags gets them. The data log is switched on. One undo step.
  // -> the name of the group, or '' when the widget names no tag
  recordWidgetTags(path) {
    const w = this.get(path);
    if (!w || !['trend', 'bar_chart'].includes(w.type)) return '';
    const tags = this.widgetLogTags(w);
    if (!tags.length) return '';
    let name = '';
    this.mutate(() => {
      const p = this.st.project;
      if (!p.data_log || typeof p.data_log !== 'object') p.data_log = {};
      delete p.data_log.enabled;
      const groups = p.data_log.groups = Array.isArray(p.data_log.groups) ? p.data_log.groups : [];
      let g = groups.find(x => x && x.name === w.group && w.group);
      if (!g) {
        const used = new Set(groups.map(x => x && x.name));
        name = w.group && !used.has(w.group) ? w.group : (() => { const b = w.type === 'trend' ? 'trend' : 'bars'; if (!used.has(b)) return b; let i = 2; while (used.has(b + i)) i++; return b + i; })();
        g = { name, trigger: 'interval', interval_ms: 1000, tags: [] };
        groups.push(g);
        w.group = name;
      }
      name = g.name;
      g.tags = Array.isArray(g.tags) ? g.tags : [];
      for (const t of tags) if (!g.tags.includes(t)) g.tags.push(t);
    });
    return name;
  },
  // the tags a trend / bar chart shows (by name)
  widgetLogTags(w) {
    if (w.type === 'bar_chart') return w.tag ? [w.tag] : [];
    return (Array.isArray(w.tags) ? w.tags : []).map(t => typeof t === 'string' ? t : t && t.tag).filter(Boolean);
  },
  display() { const d = (this.st.project && this.st.project.display) || {}; return { w: U.num(d.width, 800), h: U.num(d.height, 480) }; },

  get(path) {
    let o = this.screen();
    if (!o || !path) return null;
    for (const i of path) { o = (o.children || [])[i]; if (!o) return null; }
    return o;
  },
  parent(path) { return path && path.length ? this.get(path.slice(0, -1)) : null; },
  selected() { return this.st.sel ? this.get(this.st.sel) : null; },
  // The children of a panel with a place of their own (align / x / y): a flex layout ignores it (they keep it in the file;
  // a keyboard is not in the flow - the runtime makes it floating - so its place counts)
  flexIgnores(w) { return w && Array.isArray(w.children) ? w.children.filter(c => c && c.type !== 'keyboard' && (c.align !== undefined || c.x !== undefined || c.y !== undefined)).length : 0; },
  // A child of a flex panel has no x / y of its own: the layout places it, by its order (n of the panel's children in the
  // flow, as they stand on the screen). A keyboard is not in the flow (the runtime makes it floating): its x / y / align place it, as elsewhere.
  flexPlace(path) {
    const par = path && path.length ? this.parent(path) : null, w = par && par.flex ? this.get(path) : null;
    if (!w || w.type === 'keyboard') return null;
    const flow = par.children.filter(c => c && c.type !== 'keyboard');
    const i = flow.indexOf(w);
    return { n: /_reverse$/.test(par.flex) ? flow.length - i : i + 1, of: flow.length };      // (reversed: the last one is drawn first)
  },
  isContainer(w) { return !!w && (w.type === 'panel' || w.type === 'container' || w.type === 'obj' || w.type === undefined); },
  // What a click takes whole, as one: a group (made by "Group into a panel"), and a button with widgets in it (an icon
  // and a label: a click took the label, and Ctrl+C copied the label alone)
  clickHolder(w) { return !!w && (this.flag(w, 'group') || (w.type === 'button' && Array.isArray(w.children) && w.children.length > 0)); },
  // the widget a click on `path` selects: the outermost holder round it that the selection is not in (path itself when
  // there is none) - once the holder is selected, a click in it selects the widget there, and so on inside it
  // (mod: Ctrl / Shift - a holder that is one of the widgets selected is the one meant: taken out of the selection
  // again; it went into it, and the selection started again with the widget there)
  clickTarget(path, mod) {
    const sel = this.st.sel || [], sels = mod ? this.selection() : [];
    for (let k = 1; k < path.length; k++) {
      const pre = path.slice(0, k);
      if (!this.clickHolder(this.get(pre))) continue;
      if (sels.some(s => U.samePath(s, pre))) return pre;
      if (!(sel.length >= k && U.samePath(sel.slice(0, k), pre))) return pre;
    }
    return path;
  },

  // The tags a tag field offers: the project's (with their type), then those the runtime makes.
  tagChoices() {
    const out = ((this.st.project && this.st.project.tags) || []).filter(t => t && t.name).map(t => ({ name: t.name, note: t.type || '' }));
    out.push({ name: 'sys.datetime', note: 'string (system) 2026-11-22 13:05:07' }, { name: 'sys.date', note: 'string (system) 2026-11-22' }, { name: 'sys.time', note: 'string (system) 13:05:07' });
    out.push({ name: 'sys.sim.active', note: 'bool (system) values are simulated' }, { name: 'sys.screen', note: 'string (system) the screen shown' }, { name: 'sys.idle_s', note: 'int (system) s since the screen was touched' }, { name: 'sys.screen.off', note: 'bool (system)' }, { name: 'sys.lang', note: 'string (system)' });
    if (this.st.project && this.st.project.sound) out.push({ name: 'sys.sound.mute', note: 'bool (system)' }, { name: 'sys.sound.volume', note: 'int (system)' }, { name: 'sys.sound.alarm', note: 'bool (system)' });
    if (this.usersOn()) for (const [n, ty] of [['sys.user.name', 'string'], ['sys.user.level', 'int'], ['sys.user.level_name', 'string'], ['sys.user.logged_in', 'bool']]) out.push({ name: n, note: ty + ' (system)' });
    for (const [n, ty] of [['sys.alarm.active', 'int'], ['sys.alarm.unacked', 'int'], ['sys.alarm.shelved', 'int'], ['sys.alarm.flood', 'int'], ['sys.alarm.unchecked', 'int'], ['sys.alarm.latest', 'string'], ['sys.alarm.latest_severity', 'string']]) out.push({ name: n, note: ty + ' (system)' });
    return out;
  },

  // Snap while dragging. box: the dragged widget(s) { x, y, w, h } where they would be drawn;
  // others: the rectangles to line up with (siblings, and the parent as { x: 0, y: 0, w, h }).
  // Returns { dx, dy, gx, gy }: the correction, and where the guide lines are (null = none).
  snap(box, others, tol) {
    const best = (lines, cands) => {
      let r = null;
      for (const l of lines) for (const [c, i] of cands) { const d = c - l; if (Math.abs(d) <= tol && (!r || Math.abs(d) < Math.abs(r.d))) r = { d, at: c, i }; }
      return r;
    };
    const xs = [], ys = [];
    others.forEach((o, i) => { xs.push([o.x, i], [o.x + o.w / 2, i], [o.x + o.w, i]); ys.push([o.y, i], [o.y + o.h / 2, i], [o.y + o.h, i]); });
    const bx = best([box.x, box.x + box.w / 2, box.x + box.w], xs), by = best([box.y, box.y + box.h / 2, box.y + box.h], ys);
    // (ix / iy: which of the others it snapped to - drawn outlined)
    return { dx: bx ? Math.round(bx.d) : 0, dy: by ? Math.round(by.d) : 0, gx: bx ? bx.at : null, gy: by ? by.at : null, ix: bx ? bx.i : null, iy: by ? by.i : null };
  },

  // ---- several widgets selected at once ----------------------------------
  // st.sel is the selection as before (one path). st.more holds further widgets of the same
  // parent that are selected with it (Ctrl / Shift + click). Everything that works on
  // "the selection" uses selection(): the paths, st.sel first.
  selection() {
    const st = this.st;
    if (!st.sel || !st.sel.length || !this.get(st.sel)) return [];
    const parent = U.pathStr(st.sel.slice(0, -1)), out = [st.sel];
    for (const p of st.more || []) {
      if (p.length === st.sel.length && U.pathStr(p.slice(0, -1)) === parent && this.get(p) && !out.some(o => U.samePath(o, p))) out.push(p);
    }
    return out;
  },
  // Ctrl + click: add the widget to the selection or take it out again. A widget of another
  // parent starts a new selection: then it returns 'restarted' when something was selected before (to say so).
  toggleSelect(path) {
    const st = this.st;
    if (!path || !path.length) return;
    if (!st.sel || !st.sel.length || U.pathStr(path.slice(0, -1)) !== U.pathStr(st.sel.slice(0, -1))) {
      const had = !!(st.sel && st.sel.length && this.get(st.sel));
      st.sel = path; st.more = [];
      return had ? 'restarted' : undefined;
    }
    const all = this.selection(), i = all.findIndex(p => U.samePath(p, path));
    if (i < 0) { st.more = (st.more || []).concat([path]); return; }
    if (all.length === 1) return;                               // the last one stays selected
    all.splice(i, 1);
    st.sel = all[0]; st.more = all.slice(1);
  },
  // Shift + click in the tree: the widgets from the one selected to this one (of one parent; else this one alone)
  selectRange(path) {
    const st = this.st;
    if (!path || !path.length) return;
    if (!st.sel || !st.sel.length || U.pathStr(path.slice(0, -1)) !== U.pathStr(st.sel.slice(0, -1))) { st.sel = path; st.more = []; return; }
    const cp = path.slice(0, -1), a = st.sel[st.sel.length - 1], b = path[path.length - 1];
    const lo = Math.min(a, b), hi = Math.max(a, b), more = [];
    for (let i = lo; i <= hi; i++) if (i !== a) more.push(cp.concat(i));
    st.more = more;                                              // (the one selected first stays first: the anchor)
  },
  selectSiblings() {                                             // Ctrl+A: everything in the container of the selection
    const st = this.st, cp = st.sel && st.sel.length ? st.sel.slice(0, -1) : [], c = this.get(cp);
    const n = c && c.children ? c.children.length : 0;
    if (!n) return;
    st.sel = cp.concat(0); st.more = [];
    for (let i = 1; i < n; i++) st.more.push(cp.concat(i));
  },
  deleteSelection() {
    const sels = this.selection();
    if (!sels.length) return;
    this.mutate(() => {
      const parent = this.parent(sels[0]);
      for (const i of sels.map(p => p[p.length - 1]).sort((a, b) => b - a)) parent.children.splice(i, 1);
      this.st.sel = sels[0].slice(0, -1); this.st.more = [];
      this.tidyGroups([parent]);
    });
  },
  // off: how far the copies are put from the originals (the grid of the canvas when it is on; 10 px else)
  // Duplicate again the copy just made, moved: the new copy goes as far again (a row of 12 tank blocks: duplicate, move
  // it into place, then Ctrl+D, Ctrl+D ... - each copy came 10 px off and was moved by hand).
  // The tag names a widget uses (its binds, its actions, its conditions; and those of the widgets in it)
  tagsOf(w) {
    const out = new Set();
    this.walkTags(U.clone(w), t => { out.add(t); return t; });
    return [...out];
  },
  // f(name) -> the name to put there, for each tag name the widget uses (the same places as tagsOf)
  walkTags(w, f) {
    const tagKey = o => { if (o && typeof o === 'object') for (const k of Object.keys(o)) {
      const v = o[k];
      if ((k === 'tag' || k === 'value_tag' || k === 'when_tag') && typeof v === 'string' && v) o[k] = f(v);
      else if (v && typeof v === 'object') tagKey(v);
    } };
    if (!w || typeof w !== 'object') return;
    if (typeof w.bind === 'string' && w.bind) w.bind = f(w.bind);
    else if (w.bind && typeof w.bind === 'object') for (const k of Object.keys(w.bind)) { if (typeof w.bind[k] === 'string' && w.bind[k]) w.bind[k] = f(w.bind[k]); else tagKey(w.bind[k]); }
    for (const k of Object.keys(w)) if (/^on_/.test(k) || k === 'animate') tagKey(w[k]);
    (Array.isArray(w.children) ? w.children : []).forEach(c => this.walkTags(c, f));
  },
  // the last number in a tag name, one up (tank1_level -> tank2_level, lv09 -> lv10); a name with no number stays
  nextTagName(t) {
    return t.replace(/(\d+)(?!.*\d)/, d => String(Number(d) + 1).padStart(d.length, '0'));
  },
  duplicateSelection(off, nextTags) {
    const o = off > 0 ? off : 10;
    const sels = this.selection();
    if (!sels.length) return;
    const last = this._dup, key = JSON.stringify(sels);
    let dx = o, dy = o;
    // (the copy made last, the very object: after Undo or another project the same path is someone else - it went
    // as far from that one as the old copy had gone, off the screen)
    if (last && last.key === key && last.scr === this.st.cur && this.get(sels[0]) === last.obj) {
      const w = this.get(sels[0]);
      if (w) { dx = U.num(w.x, 0) - last.x; dy = U.num(w.y, 0) - last.y; if (!dx && !dy) { dx = last.dx; dy = last.dy; } }
    }
    let first = null;
    this.mutate(() => {
      const cp = sels[0].slice(0, -1), parent = this.get(cp), idx = sels.map(p => p[p.length - 1]).sort((a, b) => a - b);
      const at = idx[idx.length - 1] + 1;
      first = parent.children[idx[0]];
      const copies = idx.map(i => { const c = U.clone(parent.children[i]); if (!parent.flex) { c.x = U.num(c.x, 0) + dx; c.y = U.num(c.y, 0) + dy; }
        if (nextTags) this.walkTags(c, t => /^sys\./.test(t) ? t : this.nextTagName(t)); return c; });
      parent.children.splice(at, 0, ...copies);
      this.st.sel = cp.concat(at); this.st.more = copies.slice(1).map((c, k) => cp.concat(at + 1 + k));
    });
    // (where the copies' first one came from: the next duplicate goes as far from it as the copy is when it is made)
    this._dup = { key: JSON.stringify(this.selection()), scr: this.st.cur, obj: this.get(this.st.sel), x: U.num(first.x, 0), y: U.num(first.y, 0), dx, dy };
  },
  nudgeSelection(dx, dy) {
    const sels = this.selection();
    if (!sels.length) return;
    const parent = this.parent(sels[0]);
    if (parent && parent.flex) return;                          // placed by the layout
    const move = () => { for (const p of sels) { const w = this.get(p); if (this.flag(w, 'locked')) continue; w.x = U.num(w.x, 0) + dx; w.y = U.num(w.y, 0) + dy; } };   // (locked: stays)
    // Presses of an arrow key one after another (under a second apart, the same widgets, nothing else done between) are
    // one step of Undo: five presses needed five Undo.
    const st = this.st, key = JSON.stringify(sels), n = this._nudge, now = Date.now();
    if (n && n.key === key && n.top === st.undo[st.undo.length - 1] && now - n.t < 1000) { move(); st.redo = []; st.dirty = true; App.refresh(); }
    else this.mutate(move);
    this._nudge = { key, top: st.undo[st.undo.length - 1], t: now };
  },

  // Line up or space out the selected widgets. rects: [{ path, x, y, w, h }] as they are drawn
  // (the first one is the widget selected first). kind:
  //   left right top bottom hcenter vcenter   against the box around all of them
  //   hdist vdist                              equal gaps between the outermost two
  //   samew sameh                              the size of the first one
  arrange(kind, rects) {
    if (!rects || rects.length < 2) return;
    const minX = Math.min(...rects.map(r => r.x)), maxX = Math.max(...rects.map(r => r.x + r.w));
    const minY = Math.min(...rects.map(r => r.y)), maxY = Math.max(...rects.map(r => r.y + r.h));
    const move = new Map(), size = new Map();
    const shift = (r, dx, dy) => move.set(r, [dx, dy]);
    for (const r of rects) {
      if (kind === 'left') shift(r, minX - r.x, 0);
      else if (kind === 'right') shift(r, maxX - (r.x + r.w), 0);
      else if (kind === 'top') shift(r, 0, minY - r.y);
      else if (kind === 'bottom') shift(r, 0, maxY - (r.y + r.h));
      else if (kind === 'hcenter') shift(r, Math.round((minX + maxX) / 2 - (r.x + r.w / 2)), 0);
      else if (kind === 'vcenter') shift(r, 0, Math.round((minY + maxY) / 2 - (r.y + r.h / 2)));
      else if (kind === 'samew' && r.w !== rects[0].w && r.ox === undefined) size.set(r, ['w', rects[0].w]);   // (not a line: its size is its points)
      else if (kind === 'sameh' && r.h !== rects[0].h && r.ox === undefined) size.set(r, ['h', rects[0].h]);
    }
    if ((kind === 'hdist' || kind === 'vdist') && rects.length > 2) {
      const h = kind === 'hdist';
      const sorted = rects.slice().sort((a, b) => (h ? a.x - b.x : a.y - b.y));
      const total = sorted.reduce((s, r) => s + (h ? r.w : r.h), 0);
      const gap = ((h ? maxX - minX : maxY - minY) - total) / (sorted.length - 1);
      let pos = h ? minX : minY;
      for (const r of sorted) {
        const d = Math.round(pos - (h ? r.x : r.y));
        shift(r, h ? d : 0, h ? 0 : d);
        pos += (h ? r.w : r.h) + gap;
      }
    }
    if (![...move.values()].some(m => m[0] || m[1]) && !size.size) return;
    this.mutate(() => {
      for (const [r, m] of move) { const w = this.get(r.path); if (m[0]) w.x = U.num(w.x, 0) + m[0]; if (m[1]) w.y = U.num(w.y, 0) + m[1]; }
      for (const [r, s] of size) this.get(r.path)[s[0]] = s[1];
    });
  },

  // ---- copy and paste -----------------------------------------------------
  // The copied widgets as plain data, in their order on the screen.
  copySelection() {
    const sels = this.selection();
    return sels.slice().sort((a, b) => a[a.length - 1] - b[b.length - 1]).map(p => U.clone(this.get(p)));
  },
  // Paste into the selected container, else next to the selected widget, else onto the
  // screen. Works across screens (the clipboard is plain data). The pasted widgets are selected.
  // room: { w, h } of the container's box - what would be outside it is moved in, all together (a button of x 600
  // pasted into a 200 px card was there, cut and not seen; only the tree had it)
  // sizes: [{ w, h }] as they were drawn when copied (for a size that is not a number), or nothing
  // (`point`: where the top left corner of the pasted widgets goes, in the parent's px - a Paste of the right-click menu)
  // Where a line's points are, in its own px: { x, y, w, h } (at least 1 x 1), or null for any other widget. A line
  // is often written at 0, 0 with the points where it is drawn: its box then goes from the corner of the screen to
  // its points, and the box select, grouping, aligning, pasting at a point and snapping took that box for the line.
  pointsBox(w) {
    if (!w || w.type !== 'line' || !Array.isArray(w.points)) return null;
    const pts = w.points.filter(p => Array.isArray(p) && p.length >= 2).map(p => [Number(p[0]), Number(p[1])]).filter(p => isFinite(p[0]) && isFinite(p[1]));
    if (!pts.length) return null;
    const x = Math.min(...pts.map(p => p[0])), y = Math.min(...pts.map(p => p[1]));
    return { x, y, w: Math.max(1, Math.max(...pts.map(p => p[0])) - x), h: Math.max(1, Math.max(...pts.map(p => p[1])) - y) };
  },
  // Placed by the layout of a flex panel (its x / y are not used): a copy of it records where it was drawn.
  layoutPlaced(path) {
    const p = path && path.length ? this.get(path.slice(0, -1)) : null;
    return !!(p && p.flex);
  },
  // The widget with the x / y it has not got taken from where it was drawn (m: { x, y } of a copy - only a widget a
  // flex panel placed has them), else as it is.
  withDrawnPos(w, m) {
    if (!w || !m || (w.align !== undefined && w.align !== 'top_left')) return w;
    const fx = w.x === undefined && typeof m.x === 'number', fy = w.y === undefined && typeof m.y === 'number';
    if (!fx && !fy) return w;
    const c = U.clone(w);
    if (fx) c.x = Math.max(0, Math.round(m.x));
    if (fy) c.y = Math.max(0, Math.round(m.y));
    return c;
  },
  // into: the container to paste into (else the one of the selection)
  paste(widgets, room, sizes, point, into) {
    if (!widgets || !widgets.length || !this.screen()) return;
    this.mutate(() => {
      const cp = Array.isArray(into) ? into : this.containerPathFor(this.st.sel), parent = this.get(cp);
      // a widget copied out of a flex panel has no x / y (the layout placed it): into a panel that does not lay out,
      // it goes where it was drawn (sizes[i].x / y), not to 0, 0 over the header of the screen
      if (!parent.flex) widgets = widgets.map((w, i) => this.withDrawnPos(w, sizes && sizes[i]));
      parent.children = parent.children || [];
      const first = parent.children.length;
      let sx = 0, sy = 0;
      if (room && !parent.flex) {
        const sz = (w, k, d) => { const m = sizes && sizes[widgets.indexOf(w)]; return typeof w[k] === 'number' ? w[k] : m && m[k] > 0 ? m[k] : d; };
        const placed = widgets.filter(w => w.align === undefined || w.align === 'top_left');
        if (placed.length) {
          const bx = w => { const b = this.pointsBox(w), x = U.num(w.x, 0), y = U.num(w.y, 0);
            return b ? { x: x + b.x, y: y + b.y, r: x + b.x + b.w, b: y + b.y + b.h } : { x, y, r: x + sz(w, 'w', 40), b: y + sz(w, 'h', 20) }; };
          const boxes = placed.map(bx);
          const x0 = Math.min(...boxes.map(b => b.x)), y0 = Math.min(...boxes.map(b => b.y));
          const x1 = Math.max(...boxes.map(b => b.r)), y1 = Math.max(...boxes.map(b => b.b));
          if (point) { sx = point.x - x0; sy = point.y - y0; }
          if (x1 + sx > room.w || x0 + sx < 0) sx = Math.max(0, Math.min(x0 + sx, Math.round(room.w - (x1 - x0)))) - x0;
          if (y1 + sy > room.h || y0 + sy < 0) sy = Math.max(0, Math.min(y0 + sy, Math.round(room.h - (y1 - y0)))) - y0;
        }
      }
      for (const src of widgets) {
        const w = U.clone(src);
        if ((sx || sy) && (w.align === undefined || w.align === 'top_left')) { w.x = U.num(w.x, 0) + sx; w.y = U.num(w.y, 0) + sy; }
        if (parent.flex) { delete w.x; delete w.y; }               // (the layout places it, as when it is dropped in)
        // not exactly on top of a widget that is already there (pasting where it was copied)
        while (!parent.flex && parent.children.some(c => U.num(c.x, 0) === U.num(w.x, 0) && U.num(c.y, 0) === U.num(w.y, 0) && (c.align || '') === (w.align || ''))) {
          w.x = U.num(w.x, 0) + 10; w.y = U.num(w.y, 0) + 10;
        }
        parent.children.push(w);
      }
      this.st.sel = cp.concat(first);
      this.st.more = widgets.slice(1).map((w, k) => cp.concat(first + 1 + k));
    });
  },

  // ---- screens: a copy, another size ----------------------------------------
  // A copy of a screen, placed after it and shown. -> its index, or -1
  duplicateScreen(idx, name) {
    const st = this.st, src = st.screens[idx];
    if (!src) return -1;
    const safe = s => String(s || '').trim().replace(/[^A-Za-z0-9_\-]/g, '_');
    const base = safe(name) || safe(src.data.name + '_copy') || 'screen';
    let n = base;
    for (let i = 2; this.screenNameTaken(n) || this.freeScreenFile(n) !== 'screens/' + n + '.json'; i++) n = base + i;
    this.mutate(() => {
      const data = U.clone(src.data);
      data.name = n;
      st.screens.splice(idx + 1, 0, { file: this.freeScreenFile(n), data });
      st.cur = idx + 1;
      st.sel = [];
    });
    return idx + 1;
  },
  // The resize handles the canvas gives a selected widget (null: none - it is locked). The left and the top ones move
  // the widget too, so only where x / y is its top left corner (no align, or top_left). In a flex panel the layout
  // places it (x / y and align are not read): the right and the bottom ones, which write w / h only - less the side
  // whose size flex_grow sets (dragging it did nothing). A keyboard is not in the flow of a flex panel (#962).
  resizeDirs(w, parent) {
    if (!w || this.flag(w, 'locked')) return null;
    if (parent && parent.flex && w.type !== 'keyboard') {
      if (!U.num(w.flex_grow, 0)) return ['se', 'e', 's'];
      return [/^column/.test(String(parent.flex).toLowerCase()) ? 'e' : 's'];
    }
    return w.align === undefined || w.align === 'top_left' ? ['se', 'e', 's', 'ne', 'n', 'nw', 'w', 'sw'] : ['se', 'e', 's'];
  },
  // ---- the points of a line or a polygon shape, edited on the canvas (#622) ----
  // Which widgets: a line, a shape of kind polygon. The fewest points each keeps (a line 2, a polygon 3).
  hasPoints(w) { return !!w && (w.type === 'line' || (w.type === 'shape' && w.shape === 'polygon')); },
  pointsMin(w) { return w && w.type === 'line' ? 2 : 3; },
  // the indexes in w.points of the points the canvas draws (an entry that is not [x, y, ...] is not drawn)
  pointIndexes(w) { return Array.isArray(w.points) ? w.points.map((p, i) => (Array.isArray(p) && p.length >= 2 ? i : -1)).filter(i => i >= 0) : []; },
  // (a coordinate as a number: as the runtime reads it, atof; the canvas has the full reading, shapeAtof)
  pointNum(v) { const n = typeof v === 'number' ? v : typeof v === 'boolean' ? +v : parseFloat(v); return isFinite(n) ? n : 0; },
  // After the points changed: the box takes them all in. A point left of / above the box moves the widget by as much and
  // every point the other way (the points stay where they are on the screen); a point past a set w / h makes it larger.
  // (The box is not made smaller: a w / h somebody set, larger than the points, stays.)
  fitPoints(w) {
    const idx = this.pointIndexes(w);
    if (!idx.length) return;
    const pts = idx.map(i => w.points[i]), xs = pts.map(p => this.pointNum(p[0])), ys = pts.map(p => this.pointNum(p[1]));
    const minX = Math.min(...xs), minY = Math.min(...ys);
    const sx = minX < 0 && (w.x === undefined || typeof w.x === 'number') ? Math.floor(minX) : 0;
    const sy = minY < 0 && (w.y === undefined || typeof w.y === 'number') ? Math.floor(minY) : 0;
    if (sx || sy) {
      for (const p of pts) { if (sx) p[0] = this.pointNum(p[0]) - sx; if (sy) p[1] = this.pointNum(p[1]) - sy; }
      if (sx) w.x = (w.x || 0) + sx;
      if (sy) w.y = (w.y || 0) + sy;
    }
    const maxX = Math.max(...pts.map(p => this.pointNum(p[0]))), maxY = Math.max(...pts.map(p => this.pointNum(p[1])));
    if (typeof w.w === 'number' && maxX > w.w) w.w = Math.ceil(maxX);
    if (typeof w.h === 'number' && maxY > w.h) w.h = Math.ceil(maxY);
  },
  // a point put in after the n-th drawn point (one step to undo) -> false when the widget has no points
  addPoint(path, n, pt) {
    const w = this.get(path);
    if (!this.hasPoints(w)) return false;
    const idx = this.pointIndexes(w);
    const at = n < idx.length ? idx[n] + 1 : w.points.length;
    this.mutate(() => { w.points.splice(at, 0, [Math.round(pt[0]), Math.round(pt[1])]); this.fitPoints(w); });
    return true;
  },
  // the n-th drawn point taken out (one step to undo) -> false when it would leave fewer than the widget needs
  removePoint(path, n) {
    const w = this.get(path);
    if (!this.hasPoints(w)) return false;
    const idx = this.pointIndexes(w);
    if (n < 0 || n >= idx.length || idx.length <= this.pointsMin(w)) return false;
    this.mutate(() => { w.points.splice(idx[n], 1); });
    return true;
  },
  // Positions, sizes, fonts and spacings of one widget tree for a display sx times as wide and sy
  // times as high. Percentages and "content" stay; a font becomes the nearest size there is.
  scaleWidget(w, sx, sy) {
    const s = Math.min(sx, sy), fonts = this.fontSizes();
    const px = (v, f) => (typeof v === 'number' && isFinite(v) ? Math.round(v * f) : v);
    const visit = o => {
      if (!o || typeof o !== 'object') return;
      o.x = px(o.x, sx); o.y = px(o.y, sy); o.w = px(o.w, sx); o.h = px(o.h, sy);
      for (const k of ['x', 'y', 'w', 'h']) if (o[k] === undefined) delete o[k];
      if (Array.isArray(o.points)) o.points = o.points.map(p => (Array.isArray(p) && p.length >= 2 ? [px(p[0], sx), px(p[1], sy)].concat(p.slice(2)) : p));
      for (const k of Object.keys(o)) {
        if (!/^style/.test(k) || !o[k] || typeof o[k] !== 'object' || Array.isArray(o[k])) continue;
        const st = o[k];
        if (typeof st.font === 'number') { const want = st.font * s; st.font = fonts.reduce((a, b) => (Math.abs(b - want) < Math.abs(a - want) ? b : a), fonts[0]); }
        for (const sk of Object.keys(st)) {
          if (typeof st[sk] !== 'number') continue;
          if (/^pad(_|$)|^margin(_|$)|^radius$/.test(sk)) st[sk] = Math.max(st[sk] > 0 ? 1 : 0, Math.round(st[sk] * (/_left$|_right$|_column$/.test(sk) ? sx : /_top$|_bottom$|_row$/.test(sk) ? sy : s)));
        }
      }
      if (Array.isArray(o.children)) o.children.forEach(visit);
    };
    visit(w);
    return w;
  },
  // The whole project for another display: every screen is scaled, the display gets the new size.
  resizeProject(width, height) {
    const st = this.st, d = this.display();
    width = Math.round(Number(width)); height = Math.round(Number(height));
    if (!st.project || !(width >= 64 && width <= 8192 && height >= 64 && height <= 8192)) return false;
    if (width === d.w && height === d.h) return false;
    this.mutate(() => {
      const sx = width / d.w, sy = height / d.h;
      for (const s of st.screens) this.scaleWidget(s.data, sx, sy);
      st.project.display = Object.assign({}, st.project.display, { width, height });
      // the text size of the theme too (what a widget without its own font is written in)
      const th = st.project.theme, fonts = this.fontSizes();
      if (th && typeof th.font === 'number') { const want = th.font * Math.min(sx, sy); th.font = fonts.reduce((a, b) => (Math.abs(b - want) < Math.abs(a - want) ? b : a), fonts[0]); }
    });
    return true;
  },

  // ---- moving widgets in the tree ----------------------------------------------
  // A group (made by "Group into a panel") that has nothing left to group: emptied, it goes (it stayed, an invisible
  // panel that took the clicks meant for what is under it); with one widget left, the widget takes its place where it
  // is seen. Only the containers the operation took widgets out of (`from`, objects), and their groups up the tree;
  // only a group as "Group into a panel" made it - one given a name, a look, a bind, an event or a layout of its own
  // is the user's panel and stays, as does one whose widget is placed by % or align. Run inside the mutate of what
  // took widgets out; the selection follows the widgets it named.
  tidyGroups(from) {
    const scr = this.screen(); if (!scr || !from || !from.length) return;
    const made = new Set(['type', 'x', 'y', 'w', 'h', 'scrollable', 'style', 'children', 'designer']);
    const plain = c => c && c !== scr && c.type === 'panel' && this.flag(c, 'group') && Array.isArray(c.children)
      && Object.keys(c).every(k => made.has(k)) && Object.keys(c.designer).every(k => k === 'group')
      && (st => Object.keys(st).length === 4 && ['bg_opa', 'border_width', 'pad', 'radius'].every(k => st[k] === 0))(c.style || {})
      && typeof c.x === 'number' && typeof c.y === 'number';
    const byPx = k => (k.align === undefined || k.align === 'top_left') && ['x', 'y', 'w', 'h'].every(q => k[q] === undefined || typeof k[q] === 'number');
    const sels = this.selection(), objs = sels.length ? sels.map(p => this.get(p)) : this.st.sel && this.st.sel.length ? [this.get(this.st.sel)] : [];
    const instead = new Map(), todo = from.slice();
    while (todo.length) {
      const c = todo.shift();
      if (!plain(c)) continue;
      const cp = this.pathOf(c); if (!cp) continue;
      const par = cp.length > 1 ? this.get(cp.slice(0, -1)) : scr, i = cp[cp.length - 1];
      if (!par || par.flex) continue;
      if (!c.children.length) { par.children.splice(i, 1); instead.set(c, par); todo.push(par); continue; }
      const k = c.children[0];
      if (c.children.length === 1 && byPx(k)) {
        k.x = U.num(k.x, 0) + c.x; k.y = U.num(k.y, 0) + c.y;
        par.children.splice(i, 1, k); instead.set(c, k);
      }
    }
    if (!instead.size) return;
    const now = o => { while (instead.has(o)) o = instead.get(o); return o === scr ? [] : this.pathOf(o); };
    const ps = objs.map(now).filter(p => p);
    const firstParent = ps.length ? U.pathStr(ps[0].slice(0, -1)) : '';
    this.st.sel = ps[0] || [];
    this.st.more = ps.slice(1).filter(p => p.length && U.pathStr(p.slice(0, -1)) === firstParent && !U.samePath(p, ps[0]));
  },
  pathOf(obj) {
    let found = null;
    const walk = (w, path) => { if (found) return; if (w === obj) { found = path; return; } (w.children || []).forEach((c, i) => walk(c, path.concat(i))); };
    if (this.screen()) walk(this.screen(), []);
    return found;
  },
  // Move widgets (of one parent) so that they become children of the widget at destPath, at
  // index (undefined = at the end). False when that is not possible (into itself, not a container).
  // places: for each of paths, { x, y } where it is drawn in the destination (a move between containers keeps it there;
  // one placed by align, or into a flex panel, is not given x / y)
  moveWidgets(paths, destPath, index, places) {
    if (!paths || !paths.length) return false;
    const src = this.get(paths[0].slice(0, -1)), dest = this.get(destPath);
    if (!src || !dest || !(this.isContainer(dest) || !destPath.length)) return false;
    const idx = paths.map(p => p[p.length - 1]).sort((x, y) => x - y), moved = idx.map(i => src.children[i]);
    if (moved.some(w => !w)) return false;
    const inside = (w, target) => w === target || (w.children || []).some(c => inside(c, target));
    if (moved.some(w => inside(w, dest))) return false;
    this.mutate(() => {
      dest.children = dest.children || [];
      let at = index === undefined ? dest.children.length : Math.max(0, Math.min(index, dest.children.length));
      if (src === dest) at -= idx.filter(i => i < at).length;
      for (const i of idx.slice().reverse()) src.children.splice(i, 1);
      if (places && src !== dest && !dest.flex) paths.forEach((p, k) => {
        const w = src === dest ? null : moved[idx.indexOf(p[p.length - 1])], q = places[k];
        if (w && q && (w.align === undefined || w.align === 'top_left')) { w.x = Math.round(q.x); w.y = Math.round(q.y); }
      });
      dest.children.splice(at, 0, ...moved);
      const dp = this.pathOf(dest);
      this.st.sel = dp.concat(at); this.st.more = moved.slice(1).map((w, k) => dp.concat(at + 1 + k));
      if (src !== dest) this.tidyGroups([src]);
    });
    return true;
  },
  // 'front': drawn on top of its siblings (last), 'back': below them (first)
  orderSelection(where) {
    const sels = this.selection();
    if (!sels.length) return;
    const cp = sels[0].slice(0, -1);
    this.moveWidgets(sels, cp, where === 'front' ? undefined : 0);
  },

  // ---- undo / redo -------------------------------------------------------
  snapshot() { const st = this.st; return JSON.stringify({ p: st.project, s: st.screens, c: st.cur, sel: st.sel, more: st.more || [] }); },
  restore(snap) {
    const o = JSON.parse(snap), st = this.st;
    st.project = o.p; st.screens = o.s; st.cur = Math.min(o.c, st.screens.length - 1); st.sel = o.sel; st.more = o.more || [];
  },
  pushUndo() { const st = this.st; st.undo.push(this.snapshot()); if (st.undo.length > 100) st.undo.shift(); st.redo = []; },
  mutate(fn) {
    this.pushUndo();
    const st = this.st, sel = st.sel, more = st.more;
    const r = fn();
    // an operation that selects something else ends a selection of several widgets
    if (st.more === more && !U.samePath(st.sel, sel)) st.more = [];
    st.dirty = true; App.refresh(); return r;
  },
  // (after Undo / Redo the project is "not saved" unless it is again what the files hold: after Save, Undo, Redo the
  // mark stayed, and closing asked about changes there were none of - review 5, D19)
  undo() { const st = this.st; if (!st.undo.length) return; st.redo.push(this.snapshot()); this.restore(st.undo.pop()); st.dirty = !this.isClean(); App.refresh(); },
  redo() { const st = this.st; if (!st.redo.length) return; st.undo.push(this.snapshot()); this.restore(st.redo.pop()); st.dirty = !this.isClean(); App.refresh(); },
  // The project is what its files hold (it was loaded or saved just now): remembered by its mark. -> the mark
  // (the mark of what a Save would write: without the empty sections the pages make when they are shown)
  savedMark() {
    const st = this.st, p = Object.assign({}, st.project);
    for (const k of st.absent || []) { const v = p[k]; if (v && typeof v === 'object' && !Object.keys(v).length) delete p[k]; }
    return this.baseMark(p, st.screens, st.other);
  },
  markClean() { const st = this.st; st.dirty = false; st.clean = this.savedMark(); return this.baseMark(); },
  isClean() { const st = this.st; return !!st.clean && !!st.path && this.savedMark() === st.clean; },

  // ---- widgets -----------------------------------------------------------
  newWidget(type) {
    const preset = SCHEMA.presets && SCHEMA.presets[type];
    if (preset) {                                    // a ready-made widget of the palette
      const w = Object.assign(this.newWidget(preset.base), U.clone(preset.props));
      if (preset.words) w.text = preset.words[this.presetLanguage()] || preset.words.en;
      // (no other screen: left empty, and "goto without a screen" says so - it went to the screen it is on)
      if (w.on_click && w.on_click.action === 'goto' && !w.on_click.screen) {
        const cur = (this.screen() || {}).name;
        w.on_click.screen = this.screenNames().find(n => n !== cur) || '';
      }
      return w;
    }
    const t = SCHEMA.types[type] || {};
    return Object.assign({ type }, U.clone(t.def) || {});
  },

  // The language of the texts a ready-made widget brings: the project's start language when it has languages, else the
  // designer's. Not English only when the project has a font: the built-in one has Latin letters only (no 次, no ü).
  // (a code with a region, "ja-JP", is taken by its language: "ja")
  uiLang() { return typeof I18N !== 'undefined' ? I18N.lang : 'en'; },
  presetLanguage() {
    const p = this.st.project || {}, langs = this.languages();
    const lang = langs.length ? (langs.includes(p.language) ? p.language : langs[0]) : this.uiLang();
    return p.font && p.font.file ? String(lang || 'en').split(/[-_]/)[0].toLowerCase() : 'en';
  },

  // container that receives new widgets for the current selection
  containerPathFor(path) {
    if (!path) return [];
    if (!path.length) return [];
    const w = this.get(path);
    return this.isContainer(w) ? path : path.slice(0, -1);
  },

  // pos: { x, y } inside the container (a widget dropped there); else a free spot is chosen
  addWidget(type, atPath, pos) {
    return this.mutate(() => {
      const cp = this.containerPathFor(atPath);
      const parent = this.get(cp);
      parent.children = parent.children || [];
      const w = this.newWidget(type);
      // (a widget its defaults align - the keyboard at the bottom - keeps that; one "100%" wide starts at the left edge: it
      // was put at x 340 and stood out of the screen by as much)
      if (pos && !parent.flex && w.align === undefined) {
        w.x = typeof w.w === 'string' && /%$/.test(w.w) ? 0 : Math.max(0, Math.round(pos.x));
        w.y = Math.max(0, Math.round(pos.y));
      }
      else if (!parent.flex && w.align === undefined && w.x === undefined) {
        const n = parent.children.length;
        w.x = 10 + (n % 6) * 12; w.y = 10 + (n % 6) * 12;
      }
      parent.children.push(w);
      this.st.sel = cp.concat(parent.children.length - 1);
      return w;
    });
  },

  // Where a "comm_badge" from the palette goes (not one dropped at a point): into the header row of the screen - a panel
  // along the top, about as wide as the display, at most 80 px high - when there is one, else onto the screen itself.
  // It was put where the least was covered, mid-screen over a text display, not in the top band. A row with less than
  // 24 px inside (contentH: path -> the height of its content box, as drawn) is no place: the badge stood out of it. A
  // header of the template is not this screen's: the badge goes onto the screen then, beside the template's widgets.
  // -> its path
  commBadgeHome(contentH) {
    const scr = this.screen();
    if (!scr || scr.flex) return [];
    const { w: W } = this.display();
    const i = (scr.children || []).findIndex(c => c && typeof c === 'object' && c.type === 'panel' && !c.hidden && !this.flag(c, 'group')
      && ['top_left', 'top_mid', 'top_right'].includes(c.align === undefined ? 'top_left' : c.align) && !c.x && !c.y
      && (c.w === '100%' || (typeof c.w === 'number' && c.w >= W * 0.9)) && typeof c.h === 'number' && c.h >= 24 && c.h <= 80);
    return i < 0 || (contentH && !(contentH([i]) >= 24)) ? [] : [i];
  },
  // A "comm_badge" put into home (a path; its content box W x H, the drawn widgets in it as { l, t, r, b }): at the top
  // right - aligned there, so that it stays there - beside what is drawn (4 px apart), as high and then as far right as
  // it can be; in a header row as high as the row (at most its 44 px), on the screen in the top band, 8 px in. Nothing
  // free: where it covers the least. -> the widget
  addCommBadge(home, W, H, obstacles) {
    return this.mutate(() => {
      const box = this.get(home);
      box.children = box.children || [];
      const w = this.newWidget('comm_badge'), ww = U.num(w.w, 56), hh = Math.min(U.num(w.h, 44), Math.max(16, Math.round(H)));
      w.h = hh;
      if (!box.flex) {
        const m = home.length ? 0 : 8, top = home.length ? Math.max(0, Math.floor((H - hh) / 2)) : m, obs = obstacles || [];
        const area = (x, y, g) => obs.reduce((a, o) => a + Math.max(0, Math.min(x + ww, o.r + g) - Math.max(x, o.l - g)) * Math.max(0, Math.min(y + hh, o.b + g) - Math.max(y, o.t - g)), 0);
        let best = null;
        for (let y = top; y <= Math.max(top, Math.min(H - hh, top + hh)) && !(best && best.f === 0); y += 4)
          for (let x = Math.max(0, Math.floor(W - ww - m)); x >= 0; x--) {
            const f = area(x, y, 4) > 0 ? 1 : 0, cover = area(x, y, 0);
            if (!best || f < best.f || (f === best.f && cover < best.cover)) best = { x, y, f, cover };
            if (f === 0) break;
          }
        const x = best ? best.x : 0, y = best ? best.y : top;
        w.align = 'top_right';
        const dx = Math.round(x + ww - W);
        if (dx) w.x = dx;
        if (y) w.y = y;
      }
      box.children.push(w);
      this.st.sel = home.concat(box.children.length - 1);
      return w;
    });
  },

  deleteWidget(path) {
    if (!path || !path.length) return;
    this.mutate(() => {
      const parent = this.parent(path);
      parent.children.splice(path[path.length - 1], 1);
      this.st.sel = path.slice(0, -1);
      this.tidyGroups([parent]);
    });
  },

  duplicateWidget(path) {
    if (!path || !path.length) return;
    this.mutate(() => {
      const parent = this.parent(path), idx = path[path.length - 1];
      const copy = U.clone(parent.children[idx]);
      if (typeof copy.x === 'number') copy.x += 10;
      if (typeof copy.y === 'number') copy.y += 10;
      parent.children.splice(idx + 1, 0, copy);
      this.st.sel = path.slice(0, -1).concat(idx + 1);
    });
  },

  moveWidget(path, delta) {
    if (!path || !path.length) return;
    const parent = this.parent(path), idx = path[path.length - 1], to = idx + delta;
    if (to < 0 || to >= parent.children.length) return;
    this.mutate(() => {
      const [w] = parent.children.splice(idx, 1);
      parent.children.splice(to, 0, w);
      this.st.sel = path.slice(0, -1).concat(to);
    });
  },

  // The path of a widget object on the current screen (null if it is not there).
  pathOf(w) {
    const find = (o, p) => {
      if (o === w) return p;
      for (let i = 0; o && Array.isArray(o.children) && i < o.children.length; i++) { const r = find(o.children[i], p.concat(i)); if (r) return r; }
      return null;
    };
    return find(this.screen(), []);
  },
  // A widget dropped into another container (a panel, or the screen: target []) at x / y in that
  // container's own coordinates, so that it stays where it is seen. Part of a drag: the drag has
  // pushed the undo step already. In a flex container the order decides: x / y go.
  moveWidgetInto(path, target, x, y) {
    const w = this.get(path), parent = this.parent(path), into = this.get(target);
    if (!w || !parent || !into || (target.length && !this.isContainer(into))) return false;
    if (target.length >= path.length && U.samePath(target.slice(0, path.length), path)) return false;   // (not into itself)
    parent.children.splice(path[path.length - 1], 1);
    into.children = into.children || [];
    into.children.push(w);
    if (into.flex) { delete w.x; delete w.y; }
    else { w.x = Math.round(x); w.y = Math.round(y); if (!w.x) delete w.x; if (!w.y) delete w.y; }
    this.st.sel = this.pathOf(w) || [];
    this.st.more = [];
    this.tidyGroups([parent]);
    this.st.dirty = true;
    return true;
  },

  // move the widget into the previous sibling (if it is a container) or out to the grandparent
  // pos: { x, y } in the new parent, where it is drawn now (the canvas gives it): the widget stays where it is
  // Another type for a widget (a label -> a text display, a button -> a switch): its place, size, name, styles,
  // events, access, animation and the binds the new type acts on stay; what the new type has of the old one's own keys
  // (text, min, max ...) too; the rest goes (returned, to be said). null: not possible (children into a type that holds
  // none). It had to be deleted and made again, place, size, binds and events by hand.
  changeType(path, type) {
    const w = this.get(path), sch = SCHEMA.types[type];
    if (!w || !path.length || !sch || w.type === type) return null;
    const box = !!sch.container;
    if (!box && Array.isArray(w.children) && w.children.length) return null;
    const keep = new Set(['x', 'y', 'w', 'h', 'align', 'pivot_x', 'pivot_y', 'name', 'animate', 'usability', 'designer', 'level', 'level_deny',
      'hidden', 'disabled', 'clickable', 'scrollbar', 'flex_grow']);
    if (box) for (const k of ['children', 'flex', 'flex_main', 'flex_cross', 'flex_track', 'scrollable', 'overflow']) keep.add(k);
    for (const f of sch.props || []) keep.add(f.k);
    const kinds = SCHEMA.bindKindsFor(type), nat = SCHEMA.naturalBind[type];
    const dropped = [];
    // (a line made another widget: where its points were, of their size - it went to its x / y, the top left of a box
    // the points were far inside)
    // (placed by px only - by align or %, or in a flex panel, as before. A side of a straight line, 1 px: the size of
    // the new type there, not 1 px)
    const par = path.length > 1 ? this.get(path.slice(0, -1)) : null;
    const pb = w.type === 'line' && type !== 'line' && (w.align === undefined || w.align === 'top_left') && !(par && par.flex)
      && ['x', 'y'].every(k => w[k] === undefined || typeof w[k] === 'number') ? this.pointsBox(w) : null;
    this.mutate(() => {
      if (pb) {
        w.x = U.num(w.x, 0) + pb.x; w.y = U.num(w.y, 0) + pb.y;
        for (const k of ['w', 'h']) { if (pb[k] >= 10) w[k] = pb[k]; else delete w[k]; }
      }
      for (const k of Object.keys(w)) {
        if (k === 'type' || keep.has(k) || /^style/.test(k) || /^on_/.test(k)) continue;
        if (k === 'bind') {
          const b = w.bind;
          if (typeof b === 'string') { if (!nat) { dropped.push('bind'); delete w.bind; } continue; }
          if (b && typeof b === 'object') {
            for (const kk of Object.keys(b)) if (!kinds.includes(kk)) { dropped.push('bind.' + kk); delete b[kk]; }
            if (!Object.keys(b).length) delete w.bind;
          }
          continue;
        }
        dropped.push(k); delete w[k];
      }
      w.type = type;
      // (no longer a panel: no longer a group - an emptied group made a label kept the mark)
      if (!box && w.designer && w.designer.group) { delete w.designer.group; if (!Object.keys(w.designer).length) delete w.designer; }
      for (const [k, v] of Object.entries(sch.def || {})) if (w[k] === undefined && k !== 'w' && k !== 'h') w[k] = U.clone(v);
    });
    return dropped;
  },
  // Group: the selected widgets (of one parent) go into a new panel of their size, where they were, with no background,
  // border or padding of its own, so that nothing moves. rects: { x, y, w, h } of each, as drawn in the parent (by the
  // order of M.selection()). A widget placed by "align" keeps its place (top left now); a size in % or "content" keeps
  // the size it was drawn at. Ungroup: the widgets of the panel go to its parent, at the places given (rects in the
  // parent of the panel), in its place of the order; the panel goes.
  groupSelection(rects) {
    const sels = this.selection();
    if (!sels.length || !rects || rects.length !== sels.length) return false;
    const cp = sels[0].slice(0, -1), parent = this.get(cp);
    if (!parent || parent.flex) return false;
    const order = sels.map((p, k) => ({ i: p[p.length - 1], r: rects[k] })).sort((a, b) => a.i - b.i);
    const x0 = Math.min(...order.map(o => o.r.x)), y0 = Math.min(...order.map(o => o.r.y));
    const x1 = Math.max(...order.map(o => o.r.x + o.r.w)), y1 = Math.max(...order.map(o => o.r.y + o.r.h));
    this.mutate(() => {
      const kids = order.map(o => {
        const w = parent.children[o.i];
        delete w.align;
        w.x = Math.round(o.r.x - (o.r.ox || 0) - x0); w.y = Math.round(o.r.y - (o.r.oy || 0) - y0);   // (ox: a line's points start there)
        if (typeof w.w !== 'number' && w.w !== undefined) w.w = Math.round(o.r.w);
        if (typeof w.h !== 'number' && w.h !== undefined) w.h = Math.round(o.r.h);
        return w;
      });
      const at = order[0].i;
      for (const o of order.slice().reverse()) parent.children.splice(o.i, 1);
      parent.children.splice(at, 0, { type: 'panel', x: Math.round(x0), y: Math.round(y0), w: Math.round(x1 - x0), h: Math.round(y1 - y0), scrollable: false,
        style: { bg_opa: 0, border_width: 0, pad: 0, radius: 0 }, children: kids, designer: { group: true } });   // (group: a click on what is in it takes it whole - Canvas.groupOf)
      this.st.sel = cp.concat(at); this.st.more = [];
    });
    return true;
  },
  ungroup(path, rects) {
    const p = this.get(path);
    if (!p || !path.length || p.type !== 'panel' || !Array.isArray(p.children) || !p.children.length || !rects || rects.length !== p.children.length) return false;
    const gp = this.get(path.slice(0, -1));
    if (!gp || gp.flex) return false;
    const idx = path[path.length - 1];
    this.mutate(() => {
      const kids = p.children.map((w, k) => {
        delete w.align;
        w.x = Math.round(rects[k].x - (rects[k].ox || 0)); w.y = Math.round(rects[k].y - (rects[k].oy || 0));
        if (typeof w.w !== 'number' && w.w !== undefined) w.w = Math.round(rects[k].w);
        if (typeof w.h !== 'number' && w.h !== undefined) w.h = Math.round(rects[k].h);
        return w;
      });
      gp.children.splice(idx, 1, ...kids);
      this.st.sel = path.slice(0, -1).concat(idx); this.st.more = kids.slice(1).map((w, k) => path.slice(0, -1).concat(idx + 1 + k));
    });
    return true;
  },
  reparentWidget(path, dir, pos) {
    if (!path || !path.length) return;
    const place = (w, into) => {
      if (into && into.flex) { delete w.x; delete w.y; return; }
      if (pos && (w.align === undefined || w.align === 'top_left')) { w.x = Math.round(pos.x); w.y = Math.round(pos.y); }
    };
    const parent = this.parent(path), idx = path[path.length - 1];
    if (dir === 'in') {
      const target = parent.children[idx - 1];
      if (!this.isContainer(target)) return;
      this.mutate(() => {
        const [w] = parent.children.splice(idx, 1);
        target.children = target.children || [];
        place(w, target);
        target.children.push(w);
        this.st.sel = path.slice(0, -1).concat(idx - 1, target.children.length - 1);
        this.tidyGroups([parent]);
      });
    } else {
      if (path.length < 2) return;
      const gp = this.get(path.slice(0, -2)), pidx = path[path.length - 2];
      this.mutate(() => {
        const [w] = parent.children.splice(idx, 1);
        place(w, gp);
        gp.children.splice(pidx + 1, 0, w);
        this.st.sel = path.slice(0, -2).concat(pidx + 1);
        this.tidyGroups([parent]);
      });
    }
  },

  // ---- screens -----------------------------------------------------------
  // (template: the name of a screen the new one is built on)
  // A file for a new screen: screens/<name>.json unless another screen has that file - also in other case
  // letters (Windows does not tell MAIN.json from main.json: the empty new screen was saved over "main")
  freeScreenFile(name) {
    const taken = new Set(this.st.screens.map(s => String(s.file).toLowerCase()));
    let f = 'screens/' + name + '.json';
    for (let i = 2; taken.has(f.toLowerCase()); i++) f = 'screens/' + name + '_' + i + '.json';
    return f;
  },
  // a screen name another screen has, also in other case letters ("Main" next to "main")
  screenNameTaken(name, except) { const n = String(name).toLowerCase(); return this.st.screens.some((s, i) => i !== except && String(s.data.name).toLowerCase() === n); },
  // what keeps `name` from being a screen's name: '' (none), 'empty', 'chars' (it is the file name: letters A-Z,
  // digits, _ and - only) or 'taken' (`except`: the screen being renamed)
  screenNameProblem(name, except) {
    const n = String(name == null ? '' : name).trim();
    return !n ? 'empty' : !/^[A-Za-z0-9_\-]+$/.test(n) ? 'chars' : this.screenNameTaken(n, except) ? 'taken' : '';
  },
  // a name no screen has: screenN, from the number after the count of screens
  freeScreenName() {
    let i = this.st.screens.length + 1;
    while (this.screenNameTaken('screen' + i)) i++;
    return 'screen' + i;
  },
  addScreen(name, template) {
    name = String(name || '').trim().replace(/[^A-Za-z0-9_\-]/g, '_');
    if (!name || this.screenNameTaken(name)) return false;
    this.mutate(() => {
      const data = this.blankScreen(name);
      if (template && this.screenNames().includes(template)) {
        // (what the template says about the screen itself counts unless the screen says it too: say nothing)
        delete data.style; delete data.scrollable;
        data.template = template;
      }
      this.st.screens.push({ file: this.freeScreenFile(name), data });
      this.st.cur = this.st.screens.length - 1;
      this.st.sel = [];
    });
    return true;
  },
  removeScreen(idx) {
    if (this.st.screens.length <= 1) return;
    this.mutate(() => {
      this.st.screens.splice(idx, 1);
      this.st.cur = Math.max(0, Math.min(this.st.cur, this.st.screens.length - 1));
      this.st.sel = [];
    });
  },
  // -> false when the name cannot be taken (empty, or another screen has it): nothing changes
  renameScreen(idx, name) {
    name = String(name || '').trim().replace(/[^A-Za-z0-9_\-]/g, '_');     // (as a new screen's name)
    const s0 = this.st.screens[idx];
    if (!name || !s0) return false;
    if (s0.data.name === name) return true;
    if (this.screenNameTaken(name, idx)) return false;
    this.mutate(() => {
      const s = this.st.screens[idx], old = s.data.name;
      s.data.name = name;
      if (this.st.project.start_screen === old) this.st.project.start_screen = name;
      // keep the actions that name a screen (goto, popup, close), those of the schedules too, and
      // screen_show / screen_hide scripts pointing at the renamed screen
      const fix = a => { if (a && typeof a === 'object' && ['goto', 'popup', 'close'].includes(a.action) && a.screen === old) a.screen = name; };
      this.eachAction(fix);
      for (const sc of Array.isArray(this.st.project.schedules) ? this.st.project.schedules : []) if (sc) for (const a of Array.isArray(sc.do) ? sc.do : [sc.do]) fix(a);
      for (const o of this.st.screens) if (o.data.template === old) o.data.template = name;
      for (const sc of this.st.project.scripts || []) if (sc && sc.screen === old) sc.screen = name;
      for (const e of Array.isArray(this.st.project.equipment) ? this.st.project.equipment : [])
        if (e && Array.isArray(e.screens)) e.screens = e.screens.map(x => x === old ? name : x);
    });
    return true;
  },
  // every action object of every widget event on every screen
  // How many places name the screen (to say so before it is deleted): buttons and other actions that open or close it
  // (on other screens, and the schedules), screens built on it as a template, the scripts run when it shows / hides
  screenRefs(name) {
    let n = 0;
    const count = a => { if (a && typeof a === 'object' && ['goto', 'popup', 'close'].includes(a.action) && a.screen === name) n++; };
    const walk = w => {
      for (const ev of SCHEMA.events) { const acts = w[ev]; if (acts) for (const a of Array.isArray(acts) ? acts : [acts]) count(a); }
      (w.children || []).forEach(walk);
    };
    for (const sc of this.st.screens) if (sc.data.name !== name) walk(sc.data);
    for (const sc of Array.isArray(this.st.project.schedules) ? this.st.project.schedules : []) if (sc) for (const a of Array.isArray(sc.do) ? sc.do : [sc.do]) count(a);
    for (const o of this.st.screens) if (o.data.template === name) n++;
    for (const sc of this.st.project.scripts || []) if (sc && sc.screen === name) n++;
    return n;
  },
  eachAction(fn) {
    const walk = w => {
      for (const ev of SCHEMA.events) {
        const acts = w[ev]; if (!acts) continue;
        for (const a of Array.isArray(acts) ? acts : [acts]) if (a && typeof a === 'object') fn(a);
      }
      (w.children || []).forEach(walk);
    };
    this.st.screens.forEach(sc => walk(sc.data));
  },
  selectScreen(idx) { this.st.cur = idx; this.st.sel = []; this.st.more = []; App.refresh(); },
};
