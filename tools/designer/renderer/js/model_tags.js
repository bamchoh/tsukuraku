// Project model (part of `M`, loaded after model.js): where tags are used, renaming a tag, find
// and replace, tags and table rows as CSV, new tags and the import from a PLC.
'use strict';

Object.assign(M, {
  // ---- where tags are used ---------------------------------------------------
  // Calls cb(name, set, loc, what, soft) for every place that names a tag. set(newName) changes
  // it there; loc is { screen, path } or { view, index }; what says which property. soft: found
  // in Lua code (tag.name) - renamed with the tag, but not reported when the tag is unknown.
  // loc.item, where loc alone does not say which one: the name of the alarm, the log group, the transfer ..., or the
  // row of a driver's table ("#3 holding:100"), for the "used here" list (App.whereText).
  // cb(name, set, loc, what, soft, written): written = the constant an action writes into the tag ("set", a popup's
  // "set"), undefined for every other use
  eachTagRef(cb) {
    const st = this.st, p = st.project;
    if (!p) return;
    const prop = (o, k, loc, what, written) => { if (o && typeof o[k] === 'string' && o[k] !== '') cb(o[k], v => { o[k] = v; }, loc, what || k, false, written); };
    const list = (arr, loc, what) => { if (Array.isArray(arr)) arr.forEach((v, i) => { if (typeof v === 'string' && v) cb(v, n => { arr[i] = n; }, loc, what, false); }); };
    // a condition: "tag" or { "tag": ..., "gt": { "tag": ... } }
    const cond = (o, k, loc, what, soft) => {
      const c = o && o[k];
      const one = (h, key) => { if (h && typeof h[key] === 'string' && h[key] !== '') cb(h[key], v => { h[key] = v; }, loc, what, soft); };
      if (typeof c === 'string') one(o, k);
      else if (c && typeof c === 'object') { one(c, 'tag'); for (const op of ['eq', 'ne', 'gt', 'lt', 'ge', 'le']) if (c[op] && typeof c[op] === 'object') one(c[op], 'tag'); }
    };
    // loc with the name of its item (none: as it was), loc with the row of a table: "#3 holding:100"
    const named = (loc, name) => (typeof name === 'string' && name !== '' ? Object.assign(loc, { item: name }) : loc);
    const rowLoc = (loc, ri, at) => Object.assign({}, loc, { item: '#' + (ri + 1) + (at !== undefined && at !== '' ? ' ' + at : '') });
    const lua = (o, k, loc) => {
      if (!o) return;
      if (Array.isArray(o[k])) { o[k].forEach((line, i) => lua(o[k], i, loc)); return; }     // code as a list of lines
      if (typeof o[k] !== 'string') return;
      for (const name of new Set([...o[k].matchAll(/\btag\.([A-Za-z_][A-Za-z0-9_]*)/g)].map(m => m[1]))) {
        cb(name, n => { if (/^[A-Za-z_][A-Za-z0-9_]*$/.test(n)) o[k] = o[k].replace(new RegExp('\\btag\\.' + name + '\\b', 'g'), 'tag.' + n); }, loc, 'lua', true);
      }
    };
    st.screens.forEach((s, si) => {
      const visit = (w, path) => {
        const loc = { screen: si, path };
        if (typeof w.bind === 'string') prop(w, 'bind', loc, 'bind');
        else if (w.bind && typeof w.bind === 'object') {
          for (const kind of Object.keys(w.bind)) {
            const spec = w.bind[kind];
            if (typeof spec === 'string') prop(w.bind, kind, loc, kind);
            else if (spec && typeof spec === 'object') {
              prop(spec, 'tag', loc, kind);
              for (const op of ['eq', 'ne', 'gt', 'lt', 'ge', 'le']) if (spec[op] && typeof spec[op] === 'object') prop(spec[op], 'tag', loc, kind);
            }
          }
        }
        for (const k of Object.keys(w)) {
          if (!/^on_/.test(k) || !w[k]) continue;
          for (const act of Array.isArray(w[k]) ? w[k] : [w[k]]) {
            if (!act || typeof act !== 'object') continue;
            if (['set', 'toggle', 'inc', 'dec'].includes(act.action)) prop(act, 'tag', loc, act.action, act.action === 'set' ? act.value : undefined);
            if (act.action === 'script') lua(act, 'code', loc);
            // "set": { "tag": value } of a popup: the keys are tags (a rename keeps the order)
            if (act.action === 'popup' && act.set && typeof act.set === 'object' && !Array.isArray(act.set))
              for (const name of Object.keys(act.set)) if (name) cb(name, n => { act.set = this.renameKey(act.set, name, n); }, loc, 'popup set', false, act.set[name]);
          }
        }
        // "animate": { "when": ... } (an unknown tag there is reported with the other animate problems)
        for (const a of Array.isArray(w.animate) ? w.animate : [w.animate]) if (a && typeof a === 'object') cond(a, 'when', loc, 'animate', true);
        for (const s2 of Array.isArray(w.series) ? w.series : []) prop(s2, 'tag', loc, 'series');
        if (w.type === 'trend' && Array.isArray(w.tags)) w.tags.forEach((x, i) => {
          if (typeof x === 'string') { if (x) cb(x, n => { w.tags[i] = n; }, loc, 'trend', false); }
          else prop(x, 'tag', loc, 'trend');
        });
        // the cells of a table that follow a tag; the tag a log view filters by
        if (w.type === 'table' && Array.isArray(w.rows)) for (const row of w.rows) if (Array.isArray(row)) for (const cell of row) if (cell && typeof cell === 'object' && !Array.isArray(cell)) prop(cell, 'tag', loc, 'table');
        // the PLC's "jog active" of a held button: a tag, or { "tag", "after_ms", "enabled" }
        // (a "${...}" of a template is not checked: not reported as unknown - heldFeedbackProblems says so)
        const hfo = typeof w.held_feedback === 'string' ? w : w.held_feedback && typeof w.held_feedback === 'object' ? w.held_feedback : null, hfk = hfo === w ? 'held_feedback' : 'tag';
        if (hfo && typeof hfo[hfk] === 'string' && hfo[hfk] !== '') cb(hfo[hfk], v => { hfo[hfk] = v; }, loc, 'held_feedback', /\$\{/.test(hfo[hfk]));
        if (w.type === 'log_view') prop(w, 'filter_tag', loc, 'filter');
        if (w.type === 'bar_chart') prop(w, 'tag', loc, 'bar_chart');
        if (w.type === 'xy_chart') { for (const k of ['x_tag', 'y_tag', 'clear_tag']) prop(w, k, loc, 'xy_chart'); for (const s3 of Array.isArray(w.series) ? w.series : []) if (s3 && typeof s3 === 'object') { prop(s3, 'x_tag', loc, 'xy_chart'); prop(s3, 'y_tag', loc, 'xy_chart'); } }
        (w.children || []).forEach((c, i) => visit(c, path.concat(i)));
      };
      visit(s.data, []);
    });
    // a tag made from other tags ("from": ["flow1", "flow2"]): soft - a name that is no tag is said by fromFindings
    (Array.isArray(p.tags) ? p.tags : []).forEach((t, i) => {
      if (t && typeof t === 'object' && Array.isArray(t.from))
        t.from.forEach((x, j) => { if (typeof x === 'string' && x) cb(x, n => { t.from[j] = n; }, { view: 'tags', index: i }, 'tag_from', true); });
    });
    // transfers: from, to, and the tags of the condition
    (Array.isArray(p.transfers) ? p.transfers : []).forEach((t, i) => {
      if (!t || typeof t !== 'object') return;
      const loc = named({ view: 'project', index: i }, t.name);
      prop(t, 'from', loc, 'transfer');
      prop(t, 'to', loc, 'transfer');
      cond(t, 'when', loc, 'transfer', false);
    });
    // what a schedule does: the actions of a screen
    (Array.isArray(p.schedules) ? p.schedules : []).forEach((sc, i) => {
      if (!sc || typeof sc !== 'object') return;
      const loc = named({ view: 'project', index: i }, sc.name);
      for (const act of Array.isArray(sc.do) ? sc.do : [sc.do]) {
        if (!act || typeof act !== 'object') continue;
        if (['set', 'toggle', 'inc', 'dec'].includes(act.action)) prop(act, 'tag', loc, act.action === 'toggle' ? 'toggle' : 'schedule', act.action === 'set' ? act.value : undefined);
        if (act.action === 'script') lua(act, 'code', loc);
      }
    });
    // a reader that types (scanner): its tag and what it does
    if (p.scanner && typeof p.scanner === 'object') {
      const loc = { view: 'project' };
      prop(p.scanner, 'tag', loc, 'scanner');
      for (const act of Array.isArray(p.scanner.on_scan) ? p.scanner.on_scan : [p.scanner.on_scan]) {
        if (!act || typeof act !== 'object') continue;
        if (['set', 'toggle', 'inc', 'dec'].includes(act.action)) prop(act, 'tag', loc, act.action === 'toggle' ? 'toggle' : 'scanner', act.action === 'set' ? act.value : undefined);
        if (act.action === 'script') lua(act, 'code', loc);
      }
    }
    (p.drivers || []).forEach((d, i) => {
      const loc = { view: 'drivers', index: i };
      for (const [k, v] of Object.entries(d || {})) {
        if (!Array.isArray(v)) continue;
        if (k === 'tags' || k === 'publish' || k === 'subscribe') v.forEach((x, ri) => { if (typeof x === 'string' && x) cb(x, n => { v[ri] = n; }, rowLoc(loc, ri), k, false); });
        v.forEach((row, ri) => {
          if (!row || typeof row !== 'object') return;
          const at = [row.area, row.addr !== undefined ? row.addr : row.node !== undefined ? row.node : row.topic !== undefined ? row.topic : row.mode]
            .filter(x => x !== undefined && x !== '').join(':');
          const rl = rowLoc(loc, ri, at);
          prop(row, 'tag', rl, k);
          cond(row, 'when', rl, k, false);                  // (sim driver rows move only "when" ...)
          // a JSON message (mqtt): "fields": { "/pointer": "tag" }
          if (row.fields && typeof row.fields === 'object') for (const f of Object.keys(row.fields)) prop(row.fields, f, rl, k);
        });
      }
      prop(d, 'status_tag', loc);
      prop(d, 'heartbeat_tag', loc, 'heartbeat_tag', true);
    });
    (p.scripts || []).forEach((sc, i) => {
      const loc = { view: 'scripts', index: i };
      if (!sc) return;
      list(sc.tags, loc, 'trigger'); prop(sc, 'tag', loc, 'trigger'); lua(sc, 'code', loc);
    });
    for (const g of (p.data_log && p.data_log.groups) || []) { if (!g) continue; const logs = named({ view: 'logs' }, g.name); list(g.tags, logs, 'data_log'); prop(g, 'trigger_tag', logs); }
    for (const al of (p.alarms && p.alarms.items) || []) { if (!al) continue; const logs = named({ view: 'logs' }, al.name || al.message); prop(al, 'tag', logs, 'alarms'); prop(al, 'value_tag', logs); prop(al, 'suppress_tag', logs); }
    if (p.operation_log) prop(p.operation_log, 'user_tag', { view: 'logs' });
    // the tags of the equipment (names only: #491 stage 3): fault may be a list
    (Array.isArray(p.equipment) ? p.equipment : []).forEach((e, i) => {
      if (!e || typeof e !== 'object' || !e.tags || typeof e.tags !== 'object' || Array.isArray(e.tags)) return;
      const loc = named({ view: 'project', index: i }, e.name || e.id);
      for (const role of Object.keys(e.tags)) {
        if (Array.isArray(e.tags[role])) list(e.tags[role], loc, 'equipment');
        else prop(e.tags, role, loc, 'equipment');
      }
    });
    // the values moved without devices: the tag, its condition, a target that is a tag
    ((p.simulation && Array.isArray(p.simulation.items)) ? p.simulation.items : []).forEach((it, ii) => {
      if (!it || typeof it !== 'object') return;
      const loc = rowLoc({ view: 'drivers' }, ii, it.mode);
      prop(it, 'tag', loc, 'simulation'); cond(it, 'when', loc, 'simulation', false); prop(it, 'target', loc, 'simulation');
    });
    this.recipeBooks().forEach((b, bi) => {
      const loc = named({ view: 'recipes', index: bi }, b.name);
      list(b.items, loc, 'items');
      // (an item may also be { "tag", "label", "unit" })
      for (const it of Array.isArray(b.items) ? b.items : []) if (it && typeof it === 'object') prop(it, 'tag', loc, 'items');
      // the values of the recipes are keyed by tag name: a rename moves them
      for (const r of Array.isArray(b.recipes) ? b.recipes : []) {
        const vals = r && r.values;
        if (!vals || typeof vals !== 'object') continue;
        for (const k of Object.keys(vals)) cb(k, n => { if (n !== k && !(n in vals)) { vals[n] = vals[k]; delete vals[k]; } }, loc, 'recipe', true);
      }
    });
  },
  // Where each tag is connected: tag name -> [{ driver: its index, text: "plc1: holding:100" }], from the rows of the
  // drivers' tables (a map, the items of a simulation, MQTT's publish / subscribe, the tags an OPC UA server gives:
  // all of them when its list is empty: marked all, after the others) and from a driver's status tag (status: the
  // driver's name, for the word in the designer's language). For the Tags tab.
  tagAddresses() {
    const out = new Map(), add = (tag, di, text, more) => {
      if (typeof tag !== 'string' || !tag) return;
      if (!out.has(tag)) out.set(tag, []);
      out.get(tag).push(Object.assign({ driver: di, text }, more));
    };
    ((this.st.project && this.st.project.drivers) || []).forEach((d, di) => {
      if (!d || typeof d !== 'object') return;
      const spec = SCHEMA.drivers[d.type] || {}, name = d.name || d.type;
      const tables = spec.tables || (spec.table ? [spec.table] : []);
      for (const tb of tables) {
        const rows = Array.isArray(d[tb.key]) ? d[tb.key] : [];
        if (!rows.length && tb.emptyMeansAll) { for (const t of this.st.project.tags || []) if (t) add(t.name, di, name, { all: true }); continue; }
        for (const r of rows) {
          if (typeof r === 'string') { add(r, di, name); continue; }
          if (!r || typeof r !== 'object') continue;
          const where = [r.area, r.addr !== undefined ? r.addr : r.node !== undefined ? r.node : r.topic !== undefined ? r.topic : r.mode]
            .filter(v => v !== undefined && v !== '').join(':');
          add(r.tag, di, name + (where ? ': ' + where : ''));
        }
      }
      add(d.status_tag, di, name + ': status', { status: name });
    });
    // a device's own rows first, the "all tags" of an OPC UA server last: the cell is narrow, and it hid them
    for (const [k, v] of out) out.set(k, v.filter(a => !a.all).concat(v.filter(a => a.all)));
    return out;
  },
  // name -> [{ loc, what }]
  tagUses() {
    const m = new Map();
    this.eachTagRef((name, set, loc, what) => { if (!m.has(name)) m.set(name, []); m.get(name).push({ loc, what }); });
    return m;
  },
  // Give a tag another name; everything that names it follows. Returns the number of places changed.
  // A tag name: a letter or _, then letters, digits, _. No dot: a dot is for the runtime's sys.* tags, and a
  // script cannot write tag.a.b (only tag["a.b"]: a rename left the scripts behind).
  // A tag's type changed: its init, min and max follow (an int that became a string kept the number 5).
  setTagType(t, type) {
    this.mutate(() => {
      t.type = type;
      if (t.init !== undefined) {
        const v = t.init;
        if (type === 'string') t.init = typeof v === 'boolean' ? (v ? 'true' : 'false') : String(v);
        else if (type === 'bool') t.init = typeof v === 'string' ? /^(true|1|on)$/i.test(v.trim()) : !!v;
        else { const n = typeof v === 'boolean' ? (v ? 1 : 0) : Number(v); if (Number.isFinite(n)) t.init = type === 'int' ? Math.round(n) : n; else delete t.init; }
      }
      if (type === 'string' || type === 'bool') { delete t.min; delete t.max; }
    });
  },
  validTagName(n) { return /^[A-Za-z_][A-Za-z0-9_]*$/.test(String(n || '')); },
  // -> places changed, or -1 when the name is not a tag name (nothing changes)
  // A value typed for a tag, as the tag takes it: a bool tag true / false (from true, on, 1 / false, off, 0), a number
  // tag a number. What does not read as one stays the text it is (the problems list says so), as does it for a text tag
  // or a tag that is not in the list.
  valueForTag(tag, s) {
    const t = (this.st.project.tags || []).find(x => x && x.name === tag), type = t && (t.type || 'float');
    const v = String(s), low = v.trim().toLowerCase();
    if (v.trim() === '') return '';
    if (type === 'bool') return ['true', 'on', '1'].includes(low) ? true : ['false', 'off', '0'].includes(low) ? false : v;
    if (type === 'int' || type === 'float') return Number.isFinite(Number(v.trim())) ? Number(v.trim()) : v;
    return v;
  },
  renameTag(i, name) {
    const tags = this.st.project.tags, t = tags[i];
    name = String(name || '').trim();
    if (!t || t.name === name) return 0;
    if (!this.validTagName(name)) return -1;
    // a name another tag has: refused (two tags of one name, and what used the old name lost it)
    if (tags.some(x => x !== t && x.name === name)) return -2;
    let n = 0;
    this.mutate(() => {
      const old = t.name;
      t.name = name;
      // (not when another tag has the old name too: then the references are ambiguous and stay as they are)
      if (!old || !name || tags.some(x => x !== t && x.name === old)) return;
      this.eachTagRef((ref, set) => { if (ref === old) { set(name); n++; } });
    });
    return n;
  },

  // ---- find and replace: tag names and texts, over a screen or the whole project ----
  // opt: { what: 'tags' | 'texts', find, replace, whole, matchCase, scope: 'screen' | 'screens' | 'project',
  //        definitions (tags, scope project: the names in the tag list too), createTags }
  // -> the places that would change: [{ loc, what, before, after, set }]. Nothing is changed.
  replacePlan(opt) {
    const st = this.st, out = [];
    const find = String(opt.find === undefined || opt.find === null ? '' : opt.find), repl = String(opt.replace === undefined || opt.replace === null ? '' : opt.replace);
    if (!st.project || !find) return out;
    const cs = opt.matchCase !== false, whole = !!opt.whole, scope = opt.scope || 'project';
    const inScope = loc => scope === 'project' || (loc && loc.screen !== undefined && (scope === 'screens' || loc.screen === st.cur));
    const lf = find.toLowerCase();
    const change = s => {
      if (whole) return (cs ? s === find : s.toLowerCase() === lf) ? repl : s;
      if (cs) return s.split(find).join(repl);
      let r = '', i = 0;
      const ls = s.toLowerCase();
      for (;;) { const k = ls.indexOf(lf, i); if (k < 0) { r += s.slice(i); break; } r += s.slice(i, k) + repl; i = k + find.length; }
      return r;
    };
    const add = (before, set, loc, what, lua) => {
      if (typeof before !== 'string' || !inScope(loc)) return;
      const after = change(before);
      if (after !== before) out.push({ loc, what, before, after, set, lua: !!lua });
    };
    if (opt.what === 'texts') {
      const table = st.project.texts && typeof st.project.texts === 'object' ? st.project.texts : null;
      // ("@id" is a name, not a text: the text itself is in the table)
      this.eachTextRef((s, set, loc) => { if (table && s[0] === '@' && s[1] !== '@') return; add(s, set, loc, 'text'); });
      if (table && scope === 'project')
        for (const id of Object.keys(table)) {
          const row = table[id];
          if (!row || typeof row !== 'object') continue;
          for (const lang of Object.keys(row)) add(row[lang], v => { row[lang] = v; }, { view: 'texts' }, id + ' / ' + lang);
        }
    } else {
      this.eachTagRef((name, set, loc, what) => add(name, set, loc, what, what === 'lua'));
      if (opt.definitions && scope === 'project') (st.project.tags || []).forEach((t, i) => { if (t) add(t.name, v => { t.name = v; }, { view: 'tags', index: i }, 'tag', false); });
    }
    return out;
  },
  // Do it, as one step that can be undone. -> { changed, created, skipped, newProblems }
  replaceApply(opt) {
    const count = list => { const m = new Map(); for (const p of list) m.set(p.text, (m.get(p.text) || 0) + 1); return m; };
    const before = count(this.problems());
    let changed = 0, created = 0, skipped = 0;
    this.mutate(() => {
      const st = this.st, tags = st.project.tags || (st.project.tags = []);
      const plan = this.replacePlan(opt);
      const isTags = opt.what !== 'texts';
      // a tag definition does not take a name another tag has (or gets)
      const taken = new Set(tags.map(t => t && t.name));
      const todo = [];
      for (const c of plan) {
        if (isTags && c.loc.view === 'tags' && c.what === 'tag') {
          if (!c.after || taken.has(c.after)) { skipped++; continue; }
          taken.delete(c.before); taken.add(c.after);
        }
        if (isTags && c.lua && !/^[A-Za-z_][A-Za-z0-9_]*$/.test(c.after)) { skipped++; continue; }      // (not a name Lua can write as tag.x)
        todo.push(c);
      }
      // the tags the new names need: copies of the ones the old names had
      if (isTags && opt.createTags) {
        const byName = new Map(tags.map(t => [t && t.name, t]));
        for (const c of todo) {
          if ((c.loc.view === 'tags' && c.what === 'tag') || !c.after || byName.has(c.after) || /^sys\./.test(c.after)) continue;
          const src = byName.get(c.before);
          if (!src) continue;
          const copy = Object.assign(U.clone(src), { name: c.after });
          tags.splice(tags.indexOf(src) + 1, 0, copy);
          byName.set(c.after, copy);
          created++;
        }
      }
      // Lua code: a name is replaced wherever it stands in the code, so a name that is the result of
      // one replacement must not be the subject of a later one (x1 -> x11 before x11 -> x111 would
      // change both to x111): those whose new name nobody else waits for go first.
      const rest = todo.filter(c => c.lua), plain = todo.filter(c => !c.lua);
      for (const c of plain) { c.set(c.after); changed++; }
      while (rest.length) {
        let k = rest.findIndex(c => !rest.some(o => o !== c && o.before === c.after));
        if (k < 0) k = 0;                                   // (a ring of names: no order is right)
        const c = rest.splice(k, 1)[0];
        c.set(c.after); changed++;
      }
    });
    const fresh = [];
    for (const p of this.problems()) { const n = before.get(p.text) || 0; if (n) before.set(p.text, n - 1); else fresh.push(p); }
    return { changed, created, skipped, newProblems: fresh };
  },

  // ---- tags as a table of text (to and from a spreadsheet) ----------------------
  exportTags() {
    const cell = v => { const s = v === undefined || v === null ? '' : String(v); return /[",\n]/.test(s) ? '"' + s.replace(/"/g, '""') + '"' : s; };
    return ['name,type,init,min,max'].concat(((this.st.project && this.st.project.tags) || []).map(t => [t.name, t.type, t.init, t.min, t.max].map(cell).join(','))).join('\n') + '\n';
  },
  // Lines of name, type, init, min, max - separated by commas or tabs (pasted from a
  // spreadsheet); a first line "name,..." is a heading. A tag that exists is updated.
  // Returns { added, updated, errors: ['line 3: ...'] }; nothing is changed when there are errors.
  importTags(text) {
    const res = { added: 0, updated: 0, errors: [] }, rows = [];
    String(text || '').split(/\r?\n/).forEach((line, li) => {
      if (!line.trim()) return;
      const cells = this.csvCells(line);           // (a text with a comma comes back quoted: "hello, world")
      if (!rows.length && !res.errors.length && /^name$/i.test(cells[0])) return;
      const [name, type0, init, min, max] = cells, type = (type0 || 'int').toLowerCase();
      if (!this.validTagName(name)) { res.errors.push('line ' + (li + 1) + ': "' + (name || '') + '" is not a tag name (letters, digits and _; no dot)'); return; }
      if (!SCHEMA.tagTypes.includes(type)) { res.errors.push('line ' + (li + 1) + ': unknown type "' + type0 + '" (' + SCHEMA.tagTypes.join(', ') + ')'); return; }
      const t = { name, type };
      if (init !== undefined && init !== '') t.init = type === 'string' ? init : type === 'bool' ? /^(true|1|on)$/i.test(init) : Number(init);
      if (min !== undefined && min !== '') t.min = Number(min);
      if (max !== undefined && max !== '') t.max = Number(max);
      if ([t.min, t.max].concat(type === 'int' || type === 'float' ? [t.init] : []).some(v => v !== undefined && Number.isNaN(v))) { res.errors.push('line ' + (li + 1) + ': "' + name + '": not a number'); return; }
      rows.push(t);
    });
    if (res.errors.length || !rows.length) return res;
    this.mutate(() => {
      const tags = this.st.project.tags = this.st.project.tags || [];
      for (const t of rows) {
        const old = tags.find(x => x.name === t.name);
        if (old) { for (const k of ['type', 'init', 'min', 'max']) { if (t[k] === undefined) delete old[k]; else old[k] = t[k]; } res.updated++; }
        else { tags.push(t); res.added++; }
      }
    });
    return res;
  },

  // ---- the rows of a table (a driver's map, alarms ...) as CSV: to and from a spreadsheet ----
  // One row per line, the columns of the table in its order, a first line of the column names.
  exportRows(items, columns) {
    const cell = v => { const s = v === undefined || v === null ? '' : Array.isArray(v) ? v.join(' ') : String(v); return /[",\n]/.test(s) ? '"' + s.replace(/"/g, '""') + '"' : s; };
    return [columns.map(c => c.k).join(',')].concat((items || []).map(it => columns.map(c => cell(typeof it === 'string' ? (c.k === 'tag' ? it : '') : it[c.k])).join(','))).join('\n') + '\n';
  },
  // The cells of one line: tabs (a spreadsheet), or commas with "quoted, cells" and "" for a quote
  csvCells(line) {
    if (line.includes('\t')) return line.split('\t').map(c => c.trim());
    const out = [];
    let cur = '', q = false;
    for (let i = 0; i < line.length; i++) {
      const ch = line[i];
      if (q) { if (ch === '"' && line[i + 1] === '"') { cur += '"'; i++; } else if (ch === '"') q = false; else cur += ch; }
      else if (ch === '"') q = true; else if (ch === ',') { out.push(cur.trim()); cur = ''; } else cur += ch;
    }
    out.push(cur.trim());
    return out;
  },
  // Lines separated by commas or tabs (pasted from a spreadsheet). A first line that names the
  // columns may give them in another order or leave some out. -> { rows, errors, unknownTags }: rows
  // are built only when there is no error (a number that is not one, a value a list does not have).
  parseRows(text, columns) {
    const res = { rows: [], errors: [], unknownTags: [] }, keys = columns.map(c => c.k);
    let order = keys;
    const split = line => this.csvCells(line);
    String(text || '').split(/\r?\n/).forEach((line, li) => {
      if (!line.trim()) return;
      const cells = split(line);
      if (li === 0 || (!res.rows.length && !res.errors.length && order === keys)) {
        const named = cells.map(c => c.toLowerCase());
        if (named.length && named.every(c => c === '' || keys.includes(c)) && named.some(c => keys.includes(c))) { order = named; return; }
      }
      const row = {};
      order.forEach((k, i) => {
        const c = columns.find(x => x.k === k), v = cells[i];
        if (!c || v === undefined || v === '') return;
        if (c.t === 'number') { const n = Number(v); if (Number.isNaN(n)) res.errors.push('line ' + (li + 1) + ': ' + k + ' "' + v + '" is not a number'); else row[k] = n; }
        else if (c.t === 'bool') row[k] = /^(true|1|on|yes)$/i.test(v);
        else if (c.t === 'select' && c.o && !c.o.map(String).includes(v)) res.errors.push('line ' + (li + 1) + ': ' + k + ' "' + v + '" is not one of ' + c.o.filter(Boolean).join(', '));
        else if (c.t === 'csv') row[k] = v.split(/[\s,;]+/).filter(Boolean);
        else row[k] = v;
      });
      if (!Object.keys(row).length) return;
      if (row.tag !== undefined && !this.tagNames().includes(row.tag) && !res.unknownTags.includes(row.tag)) res.unknownTags.push(row.tag);
      res.rows.push(row);
    });
    if (res.errors.length) res.rows = [];
    return res;
  },
  // The rows of obj[key] replaced by those of the text (one undo step). makeTags: the tags the rows
  // name that the project does not have are made too, of the type their row says (mapRowTagType). -> parseRows'
  // result, with made: the names of the tags made
  importRows(obj, key, columns, text, makeTags) {
    const r = this.parseRows(text, columns);
    r.made = [];
    if (r.errors.length || !r.rows.length) return r;
    this.mutate(() => {
      // what a row has beyond the columns of the table (an alarm's delay, latch, sound ...; an MQTT
      // row's fields) stays: it is taken from the row with the same first column
      const old = Array.isArray(obj[key]) ? obj[key] : [], id = columns[0] && columns[0].k, shown = new Set(columns.map(c => c.k));
      for (const row of r.rows) {
        const was = id && old.find(x => x && typeof x === 'object' && x[id] !== undefined && x[id] === row[id]);
        if (was) for (const k of Object.keys(was)) if (!shown.has(k) && !(k in row)) row[k] = U.clone(was[k]);
      }
      obj[key] = r.rows;
      if (!makeTags) return;
      const tags = this.st.project.tags = this.st.project.tags || [];
      for (const name of r.unknownTags) {
        if (!this.validTagName(name)) continue;
        tags.push({ name, type: this.mapRowTagType(key === 'map' && obj && obj.type, r.rows.find(x => x.tag === name) || {}) });
        r.made.push(name);
      }
    });
    return r;
  },

  // ---- tags / drivers ----------------------------------------------------
  addTag() {
    this.mutate(() => {
      const tags = this.st.project.tags = this.st.project.tags || [];
      let n = tags.length + 1, name;
      do { name = 'tag' + n++; } while (tags.some(t => t.name === name));
      tags.push({ name, type: 'int', init: 0 });
    });
  },
  removeTag(i) { this.mutate(() => this.st.project.tags.splice(i, 1)); },
  // The type of a tag made for a row of a driver's map (driver: its type; null when not known): a bit - a coil, a
  // discrete input, a bit device or a bit of a word - is a bool; then what its dtype says; a scale or an offset with a
  // fraction (0.1) gives fractions, which an int tag would cut off. none: the type when the row says nothing of it (no
  // bit, no dtype, no fraction - an OPC UA node, a word with no dtype)
  mapRowTagType(driver, row, none = 'int') {
    const r = row && typeof row === 'object' ? row : {}, dt = String(r.dtype || '').toLowerCase(), t = String(driver || '');
    const area = String(r.area || '').toLowerCase();
    if (t.startsWith('modbus') && ['coil', 'discrete', 'di'].includes(area)) return 'bool';
    if (t && !t.startsWith('modbus') && this.heartbeatOnBit(t, r)) return 'bool';
    const frac = v => v !== undefined && v !== '' && Number.isFinite(Number(v)) && !Number.isInteger(Number(v));
    return dt === 'bool' || dt === 'bit' ? 'bool' : /^(float|real|lreal|double)$/.test(dt) || frac(r.scale) || frac(r.offset) ? 'float'
      : dt === 'string' ? 'string' : dt ? 'int' : none;
  },
  // The type "Add tag" gives a tag the project does not have: the type its row says when it is made from a row of a
  // driver's map (mapRow: { driver, row }; round 6 M7: it was int, a coil too), else the type its uses ask for (as the
  // list of problems) - also for a row that says nothing of the type (a text display of an OPC UA node is a string)
  newTagType(name, mapRow) {
    const said = mapRow && mapRow.row ? this.mapRowTagType(mapRow.driver, mapRow.row, null) : null;
    if (said) return said;
    const pr = this.problems().find(p => p.addTag && p.addTag.name === name);
    return pr ? pr.addTag.type : 'int';
  },
  // The defined tag a misspelled name most likely means: the same but for upper / lower case, else the one tag a typo
  // or two away (1 for a name below 7 letters, none below 4; two equally close: none) with the same numbers in it
  // ("pump1_run" is no typo of "pump2_run", nor "temp1" of "temp": another machine). '' when there is none.
  closeTag(name) {
    const names = this.tagNames().filter(n => n && n !== name), low = String(name).toLowerCase();
    const same = names.find(n => n.toLowerCase() === low);
    if (same) return same;
    if (low.length < 4) return '';
    const max = low.length < 7 ? 1 : 2;
    const dist = (a, b) => {                                       // (edit distance, case ignored)
      let prev = Array.from({ length: b.length + 1 }, (_, j) => j);
      for (let i = 1; i <= a.length; i++) {
        const cur = [i];
        for (let j = 1; j <= b.length; j++) cur[j] = Math.min(prev[j] + 1, cur[j - 1] + 1, prev[j - 1] + (a[i - 1] === b[j - 1] ? 0 : 1));
        prev = cur;
      }
      return prev[b.length];
    };
    const nums = s => (s.match(/[0-9]+/g) || []).join(','), mine = nums(low);
    let best = '', bestD = max + 1, tie = false;
    for (const n of names) {
      if (Math.abs(n.length - low.length) > max || nums(n) !== mine) continue;
      const d = dist(low, n.toLowerCase());
      if (d < bestD) { best = n; bestD = d; tie = false; } else if (d === bestD) tie = true;
    }
    return bestD <= max && !tie ? best : '';
  },
  // The name of the use ref (its number among the calls of eachTagRef: a problem's useTag) changed to the tag to, if
  // it still is from. One undo step. -> false when nothing was changed (the project changed since)
  useTagAt(use) {
    if (!use) return false;
    let k = -1, setAt = null;
    this.eachTagRef((name, set) => { k++; if (k === use.ref && name === use.from) setAt = set; });
    if (!setAt) return false;
    this.mutate(() => setAt(use.to));
    return true;
  },
  // a tag that is used but not defined yet (from the list of problems)
  addNamedTag(name, type) {
    this.mutate(() => {
      const tags = this.st.project.tags = this.st.project.tags || [];
      if (!tags.some(t => t.name === name)) tags.push(type === 'int' ? { name, type, init: 0 } : { name, type });
    });
  },
  // Tags and map rows from a PLC export (PLCI.parse; the items chosen, those with a reason are
  // skipped) into driver drv of that type, or into a new one when drv < 0. One undo step.
  // A tag of the same name is used again (its type set) unless another driver already reads it:
  // then, as for two items of the same name, the name gets _2, _3 ... Its row in this driver is
  // replaced (importing the file again updates the addresses).
  // readOnly: every row "ro" (the rows that write are made rw by hand).
  // -> { driver, added, updated, rows, renamed: [[plc name, tag name]] }
  importPlc(type, drv, items, readOnly) {
    const res = { driver: drv, added: 0, updated: 0, rows: 0, renamed: [] };
    const ok = (items || []).filter(it => !it.reason && it.addr);
    if (!ok.length) return res;
    this.mutate(() => {
      const p = this.st.project, tags = p.tags = p.tags || [], drivers = p.drivers = p.drivers || [];
      if (!(drv >= 0 && drivers[drv] && drivers[drv].type === type)) {
        const nd = this.newDriver(drivers, type);
        if (!nd.map) nd.map = [];
        drivers.push(nd);
        drv = drivers.length - 1;
      }
      const d = drivers[drv], map = d.map = d.map || [];
      const elsewhere = new Set();                       // tags another driver reads or writes
      drivers.forEach((o, i) => { if (i !== drv) for (const r of (o.map || o.items || [])) if (r && r.tag) elsewhere.add(r.tag); });
      const taken = new Set();                           // names given in this import
      for (const it of ok) {
        let name = it.name, n = 2;
        while (taken.has(name) || elsewhere.has(name)) name = it.name + '_' + n++;
        taken.add(name);
        if (name !== it.name) res.renamed.push([it.plc, name]);
        let t = tags.find(x => x.name === name);
        if (t) { if (t.type !== it.type) { t.type = it.type; if (t.init !== undefined && typeof t.init !== (it.type === 'string' ? 'string' : it.type === 'bool' ? 'boolean' : 'number')) delete t.init; } res.updated++; }
        else { t = { name, type: it.type }; tags.push(t); res.added++; }
        if (it.comment) t.comment = it.comment;
        const ua = type === 'opcua_client';                // (its rows name a node; without access they only read)
        const row = ua ? { tag: name, node: it.addr } : { tag: name, addr: it.addr };
        if (it.dtype) row.dtype = it.dtype;
        if (it.length) row.length = it.length;
        const old = map.findIndex(r => r && r.tag === name);
        // a new row: read only when asked (or when the PLC says so). A row that is there keeps the access chosen for it by hand
        // - importing again made a stop that was set read only writable, or one made writable read only - unless the PLC now
        // says read only.
        const access = old >= 0 ? (it.access === 'ro' ? 'ro' : map[old].access) : readOnly ? 'ro' : it.access || (ua ? 'rw' : '');
        if (access) row.access = access;
        if (old >= 0) { const keep = Object.assign({}, map[old]); for (const k of ['dtype', 'length', 'access']) delete keep[k]; map[old] = Object.assign(keep, row); } else map.push(row);
        res.rows++;
      }
      res.driver = drv;
    });
    return res;
  },
});
