// Project model (part of `M`, loaded after model.js): languages and texts ("@id"), the cells of
// a table widget as text, recipes.
'use strict';

Object.assign(M, {
  // ---- languages and texts ("@id") ---------------------------------------------------
  languages() {
    const p = this.st.project || {};
    if (Array.isArray(p.languages) && p.languages.length) return p.languages.filter(l => typeof l === 'string');
    const out = [];
    for (const t of Object.values(p.texts || {})) for (const l of Object.keys(t || {})) if (!out.includes(l)) out.push(l);
    return out;
  },
  // the language the canvas shows (the designer's choice, else the project's start language)
  previewLanguage() {
    const langs = this.languages(), p = this.st.project || {};
    if (this.st.previewLang && langs.includes(this.st.previewLang)) return this.st.previewLang;
    return langs.includes(p.language) ? p.language : langs[0];
  },
  // "@id" -> the text in the preview language, as the runtime does (texts.cpp)
  // ---- the cells of a "table" widget as one line of text (the grid of the cell editor) ----
  //   a text                    -> "Loader"            (a number stays a number: 5, 2.5)
  //   { tag }                   -> "{count}"
  //   { tag, format }           -> "{temp|%.1f C}"
  //   { tag, map }              -> "{state|0=Stop,1=Run,*=?}"      (* is "default")
  //   { tag, format, map }      -> "{state|%d|0=Stop,1=Run}"
  // A text that itself starts with "{" is written with a backslash in front: "\{not a tag}".
  cellToText(c) {
    if (c === undefined || c === null) return '';
    if (typeof c === 'string') return /^\\*\{/.test(c) ? '\\' + c : c;
    if (typeof c !== 'object') return String(c);
    let s = '{' + (c.tag === undefined ? '' : c.tag);
    if (c.format !== undefined) s += '|' + c.format;
    if (c.map && typeof c.map === 'object') s += '|' + Object.entries(c.map).map(([k, v]) => (k === 'default' ? '*' : k) + '=' + v).join(',');
    return s + '}';
  },
  textToCell(t) {
    const s = String(t === undefined || t === null ? '' : t);
    if (/^\\+\{/.test(s)) return s.slice(1);
    const m = /^\{([^|{}]*)((?:\|[^|{}]*){0,2})\}$/.exec(s.trim());
    if (!m) { const n = Number(s); return s.trim() !== '' && String(n) === s.trim() ? n : s; }
    const cell = { tag: m[1].trim() };
    for (const part of m[2] ? m[2].slice(1).split('|') : []) {
      if (/^[^%=]+=/.test(part)) {
        cell.map = {};
        for (const kv of part.split(',')) { const i = kv.indexOf('='); if (i > 0) cell.map[kv.slice(0, i).trim() === '*' ? 'default' : kv.slice(0, i).trim()] = kv.slice(i + 1); }
      } else if (part !== '') cell.format = part;
    }
    return cell;
  },
  // Can the grid show this cell and give back the very same cell? (A map whose texts hold , | { } or =,
  // or keys the grid does not know: such a cell is left as it is and edited as JSON.)
  cellEditable(c) {
    try {
      const back = this.textToCell(this.cellToText(c)), orig = c === undefined || c === null ? '' : c;
      if (typeof back !== 'object' && typeof orig !== 'object') return String(back) === String(orig);     // ("5" and 5 show the same)
      return JSON.stringify(back) === JSON.stringify(orig);
    } catch (e) { return false; }
  },

  resolveText(s) {
    if (typeof s !== 'string' || s.length < 2 || s[0] !== '@') return s;
    if (s[1] === '@') return s.slice(1);
    const t = ((this.st.project || {}).texts || {})[s.slice(1)];
    if (!t || typeof t !== 'object') return s;
    const lang = this.previewLanguage(), first = this.languages()[0];
    return t[lang] || (first && t[first]) || Object.values(t)[0] || s;
  },
  // "@id" whose id is in the texts table: { id, lang, value } - its text in the preview language ('' when that
  // language has none yet). What the inline editor edits, so that typing changes the translation and the widget
  // keeps "@id" (typing over "@id" cut the link to the other languages). Anything else: null.
  linkedText(s) {
    if (typeof s !== 'string' || !/^@[A-Za-z_][A-Za-z0-9_.-]*$/.test(s)) return null;
    const id = s.slice(1), t = ((this.st.project || {}).texts || {})[id], lang = this.previewLanguage();
    if (!t || typeof t !== 'object' || !lang) return null;
    return { id, lang, value: typeof t[lang] === 'string' ? t[lang] : '' };
  },
  // the text of one id in one language, as one undo step ('' removes it, as the Texts page does)
  setLinkedText(id, lang, value) {
    this.mutate(() => {
      const p = this.st.project; p.texts = p.texts || {}; p.texts[id] = p.texts[id] || {};
      if (value === '') delete p.texts[id][lang]; else p.texts[id][lang] = value;
    });
  },
  textIds() { return Object.keys((this.st.project || {}).texts || {}); },
  // how many places write "@id" (a text, a map value, an alarm message, a label, a template argument ...)
  textUseCount(id) { return (this.textUses().get(id) || []).length; },
  // id -> [{ loc, what }]: every value "@id" in the screens (loc: the widget, what: its property) and in project.json
  // but its table of texts (loc: the view of that part). "@@..." is a text that begins with "@", no id.
  textUses() {
    const m = new Map(), p = this.st.project || {};
    const scan = (o, loc, what) => {
      if (typeof o === 'string') {
        if (/^@[A-Za-z_]/.test(o)) { const id = o.slice(1); if (!m.has(id)) m.set(id, []); m.get(id).push({ loc, what }); }
      } else if (o && typeof o === 'object') for (const v of Object.values(o)) scan(v, loc, what);
    };
    this.st.screens.forEach((s, si) => {
      const visit = (w, path) => {
        if (!w || typeof w !== 'object') return;
        for (const [k, v] of Object.entries(w)) if (k !== 'children') scan(v, { screen: si, path }, k);
        (Array.isArray(w.children) ? w.children : []).forEach((c, i) => visit(c, path.concat(i)));
      };
      visit(s.data, []);
    });
    const views = { alarms: 'logs', data_log: 'logs', operation_log: 'logs', drivers: 'drivers', scripts: 'scripts', users: 'users', recipes: 'recipes' };
    // (not "screens": a screen written inside project.json is there too, and was counted above)
    for (const [k, v] of Object.entries(p)) if (k !== 'texts' && k !== 'screens') scan(v, { view: views[k] || 'project' }, k);
    return m;
  },
  // the ids of the Texts view a filter lets through: the id, or the text in any language, holds it (case does not matter)
  filterTexts(q) {
    const texts = (this.st.project || {}).texts || {}, low = String(q || '').toLowerCase();
    return Object.keys(texts).filter(id => !low || id.toLowerCase().includes(low)
      || Object.values(texts[id] || {}).some(v => typeof v === 'string' && v.toLowerCase().includes(low)));
  },
  addText(id) {
    id = String(id || '').trim();
    const p = this.st.project;
    if (!/^[A-Za-z_][A-Za-z0-9_.-]{0,63}$/.test(id) || (p.texts && p.texts[id])) return false;
    this.mutate(() => { p.texts = p.texts || {}; p.texts[id] = {}; });
    return true;
  },
  // rename an id: every "@old" in the screens, alarm messages and widget labels follows
  renameText(oldId, id) {
    id = String(id || '').trim();
    const p = this.st.project, texts = p.texts || {};
    if (oldId === id) return true;
    if (!/^[A-Za-z_][A-Za-z0-9_.-]{0,63}$/.test(id) || texts[id] || !texts[oldId]) return false;
    this.mutate(() => {
      const t = {};
      for (const [k, v] of Object.entries(texts)) t[k === oldId ? id : k] = v;      // (keeps the order)
      p.texts = t;
      this.eachTextRef((s, set) => { if (s === '@' + oldId) set('@' + id); });
    });
    return true;
  },
  // every place a text may be "@id": cb(text, set, loc)
  eachTextRef(cb) {
    const st = this.st, p = st.project || {};
    const str = (o, k, loc) => { if (o && typeof o[k] === 'string') cb(o[k], v => { o[k] = v; }, loc); };
    st.screens.forEach((s, si) => {
      const visit = (w, path) => {
        const loc = { screen: si, path };
        str(w, 'text', loc); str(w, 'placeholder', loc);
        if (Array.isArray(w.options)) w.options.forEach((o, i) => { if (typeof o === 'string') cb(o, v => { w.options[i] = v; }, loc); });
        if (w.type === 'trend') for (const l of [w.tags, w.limits]) if (Array.isArray(l)) l.forEach(x => { if (x && typeof x === 'object') str(x, 'label', loc); });
        if (w.labels && typeof w.labels === 'object') for (const k of Object.keys(w.labels)) str(w.labels, k, loc);
        (w.children || []).forEach((c, i) => visit(c, path.concat(i)));
      };
      visit(s.data, []);
    });
    for (const a of (p.alarms && p.alarms.items) || []) str(a, 'message', { view: 'logs' });
  },
  textProblems() {
    const out = [], p = this.st.project || {}, texts = p.texts || {}, langs = this.languages();
    for (const [id, t] of Object.entries(texts)) {
      const missing = langs.filter(l => !t || typeof t[l] !== 'string' || t[l] === '');
      if (missing.length) out.push({ text: 'text "' + id + '" has no ' + missing.join(', '), view: 'texts' });
      // a translation much longer than the first language may not fit where the first one does
      const base = t && t[langs[0]];
      if (base) for (const l of langs.slice(1)) {
        const v = t[l];
        if (typeof v === 'string' && U.textWidth(v) > U.textWidth(base) * 1.5 + 6 /* (room: short words differ a lot) */) out.push({ text: 'text "' + id + '" in ' + l + ' is much longer than in ' + langs[0] + ': it may not fit', view: 'texts' });
      }
    }
    this.eachTextRef((s, set, loc) => {
      if (typeof s === 'string' && /^@[A-Za-z_][A-Za-z0-9_.-]*$/.test(s) && !texts[s.slice(1)]) out.push(Object.assign({ text: 'no text "' + s.slice(1) + '" (shown as "' + s + '")' }, loc));
    });
    if (p.language && langs.length && !langs.includes(p.language)) out.push({ text: 'the start language "' + p.language + '" is not one of the languages', view: 'texts' });
    return out;
  },
  textsCsv() {
    const langs = this.languages(), texts = (this.st.project || {}).texts || {};
    const cell = v => { let s = v === undefined || v === null ? '' : String(v); if (/^[=+\-@\t\r']/.test(s) && !/^[+-]?\d+(\.\d+)?$/.test(s)) s = "'" + s; return /[",\n\r]/.test(s) ? '"' + s.replace(/"/g, '""') + '"' : s; };
    return [['id'].concat(langs).map(cell).join(',')].concat(Object.entries(texts).map(([id, t]) => [id].concat(langs.map(l => (t || {})[l])).map(cell).join(','))).join('\n') + '\n';
  },
  // replace the texts with a table (first line: id,<language>...); new languages are added. { count, errors }
  importTextsCsv(text) {
    const res = { count: 0, errors: [] }, rows = U.parseTable(text);
    if (!rows.length || rows[0][0] !== 'id') { res.errors.push('the first line must be: id,<language>,<language>...'); return res; }
    const langs = rows[0].slice(1).map(s => s.trim());
    for (const l of langs) if (!/^[A-Za-z0-9_-]{1,16}$/.test(l)) res.errors.push('"' + l + '" is not a language code (letters, digits, - and _)');
    const texts = {};
    rows.slice(1).forEach((r, i) => {
      const id = String(r[0] || '').trim();
      if (!/^[A-Za-z_][A-Za-z0-9_.-]{0,63}$/.test(id)) { res.errors.push('line ' + (i + 2) + ': "' + id + '" is not an id'); return; }
      if (texts[id]) { res.errors.push('line ' + (i + 2) + ': "' + id + '" twice'); return; }
      const t = {};
      langs.forEach((l, k) => { let v = r[k + 1]; if (v === undefined || v === '') return; if (v[0] === "'") v = v.slice(1); t[l] = v; });
      texts[id] = t;
    });
    if (res.errors.length) return res;
    this.mutate(() => {
      const p = this.st.project;
      p.texts = texts;
      const all = this.languages().concat(langs.filter(l => !this.languages().includes(l)));
      p.languages = Array.from(new Set((Array.isArray(p.languages) ? p.languages : []).concat(all)));
    });
    res.count = Object.keys(texts).length;
    return res;
  },

  // ---- recipes ---------------------------------------------------------------------
  recipeBooks() { const r = this.st.project && this.st.project.recipes; return r && Array.isArray(r.books) ? r.books : []; },
  validRecipeName(n) { return typeof n === 'string' && n.length >= 1 && n.length <= 32 && !/[\x00-\x1f\x7f]/.test(n) && n.trim() === n; },
  validBookName(n) { return this.validRecipeName(n) && !/[\/\\:*?"<>|.]/.test(n); },
  addRecipeBook() {
    const p = this.st.project, books = this.recipeBooks();
    let n = 1;
    while (books.some(b => b.name === 'book' + n)) n++;
    const name = 'book' + n;
    this.mutate(() => {
      p.recipes = p.recipes || {};
      p.recipes.books = p.recipes.books || [];
      p.recipes.books.push({ name, items: this.tagNames().slice(0, 3), recipes: [] });
    });
    return name;
  },
  // A data log group got another name: what names it follows - trend, bar chart and log view widgets,
  // the "data_log.sample" / "data_log.export" calls, uploads of "data:<group>". (In a mutation.)
  renameDataLogGroupRefs(old, name) {
    const walk = w => {
      if (['trend', 'bar_chart', 'log_view'].includes(w.type) && w.group === old) w.group = name;
      (w.children || []).forEach(walk);
    };
    this.st.screens.forEach(s => walk(s.data));
    const call = a => {
      if (!a || typeof a !== 'object' || a.action !== 'call' || typeof a.arg !== 'string') return;
      if (a.fn === 'data_log.sample' && a.arg === old) a.arg = name;
      if (a.fn === 'data_log.export' && (a.arg === old || a.arg.startsWith(old + ','))) a.arg = name + a.arg.slice(old.length);
    };
    this.eachAction(call);
    for (const sc of Array.isArray(this.st.project.schedules) ? this.st.project.schedules : []) if (sc) for (const a of Array.isArray(sc.do) ? sc.do : [sc.do]) call(a);
    for (const u of Array.isArray(this.st.project.uploads) ? this.st.project.uploads : []) {
      if (u && Array.isArray(u.logs)) u.logs = u.logs.map(l => (l === 'data:' + old ? 'data:' + name : l));
    }
  },
  renameRecipeBook(i, name) {
    name = String(name || '').trim();
    const books = this.recipeBooks(), b = books[i];
    if (!b || !this.validBookName(name) || books.some((x, j) => j !== i && x.name === name)) return false;
    const old = b.name;
    this.mutate(() => {
      b.name = name;
      // recipe tables on the screens follow
      const walk = w => { if (w.type === 'recipe_table' && w.book === old) w.book = name; (w.children || []).forEach(walk); };
      this.st.screens.forEach(s => walk(s.data));
    });
    return true;
  },
  addRecipe(bi) {
    const b = this.recipeBooks()[bi];
    if (!b) return;
    b.recipes = b.recipes || [];
    let n = b.recipes.length + 1;
    while (b.recipes.some(r => r.name === 'Recipe ' + n)) n++;
    this.mutate(() => b.recipes.push({ name: 'Recipe ' + n, values: {} }));
  },
  // text from a cell: as the tag's type ('' removes the value)
  setRecipeValue(bi, ri, tag, text) {
    const b = this.recipeBooks()[bi], r = b && b.recipes[ri];
    if (!r) return;
    const t = ((this.st.project.tags) || []).find(x => x.name === tag), s = String(text).trim();
    this.mutate(() => {
      r.values = r.values || {};
      if (s === '') { delete r.values[tag]; return; }
      if (t && t.type === 'string') r.values[tag] = s;
      else if (t && t.type === 'bool') r.values[tag] = /^(true|1|on)$/i.test(s);
      else r.values[tag] = Number.isFinite(Number(s)) ? Number(s) : s;      // (kept as typed: the problems list says what is wrong)
    });
  },
  // what the runtime would refuse
  recipeProblems() {
    const out = [], tags = (this.st.project && this.st.project.tags) || [];
    const books = this.recipeBooks(), seen = new Set();
    books.forEach((b, bi) => {
      const at = { view: 'recipes', index: bi }, bn = b.name || '';
      if (!this.validBookName(bn)) out.push(Object.assign({ text: 'recipe book "' + bn + '": 1-32 characters, no / \\ : * ? " < > | .' }, at));
      if (seen.has(bn)) out.push(Object.assign({ text: 'recipe book "' + bn + '" is defined twice' }, at));
      seen.add(bn);
      const names = new Set();
      for (const r of Array.isArray(b.recipes) ? b.recipes : []) {
        if (!this.validRecipeName(r.name)) out.push(Object.assign({ text: 'recipe book "' + bn + '": a recipe name is 1 to 32 characters' }, at));
        else if (names.has(r.name)) out.push(Object.assign({ text: 'recipe book "' + bn + '": recipe "' + r.name + '" is defined twice' }, at));
        names.add(r.name);
        for (const [k, v] of Object.entries(r.values || {})) {
          const t = tags.find(x => x.name === k);
          if (!t) continue;
          if (t.type !== 'string' && t.type !== 'bool' && typeof v !== 'number') out.push(Object.assign({ text: 'recipe "' + r.name + '": ' + k + ' is not a number' }, at));
          else if (typeof v === 'number' && ((t.min !== undefined && v < t.min) || (t.max !== undefined && v > t.max)))
            out.push(Object.assign({ text: 'recipe "' + r.name + '": ' + k + ' = ' + v + ' is outside ' + (t.min === undefined ? '' : t.min) + '..' + (t.max === undefined ? '' : t.max) }, at));
        }
      }
    });
    const level = this.st.project && this.st.project.recipes && U.num(this.st.project.recipes.level, 0);
    if (level > 0 && !this.usersOn()) out.push({ text: 'recipes: a level is set, but user management is off (Users tab)', view: 'recipes' });
    // trends need a data log group that exists, and tags that it records
    const groups = (this.st.project && this.st.project.data_log && this.st.project.data_log.groups) || [];
    this.st.screens.forEach((s, si) => {
      const walk = (w, path) => {
        if (w.type === 'trend') {
          const g = groups.find(x => x.name === w.group);
          if (!g) out.push({ text: !w.group ? 'trend: choose a data log group (group), or enter the tags and press "New log group for these tags": it records the tags the trend shows'
            : 'trend: no data log group "' + w.group + '"', screen: si, path });
          else for (const t of Array.isArray(w.tags) ? w.tags : []) {
            const n = typeof t === 'string' ? t : t && t.tag;
            if (n && !(g.tags || []).includes(n)) out.push({ text: 'trend: data log group "' + g.name + '" does not record "' + n + '"', screen: si, path });
          }
        }
        if (w.type === 'bar_chart') {
          const g = groups.find(x => x.name === w.group);
          if (!g) out.push({ text: !w.group ? 'bar_chart: choose a data log group (group), or enter the tag and press "New log group for these tags": it records the tag the chart shows'
            : 'bar_chart: no data log group "' + w.group + '"', screen: si, path });
          else if (!w.tag) out.push({ text: 'bar_chart: no tag', screen: si, path });
          else if (!(g.tags || []).includes(w.tag)) out.push({ text: 'bar_chart: data log group "' + g.name + '" does not record "' + w.tag + '"', screen: si, path });
        }
        (w.children || []).forEach((c, i) => walk(c, path.concat(i)));
      };
      walk(s.data, []);
    });
    // a widget placed partly outside the screen: the device cuts it off, and the screen becomes
    // scrollable. Only what is placed by x / y (not aligned, not in a flex row) on a screen.
    {
      const { w: W, h: H } = this.display();
      this.st.screens.forEach((s, si) => {
        if (!s.data || s.data.popup || s.data.flex) return;
        (s.data.children || []).forEach((w, i) => {
          if (!w || (w.align !== undefined && w.align !== 'top_left')) return;
          const x = w.x === undefined ? 0 : w.x, y = w.y === undefined ? 0 : w.y;
          if (![x, y, w.w, w.h].every(v => typeof v === 'number' && isFinite(v))) return;
          if (x < 0 || y < 0 || x + w.w > W || y + w.h > H)
            out.push({ text: 'reaches outside the screen (' + x + ', ' + y + ', ' + w.w + ' x ' + w.h + ' on ' + W + ' x ' + H + '): the device cuts it off and the screen scrolls', screen: si, path: [i] });
        });
      });
    }
    // a widget a person presses under the corner sign of the runtime (as --check, #722: badge.cpp - the top right, 44 px
    // on a display under 600 px wide, else 48): while a device is away a touch there opens the sign, not the widget
    {
      const p = this.st.project || {}, { w: W } = this.display();
      if (Array.isArray(p.drivers) && p.drivers.length) {
        const side = W < 600 ? 44 : 48, takes = ['button', 'switch', 'checkbox', 'slider', 'arc', 'dropdown', 'roller', 'textarea'];
        // (a screen with a "comm_badge" widget - or a template with one - has the sign there, not in the corner)
        const hasPlace = ch => Array.isArray(ch) && ch.some(w => w && typeof w === 'object' && w.hidden !== true
          && (w.type === 'comm_badge' ? !(w.w < 24) && !(w.h < 24) : hasPlace(w.children)));      // (hidden, or too small for the symbol: no place)
        this.st.screens.forEach((s, si) => {
          if (!s.data || s.data.popup) return;
          if (hasPlace(s.data.children)) return;
          if (this.templateChain(s.data).layers.some(t => hasPlace(t.children))) return;   // (the whole chain: #969)
          (s.data.children || []).forEach((w, i) => {
            if (!w || typeof w !== 'object') return;
            const presses = takes.includes(w.type) || ((w.type === 'numeric_display' || w.type === 'text_display') && w.input === true) || w.type === 'password_display'
              || Object.keys(w).some(k => k.startsWith('on_'));
            if (!presses) return;
            if ((w.x !== undefined && typeof w.x !== 'number') || (w.y !== undefined && typeof w.y !== 'number') || typeof w.w !== 'number' || typeof w.h !== 'number') return;
            const align = w.align === undefined ? 'top_left' : w.align, x = w.x || 0, top = w.y || 0;
            const left = align === 'top_left' ? x : align === 'top_right' ? W - w.w + x : null;
            if (left === null) return;
            if (left < W && left + w.w > W - side && top < side && top + w.h > 0)
              out.push({ advice: true, screen: si, path: [i], text: 'the corner sign of the runtime ("No connection", "Not sent": the top right, ' + side + ' x ' + side
                + ' px) lies over it while a device is away - a touch there opens the sign, not this widget: keep it ' + side + ' px away from the top right corner, or give the sign a place on the screen (a "comm_badge" widget)' });
          });
        });
      }
    }
    // recipe tables need a book that exists
    this.st.screens.forEach((s, si) => {
      const walk = (w, path) => {
        if (w.type === 'recipe_table' && !w.book) out.push({ text: 'recipe table: choose its recipe book (book)', screen: si, path });
        else if (w.type === 'recipe_table' && !books.some(b => b.name === w.book)) out.push({ text: 'recipe table: no recipe book "' + w.book + '"', screen: si, path });
        (w.children || []).forEach((c, i) => walk(c, path.concat(i)));
      };
      walk(s.data, []);
    });
    return out;
  },
  // An item of a recipe book is a tag name, or { "tag", "label", "unit" } (the runtime takes both):
  // the tag it is about, and its label (what the device shows).
  itemTag(it) { return typeof it === 'string' ? it : (it && typeof it === 'object' && typeof it.tag === 'string' ? it.tag : ''); },
  itemTags(b) { return (Array.isArray(b && b.items) ? b.items : []).map(it => this.itemTag(it)); },
  // the items from a comma separated list of tag names: an item already there keeps its label and unit
  setRecipeItems(b, names) {
    this.mutate(() => {
      const old = Array.isArray(b.items) ? b.items : [];
      b.items = names.map(n => old.find(it => typeof it === 'object' && this.itemTag(it) === n) || n);
    });
  },
  recipesCsv(bi) {
    const b = this.recipeBooks()[bi];
    if (!b) return '';
    const cell = v => { let s = v === undefined || v === null ? '' : String(v); if (/^[=+\-@\t\r']/.test(s) && !/^[+-]?\d+(\.\d+)?([eE][+-]?\d+)?$/.test(s)) s = "'" + s; return /[",\n\r]/.test(s) ? '"' + s.replace(/"/g, '""') + '"' : s; };
    const items = this.itemTags(b);
    return [['name'].concat(items).map(cell).join(',')].concat((b.recipes || []).map(r => [r.name].concat(items.map(t => (r.values || {})[t])).map(cell).join(','))).join('\n') + '\n';
  },
  // replace the recipes of a book with lines of a table (first line: name,<tag>...). { count, errors }
  importRecipesCsv(bi, text) {
    const b = this.recipeBooks()[bi], res = { count: 0, errors: [] };
    if (!b) return res;
    const rows = [];
    let row = [], cell = '', q = false;
    const src = String(text || '').replace(/^\uFEFF/, '');
    for (let i = 0; i < src.length; i++) {
      const c = src[i];
      if (q) { if (c === '"' && src[i + 1] === '"') { cell += '"'; i++; } else if (c === '"') q = false; else cell += c; continue; }
      if (c === '"') q = true;
      else if (c === ',' || c === '\t') { row.push(cell); cell = ''; }
      else if (c === '\r') continue;
      else if (c === '\n') { row.push(cell); if (row.some(x => x !== '')) rows.push(row); row = []; cell = ''; }
      else cell += c;
    }
    row.push(cell); if (row.some(x => x !== '')) rows.push(row);
    if (!rows.length || rows[0][0] !== 'name') { res.errors.push('the first line must be: name,<tag>,<tag>...'); return res; }
    const cols = rows[0].slice(1);
    for (const c of cols) if (!this.itemTags(b).includes(c)) res.errors.push('column "' + c + '" is not an item of the book');
    const list = [], names = new Set();
    rows.slice(1).forEach((r, i) => {
      const name = String(r[0] || '').replace(/^'/, '');
      if (!this.validRecipeName(name)) res.errors.push('line ' + (i + 2) + ': a recipe name is 1 to 32 characters');
      else if (names.has(name)) res.errors.push('line ' + (i + 2) + ': recipe "' + name + '" twice');
      names.add(name);
      const values = {};
      cols.forEach((c, ci) => {
        let v = r[ci + 1];
        if (v === undefined || v === '') return;
        v = v.replace(/^'/, '');
        const t = ((this.st.project.tags) || []).find(x => x.name === c);
        if (t && t.type === 'string') values[c] = v;
        else if (t && t.type === 'bool') values[c] = /^(true|1|on)$/i.test(v);
        else if (Number.isFinite(Number(v))) values[c] = Number(v);
        else res.errors.push('line ' + (i + 2) + ': ' + c + ' "' + v + '" is not a number');
      });
      list.push({ name, values });
    });
    if (res.errors.length) return res;
    this.mutate(() => { b.recipes = list; });
    res.count = list.length;
    return res;
  },
});
