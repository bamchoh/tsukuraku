// Property panel for the selected widget / screen. Global `Props`.
'use strict';

const Props = {
  el: null, styleSel: 'style', TRUE_DEFAULT: ['adjustable', 'clickable', 'scrollable', 'enabled', 'ack', 'blink', 'dim', 'wake_on_alarm', 'tls', 'verify', 'no_points', 'send_alarms', 'comm_warning', 'comm_alarm', 'procedure', 'shelve_on_hold'],

  init() { this.el = document.getElementById('props'); },

  // ---- generic editors ---------------------------------------------------
  // fk = focus key, used by App.refresh() to restore the focus after a rebuild
  setVal(obj, k, v) {
    // (flex switched on: the children's align / x / y stay in the file but the layout places them by order - say so)
    const ign = k === 'flex' && v && !obj.flex ? M.flexIgnores(obj) : 0;
    M.mutate(() => { if (v === undefined || v === '' || v === null) delete obj[k]; else obj[k] = v; });
    if (ign) App.toast(I18N.f('{0} widget(s) in it have a place (align / x / y) that the flex layout ignores: it places them by their order', ign), 5000);
  },

  // Editing shows on the canvas while typing or dragging in a colour picker, not only when
  // the field is left. The property panel itself is not rebuilt meanwhile (the field would
  // lose the cursor); one undo step covers the whole edit.
  //   live(...)    while the value changes (v undefined = not a usable value yet: ignored)
  //   commit(...)  when the edit is finished
  live(state, obj, k, v) {
    if (v === undefined) return;
    if (!state.on) { M.pushUndo(); state.on = true; M.st.dirty = true; App.toolbar(); }
    if (v === '' || v === null) delete obj[k]; else obj[k] = v;
    Canvas.render();
  },
  commit(state, obj, k, v) {
    if (!state.on) { this.setVal(obj, k, v); return; }
    state.on = false;
    if (v === undefined || v === '' || v === null) delete obj[k]; else obj[k] = v;
    M.st.dirty = true;
    App.refresh();
  },

  editor(obj, k, f, fk) {
    const t = f.t || 'text', v = obj[k];
    const attrs = { dataset: { fk: fk + '.' + k } };
    // An empty field means "the default": say what that is, in the field itself (it was only in
    // the tooltip: "... (default 30, 0 = keep forever)"). The default is the table's (schema.js "d"); a hint that
    // states one (a page whose keys are not in the table yet: users) is read as before.
    const dflt = f.hint && /default ([^,;)]+)/.exec(f.hint);
    if (f.d !== undefined && typeof f.d !== 'boolean' && f.d !== '') attrs.placeholder = String(f.d);
    else if (dflt) attrs.placeholder = dflt[1].trim();
    const st = { on: false };                       // the state of a live edit of this field
    switch (t) {
      case 'number': {
        // letters in a number field: the browser calls them '' - that is not "cleared" (the widget jumped
        // to 0): the value is left as it was
        const num = s => (s === '' ? '' : isNaN(Number(s)) ? undefined : Number(s));
        // (the range of the table: the arrows of the field stay inside it, and a value outside is marked)
        if (typeof f.min === 'number') attrs.min = f.min;
        if (typeof f.max === 'number') attrs.max = f.max;
        return U.el('input', Object.assign(attrs, { type: 'number', step: 'any', value: v === undefined ? '' : v,
          oninput: e => { if (!(e.target.validity && e.target.validity.badInput)) this.live(st, obj, k, num(e.target.value)); },
          onchange: e => {
            if (e.target.validity && e.target.validity.badInput) {
              e.target.value = obj[k] === undefined ? '' : obj[k];
              App.toast(I18N.t('Not a number: left as it was'), 2500);
              if (st.on) this.commit(st, obj, k, obj[k]);
              return;
            }
            this.commit(st, obj, k, e.target.value === '' ? undefined : Number(e.target.value));
          } }));
      }
      case 'bool': {
        // undefined means true for these keys; an alarm can be shelved by default unless it is critical (as the runtime)
        const dflt = this.TRUE_DEFAULT.includes(k) || (k === 'shelvable' && !/^critical$/i.test(String(obj.severity || '')));
        return U.el('input', Object.assign(attrs, { type: 'checkbox', checked: v === undefined ? dflt : !!v,
          onchange: e => this.setVal(obj, k, e.target.checked ? (dflt ? undefined : true) : (dflt ? false : undefined)) }));
      }
      case 'select': {
        const o = f.o || [];
        // (f.conv: the value as the file keeps it - one change handler, so one undo step. f.vin: the choice its values are
        // named in, when a value means another thing there. f.empty: what no value means - a value of the choice, or a text)
        const s = U.el('select', Object.assign(attrs, { onchange: e => this.setVal(obj, k, f.conv ? f.conv(e.target.value) : e.target.value) }));
        const none = f.empty && I18N.value(f.empty, f.vin) !== String(f.empty) ? I18N.value(f.empty, f.vin) : I18N.t(f.empty || '(default)');
        for (const opt of o) s.append(U.el('option', { value: opt, selected: String(v === undefined ? '' : v) === String(opt) }, opt === '' ? none : I18N.value(opt, f.vin)));
        if (v !== undefined && !o.map(String).includes(String(v))) s.append(U.el('option', { value: v, selected: true }, v));
        return s;
      }
      case 'font': {
        // (a number in the file: the select gave "14")
        return this.editor(obj, k, { t: 'select', o: [''].concat(M.fontSizes()), conv: x => (x === '' ? undefined : Number(x)) }, fk);
      }
      case 'anim': return this.editor(obj, k, { t: 'select', o: [''].concat(SCHEMA.anims) }, fk);
      case 'screen': return this.editor(obj, k, { t: 'select', o: [''].concat(M.screenNames()) }, fk);
      case 'script': return this.editor(obj, k, { t: 'select', o: [''].concat(M.scriptNames()), empty: '(inline code)' }, fk);
      case 'code': return U.el('textarea', Object.assign(attrs, { rows: 3, class: 'mono code', spellcheck: false, placeholder: 'Lua, e.g.  tag.count = tag.count + 1',
        value: Array.isArray(v) ? v.join('\n') : (v || ''), onkeydown: U.tabKey, onchange: e => this.setVal(obj, k, e.target.value) }));
      case 'loggroup': {
        const p = M.st.project, names = ((p && p.data_log && p.data_log.groups) || []).map(g => g.name).filter(Boolean);
        const s = U.el('select', Object.assign(attrs, { onchange: e => this.setVal(obj, k, e.target.value || undefined) }));
        s.append(U.el('option', { value: '' }, '-'));
        for (const n of names) s.append(U.el('option', { value: n, selected: v === n }, n));
        if (v && !names.includes(v)) s.append(U.el('option', { value: v, selected: true }, v + ' (?)'));
        return s;
      }
      case 'recipebook': {
        const names = M.recipeBooks().map(b => b.name);
        const s = U.el('select', Object.assign(attrs, { onchange: e => this.setVal(obj, k, e.target.value || undefined) }));
        s.append(U.el('option', { value: '' }, '-'));
        for (const n of names) s.append(U.el('option', { value: n, selected: v === n }, n));
        if (v && !names.includes(v)) s.append(U.el('option', { value: v, selected: true }, v + ' (?)'));
        return s;
      }
      case 'tag': return this.withAddTag(U.el('input', Object.assign(attrs, { type: 'text', list: 'dl-tags', value: v === undefined ? '' : v, placeholder: 'tag',
        onchange: e => this.setVal(obj, k, e.target.value.trim()) })), v, f.mapRow, /^w:/.test(String(fk)));
      case 'size': {
        // a width or a height: pixels (not below 0), "50%", "content" or "full"; anything else is not taken
        const size = s => (s === '' ? '' : /^\d+(\.\d+)?$/.test(s) ? Number(s) : /^(\d+(\.\d+)?%|content|full)$/.test(s) ? s : undefined);
        return U.el('input', Object.assign(attrs, { type: 'text', value: v === undefined ? '' : v, placeholder: 'px / 50% / content',
          oninput: e => this.live(st, obj, k, size(e.target.value.trim())),
          onchange: e => {
            const s = e.target.value.trim(), got = size(s);
            if (got === undefined) {
              e.target.value = obj[k] === undefined ? '' : obj[k];
              App.toast(I18N.t('A size is pixels (0 or more), 50%, content or full: left as it was'), 3000);
              if (st.on) this.commit(st, obj, k, obj[k]);
              return;
            }
            this.commit(st, obj, k, got === '' ? undefined : got);
          } }));
      }
      case 'pivot': {
        // the point it turns around: pixels (also below 0) or a percent ("50%"); anything else is not taken
        const pivot = s => (s === '' ? '' : /^[-+]?(\d+\.?\d*|\.\d+)$/.test(s) ? Number(s) : /^[-+]?(\d+\.?\d*|\.\d+)%$/.test(s) ? s : undefined);
        return U.el('input', Object.assign(attrs, { type: 'text', value: v === undefined ? '' : v, placeholder: '50%',
          oninput: e => this.live(st, obj, k, pivot(e.target.value.trim())),
          onchange: e => {
            const got = pivot(e.target.value.trim());
            if (got === undefined) {
              e.target.value = obj[k] === undefined ? '' : obj[k];
              App.toast(I18N.t('A pivot is pixels or a percent (50%): left as it was'), 3000);
              if (st.on) this.commit(st, obj, k, obj[k]);
              return;
            }
            this.commit(st, obj, k, got === '' ? undefined : got);
          } }));
      }
      case 'color': {
        const usable = s => (s === '' ? '' : /^#([0-9a-f]{3}|[0-9a-f]{6})$/i.test(s) ? s : undefined);   // names are applied when the field is left
        const txt = U.el('input', Object.assign(attrs, { type: 'text', class: 'color-text', value: v === undefined ? '' : v, placeholder: '#rrggbb / red',
          oninput: e => { const c = usable(e.target.value.trim()); this.live(st, obj, k, c); if (c) sw.value = U.hex6(c, '#808080'); },
          onchange: e => {
            // what the device cannot draw is not taken (navy, #12, rgb(255,0,0) were kept: the device drew its own colour)
            const c = e.target.value.trim();
            if (!U.colorOk(c, k)) {
              e.target.value = obj[k] === undefined ? '' : obj[k];
              this.live(st, obj, k, obj[k]);
              App.toast(I18N.f('"{0}" is not a colour the device draws: #rrggbb, #rgb or a palette name (red, blue_grey, ...). Left as it was', c), 4500);
              return;
            }
            this.commit(st, obj, k, c);
          } }));
        const sw = U.el('input', { type: 'color', value: U.hex6(v, '#808080'),
          oninput: e => { txt.value = e.target.value; this.live(st, obj, k, e.target.value); },
          onchange: e => this.commit(st, obj, k, e.target.value) });
        return U.el('span', { class: 'color-ed' }, sw, txt);
      }
      // a text of several lines, kept as one string (the body of a mail)
      case 'longtext': return U.el('textarea', Object.assign(attrs, { rows: 4, value: v === undefined ? '' : String(v), placeholder: f.placeholder || '',
        onchange: e => this.setVal(obj, k, e.target.value === '' ? undefined : e.target.value) }));
      case 'lines': return U.el('textarea', Object.assign(attrs, { rows: 3, value: Array.isArray(v) ? v.join('\n') : (v || ''),
        onchange: e => { const a = e.target.value.split('\n').filter(s => s !== ''); this.setVal(obj, k, a.length ? a : undefined); } }));
      case 'csv': return U.el('input', Object.assign(attrs, { type: 'text', value: Array.isArray(v) ? v.join(', ') : (v || ''), placeholder: f.placeholder ? I18N.t(f.placeholder) : 'a, b, c',
        onchange: e => { const a = e.target.value.split(',').map(s => s.trim()).filter(Boolean); this.setVal(obj, k, a.length ? a : undefined); } }));
      case 'points': return U.el('textarea', Object.assign(attrs, { rows: 3, value: Array.isArray(v) ? v.map(p => p.join(',')).join('\n') : '', placeholder: 'x,y per line',
        onchange: e => { const a = e.target.value.split('\n').map(l => l.split(',').map(Number)).filter(p => p.length >= 2 && !p.some(isNaN)); this.setVal(obj, k, a.length ? a : undefined); } }));
      // dashes: "6 4" (spaces or commas) <-> [6, 4]; empty removes the key
      case 'dash': return U.el('input', Object.assign(attrs, { type: 'text', value: Array.isArray(v) ? v.join(' ') : '', placeholder: '6 4',
        onchange: e => { const a = e.target.value.split(/[\s,]+/).filter(Boolean).map(Number); this.setVal(obj, k, a.length && !a.some(x => isNaN(x) || x < 0) ? a : undefined); } }));
      case 'image': {
        const txt = U.el('input', Object.assign(attrs, { type: 'text', value: v === undefined ? '' : v, placeholder: 'assets/img.png', onchange: e => this.setVal(obj, k, e.target.value.trim()) }));
        const btn = U.el('button', { class: 'mini', title: 'choose an image: PNG, JPEG, BMP or GIF (copied into the project)', onclick: async () => { const rel = await App.pickImage(); if (rel) this.setVal(obj, k, rel); } }, '…');
        return U.el('span', { class: 'with-btn' }, txt, btn);
      }
      case 'cond': return this.condEditor(v, nv => this.setVal(obj, k, nv), fk + '.' + k);
      case 'tagvalues': return this.tagValuesEditor(obj, k, fk + '.' + k);
      case 'json': return U.el('textarea', Object.assign(attrs, { rows: 4, value: v === undefined ? '' : JSON.stringify(v),
        onchange: e => { try { this.setVal(obj, k, e.target.value.trim() === '' ? undefined : U.parseJson(e.target.value)); } catch (err) { App.toast('JSON: ' + err.message); } } }));
      default: {
        if (f.list) attrs.list = f.list;   // (suggestions: the functions of a call ...)
        const inp = U.el('input', Object.assign(attrs, { type: 'text', value: v === undefined ? '' : v, placeholder: f.placeholder ? I18N.t(f.placeholder) : attrs.placeholder,
          oninput: e => this.live(st, obj, k, e.target.value), onchange: e => this.commit(st, obj, k, f.forTag !== undefined ? M.valueForTag(f.forTag, e.target.value) : e.target.value) }));
        // a text "@id" of the texts table: what it shows in the canvas's language, under the field (the field is the id)
        const link = k === 'text' && M.linkedText(v);
        if (!link) return inp;
        return U.el('span', { class: 'text-id' }, inp, U.el('span', { class: 'dim', title: I18N.f('Text "{0}" in {1} - the Texts page has every language', link.id, link.lang) },
          link.value ? link.lang + ': ' + link.value : I18N.f('{0}: no text yet', link.lang)));
      }
    }
  },

  // A condition, as "when" of an animation or a transfer is written: empty (always), a tag (while it is true / not 0),
  // or a tag compared with a value or with another tag ("{tag}"), maybe inverted - "run", or
  // { "tag": "mode", "eq": 2, "invert": true }. write(v) gets the new value (undefined: no condition).
  condEditor(v, write, fk) {
    const tag = typeof v === 'string' ? v : (v && typeof v === 'object' ? v.tag || '' : '');
    const op = v && typeof v === 'object' ? (SCHEMA.bindOps.find(o => o && v[o] !== undefined) || '') : '';
    const val = op ? v[op] : undefined, inv = !!(v && typeof v === 'object' && v.invert);
    const make = (t, o, x, i) => {
      if (!t) return undefined;
      if (!o && !i) return t;
      const c = { tag: t };
      if (o) c[o] = x === undefined || x === '' ? 0 : x;
      if (i) c.invert = true;
      return c;
    };
    const parse = s => { const m = /^\{(.+)\}$/.exec(s); return m ? { tag: m[1].trim() } : /^-?\d+(\.\d+)?$/.test(s) ? Number(s) : s; };
    const tagIn = U.el('input', { type: 'text', list: 'dl-tags', value: tag, placeholder: I18N.t('always'), dataset: { fk },
      onchange: e => write(make(e.target.value.trim(), op, val, inv)) });
    if (!tag) return U.el('div', { class: 'cond-ed' }, tagIn);
    const opSel = U.el('select', { dataset: { fk: fk + '.op' }, onchange: e => write(make(tag, e.target.value, val, inv)) });
    for (const o of SCHEMA.bindOps) opSel.append(U.el('option', { value: o, selected: o === op }, o === '' ? I18N.t('(truthy)') : I18N.value(o)));
    const valIn = U.el('input', { type: 'text', disabled: !op, value: val === undefined ? '' : (val && typeof val === 'object' ? '{' + (val.tag || '') + '}' : val),
      placeholder: 'value or {tag}', dataset: { fk: fk + '.value' }, onchange: e => write(make(tag, op, parse(e.target.value.trim()), inv)) });
    const invBox = U.el('label', { class: 'cond-inv', title: I18N.t('true while the condition does NOT hold') },
      U.el('input', { type: 'checkbox', checked: inv, dataset: { fk: fk + '.invert' }, onchange: e => write(make(tag, op, val, e.target.checked)) }), I18N.t('Invert'));
    return U.el('div', { class: 'cond-ed' }, tagIn, U.el('div', { class: 'cond-line' }, opSel, valIn, invBox));
  },

  // { "tag": value, ... } (the "set" of a popup action): a line per tag - the tag (from the list of tags), the value, x -
  // and "+ value". The value is taken as the tag takes it (M.tagValue: true / false, a number, a text). Empty: no key.
  tagValuesEditor(obj, k, fk) {
    const cur = () => (obj[k] && typeof obj[k] === 'object' && !Array.isArray(obj[k])) ? obj[k] : {};
    const write = o => M.mutate(() => { if (Object.keys(o).length) obj[k] = o; else delete obj[k]; });
    const shown = v => (v === undefined || v === null) ? '' : typeof v === 'object' ? JSON.stringify(v) : String(v);
    const rows = Object.keys(cur()).map((tag, i) => U.el('div', { class: 'tv-row' },
      U.el('input', { type: 'text', class: 'tv-tag', list: 'dl-tags', value: tag, placeholder: 'tag', title: I18N.t('tag'), dataset: { fk: fk + '.' + i + '.tag' },
        onchange: e => { const n = e.target.value.trim(), o = Object.assign({}, cur()); if (!n) { delete o[tag]; write(o); } else write(M.renameKey(o, tag, n)); } }),
      U.el('input', { type: 'text', class: 'tv-val', value: shown(cur()[tag]), placeholder: I18N.t('value'), title: I18N.t('value'), dataset: { fk: fk + '.' + i + '.value' },
        onchange: e => { const o = Object.assign({}, cur()); o[tag] = M.tagValue(tag, e.target.value); write(o); } }),
      U.el('button', { class: 'mini danger', title: I18N.t('remove'), onclick: () => { const o = Object.assign({}, cur()); delete o[tag]; write(o); } }, '×')));
    const add = U.el('button', { class: 'mini', dataset: { fk: fk + '.add' }, title: I18N.t('a tag and the value it gets before the popup opens'),
      onclick: () => {
        const o = Object.assign({}, cur()), name = M.tagNames().find(n => !(n in o));
        if (name === undefined && '' in o) return;
        const t = ((M.st.project && M.st.project.tags) || []).find(x => x && x.name === name);
        o[name || ''] = !t ? 0 : t.type === 'bool' ? true : t.type === 'string' ? '' : 0;
        write(o);
      } }, '+ value');
    return U.el('div', { class: 'tv-ed' }, ...rows, add);
  },

  // label: a property key or a fixed text. It is shown by its display name in the chosen
  // language; the tooltip then names the key (what is written in the project files).
  // x and y on one line, w and h on one line (four lines pushed the style out of view), the rest as usual
  placeRows(w, common, fk) {
    const f = k => common.find(c => c.k === k), half = k => U.el('span', { class: 'half', title: I18N.named(k) ? k : '' },
      U.el('label', null, I18N.label(k)), this.editor(w, k, f(k), fk));
    const rows = [];
    if (f('x') && f('y')) rows.push(U.el('div', { class: 'row pair' }, half('x'), half('y')));
    if (f('w') && f('h')) rows.push(U.el('div', { class: 'row pair' }, half('w'), half('h')));
    return rows.concat(this.fields(w, common.filter(c => !['x', 'y', 'w', 'h'].includes(c.k)), fk));
  },
  // (f: the field - what the table says of it, its default and range, is a line of the tooltip)
  row(label, input, hint, f) {
    const tip = [I18N.named(label) ? (f && f.k && f.label === label ? f.k : label) : '', hint ? I18N.t(hint) : '', this.specLine(f)].filter(Boolean).join('\n');
    return U.el('div', { class: 'row', title: tip }, U.el('label', null, I18N.label(label)), input);
  },
  // "default 50 · 1 .. 500 ms" of a field, from the table (schema.js); '' when it says nothing
  specLine(f) { return f && typeof f === 'object' ? SCHEMA.specText(f, w => I18N.t(w)) : ''; },
  // A project page's fields with what the table says of their keys (schema.js values: SCHEMA.spec) - the default,
  // the range, the values. place: 'mail', 'alarms.items' ... The field's own k / t / hint stay.
  withSpecs(place, defs) { return defs.map(f => Object.assign({}, SCHEMA.spec(place, f.k), f)); },
  fields(obj, defs, fk) {
    return defs.map(f => f.t === 'list' ? this.listEditor(obj, f, fk) : f.t === 'map' ? this.mapEditor(obj, f, fk) : f.t === 'cells' ? this.cellsEditor(obj, f, fk)
      : f.t === 'actions' ? U.el('div', { class: 'list-actions' }, U.el('div', { class: 'row', title: f.k + (f.hint ? '\n' + I18N.t(f.hint) : '') }, U.el('label', null, I18N.label(f.label || f.k)), U.el('span', { class: 'dim' }, I18N.t(f.hint || ''))),
          ...this.actionCards(obj, f.k, fk + '.' + f.k))
      : this.row(f.label || f.k, this.editor(obj, f.k, f, fk), f.hint, f));
  },

  // ---- properties that are lists and tables ------------------------------
  // { k, t: 'list', fields: [...], item: {...} | () => ({...}), wrap: 'title', max }: a list of objects, one line of
  // small editors per item. "wrap": an item may also be written as a bare value (a column of a table as
  // its title); it becomes an object when one of its other fields is filled in (with "bare": only then).
  listEditor(obj, f, fk) {
    const list = Array.isArray(obj[f.k]) ? obj[f.k] : [];
    const holder = i => new Proxy({}, {
      get: (t, k) => { const it = list[i]; return it && typeof it === 'object' ? it[k] : (f.wrap && k === f.wrap ? it : undefined); },
      // (f.bare: a bare item stays bare while only its wrapped field is set - a trend line that is only a tag name stays "temp")
      set: (t, k, v) => { const it = list[i]; if (it && typeof it === 'object') it[k] = v; else if (f.bare && k === f.wrap) list[i] = v; else list[i] = f.wrap && k !== f.wrap && it !== undefined && it !== null && it !== '' ? { [f.wrap]: it, [k]: v } : { [k]: v }; return true; },
      deleteProperty: (t, k) => { const it = list[i]; if (it && typeof it === 'object') delete it[k]; else if (f.wrap && k === f.wrap) list[i] = ''; return true; },
    });
    const one = (i, sf) => { const e = this.editor(holder(i), sf.k, sf, fk + '.' + f.k + '.' + i); e.title = [I18N.label(sf.label || sf.k), sf.hint ? I18N.t(sf.hint) : '', this.specLine(sf)].filter(Boolean).join('\n');
      if (e.placeholder !== undefined && !e.placeholder) e.placeholder = I18N.label(sf.label || sf.k); return e; };
    const upDel = i => [
      U.el('button', { class: 'mini', title: 'Move up', disabled: i === 0, dataset: { fk: fk + '.' + f.k + '.' + i + '.up' }, onclick: () => M.mutate(() => { list.splice(i - 1, 0, list.splice(i, 1)[0]); }) }, '↑'),
      U.el('button', { class: 'mini danger', title: 'Remove', dataset: { fk: fk + '.' + f.k + '.' + i + '.del' }, onclick: () => M.mutate(() => { list.splice(i, 1); if (!list.length) delete obj[f.k]; }) }, '×')];
    // f.form: each item as a small form, a label per field (an item with many settings: an upload)
    const formRows = () => list.map((it, i) => U.el('div', { class: 'list-form' },
      U.el('div', { class: 'row sub list-item' }, U.el('span', { class: 'grow list-form-name' }, String((it && it.name) || '#' + (i + 1))), ...upDel(i)),
      ...this.fields(holder(i), f.fields, fk + '.' + f.k + '.' + i)));
    // (a field marked "below" gets a line of its own under the item: a text that is long)
    const rows = f.form ? formRows() : list.map((it, i) => [U.el('div', { class: 'row sub list-item' },
      ...f.fields.filter(sf => !sf.below).map(sf => one(i, sf)),
      U.el('button', { class: 'mini', title: 'Move up', disabled: i === 0, dataset: { fk: fk + '.' + f.k + '.' + i + '.up' }, onclick: () => M.mutate(() => { list.splice(i - 1, 0, list.splice(i, 1)[0]); }) }, '↑'),
      U.el('button', { class: 'mini danger', title: 'Remove', dataset: { fk: fk + '.' + f.k + '.' + i + '.del' }, onclick: () => M.mutate(() => { list.splice(i, 1); if (!list.length) delete obj[f.k]; }) }, '×')),
      ...f.fields.filter(sf => sf.below).map(sf => U.el('div', { class: 'row sub list-item list-below' }, one(i, sf)))]).flat();
    const full = f.max !== undefined && list.length >= f.max;
    const add = U.el('button', { class: 'mini', disabled: full, dataset: { fk: fk + '.' + f.k + '.add' }, onclick: () => M.mutate(() => {
      if (!Array.isArray(obj[f.k])) obj[f.k] = [];
      obj[f.k].push(typeof f.item === 'function' ? f.item(obj) : U.clone(f.item || {}));
    }) }, '+');
    const head = U.el('div', { class: 'row', title: f.k + (f.hint ? '\n' + I18N.t(f.hint) : '') }, U.el('label', null, I18N.label(f.label || f.k)),
      U.el('span', { class: 'dim list-head' }, f.form ? '' : f.fields.filter(sf => !sf.below).map(sf => I18N.label(sf.label || sf.k)).join(' / ')), add);
    return U.el('div', { class: 'list-editor', dataset: { list: f.k } }, head, ...rows);
  },

  // { k, t: 'map', keys: obj => [...], vt: 'text' | 'number' }: an object with a value for each of a few known
  // keys (the title of each column of a log view). The object exists only while it holds something.
  mapEditor(obj, f, fk) {
    const holder = new Proxy({}, {
      get: (t, k) => (obj[f.k] && typeof obj[f.k] === 'object' ? obj[f.k] : {})[k],
      set: (t, k, v) => { if (!obj[f.k] || typeof obj[f.k] !== 'object') obj[f.k] = {}; obj[f.k][k] = v; return true; },
      deleteProperty: (t, k) => { if (obj[f.k] && typeof obj[f.k] === 'object') { delete obj[f.k][k]; if (!Object.keys(obj[f.k]).length) delete obj[f.k]; } return true; },
    });
    const have = obj[f.k] && typeof obj[f.k] === 'object' ? Object.keys(obj[f.k]) : [];
    const keys = [...new Set((f.keys ? f.keys(obj) : []).concat(have))];        // (also what the file holds beyond them)
    const rows = keys.map(k => U.el('div', { class: 'row sub map-item' }, U.el('label', { class: 'dim', title: I18N.named(k) ? k : '' }, document.createTextNode(I18N.label(k))), this.editor(holder, k, { t: f.vt || 'text' }, fk + '.' + f.k)));
    return U.el('details', { class: 'sec map-editor', open: have.length > 0, dataset: { map: f.k }, title: f.k + (f.hint ? '\n' + I18N.t(f.hint) : '') },
      U.el('summary', null, I18N.label(f.label || f.k) + (have.length ? ' ●' : '')), U.el('div', { class: 'sec-body' }, ...rows));
  },

  // { k: 'rows', t: 'cells' }: the cells of a table, edited as a grid in a dialog (one line of text per cell:
  // M.cellToText). The columns come from "columns" and from the longest row.
  cellsEditor(obj, f, fk) {
    const rows = Array.isArray(obj[f.k]) ? obj[f.k] : [];
    const count = rows.length + ' × ' + Math.max(Array.isArray(obj.columns) ? obj.columns.length : 0, ...rows.map(r => Array.isArray(r) ? r.length : 0), 0);
    const btn = U.el('button', { class: 'mini', dataset: { fk: fk + '.' + f.k + '.edit' }, onclick: () => this.openCells(obj, f) }, 'Edit cells…');
    return this.row(f.label || f.k, U.el('span', { class: 'with-btn' }, U.el('span', { class: 'dim' }, document.createTextNode(count)), btn), f.hint);
  },
  openCells(obj, f) {
    const title = c => c && typeof c === 'object' ? (c.title === undefined ? '' : String(c.title)) : (c === undefined || c === null ? '' : String(c));
    const src = Array.isArray(obj[f.k]) ? obj[f.k] : [];
    let ncol = Math.max(Array.isArray(obj.columns) ? obj.columns.length : 0, ...src.map(r => Array.isArray(r) ? r.length : 0), 1);
    // the grid being edited: a text per cell, or the cell itself when the grid cannot write it as a text
    let grid = src.map(r => Array.from({ length: ncol }, (_, i) => { const c = Array.isArray(r) ? r[i] : undefined; return M.cellEditable(c) ? { text: M.cellToText(c) } : { keep: c }; }));
    const body = U.el('div', { class: 'cells-dialog' });
    const draw = () => {
      body.innerHTML = '';
      const table = U.el('table', { class: 'cells' });
      table.append(U.el('tr', null, U.el('th', null, ''), ...Array.from({ length: ncol }, (_, i) => U.el('th', null, document.createTextNode(title((obj.columns || [])[i]) || String(i + 1)))), U.el('th', null, '')));
      grid.forEach((row, r) => table.append(U.el('tr', null, U.el('td', { class: 'dim' }, document.createTextNode(String(r + 1))),
        ...row.map((cell, c) => U.el('td', null, 'keep' in cell
          ? U.el('input', { type: 'text', disabled: true, value: JSON.stringify(cell.keep), title: 'This cell is kept as it is (edit it as JSON in the project file)' })
          : U.el('input', { type: 'text', value: cell.text, dataset: { rc: r + ',' + c }, list: 'dl-tag-cells', oninput: e => { cell.text = e.target.value; } }))),
        U.el('td', null, U.el('button', { class: 'mini danger', title: 'Remove this row', dataset: { delrow: r }, onclick: () => { grid.splice(r, 1); draw(); } }, '×')))));
      const tools = U.el('div', { class: 'cells-tools' },
        U.el('button', { class: 'mini', dataset: { act: 'addrow' }, onclick: () => { grid.push(Array.from({ length: ncol }, () => ({ text: '' }))); draw(); } }, '+ row'),
        U.el('button', { class: 'mini', dataset: { act: 'addcol' }, disabled: ncol >= 32, onclick: () => { ncol++; grid.forEach(row => row.push({ text: '' })); draw(); } }, '+ column'),
        U.el('button', { class: 'mini', dataset: { act: 'delcol' }, disabled: ncol <= 1, onclick: () => { ncol--; grid.forEach(row => row.pop()); draw(); } }, '− column'));
      // the tags of the project, ready to pick as "{tag}"
      const dl = U.el('datalist', { id: 'dl-tag-cells' }, ...M.tagNames().map(n => U.el('option', { value: '{' + n + '}' })));
      body.append(table, tools, dl, U.el('div', { class: 'hint' },
        'A cell is a text, or a tag in braces: {count}  ·  with a format: {temp|%.1f C}  ·  with a text per value: {state|0=Stop,1=Run,*=?} (* = any other value). The titles and widths of the columns are set under "columns".'));
    };
    draw();
    App.modal({ title: 'Table cells', body, buttons: [{ label: 'Cancel' }, { label: 'OK', primary: true, onclick: () => {
      M.mutate(() => {
        const out = grid.map(row => { const cells = row.map(cell => 'keep' in cell ? cell.keep : M.textToCell(cell.text));
          while (cells.length && (cells[cells.length - 1] === '' || cells[cells.length - 1] === undefined || cells[cells.length - 1] === null)) cells.pop();      // (a short row is a short row)
          return cells; });
        if (out.length) obj[f.k] = out; else delete obj[f.k];
        // a column that was taken away takes its title with it
        if (Array.isArray(obj.columns) && obj.columns.length > ncol) obj.columns.length = ncol;
      });
    } }] });
  },
  section(title, open, ...body) { return U.el('details', { open: open !== false, class: 'sec' }, U.el('summary', null, I18N.t(title)), U.el('div', { class: 'sec-body' }, ...body)); },

  // ---- panel -------------------------------------------------------------
  changeType(path, type) {
    const dropped = M.changeType(path, type);
    if (dropped === null) { App.toast('A widget with widgets in it can only become a panel', 3500); this.render(); return; }
    if (dropped.length) App.toast(I18N.f('The new type has no: {0} (taken out; Undo puts it back)', dropped.join(', ')), 5000);
  },
  // A tag field with a name the project has no tag of: "+" beside it makes the tag, of the type its uses ask for (as the
  // problems list does) - or, in a row of a driver's map (mapRow: { driver, row }), of the type the row says; that row
  // already connects it (round 6 M7: it was int, and the toast sent the user to the Tags tab, over the row).
  // uses (a field of a widget): a tag of the list gets a button with the number of places that use it, which lists them
  // (as in the Tags tab; there was no way from a widget to where else its tag is used)
  withAddTag(input, name, mapRow, uses) {
    const n = typeof name === 'string' ? name.trim() : '';
    if (!n || /^sys\./.test(n)) return input;
    if (M.tagNames().includes(n)) {
      if (!uses) return input;
      // (counted once for a drawing of the page, not once per field: forgotten when the drawing is done)
      if (!this.usesNow) { this.usesNow = M.tagUses(); setTimeout(() => { this.usesNow = null; }, 0); }
      const here = this.usesNow.get(n);
      if (!here) return input;
      return U.el('span', { class: 'inline tag-add' }, input,
        U.el('button', { class: 'mini tag-uses', title: 'Show where this tag is used', onclick: () => App.usesDialog(n) }, String(here.length)));
    }
    const add = U.el('button', { class: 'mini', title: I18N.f('Add tag "{0}"', n), onclick: e => {
      const type = M.newTagType(n, mapRow), at = e.currentTarget.getBoundingClientRect();
      M.addNamedTag(n, type);
      if (mapRow) App.toast(I18N.f('Tag "{0}" was added ({1}), connected by this row', n, type), 4000, at);
      else App.toast(I18N.f('Tag "{0}" was added ({1}). To connect it to a device, map it in the Drivers tab', n, type), 4000);
    } }, '+');
    // (a misspelled name: the tag it is close to, as the list of problems offers it. #1002)
    const to = M.closeTag(n);
    const use = to ? U.el('button', { class: 'mini tag-close', title: I18N.f('Use "{0}"', to), onclick: () => { input.value = to; input.dispatchEvent(new Event('change')); } }, '→ ' + to) : null;
    return U.el('span', { class: 'inline tag-add' }, input, use, add);
  },
  render() {
    const el = this.el; el.innerHTML = '';
    const path = M.st.sel, w = path ? M.get(path) : null;
    if (!w) { el.append(U.el('div', { class: 'hint' }, I18N.t('Select a widget on the canvas or in the tree.'))); return; }
    const sels = M.selection();
    if (sels.length > 1) { this.renderSeveral(el, sels); return; }
    const isRoot = path.length === 0, fk = 'w:' + U.pathStr(path);
    const common = SCHEMA.common.map(f => f.k === 'align' ? Object.assign({}, f, { o: SCHEMA.aligns }) : f);

    if (isRoot) {
      const name = U.el('input', { type: 'text', value: w.name || '', dataset: { fk: fk + '.name' }, onchange: e => { if (!App.screenNameOk(e.target.value)) { App.doRefresh(); return; } if (!M.renameScreen(M.st.cur, e.target.value)) { App.toast('name already used or invalid'); App.doRefresh(); } } });
      el.append(U.el('div', { class: 'props-head' }, I18N.t('Screen')));
      el.append(this.section('Screen', true, this.row('name', name), ...this.fields(w, [{ k: 'scrollable', t: 'bool' },
        { k: 'level', t: 'number', hint: 'minimum user level to open this screen (0 / empty = everybody); the login screen is shown first. Needs users (Users tab)' },
        { k: 'popup', t: 'bool', hint: 'shown over the current screen by the action "popup" (closed by "close", "back" or a screen change), never as a screen of its own' },
        { k: 'template', t: 'select', o: [''].concat(M.st.screens.map(s => s.data).filter(s => s !== w && !s.popup).map(s => s.name)), empty: '(none)',
          hint: 'this screen is built on another one: the widgets of that screen (a header, a navigation) come first, the widgets of this screen on top. Change the template and every screen that uses it follows' }], fk)));
      if (w.template !== undefined) el.append(this.mapEditor(w, { k: 'template_args', t: 'map', keys: s => M.templatePlaceholders(s),
        hint: 'what this screen puts where the template has ${name} in a text (a title ...). ${screen} is the name of the screen' }, fk));
      if (w.popup) el.append(this.section('Popup', true, ...this.fields(w, [{ k: 'w', t: 'size' }, { k: 'h', t: 'size' }, { k: 'align', t: 'select', o: SCHEMA.aligns },
        { k: 'x', t: 'number' }, { k: 'y', t: 'number' }, { k: 'dim', t: 'bool', hint: 'darken the screen below (it cannot be touched either way)' }], fk)));
      el.append(this.section('Layout (flex)', false, ...this.fields(w, SCHEMA.flex.filter(f => f.k !== 'flex_grow'), fk)));
      el.append(this.styleSection(w, fk));
      return;
    }

    const type = w.type || 'panel', sch = SCHEMA.types[type] || { props: [] };
    // (the type can be changed here: place, size, binds and events stay - Props.changeType)
    const tsel = U.el('select', { class: 'type-sel', title: I18N.t('Change the type (place, size, binds and events stay)'), onchange: e => this.changeType(path, e.target.value) });
    for (const t of Object.keys(SCHEMA.types)) tsel.append(U.el('option', { value: t, selected: t === type }, Tree.typeName(t)));
    el.append(U.el('div', { class: 'props-head' }, tsel, ' ', U.el('span', { class: 'dim', title: 'type: ' + type }, type + '  #' + U.pathStr(path))));
    const specific = this.fields(w, sch.props, fk);
    if (sch.series) specific.push(this.seriesEditor(w, fk));
    if (type === 'trend' || type === 'bar_chart') { const r = this.recordRow(w, path); if (r) specific.splice(2, 0, r); }
    if (specific.length) el.append(this.section('Widget', true, ...specific));
    // what it shows and what it does come first: that is what a widget is for. Where it is and
    // how it looks follow.
    el.append(this.bindSection(w, fk));
    el.append(this.eventSection(w, fk));
    el.append(this.section('Position & size', true, ...this.placeRows(w, common, fk)));
    const layout = this.fields(w, M.isContainer(w) ? SCHEMA.flex : SCHEMA.flex.filter(f => f.k === 'flex_grow'), fk);
    el.append(this.section('Layout', !!w.flex, ...layout));
    el.append(this.section('Flags', false, ...this.fields(w, SCHEMA.flags, fk)));
    el.append(this.section('Access (users)', w.level !== undefined, ...this.fields(w, SCHEMA.access, fk)));
    el.append(this.section('Animation', w.animate !== undefined, ...this.animateRows(w, fk)));
    el.append(this.styleSection(w, fk));
  },

  focusFirst() { const i = this.el.querySelector('input,select,textarea'); if (i) i.focus(); },

  // several widgets selected: line them up, space them out, make them the same size
  changeTypes(paths, type) {
    // (one undo step for all: the history as it was, and the project before the first change - with 100 steps kept,
    // cutting the history at its old length did nothing)
    const st = M.st, before = st.undo.slice(), s0 = M.snapshot(), dropped = new Set();
    let kept = 0, changed = 0;
    for (const p of paths) {
      if ((M.get(p) || {}).type === type) continue;                  // (already one: not "stayed")
      const d = M.changeType(p, type); if (d === null) kept++; else { changed++; d.forEach(k => dropped.add(k)); }
    }
    if (changed) { st.undo = before.concat(s0).slice(-100); st.redo = []; }
    if (kept) App.toast(I18N.f('{0} with widgets in them stayed: only a panel holds widgets', kept), 4000);
    else if (dropped.size) App.toast(I18N.f('The new type has no: {0} (taken out; Undo puts it back)', [...dropped].join(', ')), 5000);
    this.render();
  },
  // the tag of the bind a widget of this type shows (its natural one: a bar's value, a lamp's on)
  natTag(w) {
    const nat = SCHEMA.naturalBind[w.type], b = w.bind;
    if (typeof b === 'string') return b;
    if (!nat || !b || typeof b !== 'object' || b[nat] === undefined) return '';
    return typeof b[nat] === 'string' ? b[nat] : (b[nat] && b[nat].tag) || '';
  },
  setNatTag(w, t) {
    const nat = SCHEMA.naturalBind[w.type], b = w.bind;
    if (!nat) return;
    if (b === undefined || typeof b === 'string') { if (t) w.bind = t; else delete w.bind; return; }
    if (!t) { delete b[nat]; if (!Object.keys(b).length) delete w.bind; return; }
    if (b[nat] && typeof b[nat] === 'object') b[nat].tag = t; else b[nat] = t;
  },
  renderSeveral(el, sels) {
    const parent = M.parent(sels[0]), flex = !!(parent && parent.flex);
    // the type of all of them (one undo step), as for one widget
    const types = [...new Set(sels.map(p => (M.get(p) || {}).type || 'panel'))];
    const tsel = U.el('select', { class: 'type-sel', title: I18N.t('Change the type of all of them (place, size, binds and events stay)'), onchange: e => this.changeTypes(sels, e.target.value) });
    if (types.length > 1) tsel.append(U.el('option', { value: '', selected: true, disabled: true }, I18N.t('(several types)')));
    for (const t of Object.keys(SCHEMA.types)) tsel.append(U.el('option', { value: t, selected: types.length === 1 && t === types[0] }, Tree.typeName(t)));
    el.append(U.el('div', { class: 'props-head' }, I18N.f('{0} widgets selected', sels.length), ' ', tsel));
    const go = kind => M.arrange(kind, sels.map(p => Object.assign({ path: p }, Canvas.rect(p))).filter(r => r.w !== undefined));
    const btn = (icon, kind, title, min) => U.el('button', { class: 'arr', title, disabled: flex || sels.length < (min || 2), onclick: () => go(kind) }, icon);
    el.append(this.section('Align', true,
      U.el('div', { class: 'arr-row' }, btn('⇤', 'left', 'Align left edges'), btn('⇹', 'hcenter', 'Align centers horizontally'), btn('⇥', 'right', 'Align right edges'),
        btn('⤒', 'top', 'Align top edges'), btn('⇳', 'vcenter', 'Align centers vertically'), btn('⤓', 'bottom', 'Align bottom edges')),
      U.el('div', { class: 'arr-row' }, btn('⋯', 'hdist', 'Space out horizontally (equal gaps)', 3), btn('⋮', 'vdist', 'Space out vertically (equal gaps)', 3),
        btn('↔', 'samew', 'Same width as the first selected'), btn('↕', 'sameh', 'Same height as the first selected')),
      flex ? U.el('div', { class: 'hint' }, 'These widgets are placed by their panel\'s layout (flex); change the order in the tree instead.') : null));
    this.severalFields(el, sels.map(p => M.get(p)).filter(Boolean));
    el.append(U.el('div', { class: 'hint' }, 'Drag one of them to move all. Arrow keys move by 1 px (Shift: 10; with a grid: to its next line, Shift: 1 px). Ctrl+C / Ctrl+V copy and paste, Ctrl+D duplicates, Del deletes. Ctrl+click adds or removes a widget.'));
  },

  // The properties the selected widgets share, edited for all at once (one undo step). A field
  // whose widgets differ is empty and says so; what is typed into it goes to all of them.
  // get: the value when all have the same; set / delete: on every widget.
  // (shift(o, k): what is added to a number as seen - a line's X / Y are where its points start, as aligning takes them)
  allOf(objs, shift) {
    const sh = (o, k) => (shift && shift(o, k)) || 0, view = (o, k) => sh(o, k) ? U.num(o[k], 0) + sh(o, k) : o[k];
    const same = k => { const a = objs.map(o => JSON.stringify(view(o, k))); return a.every(x => x === a[0]); };
    return { mixed: k => !same(k), holder: new Proxy({}, {
      get: (t, k) => (same(k) ? view(objs[0], k) : undefined),
      set: (t, k, v) => { for (const o of objs) o[k] = typeof v === 'number' && sh(o, k) ? v - sh(o, k) : U.clone(v); return true; },
      deleteProperty: (t, k) => { for (const o of objs) delete o[k]; return true; },
      has: (t, k) => objs.some(o => k in o),
    }) };
  },
  markMixed(ed) {
    const i = ed.matches && ed.matches('input,select,textarea') ? ed : ed.querySelector('input:not([type=color]),select,textarea');
    if (!i) return ed;
    if (i.type === 'checkbox') i.indeterminate = true;
    else if (i.tagName === 'SELECT') i.prepend(U.el('option', { value: '', selected: true, disabled: true }, I18N.t('(several values)')));
    else { i.value = ''; i.placeholder = I18N.t('(several values)'); }
    ed.classList.add('mixed');
    return ed;
  },
  severalFields(el, ws) {
    const fk = 'multi', all = this.allOf(ws);
    const rows = defs => defs.filter(f => !['list', 'map', 'cells'].includes(f.t)).map(f => {
      const ed = this.editor(all.holder, f.k, f, fk);
      return this.row(f.label || f.k, all.mixed(f.k) ? this.markMixed(ed) : ed, f.hint);
    });
    const types = [...new Set(ws.map(w => w.type || 'panel'))];
    const sch = types.length === 1 ? SCHEMA.types[types[0]] : null;
    if (sch && sch.props.length) el.append(this.section(I18N.f('Widget: all {0}', ws.length), true, ...rows(sch.props)));
    // the tag they show (one type that shows one): 12 tanks were bound again one by one
    if (types.length === 1 && SCHEMA.naturalBind[types[0]]) {
      const tags = ws.map(w => this.natTag(w)), same = tags.every(t => t === tags[0]);
      const inp = U.el('input', { type: 'text', list: 'dl-tags', value: same ? tags[0] : '', placeholder: same ? I18N.t('type a tag name, or choose one') : I18N.t('(several values)'),
        dataset: { fk: fk + '.bind' }, class: same ? null : 'mixed', onchange: e => { const t = e.target.value.trim(); M.mutate(() => ws.forEach(w => this.setNatTag(w, t))); } });
      el.append(this.section('Bind (tags): all', true, this.row(SCHEMA.naturalBind[types[0]], inp, 'the tag all of them show; empty: none')));
    }
    // (X 20 for a label and a line: the line's points start at 20, as "Align left edges" puts them - its x was 20, the
    // points 50 further)
    const place = this.allOf(ws, (o, k) => (k === 'x' || k === 'y') && M.pointsBox(o) ? M.pointsBox(o)[k] : 0);
    el.append(this.section('Place and size: all', true, ...SCHEMA.common.filter(f => ['x', 'y', 'w', 'h'].includes(f.k)).map(f => {
      const ed = this.editor(place.holder, f.k, f, fk);
      return this.row(f.label || f.k, place.mixed(f.k) ? this.markMixed(ed) : ed, f.hint);
    })));
    el.append(this.section('Flags', false, ...rows(SCHEMA.flags)));
    el.append(this.section('Access (users)', false, ...rows(SCHEMA.access)));
    // the style of the chosen selector, on every widget (the style object made or removed as on one)
    const cur = this.styleSel;
    const styles = ws.map(w => new Proxy(w[cur] && typeof w[cur] === 'object' ? w[cur] : {}, {
      set: (o, p, v) => { if (!w[cur] || typeof w[cur] !== 'object') w[cur] = o; o[p] = v; return true; },
      deleteProperty: (o, p) => { delete o[p]; if (w[cur] === o && !Object.keys(o).length) delete w[cur]; return true; },
    }));
    const st = this.allOf(styles);
    const sel = U.el('select', { onchange: e => { this.styleSel = e.target.value; this.render(); } });
    for (const s of SCHEMA.styleSelectors) sel.append(U.el('option', { value: s, selected: s === cur }, s));
    const srows = SCHEMA.commonStyle.map(k => {
      const kind = SCHEMA.styleKeys[k];
      const f = Array.isArray(kind) ? { t: 'select', o: [''].concat(kind) } : { t: kind || 'text' };
      const ed = this.editor(st.holder, k, f, fk + '.' + cur);
      return U.el('div', { class: 'row', title: I18N.named(k) ? k : '' }, U.el('label', null, I18N.label(k)), st.mixed(k) ? this.markMixed(ed) : ed);
    });
    el.append(this.section('Style: all', true, this.row('selector', sel), ...srows));
  },

  // ---- style -------------------------------------------------------------
  // "animate": a card for each animation - what moves (a ready one, or a property and where it goes), only the settings
  // of that kind, and when it moves (a tag and a condition, as in a bind). The file keeps one object, or a list of
  // several. The JSON stays at hand, closed, for what the cards do not show.
  animateRows(w, fk) {
    const A = SCHEMA.animate;
    const list = w.animate === undefined ? [] : (Array.isArray(w.animate) ? w.animate.slice() : [w.animate]);
    // (the change is made inside the undo step; a ready one written as a bare name becomes an object then)
    const commit = change => M.mutate(() => {
      for (let i = 0; i < list.length; i++) if (typeof list[i] === 'string') list[i] = { preset: list[i] };
      change();
      if (!list.length) delete w.animate; else w.animate = list.length === 1 ? list[0] : list;
    });
    const KINDS = ['blink', 'pulse', 'spin', 'opa', 'x', 'y', 'w', 'h', 'rotation', 'zoom', 'bg_color', 'text_color', 'frames'];
    const NAME = {
      blink: 'Blink', pulse: 'Pulse (brighter and dimmer, slowly)', spin: 'Spin (turns round and round)', opa: 'Fade (opacity)',
      x: 'Move sideways (x)', y: 'Move up and down (y)', w: 'Change the width', h: 'Change the height', rotation: 'Turn (degrees)',
      zoom: 'Grow and shrink', bg_color: 'Change the background color', text_color: 'Change the text color', frames: 'Pictures one after the other',
    };
    const UNIT = { opa: '%', x: 'px', y: 'px', w: 'px', h: 'px', rotation: '°', zoom: '×' };
    const kindOf = a => (typeof a === 'string' ? a : a && (a.preset || a.prop)) || '';
    const n = (v, d) => (typeof v === 'number' && isFinite(v) ? v : d);
    // a new one of a kind: where it goes is a little away from where the widget is
    const fresh = k => {
      if (A.presets.includes(k)) return { preset: k };
      if (k === 'frames') return { prop: 'frames', files: [], time: 600 };
      const to = { opa: 30, x: n(w.x, 0) + 100, y: n(w.y, 0) + 50, w: Math.round(n(w.w, 100) * 1.5), h: Math.round(n(w.h, 50) * 1.5),
        rotation: 360, zoom: 1.5, bg_color: '#c62828', text_color: '#c62828' }[k];
      return Object.assign({ prop: k, to, time: 1000 }, k === 'rotation' ? {} : { playback: true });
    };
    const tags = new Set(M.tagNames());
    const cards = list.map((a0, i) => {
      const afk = fk + '.animate.' + i, a = typeof a0 === 'string' ? { preset: a0 } : (a0 || {});
      const at = () => list[i];                                         // (the object itself, after the commit made it one)
      const kind = kindOf(a), preset = A.presets.includes(kind);
      const set = (k, v) => commit(() => { const o = at(); if (v === undefined || v === '') delete o[k]; else o[k] = v; });
      const sel = U.el('select', { title: 'what moves', dataset: { fk: afk + '.kind' }, onchange: e => commit(() => {
        const keep = {}, o = at();
        for (const k of ['when', 'delay', 'repeat']) if (o && o[k] !== undefined) keep[k] = o[k];
        list[i] = Object.assign(fresh(e.target.value), keep);
      }) });
      for (const k of KINDS) if (k !== 'frames' || w.type === 'image' || kind === 'frames') sel.append(U.el('option', { value: k, selected: k === kind }, I18N.t(NAME[k])));
      if (!KINDS.includes(kind)) sel.append(U.el('option', { value: kind, selected: true }, kind + ' (?)'));
      const up = U.el('button', { class: 'mini', title: 'earlier', disabled: i === 0, onclick: () => commit(() => list.splice(i - 1, 0, list.splice(i, 1)[0])) }, '↑');
      const del = U.el('button', { class: 'mini danger', title: 'remove this animation', dataset: { fk: afk + '.del' }, onclick: () => commit(() => list.splice(i, 1)) }, '×');
      const head = U.el('div', { class: 'row act-head' }, U.el('span', { class: 'act-no' }, String(i + 1)), sel, list.length > 1 ? up : null, del);
      const line = (label, input, hint) => U.el('div', { class: 'row sub', title: I18N.t(hint || '') }, U.el('label', null, I18N.t(label)), input);
      const num = (k, ph) => U.el('input', { type: 'number', step: 'any', value: a[k] === undefined ? '' : a[k], placeholder: I18N.t(ph || ''), dataset: { fk: afk + '.' + k },
        onchange: e => set(k, e.target.value === '' || isNaN(Number(e.target.value)) ? undefined : Number(e.target.value)) });
      const color = k => {
        const txt = U.el('input', { type: 'text', class: 'color-text', value: a[k] === undefined ? '' : a[k], placeholder: k === 'from' ? I18N.t('now') : '#rrggbb', dataset: { fk: afk + '.' + k },
          onchange: e => set(k, e.target.value.trim() || undefined) });
        return U.el('span', { class: 'color-ed' }, U.el('input', { type: 'color', value: U.hex6(a[k], '#808080'), onchange: e => set(k, e.target.value) }), txt);
      };
      const rows = [];
      if (preset) {
        rows.push(line('Time (ms)', num('time', { blink: '500', pulse: '700', spin: '2000' }[kind]), 'blink and pulse: the time of one way; spin: one turn'));
      } else if (kind === 'frames') {
        const files = Array.isArray(a.files) ? a.files : [];
        files.forEach((f, j) => rows.push(U.el('div', { class: 'row sub' }, U.el('label', null, j === 0 ? I18N.t('Pictures') : ''),
          U.el('input', { type: 'text', value: f, dataset: { fk: afk + '.files.' + j }, onchange: e => commit(() => { at().files[j] = e.target.value.trim(); }) }),
          U.el('button', { class: 'mini danger', title: 'remove this picture', onclick: () => commit(() => { at().files.splice(j, 1); }) }, '×'))));
        rows.push(U.el('div', { class: 'row sub' }, U.el('label', null, files.length ? '' : I18N.t('Pictures')),
          U.el('button', { class: 'mini', dataset: { fk: afk + '.files.add' }, onclick: async () => { const rel = await App.pickImage(); if (rel) commit(() => { const o = at(); o.files = (Array.isArray(o.files) ? o.files : []).concat([rel]); }); } }, I18N.t('+ picture…'))));
        rows.push(line('Time (ms)', num('time', '1000'), 'the time of one round of all the pictures'));
      } else {
        const unit = UNIT[kind] ? ' (' + UNIT[kind] + ')' : '';
        const colorKind = kind === 'bg_color' || kind === 'text_color';
        const ends = k => (colorKind ? color(k) : num(k, k === 'from' ? 'now' : ''));
        rows.push(line(I18N.t('From') + unit, ends('from'), 'empty: from where it is'), line(I18N.t('To') + unit, ends('to')));
        rows.push(line('Time (ms)', num('time', '1000'), 'the time of one way'));
        rows.push(line('There and back', U.el('input', { type: 'checkbox', checked: !!a.playback, dataset: { fk: afk + '.playback' }, onchange: e => set('playback', e.target.checked ? true : undefined) })));
        const path = U.el('select', { dataset: { fk: afk + '.path' }, onchange: e => set('path', e.target.value === 'linear' ? undefined : e.target.value) });
        for (const p of A.paths) path.append(U.el('option', { value: p, selected: (a.path || 'linear') === p }, I18N.value(p)));
        rows.push(line('Motion', path));
      }
      if (!preset) rows.push(line('Times', num('repeat', 'forever'), 'how many times it runs; empty: again and again'));
      rows.push(line('Delay (ms)', num('delay', '0'), 'the time before it starts'));
      rows.push(line('Moves while', this.condEditor(a.when, v => commit(() => { const o = at(); if (v === undefined) delete o.when; else o.when = v; }), afk + '.when'),
        'a tag: it moves while the tag is true (not 0), or while the comparison holds; empty: always'));
      return U.el('div', { class: 'act-card anim-card', dataset: { anim: String(i) } }, head, ...rows);
    });
    const add = U.el('select', { class: 'add-event', dataset: { fk: fk + '.animate.add' }, onchange: e => { const k = e.target.value; if (k) commit(() => list.push(fresh(k))); } },
      U.el('option', { value: '' }, I18N.t('+ add animation…')));
    for (const k of KINDS) if (k !== 'frames' || w.type === 'image') add.append(U.el('option', { value: k }, I18N.t(NAME[k])));
    const problems = M.animateProblems(w, tags).map(t => U.el('div', { class: 'row sub warn' }, I18N.t(t)));
    const raw = U.el('details', { class: 'anim-json' }, U.el('summary', null, I18N.t('JSON (all the keys)')),
      this.row('animate', this.editor(w, 'animate', { t: 'json' }, fk), 'one animation, or a list of them, as the project file has it'));
    return [...cards, ...problems, U.el('div', { class: 'row' }, add),
      U.el('div', { class: 'hint' }, I18N.t('It moves while its screen is shown (and "Moves while" holds). The canvas does not play it: use Preview or Run.')), raw];
  },
  styleSection(w, fk) {
    const sel = U.el('select', { onchange: e => { this.styleSel = e.target.value; this.render(); } });
    for (const s of SCHEMA.styleSelectors) {
      const has = w[s] && Object.keys(w[s]).length;
      sel.append(U.el('option', { value: s, selected: s === this.styleSel }, s + (has ? ' ●' : '')));
    }
    const cur = this.styleSel, has = !!(w[cur] && typeof w[cur] === 'object');
    // The usual properties are always offered (empty = the theme's value); a value typed into
    // one of them creates the style object, emptying the last one removes it again.
    const st = has ? w[cur] : {};
    const rows = [];
    const shown = SCHEMA.commonStyle.concat(Object.keys(st).filter(k => !SCHEMA.commonStyle.includes(k)));
    for (const k of shown) {
      const kind = SCHEMA.styleKeys[k];
      const f = Array.isArray(kind) ? { t: 'select', o: [''].concat(kind) } : { t: kind || 'text' };
      const set = k in st;
      // edits go through a holder so that the style object only exists while it has something in it
      const holder = new Proxy(st, {
        set: (o, p, val) => { if (!w[cur] || typeof w[cur] !== 'object') w[cur] = o; o[p] = val; return true; },
        deleteProperty: (o, p) => { delete o[p]; if (w[cur] === o && !Object.keys(o).length) delete w[cur]; return true; },
      });
      const del = set ? U.el('button', { class: 'mini danger', title: 'remove', onclick: () => M.mutate(() => { delete holder[k]; }) }, '×') : null;
      // (a style whose use is not plain from its name says it in the tooltip)
      const hint = { max_height: 'only for a widget whose height is "content": it grows with what is in it up to this height, and scrolls beyond it' }[k];
      rows.push(U.el('div', { class: 'row' + (set ? '' : ' unset'), title: (I18N.named(k) ? k : '') + (hint ? String.fromCharCode(10) + I18N.t(hint) : '') }, U.el('label', null, I18N.label(k)), this.editor(holder, k, f, fk + '.' + cur), del));
    }
    const add = U.el('select', { onchange: e => {
      const k = e.target.value; if (!k) return;
      const kind = SCHEMA.styleKeys[k];
      const def = kind === 'image' ? '' : kind === 'color' ? '#ffffff' : kind === 'font' ? 16 : kind === 'bool' ? true : Array.isArray(kind) ? kind[0] : kind === 'size' ? 100 : 0;
      M.mutate(() => { w[cur] = w[cur] || {}; w[cur][k] = def; });
    } }, U.el('option', { value: '' }, I18N.t('+ add property…')));
    // (a line and a shape are drawn with their own stroke keys, not with these)
    const own = ['line', 'shape'].includes(w.type) ? ['line_color', 'line_width', 'line_rounded'] : [];
    for (const k of Object.keys(SCHEMA.styleKeys)) if (!shown.includes(k) && !own.includes(k)) add.append(U.el('option', { value: k }, I18N.named(k) ? I18N.label(k) + '  (' + k + ')' : k));
    return this.section('Style', true, this.row('selector', sel), ...rows, this.row('', add));
  },

  // ---- bind --------------------------------------------------------------
  bindEntries(w) {
    const b = w.bind, nat = SCHEMA.naturalBind[w.type] || 'value';
    if (b === undefined || b === null) return [];
    if (typeof b === 'string') return [{ kind: nat, cfg: { tag: b } }];
    if (typeof b === 'object') return Object.entries(b).map(([kind, v]) => ({ kind, cfg: typeof v === 'string' ? { tag: v } : U.clone(v) || {} }));
    return [];
  },
  writeBind(w, entries) {
    if (!entries.length) { delete w.bind; return; }
    const nat = SCHEMA.naturalBind[w.type] || 'value';
    const simple = e => Object.keys(e.cfg).length === 1 && typeof e.cfg.tag === 'string';
    if (entries.length === 1 && entries[0].kind === nat && simple(entries[0])) { w.bind = entries[0].cfg.tag; return; }
    const o = {};
    for (const e of entries) o[e.kind] = simple(e) ? e.cfg.tag : e.cfg;
    w.bind = o;
  },
  // Does a bind of this kind write the widget's changes back to the tag when two_way is not set (src/ui_binding.cpp)?
  twoWayDefault(w, kind) {
    // (input: a password field takes one unless told not to - the runtime's default, ui_widget.cpp)
    const t = w.type, ta = t === 'textarea' || (['numeric_display', 'text_display'].includes(t) && w.input === true) || (t === 'password_display' && w.input !== false);
    if (kind === 'value') return ['slider', 'arc', 'dropdown', 'roller'].includes(t) || ta;
    if (kind === 'checked' || kind === 'on') return ['switch', 'checkbox', 'button'].includes(t);
    if (kind === 'text') return ta;
    return false;
  },
  bindSection(w, fk) {
    const entries = this.bindEntries(w), blocks = [];
    const commit = () => M.mutate(() => this.writeBind(w, entries));
    // The kinds this widget acts on and no other entry has (two of a kind are one key of "bind": the last one won);
    // the entry's own kind stays offered, also one the widget does not act on (said in the problems)
    const kindSelect = (cur, onpick) => {
      const s = U.el('select', { onchange: ev => onpick(ev.target.value) });
      const used = entries.map(x => x.kind);
      const ks = SCHEMA.bindKindsFor(w.type).filter(k => k === cur || !used.includes(k));
      if (cur && !ks.includes(cur)) ks.unshift(cur);
      for (const k of ks) s.append(U.el('option', { value: k, selected: k === cur }, I18N.named(k) ? I18N.label(k) + '  (' + k + ')' : I18N.value(k)));
      return s;
    };
    entries.forEach((e, i) => {
      const cfg = e.cfg, bfk = fk + '.bind.' + i;
      const kind = kindSelect(e.kind, k => { e.kind = k; commit(); });
      const tag = U.el('input', { type: 'text', list: 'dl-tags', value: cfg.tag || '', placeholder: 'tag', dataset: { fk: bfk + '.tag' }, onchange: ev => { cfg.tag = ev.target.value.trim(); commit(); } });
      const del = U.el('button', { class: 'mini danger', onclick: () => { entries.splice(i, 1); commit(); } }, '×');
      const head = U.el('div', { class: 'row bind-head' }, kind, this.withAddTag(tag, cfg.tag, null, true), del);
      const opt = (label, input) => U.el('div', { class: 'row sub' }, U.el('label', { title: label }, I18N.label(label)), input);
      const txt = (k, ph) => U.el('input', { type: 'text', value: cfg[k] === undefined ? '' : cfg[k], placeholder: ph || '', dataset: { fk: bfk + '.' + k },
        onchange: ev => { const s = ev.target.value; if (s === '') delete cfg[k]; else cfg[k] = s; commit(); } });
      const num = k => U.el('input', { type: 'number', step: 'any', value: cfg[k] === undefined ? '' : cfg[k], dataset: { fk: bfk + '.' + k },
        onchange: ev => { if (ev.target.value === '') delete cfg[k]; else cfg[k] = Number(ev.target.value); commit(); } });
      const chk = k => U.el('input', { type: 'checkbox', checked: !!cfg[k], onchange: ev => { if (ev.target.checked) cfg[k] = true; else delete cfg[k]; commit(); } });
      const details = [];
      if (e.kind === 'text') details.push(opt('format', txt('format', '%.1f C')));
      if (e.kind === 'value' || e.kind === 'text') details.push(opt('scale', num('scale')), opt('offset', num('offset')));
      if (['visible', 'hidden', 'enabled', 'disabled', 'checked', 'on'].includes(e.kind)) {
        const op = U.el('select', { onchange: ev => { for (const o of SCHEMA.bindOps) if (o) delete cfg[o]; if (ev.target.value) cfg[ev.target.value] = cfg[ev.target.value] === undefined ? 0 : cfg[ev.target.value]; commit(); } });
        let curOp = SCHEMA.bindOps.find(o => o && cfg[o] !== undefined) || '';
        for (const o of SCHEMA.bindOps) op.append(U.el('option', { value: o, selected: o === curOp }, o === '' ? I18N.t('(truthy)') : I18N.value(o)));
        // a constant, or "{tag}" to compare with another tag ({ "tag": "name" } in the JSON)
        const condText = v => (v && typeof v === 'object') ? '{' + (v.tag || '') + '}' : v;
        const val = U.el('input', { type: 'text', value: curOp ? condText(cfg[curOp]) : '', disabled: !curOp, placeholder: 'value or {tag}', dataset: { fk: bfk + '.cond' },
          onchange: ev => { const s = ev.target.value.trim(); const m = /^\{(.+)\}$/.exec(s); cfg[curOp] = m ? { tag: m[1].trim() } : /^-?\d+(\.\d+)?$/.test(s) ? Number(s) : s; commit(); } });
        details.push(opt('condition', U.el('span', { class: 'inline' }, op, val)), opt('invert', chk('invert')));
      }
      if (e.kind === 'bg_color' || e.kind === 'text_color') {
        const map = cfg.map = cfg.map || {};
        const mrows = Object.keys(map).map(key => U.el('div', { class: 'row sub' },
          U.el('input', { type: 'text', class: 'map-key', value: key, dataset: { fk: bfk + '.map.' + key }, onchange: ev => { const nk = ev.target.value.trim(); if (nk && nk !== key) { map[nk] = map[key]; delete map[key]; } commit(); } }),
          U.el('input', { type: 'color', value: U.hex6(map[key], '#808080'), onchange: ev => { map[key] = ev.target.value; commit(); } }),
          U.el('input', { type: 'text', class: 'color-text', value: map[key], dataset: { fk: bfk + '.mapv.' + key }, onchange: ev => { map[key] = ev.target.value.trim(); commit(); } }),
          U.el('button', { class: 'mini danger', onclick: () => { delete map[key]; commit(); } }, '×')));
        const addMap = U.el('button', { class: 'mini', onclick: () => { let n = 0; while (map[String(n)] !== undefined) n++; map[String(n)] = '#ffffff'; commit(); } }, '+ map entry');
        if (e.kind === 'bg_color') details.push(opt('part', (() => { const s = U.el('select', { onchange: ev => { if (ev.target.value) cfg.part = ev.target.value; else delete cfg.part; commit(); } }); for (const p of ['', 'main', 'indicator', 'knob']) s.append(U.el('option', { value: p, selected: (cfg.part || '') === p }, p || '(main)')); return s; })()));
        details.push(U.el('div', { class: 'row sub' }, U.el('label', null, 'map value → color')), ...mrows, U.el('div', { class: 'row sub' }, U.el('label'), addMap));
      }
      // two_way: shown as the runtime takes it (a slider writes unless told not to - it was shown off, and unticking it
      // could not stop the writing); only where the widget can write (a bar, a lamp: it meant nothing)
      const tw = this.twoWayDefault(w, e.kind);
      if (tw || cfg.two_way !== undefined) details.push(opt('two_way', U.el('input', { type: 'checkbox', checked: cfg.two_way === undefined ? tw : !!cfg.two_way,
        dataset: { fk: bfk + '.two_way' }, onchange: ev => { if (ev.target.checked === tw) delete cfg.two_way; else cfg.two_way = ev.target.checked; commit(); } })));
      blocks.push(U.el('div', { class: 'bind-block' }, head, ...details));
    });
    // "+ bind" opens a new entry that is written once its tag is chosen (it bound the first tag of the list, unasked)
    const free = SCHEMA.bindKindsFor(w.type).filter(k => !entries.some(x => x.kind === k));
    const draft = this.bindDraft && this.bindDraft.w === w && free.includes(this.bindDraft.kind) ? this.bindDraft : null;
    if (draft) {
      const dfk = fk + '.bind.new';
      const kind = kindSelect(draft.kind, k => { draft.kind = k; this.render(); });
      const tag = U.el('input', { type: 'text', list: 'dl-tags', value: '', placeholder: I18N.t('type a tag name, or choose one'), dataset: { fk: dfk + '.tag' },
        onchange: ev => { const t = ev.target.value.trim(); if (!t) return; this.bindDraft = null; entries.push({ kind: draft.kind, cfg: { tag: t } }); commit(); } });
      const del = U.el('button', { class: 'mini danger', onclick: () => { this.bindDraft = null; this.render(); } }, '×');
      blocks.push(U.el('div', { class: 'bind-block' }, U.el('div', { class: 'row bind-head' }, kind, tag, del)));
      setTimeout(() => { if (tag.isConnected && document.activeElement !== tag) tag.focus(); }, 0);
    }
    const nat = SCHEMA.naturalBind[w.type];
    const add = U.el('button', { class: 'mini', disabled: !!draft || !free.length,
      onclick: () => { this.bindDraft = { w, kind: free.includes(nat) ? nat : free[0] }; this.render(); } }, '+ bind');
    // (open also on a widget that shows a tag and has none yet - a bar, a lamp: folded, binding was four hidden steps)
    return this.section('Bind (tags)', entries.length > 0 || !!draft || (!!nat && free.includes(nat)), ...blocks, U.el('div', { class: 'row' }, U.el('label'), add));
  },

  // ---- events / actions --------------------------------------------------
  // An event is a block; each of its actions is a card of its own: the kind of action over the
  // whole width (it has to be readable: "Open the system settings"), then one line per setting.
  // The panel is narrow - nothing is put side by side that has to share its width.
  // The actions of obj[k] (one action or a list of them) as cards, and "+ action": [cards..., add]
  actionCards(obj, k, fk, afterAdd) {
    const acts = Array.isArray(obj[k]) ? obj[k] : (obj[k] && typeof obj[k] === 'object') ? [obj[k]] : [];
    // (the change is made inside the step: made before it, the undo step held it already)
    const commit = change => M.mutate(() => { change(); obj[k] = acts; if (!acts.length) delete obj[k]; });
    const cards = acts.map((a, i) => {
      const sel = U.el('select', { title: 'what happens', dataset: { fk: fk + '.' + i + '.action' }, onchange: e => { const kind = e.target.value; commit(() => { for (const x of Object.keys(a)) delete a[x]; a.action = kind; }); } });
      for (const x of Object.keys(SCHEMA.actions)) sel.append(U.el('option', { value: x, selected: x === a.action }, I18N.action(x)));
      const del = U.el('button', { class: 'mini danger', title: 'remove this action', onclick: () => commit(() => acts.splice(i, 1)) }, '×');
      const up = U.el('button', { class: 'mini', title: 'earlier (runs first)', disabled: i === 0, onclick: () => commit(() => acts.splice(i - 1, 0, acts.splice(i, 1)[0])) }, '↑');
      const head = U.el('div', { class: 'row act-head' }, U.el('span', { class: 'act-no' }, String(i + 1)), sel, acts.length > 1 ? up : null, del);
      // (the value a "set" writes: kept as the tag takes it - false, 0 as a bool and a number, not as text)
      const fields = (SCHEMA.actions[a.action] || []).map(f => a.action === 'set' && f.k === 'value' ? Object.assign({}, f, { forTag: a.tag || '' }) : f).map(f =>
        U.el('div', { class: 'row sub' + (f.t === 'tagvalues' ? ' tv' : '') }, U.el('label', { title: f.k + (f.hint ? '\n' + I18N.t(f.hint) : '') }, I18N.label(f.k)), this.editor(a, f.k, f, fk + '.' + i)));
      return U.el('div', { class: 'act-card' }, head, ...fields);
    });
    const add = U.el('button', { class: 'mini', dataset: { fk: fk + '.add' }, onclick: () => { commit(() => acts.push(M.firstSetAction())); if (afterAdd) afterAdd(); } }, '+ action');
    return [...cards, U.el('div', { class: 'row' }, add)];
  },

  eventSection(w, fk) {
    const blocks = [];
    const evName = ev => { const t = I18N.value(ev); return t === ev ? ev : t; };
    for (const ev of SCHEMA.events) {
      if (w[ev] === undefined) continue;
      const delEv = U.el('button', { class: 'mini danger', title: 'remove event', onclick: () => M.mutate(() => delete w[ev]) }, '×');
      const name = evName(ev);
      blocks.push(U.el('div', { class: 'ev-block', dataset: { ev } },
        U.el('div', { class: 'row ev-head' }, U.el('b', null, name), name.includes(ev) ? null : U.el('span', { class: 'dim' }, ev), U.el('span', { class: 'grow' }), delEv),
        ...this.actionCards(w, ev, fk + '.' + ev, () => this.openActionList(ev))));
    }
    // A new event starts with the action most often wanted for the widget, and the list of
    // what can happen opens at once: "what should it do?" is the next question anyway.
    const firstAction = () => (w.type === 'button' && M.screenNames().length > 1)
      ? { action: 'goto', screen: M.screenNames().find(n => n !== (M.screen() || {}).name) || '' }
      : M.firstSetAction();
    const addEv = U.el('select', { class: 'add-event', onchange: e => { const ev = e.target.value; if (!ev) return; M.mutate(() => { w[ev] = [firstAction()]; }); this.openActionList(ev); } },
      U.el('option', { value: '' }, I18N.t('+ add event…')));
    for (const ev of SCHEMA.events) if (w[ev] === undefined) { const n = evName(ev); addEv.append(U.el('option', { value: ev }, n.includes(ev) ? n : n + '  (' + ev + ')')); }
    // a held button (on_press + on_release): the PLC's "jog active" it is checked against
    if ((w.on_press !== undefined && w.on_release !== undefined) || w.held_feedback !== undefined) blocks.push(this.heldFeedbackBlock(w, fk));
    // (a button without an event does nothing: its section is open, so that "+ add event" is seen)
    return this.section('Events / actions', blocks.length > 0 || w.type === 'button', ...blocks, U.el('div', { class: 'row' }, addEv));
  },

  // "held_feedback" of a held button: a tag, or { "tag", "after_ms", "enabled" } (src/held_feedback.hpp). The fields
  // edit it as an object; it is written in its shortest form - the tag alone when the rest is the default.
  heldFeedbackBlock(w, fk) {
    const holder = new Proxy({}, {
      get: (t, k) => M.heldFeedback(w)[k],
      set: (t, k, v) => { M.setHeldFeedback(w, k, v); return true; },
      deleteProperty: (t, k) => { M.setHeldFeedback(w, k, undefined); return true; },
    });
    return U.el('div', { class: 'ev-block held-feedback', dataset: { ev: 'held_feedback' } },
      U.el('div', { class: 'row ev-head' }, U.el('b', null, I18N.t('Held button: PLC feedback'))),
      ...this.fields(holder, SCHEMA.heldFeedback, fk + '.held_feedback'));
  },

  // After the panel was drawn again: the kind of the (last) action of this event, opened as a list.
  openActionList(ev) {
    setTimeout(() => {
      const heads = [...document.querySelectorAll('#props .ev-block')].filter(b => b.dataset.ev === ev);
      const sel = heads.length ? [...heads[0].querySelectorAll('.act-head > select')].pop() : null;
      if (!sel) return;
      sel.focus();
      try { if (sel.showPicker) sel.showPicker(); } catch (e) { /* (needs a user gesture in some browsers: the focus is enough then) */ }
    }, 60);
  },

  // A trend / bar chart shows what a data log group records: one button makes the group from the widget's tags (or adds
  // the tags it misses), instead of a trip to the Logs tab. null when there is nothing to do.
  recordRow(w, path) {
    const tags = M.widgetLogTags(w), groups = (M.st.project && M.st.project.data_log && M.st.project.data_log.groups) || [];
    const g = w.group ? groups.find(x => x && x.name === w.group) : null;
    const missing = g ? tags.filter(t => !(g.tags || []).includes(t)) : tags;
    if (g && !missing.length) return null;
    const what = w.type === 'trend' ? 'tags' : 'tag';
    const label = !tags.length ? I18N.t(w.type === 'trend' ? 'Enter the tags: then a group can be made for them' : 'Enter the tag: then a group can be made for it')
      : g ? I18N.f('Record {0} in "{1}"', missing.join(', '), g.name) : I18N.t('New log group for these tags');
    const btn = U.el('button', { class: 'mini rec-group', disabled: !tags.length, dataset: { fk: 'rec-group' },
      title: I18N.t('a data log group that records the ' + what + ' of this widget every second (Logs tab: when and how often)'),
      onclick: () => { const n = M.recordWidgetTags(path); if (n) App.toast(I18N.f('Data log group "{0}" records the tags', n), 2500); } }, label);
    return U.el('div', { class: 'row' }, U.el('label'), btn);
  },

  // ---- chart series ------------------------------------------------------
  seriesEditor(w, fk) {
    const series = Array.isArray(w.series) ? w.series : [];                 // (made by the first one added: selecting a chart wrote "series": [])
    const rows = series.map((s, i) => U.el('div', { class: 'row sub' },
      this.editor(s, 'tag', { t: 'tag' }, fk + '.series.' + i),
      this.editor(s, 'color', { t: 'color' }, fk + '.series.' + i),
      U.el('input', { type: 'number', step: 'any', value: s.scale === undefined ? '' : s.scale, placeholder: 'scale', dataset: { fk: fk + '.series.' + i + '.scale' }, onchange: e => this.setVal(s, 'scale', e.target.value === '' ? undefined : Number(e.target.value)) }),
      U.el('button', { class: 'mini danger', onclick: () => M.mutate(() => series.splice(i, 1)) }, '×')));
    const add = U.el('button', { class: 'mini', onclick: () => M.mutate(() => { if (!Array.isArray(w.series)) w.series = series; series.push({ tag: M.tagNames()[0] || '', color: series.length ? '#4caf50' : '#2196f3' }); }) }, '+ series');
    return U.el('div', null, U.el('div', { class: 'row' }, U.el('label', null, 'series (tag / color / scale)')), ...rows, U.el('div', { class: 'row' }, U.el('label'), add));
  },
};
