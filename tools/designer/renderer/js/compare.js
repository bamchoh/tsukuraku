// What changed between two versions of a project - before a deploy (no DOM: tested with node).
//   CMP.screens(oldVersion, newVersion)  which screens changed, were added, were removed (by their JSON, the template they
//                                        use and the project settings that change how every screen looks)
//   CMP.changes(oldProject, newProject)  what changed beside the screens: tags, alarms, drivers, scripts ... as a list
//   CMP.boxes(a, b, w, h)                where two renders of a screen differ: rectangles to mark
// A version is what the host renders: { project: text of project.json, screens: [{ name, file, text, image }] }.
'use strict';

const CMP = {
  // the same JSON however it is written (key order, spaces, comments): a text to compare
  canon(v) {
    if (Array.isArray(v)) return '[' + v.map(x => this.canon(x)).join(',') + ']';
    if (v && typeof v === 'object') return '{' + Object.keys(v).sort().map(k => JSON.stringify(k) + ':' + this.canon(v[k])).join(',') + '}';
    return JSON.stringify(v === undefined ? null : v);
  },
  parse(text) {
    try { return typeof U !== 'undefined' && U.parseLooseJson ? U.parseLooseJson(text) : JSON.parse(text); } catch (_) { return null; }
  },
  same(a, b) { return this.canon(a) === this.canon(b); },

  // project settings that change how every screen looks
  visualKeys: ['display', 'theme', 'font', 'texts', 'languages', 'language', 'locale', 'styles'],

  // -> [{ name, state: 'changed' | 'added' | 'removed' | 'same', why: [...], old, new }] (old / new: the screens of the versions)
  screens(oldV, newV) {
    const op = this.parse(oldV.project) || {}, np = this.parse(newV.project) || {};
    const global = this.visualKeys.filter(k => !this.same(op[k], np[k]));
    // tags: the start value or the type of a tag both have (a value shown before anything is read); a new tag changes no look
    const tagMap = p => { const m = new Map(); for (const t of Array.isArray(p.tags) ? p.tags : []) if (t && t.name) m.set(t.name, this.canon([t.type, t.init])); return m; };
    const ot = tagMap(op), nt = tagMap(np);
    if ([...nt].some(([n, v]) => ot.has(n) && ot.get(n) !== v)) global.push('tags');
    const index = v => { const m = new Map(); for (const s of v.screens || []) m.set(s.name, s); return m; };
    const om = index(oldV), nm = index(newV);
    const data = s => (s ? this.parse(s.text) : null);
    const templateChanged = name => !!name && om.has(name) && nm.has(name) && !this.same(data(om.get(name)), data(nm.get(name)));
    const out = [];
    for (const [name, s] of nm) {
      const o = om.get(name);
      if (!o) { out.push({ name, state: 'added', why: [], old: null, new: s }); continue; }
      const od = data(o), nd = data(s), why = [];
      if (!this.same(od, nd)) why.push('screen');
      const tpl = nd && nd.template;
      if (tpl && tpl !== name && templateChanged(tpl)) why.push('template ' + tpl);
      for (const k of global) why.push(k);
      out.push({ name, state: why.length ? 'changed' : 'same', why, old: o, new: s });
    }
    for (const [name, o] of om) if (!nm.has(name)) out.push({ name, state: 'removed', why: [], old: o, new: null });
    return out;
  },

  // A list of what changed beside the screens: [{ area, kind: 'added' | 'removed' | 'changed', name, detail }]
  // Secrets (users' PINs and passwords, mail and driver passwords) are never shown: only that something changed.
  changes(oldText, newText) {
    const op = (typeof oldText === 'string' ? this.parse(oldText) : oldText) || {}, np = (typeof newText === 'string' ? this.parse(newText) : newText) || {};
    const out = [];
    const secret = k => /pin|pass|secret|key_file|token|card/i.test(k);   // (a card's number is as secret as a PIN)
    const keysDiff = (a, b) => {
      const ks = [...new Set(Object.keys(a || {}).concat(Object.keys(b || {})))].sort();
      return ks.filter(k => !this.same((a || {})[k], (b || {})[k]));
    };
    // (a value that is an object or a list is shown as JSON: a secret in it, at any depth, is hidden as well)
    const masked = v => (Array.isArray(v) ? v.map(masked)
      : v && typeof v === 'object' ? Object.fromEntries(Object.keys(v).map(k => [k, secret(k) ? '***' : masked(v[k])])) : v);
    const show = (o, k) => { const v = (o || {})[k]; return secret(k) ? '***' : v === undefined ? '-' : typeof v === 'object' ? this.canon(masked(v)) : String(v); };
    const detailOf = (a, b) => keysDiff(a, b).map(k => k + ': ' + this.short(show(a, k)) + ' → ' + this.short(show(b, k))).join(', ');
    // lists of things with a name
    const byName = (area, la, lb, nameOf, detail) => {
      const ma = new Map(), mb = new Map();
      (Array.isArray(la) ? la : []).forEach((x, i) => ma.set(nameOf(x, i), x));
      (Array.isArray(lb) ? lb : []).forEach((x, i) => mb.set(nameOf(x, i), x));
      for (const [n, b] of mb) {
        if (!ma.has(n)) out.push({ area, kind: 'added', name: n, detail: '' });
        else if (!this.same(ma.get(n), b)) out.push({ area, kind: 'changed', name: n, detail: detail ? detail(ma.get(n), b) : '' });
      }
      for (const n of ma.keys()) if (!mb.has(n)) out.push({ area, kind: 'removed', name: n, detail: '' });
    };
    const nm = x => (x && typeof x === 'object' ? x.name : String(x));
    byName('tags', op.tags, np.tags, nm, detailOf);
    byName('alarms', (op.alarms || {}).items, (np.alarms || {}).items, nm, detailOf);
    byName('scripts', op.scripts, np.scripts, nm, (a, b) => keysDiff(a, b).join(', '));
    byName('schedules', op.schedules, np.schedules, nm, (a, b) => keysDiff(a, b).join(', '));
    byName('data log groups', (op.data_log || {}).groups, (np.data_log || {}).groups, nm, detailOf);
    byName('recipe books', (op.recipes || {}).books, (np.recipes || {}).books, nm, (a, b) => keysDiff(a, b).join(', '));
    byName('users', (op.users || {}).list, (np.users || {}).list, nm, (a, b) => keysDiff(a, b).map(k => secret(k) ? k + ' (changed)' : k + ': ' + this.short(show(a, k)) + ' → ' + this.short(show(b, k))).join(', '));
    // drivers: by their place and type; settings and the rows of the map
    const da = Array.isArray(op.drivers) ? op.drivers : [], db = Array.isArray(np.drivers) ? np.drivers : [];
    const dname = (d, i) => (d && d.name) || ((d && d.type) || '?') + ' #' + (i + 1);
    for (let i = 0; i < Math.max(da.length, db.length); i++) {
      const a = da[i], b = db[i];
      if (!a) { out.push({ area: 'drivers', kind: 'added', name: dname(b, i), detail: '' }); continue; }
      if (!b) { out.push({ area: 'drivers', kind: 'removed', name: dname(a, i), detail: '' }); continue; }
      if (this.same(a, b)) continue;
      const tables = ['map', 'items', 'publish', 'subscribe', 'tags'];
      const parts = keysDiff(a, b).filter(k => !tables.includes(k)).map(k => k + ': ' + this.short(show(a, k)) + ' → ' + this.short(show(b, k)));
      for (const t of tables) {
        if (this.same(a[t], b[t])) continue;
        const rows = x => (Array.isArray(x) ? x.map(r => this.canon(r)) : []);
        const ra = rows(a[t]), rb = rows(b[t]);
        const added = rb.filter(r => !ra.includes(r)).length, removed = ra.filter(r => !rb.includes(r)).length;
        parts.push(t + ': ' + [added ? '+' + added : '', removed ? '-' + removed : ''].filter(Boolean).join(' ') + ' rows');
      }
      out.push({ area: 'drivers', kind: 'changed', name: dname(b, i), detail: parts.join(', ') });
    }
    // everything else on the top level: that it changed
    const done = ['tags', 'alarms', 'scripts', 'schedules', 'data_log', 'recipes', 'users', 'drivers', 'screens', 'texts'];
    for (const k of keysDiff(op, np)) {
      if (done.includes(k)) {
        if (k === 'alarms' && !this.same(Object.assign({}, op.alarms, { items: 0 }), Object.assign({}, np.alarms, { items: 0 })))
          out.push({ area: 'alarms', kind: 'changed', name: '(settings)', detail: keysDiff(Object.assign({}, op.alarms, { items: 0 }), Object.assign({}, np.alarms, { items: 0 })).join(', ') });
        continue;
      }
      out.push({ area: 'project', kind: op[k] === undefined ? 'added' : np[k] === undefined ? 'removed' : 'changed', name: k, detail: '' });
    }
    // texts: how many ids changed (the screens show where)
    if (!this.same(op.texts, np.texts)) {
      const ta = op.texts || {}, tb = np.texts || {};
      const ids = keysDiff(ta, tb);
      out.push({ area: 'texts', kind: 'changed', name: ids.length + ' id(s)', detail: ids.slice(0, 12).join(', ') + (ids.length > 12 ? ' …' : '') });
    }
    return out;
  },
  short(s) { s = String(s); return s.length > 60 ? s.slice(0, 57) + '…' : s; },

  // Where two images of the same size differ: the cells (cell x cell px) with a pixel that differs by more than tol in
  // a colour, joined into rectangles of touching cells. a, b: RGBA bytes (canvas getImageData().data). -> [{ x, y, w, h }]
  boxes(a, b, w, h, cell, tol) {
    cell = cell || 8; tol = tol === undefined ? 24 : tol;
    const cw = Math.ceil(w / cell), ch = Math.ceil(h / cell), hit = new Uint8Array(cw * ch);
    for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
      const i = (y * w + x) * 4;
      if (Math.abs(a[i] - b[i]) > tol || Math.abs(a[i + 1] - b[i + 1]) > tol || Math.abs(a[i + 2] - b[i + 2]) > tol) hit[Math.floor(y / cell) * cw + Math.floor(x / cell)] = 1;
    }
    const seen = new Uint8Array(cw * ch), out = [];
    for (let i = 0; i < hit.length; i++) {
      if (!hit[i] || seen[i]) continue;
      let x0 = cw, y0 = ch, x1 = -1, y1 = -1;
      const stack = [i];
      seen[i] = 1;
      while (stack.length) {
        const j = stack.pop(), cx = j % cw, cy = (j - cx) / cw;
        x0 = Math.min(x0, cx); y0 = Math.min(y0, cy); x1 = Math.max(x1, cx); y1 = Math.max(y1, cy);
        for (let dy = -1; dy <= 1; dy++) for (let dx = -1; dx <= 1; dx++) {
          const nx = cx + dx, ny = cy + dy;
          if (nx < 0 || ny < 0 || nx >= cw || ny >= ch) continue;
          const k = ny * cw + nx;
          if (hit[k] && !seen[k]) { seen[k] = 1; stack.push(k); }
        }
      }
      out.push({ x: x0 * cell, y: y0 * cell, w: Math.min(w, (x1 + 1) * cell) - x0 * cell, h: Math.min(h, (y1 + 1) * cell) - y0 * cell });
    }
    return out;
  },
};
