// App, continued: the screen being worked on - the screen map, try values, copy and paste,
// the screen tabs above the canvas, the context menu of a widget. Loaded after app.js.
'use strict';

Object.assign(App, {
  // ---- the screen map: the screens and the buttons that go from one to another ----
  // Columns by how many steps from the start screen; screens nothing goes to come last. A screen
  // opens it, a line in the list below selects the button.
  screenMap() {
    const scr = M.st.screens, links = M.navLinks(), names = scr.map(s => s.data.name);
    const startName = M.st.project && M.st.project.start_screen, start = Math.max(0, names.indexOf(startName));
    // a template (a header, a navigation other screens are built on): its buttons are on every screen
    // built on it. They count for those screens; drawn, they would cover the map: the box says how many.
    const isTpl = scr.map(s => scr.some(o => o.data.template === s.data.name));
    const chain = i => { const out = [i], seen = new Set([i]); let t = scr[i].data.template;
      while (t !== undefined) { const j = names.indexOf(t); if (j < 0 || seen.has(j)) break; out.push(j); seen.add(j); t = scr[j].data.template; } return out; };
    const col = new Array(scr.length).fill(-1);
    if (scr.length) { col[start] = 0; const q = [start];
      while (q.length) { const i = q.shift(), from = chain(i);
        for (const l of links) if (from.includes(l.from) && !l.missing) { const j = names.indexOf(l.to); if (col[j] < 0) { col[j] = col[i] + 1; q.push(j); } } } }
    const last = Math.max(0, ...col.filter((c, i) => !isTpl[i] || c >= 0)) + 1;
    scr.forEach((s, i) => { if (col[i] < 0) col[i] = isTpl[i] ? last + 1 : last; });
    if (!scr.some((s, i) => col[i] === last)) scr.forEach((s, i) => { if (col[i] === last + 1) col[i] = last; });
    const W = 150, H = 46, GX = 70, GY = 22, rows = {}, pos = [];
    scr.forEach((s, i) => { const r = rows[col[i]] = (rows[col[i]] || 0) + 1; pos[i] = { x: 20 + col[i] * (W + GX), y: 20 + (r - 1) * (H + GY) }; });
    const width = 40 + (Math.max(...col, 0) + 1) * (W + GX) - GX, height = 40 + Math.max(1, ...Object.values(rows)) * (H + GY) - GY;
    const svg = U.svg('svg', { width, height, viewBox: '0 0 ' + width + ' ' + height, class: 'navmap' });
    const defs = U.svg('defs');
    defs.append(U.svg('marker', { id: 'nav-arrow', viewBox: '0 0 10 10', refX: 9, refY: 5, markerWidth: 7, markerHeight: 7, orient: 'auto-start-reverse' }, U.svg('path', { d: 'M0 0 L10 5 L0 10 z', fill: '#4fc3f7' })));
    svg.append(defs);
    let close = null;
    // one line per pair of screens (several buttons to the same screen: one line, its count)
    const pairs = new Map();
    for (const l of links) { if (l.missing || isTpl[l.from]) continue; const j = names.indexOf(l.to); const k = l.from + '>' + j + '>' + l.kind; pairs.set(k, (pairs.get(k) || 0) + 1); }
    for (const [k, n] of pairs) {
      const [i, j, kind] = k.split('>'); const a = pos[+i], b = pos[+j];
      if (+i === +j) continue;
      const back = b.x <= a.x;            // to the left or the same column: around
      const x1 = back ? a.x + W / 2 : a.x + W, y1 = back ? a.y + H : a.y + H / 2, x2 = back ? b.x + W / 2 : b.x, y2 = back ? b.y + H : b.y + H / 2;
      const d = back ? 'M' + x1 + ' ' + y1 + ' C' + x1 + ' ' + (Math.max(y1, y2) + 40) + ' ' + x2 + ' ' + (Math.max(y1, y2) + 40) + ' ' + x2 + ' ' + (y2 + 2)
        : 'M' + x1 + ' ' + y1 + ' C' + (x1 + GX / 2) + ' ' + y1 + ' ' + (x2 - GX / 2) + ' ' + y2 + ' ' + (x2 - 2) + ' ' + y2;
      svg.append(U.svg('path', { d, fill: 'none', stroke: '#4fc3f7', 'stroke-width': 1.5, 'stroke-dasharray': kind === 'popup' ? '5 4' : '', 'marker-end': 'url(#nav-arrow)', opacity: 0.85 }));
      if (n > 1) svg.append(U.svg('text', { x: (x1 + x2) / 2, y: (y1 + y2) / 2 - 4, fill: '#9fb3c8', 'font-size': 11, 'text-anchor': 'middle' }, '×' + n));
    }
    scr.forEach((s, i) => {
      const p = pos[i], d = s.data, nothing = col[i] >= last && i !== start && !isTpl[i];
      const g = U.svg('g', { class: 'navbox', style: 'cursor:pointer', 'data-screen': d.name });
      g.addEventListener('click', () => { if (close) close(); Panels.showView('screen'); M.selectScreen(i); });
      g.append(U.svg('rect', { x: p.x, y: p.y, width: W, height: H, rx: 6, fill: i === M.st.cur ? '#26415f' : '#22262d', stroke: i === start ? '#ffb74d' : nothing ? '#666' : '#4a5563',
        'stroke-width': i === start ? 2 : 1, 'stroke-dasharray': d.popup || nothing ? '4 3' : '' }));
      g.append(U.svg('text', { x: p.x + W / 2, y: p.y + 20, fill: '#e6e6e6', 'font-size': 13, 'text-anchor': 'middle' }, d.name.length > 18 ? d.name.slice(0, 17) + '…' : d.name));
      const tag = isTpl[i] ? I18N.f('template · {0} link(s)', links.filter(l => l.from === i).length)
        : (i === start ? I18N.t('start') : '') + (d.popup ? (i === start ? ' · ' : '') + I18N.t('popup') : '') + (d.template ? ' ⊂ ' + d.template : '');
      g.append(U.svg('text', { x: p.x + W / 2, y: p.y + 36, fill: '#8a96a3', 'font-size': 10, 'text-anchor': 'middle' }, tag || I18N.f('{0} widget(s)', (d.children || []).length)));
      g.append(U.svg('title', null, d.name));
      svg.append(g);
    });
    // the list: every button that changes the screen, the ones going nowhere first
    const list = U.el('div', { class: 'navlist' });
    const sorted = links.slice().sort((a, b) => (b.missing - a.missing) || a.from - b.from);
    for (const l of sorted) list.append(U.el('div', { class: 'navlink' + (l.missing ? ' bad' : ''), title: I18N.t('Select this widget'), onclick: () => {
      if (close) close(); Panels.showView('screen'); M.st.cur = l.from; M.st.sel = l.path; M.st.more = []; App.refresh(); } },
      U.el('span', null, names[l.from]), ' · ', U.el('b', null, l.text), ' ', U.el('span', { class: 'dim' }, l.ev), ' → ',
      U.el('span', null, (l.kind === 'popup' ? I18N.t('popup') + ' ' : '') + l.to + (l.missing ? '  (' + I18N.t('no such screen') + ')' : ''))));
    if (!links.length) list.append(U.el('div', { class: 'hint' }, I18N.t('No widget goes to another screen yet ("Go to a screen" in the palette).')));
    const unreached = scr.map((s, i) => i).filter(i => col[i] >= last && i !== start && !scr[i].data.popup && !isTpl[i]);
    const body = U.el('div', null, U.el('div', { class: 'navwrap' }, svg),
      unreached.length ? U.el('div', { class: 'hint' }, I18N.f('No button goes to: {0}', unreached.map(i => names[i]).join(', '))) : null,
      U.el('div', { class: 'hint' }, I18N.t('Click a screen to open it, a line to select its button. Dashed arrow: popup. Orange: the start screen. The buttons of a template count for every screen built on it (not drawn).')), list);
    close = this.modal({ title: 'Screen map', body });
  },

  // ---- try values: the tags of the screen given values, the canvas follows ----
  // The values are the designer's only: not saved, gone when the panel is closed.
  screenTags() {
    const names = new Set(), scr = M.screen();
    const add = c => { if (typeof c === 'string') names.add(c); else if (c && typeof c === 'object') { if (typeof c.tag === 'string') names.add(c.tag);
      for (const k of ['eq', 'ne', 'gt', 'lt', 'ge', 'le']) if (c[k] && typeof c[k] === 'object' && c[k].tag) names.add(c[k].tag); } };
    // (and the tags the widgets' actions write: a button that sets pump_run - pressed in Operate, nothing was seen to change)
    const acts = a => { for (const x of Array.isArray(a) ? a : a && typeof a === 'object' ? [a] : []) if (x && ['set', 'toggle', 'inc', 'dec'].includes(x.action) && typeof x.tag === 'string') names.add(x.tag); };
    const walk = w => { const b = w.bind; if (typeof b === 'string') add(b); else if (b && typeof b === 'object') Object.values(b).forEach(add);
      for (const k of Object.keys(w)) if (/^on_/.test(k)) acts(w[k]);
      (w.children || []).forEach(walk); };
    if (scr) walk(scr);
    // (and what its template shows: a header, a navigation - drawn on the canvas, they follow the values too)
    if (scr && scr.template !== undefined) for (const layer of M.templateChain(scr).layers) walk(layer);
    return [...names].filter(Boolean).sort();
  },
  trialPanel() {
    const old = document.getElementById('trial');
    if (old) { old.remove(); Canvas.trial = null; Canvas.operate = false; document.getElementById('canvas-wrap').classList.remove('hd-operate'); document.getElementById('b-trial').classList.remove('on'); Canvas.render(); return; }
    Canvas.trial = {};
    document.getElementById('b-trial').classList.add('on');
    const box = U.el('div', { id: 'trial' });
    const tags = (M.st.project && M.st.project.tags) || [];
    const fill = () => {
      box.innerHTML = '';
      box.dataset.scr = String(M.st.cur);
      const names = this.screenTags();
      box.dataset.names = names.join('\n');
      // (the head moves the panel - it covered the top right of the canvas, the widgets and handles there; ▾ folds it)
      const head = U.el('div', { class: 'trial-head', title: I18N.t('Drag to move') }, U.el('b', null, I18N.t('Try values')),
        U.el('button', { class: 'mini', title: I18N.t('Fold'), onclick: e => { this.trialMin = !this.trialMin; box.classList.toggle('trial-min', this.trialMin); e.target.textContent = this.trialMin ? '▸' : '▾'; } }, this.trialMin ? '▸' : '▾'),
        U.el('button', { class: 'mini', title: I18N.t('Back to the initial values'), onclick: () => { Canvas.trial = {}; fill(); Canvas.render(); } }, I18N.t('Reset')),
        U.el('button', { class: 'mini' + (Canvas.operate ? ' on' : ''), title: I18N.t('Operate: a click on the canvas presses buttons, flips switches, moves sliders with the values tried (nothing is edited)'),
          onclick: e => { Canvas.operate = !Canvas.operate; e.target.classList.toggle('on', Canvas.operate); document.getElementById('canvas-wrap').classList.toggle('hd-operate', Canvas.operate); } }, I18N.t('Operate')),
        U.el('button', { class: 'mini', title: I18N.t('Close'), onclick: () => this.trialPanel() }, '×'));
      head.addEventListener('mousedown', e => {
        if (e.button !== 0 || e.target.closest('button')) return;
        e.preventDefault();
        const q = box.getBoundingClientRect(), dx = e.clientX - q.left, dy = e.clientY - q.top;
        const mv = ev => {
          const x = Math.max(0, Math.min(window.innerWidth - 40, ev.clientX - dx)), y = Math.max(0, Math.min(window.innerHeight - 24, ev.clientY - dy));
          Object.assign(box.style, { left: x + 'px', top: y + 'px', right: 'auto' }); this.trialPos = { x, y };
        };
        const up = () => { document.removeEventListener('mousemove', mv); document.removeEventListener('mouseup', up); };
        document.addEventListener('mousemove', mv); document.addEventListener('mouseup', up);
      });
      box.append(head);
      box.classList.toggle('trial-min', !!this.trialMin);
      if (!names.length) box.append(U.el('div', { class: 'hint' }, I18N.t('No widget of this screen is bound to a tag.')));
      for (const n of names) {
        const t = tags.find(x => x.name === n) || {};
        const cur = n in Canvas.trial ? Canvas.trial[n] : Canvas.tagInit(n);
        const set = v => { Canvas.trial[n] = v; Canvas.render(); };
        // (a tag not in the project: by what it holds - a button's toggle / set wrote true or "abc", and a number field
        // showed nothing)
        const kind = t.type || (typeof cur === 'boolean' ? 'bool' : typeof cur === 'string' && (cur === '' || isNaN(Number(cur))) ? 'string' : '');
        let ed;
        if (kind === 'bool') ed = U.el('input', { type: 'checkbox', checked: !!cur, onchange: e => set(e.target.checked) });
        else if (kind === 'string') ed = U.el('input', { type: 'text', value: cur === undefined ? '' : cur, oninput: e => set(e.target.value) });
        else ed = U.el('input', { type: 'number', step: 'any', value: cur === undefined ? '' : cur, oninput: e => { if (e.target.value !== '' && !isNaN(Number(e.target.value))) set(Number(e.target.value)); } });
        box.append(U.el('label', { class: 'row', title: t.type ? n + ' (' + t.type + ')' : n + ' (?)' }, U.el('span', null, n), ed));
      }
    };
    fill();
    this.trialRefill = fill;
    const r = document.getElementById('canvas-wrap').getBoundingClientRect();
    if (this.trialPos) Object.assign(box.style, { left: this.trialPos.x + 'px', top: this.trialPos.y + 'px' });    // (where it was put last)
    else { box.style.top = (r.top + 8) + 'px'; box.style.right = (window.innerWidth - r.right + 18) + 'px'; }
    document.body.append(box);
    Canvas.render();
  },

  // a copy whose tags are the next ones (tank1_level -> tank2_level): the copies of a block were bound again by hand
  duplicateNext() {
    if (!M.selection().length) return;                               // (nothing duplicated: no "Duplicated")
    // (no tag in what is duplicated: a plain duplicate, and said so - "with the next tags" was said of a label)
    const tagged = M.selection().some(p => M.tagsOf(M.get(p)).some(t => !/^sys\./.test(t)));
    M.duplicateSelection(Canvas.grid, true);
    if (!tagged) { this.toast(I18N.t('Duplicated: no tag in it to number'), 3000); return; }
    const made = M.tagNames(), miss = new Set();
    for (const p of M.selection()) M.tagsOf(M.get(p)).forEach(t => { if (!made.includes(t) && !/^sys\./.test(t)) miss.add(t); });
    this.toast(miss.size ? I18N.f('Duplicated with the next tags; not in the project yet: {0}', [...miss].join(', ')) : I18N.t('Duplicated with the next tags'), 4000);
  },
  // ---- copy and paste (also from one screen to another) -------------------
  clip: null,
  copy() {
    const ws = M.copySelection();
    if (!ws.length) return false;
    this.clip = ws;
    // their sizes as drawn (a numeric display with no h was taken as 20 high, and hung out of a popup when pasted), and,
    // for one a flex panel places (it has no x / y: pasted on another screen it went to 0, 0), where it was drawn, in
    // the screen's px (paste() turns that into the px of the panel it goes into)
    const z = M.st.zoom;
    this.clipSizes = M.selection().slice().sort((a, b) => a[a.length - 1] - b[b.length - 1]).map(p => {
      const e = document.querySelector('#canvas [data-path="' + U.pathStr(p) + '"]'), q = e && z > 0 ? e.getBoundingClientRect() : null;
      if (!q) return null;
      const s = { w: q.width / z, h: q.height / z }, o = M.layoutPlaced(p) ? this.screenOrigin() : null;
      if (o) { s.x = Math.round((q.left - o.left) / z); s.y = Math.round((q.top - o.top) / z); }
      return s;
    });
    this.toast(I18N.f('{0} widget(s) copied', ws.length), 1200);
    return true;
  },
  cut() { if (this.copy()) M.deleteSelection(); },
  // the top left corner of the screen as drawn (of the popup's box on a popup screen), in the window
  screenOrigin() {
    const scr = M.screen(), e = scr && scr.popup ? document.querySelector('#canvas .lv-popup-box') : Canvas.root;
    return e ? e.getBoundingClientRect() : null;
  },
  // (`at`: a point of the window - the right click of the menu's Paste: the widgets go there, their top left corner
  // at the pointer; they went where they were copied from, far from the click)
  paste(at) {
    if (!this.clip) return;
    // the box it goes into, as drawn (what would be outside it is moved in: model paste)
    const z = M.st.zoom, scr = M.screen();
    const roomOf = cp => {
      const e = cp.length ? document.querySelector('#canvas [data-path="' + U.pathStr(cp) + '"]') : scr && scr.popup ? document.querySelector('#canvas .lv-popup-box') : null;
      const box = e ? e.querySelector(':scope > .lv-content') || e : null;
      let room = null;
      if (box && z > 0) { const q = box.getBoundingClientRect(); room = { w: q.width / z, h: q.height / z }; }
      else if (!cp.length) { const d = M.display(); room = { w: d.w, h: d.h }; }
      return { box, room };
    };
    // a panel the widgets do not fit in (a right click on a footer bar): into the panel round it, or the screen - they
    // went into it, cut off, and nothing said so
    const ext = this.clipExtent();
    let cp = M.containerPathFor(M.st.sel);
    // a group selected (one thing, as a widget is): beside it - Ctrl+C, Ctrl+V of a group put the copy inside it
    if (cp.length && U.samePath(cp, M.st.sel) && M.flag(M.get(cp), 'group')) cp = M.containerPathFor(cp.slice(0, -1));
    let { box, room } = roomOf(cp), out = false;
    while (cp.length && ext && room && (ext.w > room.w + 0.5 || ext.h > room.h + 0.5)) { cp = M.containerPathFor(cp.slice(0, -1)); ({ box, room } = roomOf(cp)); out = true; }
    let point = null;
    const pbox = box || (!cp.length && !(scr && scr.popup) ? Canvas.root : null);
    if (at && pbox && z > 0) { const q = pbox.getBoundingClientRect(); point = { x: Math.round((at.x - q.left) / z), y: Math.round((at.y - q.top) / z) }; }
    // (a drawn position of the copy is in the screen's px: here, in the px of the box it goes into)
    const so = this.screenOrigin(), bq = box && so && z > 0 ? box.getBoundingClientRect() : null;
    const dx = bq ? (bq.left - so.left) / z : 0, dy = bq ? (bq.top - so.top) / z : 0;
    const sizes = (this.clipSizes || []).map(m => m && typeof m.x === 'number' ? Object.assign({}, m, { x: m.x - dx, y: m.y - dy }) : m);
    M.paste(this.clip, room, sizes, point, cp);
    if (out) this.toast(cp.length ? I18N.t('Too big for that panel: pasted into the one round it') : I18N.t('Too big for that panel: pasted on the screen'), 3500);
    else if (at && cp.length) { const p = M.get(cp); this.toast(I18N.f('Pasted into the panel "{0}"', (p && p.name) || (p && p.type) || ''), 2500); }
  },
  // the size of the widgets copied, as a block (those placed by x / y; drawn sizes where they have none)
  clipExtent() {
    const ws = this.clip || [], sizes = this.clipSizes || [];
    const ps = ws.map((w, i) => ({ w: M.withDrawnPos(w, sizes[i]), s: sizes[i] })).filter(o => o.w.align === undefined || o.w.align === 'top_left');
    if (!ps.length) return null;
    const side = (o, k, d) => typeof o.w[k] === 'number' ? o.w[k] : o.s && o.s[k] > 0 ? o.s[k] : d;
    // (a line: the box of its points - M.pointsBox)
    const bx = o => { const b = M.pointsBox(o.w), x = U.num(o.w.x, 0), y = U.num(o.w.y, 0);
      return b ? { x: x + b.x, y: y + b.y, r: x + b.x + b.w, b: y + b.y + b.h } : { x, y, r: x + side(o, 'w', 40), b: y + side(o, 'h', 20) }; };
    const bs = ps.map(bx), x0 = Math.min(...bs.map(b => b.x)), y0 = Math.min(...bs.map(b => b.y));
    return { w: Math.max(...bs.map(b => b.r)) - x0, h: Math.max(...bs.map(b => b.b)) - y0 };
  },

  // ---- screen tabs: the screens being worked on, above the canvas -----------
  tabs: [],                                         // the files of the open screens
  renderTabs() {
    const bar = document.getElementById('screen-tabs'), st = M.st;
    bar.hidden = Panels.view !== 'screen' || !st.screens.length;
    bar.innerHTML = '';
    if (bar.hidden) return;
    const files = st.screens.map(s => s.file), cur = st.screens[st.cur];
    // a tab whose screen goes (deleted) is kept in mind, and comes back where it was when the screen does (undo; it
    // came back only in the list of the other screens)
    this.tabsGone = this.tabsGone || {};
    this.tabs.forEach((f, i) => { if (!files.includes(f)) this.tabsGone[f] = i; });
    this.tabs = this.tabs.filter(f => files.includes(f));
    for (const f of Object.keys(this.tabsGone)) if (files.includes(f)) {
      if (!this.tabs.includes(f)) this.tabs.splice(Math.min(this.tabsGone[f], this.tabs.length), 0, f);
      delete this.tabsGone[f];
    }
    if (cur && !this.tabs.includes(cur.file)) this.tabs.push(cur.file);
    for (const f of this.tabs) {
      const i = files.indexOf(f), s = st.screens[i];
      bar.append(U.el('div', { class: 'stab' + (i === st.cur ? ' active' : ''), title: s.file,
        onmousedown: e => { if (e.button === 1) { e.preventDefault(); this.closeTab(f); } },
        onclick: () => { if (i !== M.st.cur) M.selectScreen(i); } },
        // (the start screen: an arrow - a dot here looked like the dot that means "not saved" in the title, D18)
        U.el('span', { title: st.project.start_screen === s.data.name ? I18N.t('start screen') : undefined }, (st.project.start_screen === s.data.name ? '▶ ' : '') + s.data.name),
        this.tabs.length > 1 ? U.el('span', { class: 'x', title: 'Close the tab (the screen stays in the project)', onclick: e => { e.stopPropagation(); this.closeTab(f); } }, '×') : null));
    }
    // "+" makes a new screen (it looked like that, but it only opened one there was); the screens that
    // have no tab are in a list of their own
    const rest = st.screens.filter(s => !this.tabs.includes(s.file));
    if (rest.length) {
      const sel = U.el('select', { class: 'stab-more', title: 'Open another screen in a tab', onchange: e => { const i = files.indexOf(e.target.value); if (i >= 0) M.selectScreen(i); } },
        U.el('option', { value: '' }, ''), ...rest.map(s => U.el('option', { value: s.file }, s.data.name)));   // (the list's own arrow says it)
      bar.append(sel);
    }
    bar.append(U.el('button', { class: 'stab-add', title: 'New screen', onclick: () => this.newScreen() }, '+'));
    // which language the canvas shows the texts ("@id") in: only for a project with texts in more than one
    // language (as "Preview in" of the Texts view)
    const langs = M.languages();
    if (langs.length > 1) bar.append(U.el('span', { class: 'grow' }),
      U.el('select', { class: 'stab-lang', title: 'The language the canvas shows the texts (@id) in. The device starts in the start language of the project (Texts tab)',
        onchange: e => { M.st.previewLang = e.target.value; this.doRefresh(); } },
        ...langs.map(l => U.el('option', { value: l, selected: l === M.previewLanguage() }, I18N.f('Texts: {0}', l)))));
  },
  // A screen's name is its file name: letters, digits, _ and - only. Other letters were turned into _ without a word
  // ("タンク監視" became "_____"): refused here, with what can be used.
  screenNameOk(n) {
    if (/^[A-Za-z0-9_\-]*$/.test(String(n).trim())) return true;
    this.toast(I18N.t('A screen name is letters A-Z, digits, _ and - (it is the file name): left as it was'), 4000);
    return false;
  },
  // The check of the dialogs that ask a screen name (new, rename; `except`: the screen renamed): the dialog stays open
  // with what is wrong and a name that can be used - a name in Japanese was refused after the dialog had closed, and
  // the name and the new screen were lost
  screenNameCheck(except) {
    return v => {
      const p = M.screenNameProblem(v, except);
      return p ? { error: p === 'chars' ? 'A screen name is letters A-Z, digits, _ and - only (it is the file name)' : p === 'taken' ? 'Another screen has this name' : 'Type a name',
        suggest: M.freeScreenName() } : null;
    };
  },
  // a new screen, on the template chosen in the Screens tab (as its "Add screen" does)
  async newScreen() {
    const n = await this.prompt('New screen name', M.freeScreenName(), this.screenNameCheck());
    if (n && !M.addScreen(n, Panels.newScreenTemplate || '')) this.toast('name already used or invalid', 2500);
  },
  closeTab(file) {
    if (this.tabs.length < 2) return;
    const at = this.tabs.indexOf(file), cur = M.st.screens[M.st.cur];
    this.tabs.splice(at, 1);
    if (cur && cur.file === file) { const next = this.tabs[Math.min(at, this.tabs.length - 1)]; M.selectScreen(M.st.screens.findIndex(s => s.file === next)); }
    else this.renderTabs();
  },
  nextTab(dir) {
    const cur = M.st.screens[M.st.cur];
    if (!cur || this.tabs.length < 2) return;
    const next = this.tabs[(this.tabs.indexOf(cur.file) + dir + this.tabs.length) % this.tabs.length];
    M.selectScreen(M.st.screens.findIndex(s => s.file === next));
  },

  // ---- context menu -------------------------------------------------------------
  // items: [{ label, key, onclick, disabled }] or null for a separator
  menu(x, y, items) {
    this.closeMenu();
    const m = U.el('div', { id: 'ctx-menu' });
    for (const it of items) {
      if (!it) { m.append(U.el('div', { class: 'sep' })); continue; }
      m.append(U.el('div', { class: 'mi' + (it.disabled ? ' off' : ''), onclick: () => { if (it.disabled) return; this.closeMenu(); it.onclick(); } },
        U.el('span', null, I18N.t(it.label)), U.el('span', { class: 'k' }, it.key || '')));
    }
    document.body.append(m);
    m.style.left = Math.max(0, Math.min(x, window.innerWidth - m.offsetWidth - 4)) + 'px';
    m.style.top = Math.max(0, Math.min(y, window.innerHeight - m.offsetHeight - 4)) + 'px';
    setTimeout(() => document.addEventListener('mousedown', this._menuOff = e => { if (!m.contains(e.target)) this.closeMenu(); }), 0);
  },
  closeMenu() {
    const m = document.getElementById('ctx-menu');
    if (m) m.remove();
    if (this._menuOff) { document.removeEventListener('mousedown', this._menuOff); this._menuOff = null; }
  },
  // Group / ungroup (the right-click menu): measured where the widgets are drawn, so that nothing moves
  group() {
    const rects = M.selection().map(p => Canvas.rect(p));
    if (rects.some(r => !r)) return;
    if (!M.groupSelection(rects)) this.toast('Only widgets of a panel without a layout (or of the screen) can be grouped', 3500);
  },
  // (a widget of a group selected: its group - right-clicking a widget of it selected the widget, and Ungroup was off)
  ungroupPath() {
    const sels = M.selection(); if (sels.length !== 1) return null;
    const s = sels[0], par = s.length > 1 ? M.get(s.slice(0, -1)) : null;
    return M.flag(M.get(s), 'group') || !par || !M.flag(par, 'group') ? s : s.slice(0, -1);
  },
  canUngroup() {
    const sels = M.selection(), up = this.ungroupPath(), p = up ? M.get(up) : null;
    return !!(p && sels.length === 1 && up.length && p.type === 'panel' && Array.isArray(p.children) && p.children.length && !p.flex && !(M.parent(up) || {}).flex);
  },
  ungroup() {
    if (!this.canUngroup()) return;
    const path = this.ungroupPath(), z = M.st.zoom || 1;
    const pel = document.querySelector('#canvas [data-path="' + U.pathStr(path) + '"]'), op = pel && pel.offsetParent;
    if (!op) return;
    const o = op.getBoundingClientRect();
    const rects = M.get(path).children.map((c, k) => {
      const e = document.querySelector('#canvas [data-path="' + U.pathStr(path.concat(k)) + '"]'); if (!e) return null;
      const r = e.getBoundingClientRect();
      return { x: (r.left - o.left) / z - op.clientLeft, y: (r.top - o.top) / z - op.clientTop, w: e.offsetWidth, h: e.offsetHeight };
    });
    if (rects.some(r => !r)) return;
    M.ungroup(path, rects);
  },
  // (`first`: items put before the others - the canvas gives "Add a point here" on a side of a line / polygon)
  // (`at`: the point of a right click on the canvas: Paste puts the widgets there)
  widgetMenu(e, path, first, at) {
    // a right click on something that is not selected selects it first
    if (!M.selection().some(p => U.samePath(p, path)) && !(path.length === 0 && U.samePath(M.st.sel, []))) this.select(path);
    const n = M.selection().length, none = n === 0;
    this.menu(e.clientX, e.clientY, [
      ...(first && first.length ? first.concat([null]) : []),
      { label: 'Cut', key: 'Ctrl+X', disabled: none, onclick: () => this.cut() },
      { label: 'Copy', key: 'Ctrl+C', disabled: none, onclick: () => this.copy() },
      { label: 'Paste', key: 'Ctrl+V', disabled: !this.clip, onclick: () => this.paste(at) },
      { label: 'Duplicate', key: 'Ctrl+D', disabled: none, onclick: () => M.duplicateSelection(Canvas.grid) },
      { label: 'Duplicate with tag numbers + 1', key: 'Ctrl+Shift+D', disabled: none, onclick: () => this.duplicateNext() },
      { label: 'Delete', key: 'Del', disabled: none, onclick: () => M.deleteSelection() },
      null,
      { label: 'Copy style', key: 'Ctrl+Alt+C', disabled: none, onclick: () => this.copyStyle() },
      { label: 'Paste style', key: 'Ctrl+Alt+V', disabled: none || !this.styleClip, onclick: () => M.pasteStyle(this.styleClip) },
      null,
      M.flag(M.selected(), 'locked') ? { label: 'Unlock', disabled: none, onclick: () => M.setFlag('locked', false) } : { label: 'Lock (cannot be clicked on the canvas)', disabled: none, onclick: () => M.setFlag('locked', true) },
      M.flag(M.selected(), 'hidden') ? { label: 'Show on the canvas', disabled: none, onclick: () => M.setFlag('hidden', false) } : { label: 'Hide on the canvas (designer only)', disabled: none, onclick: () => M.setFlag('hidden', true) },
      { label: 'Show all / unlock all', disabled: !M.anyFlag('hidden') && !M.anyFlag('locked'), onclick: () => M.clearFlag() },
      null,
      { label: 'Group into a panel', disabled: none || !!(M.parent(M.selection()[0]) || {}).flex, onclick: () => this.group() },
      { label: 'Ungroup', disabled: !this.canUngroup(), onclick: () => this.ungroup() },
      null,
      { label: 'Bring to front', disabled: none, onclick: () => M.orderSelection('front') },
      { label: 'One step forward', disabled: none || M.selection().length > 1, onclick: () => M.moveWidget(M.st.sel, 1) },
      { label: 'One step back', disabled: none || M.selection().length > 1, onclick: () => M.moveWidget(M.st.sel, -1) },
      { label: 'Send to back', disabled: none, onclick: () => M.orderSelection('back') },
      null,
      // (several selected: lining them up from here too - it was only in the properties)
      ...(M.selection().length > 1 && !(M.parent(M.selection()[0]) || {}).flex ? [
        ['left', 'Align left edges'], ['hcenter', 'Align centers horizontally'], ['right', 'Align right edges'],
        ['top', 'Align top edges'], ['vcenter', 'Align centers vertically'], ['bottom', 'Align bottom edges'],
        ['hdist', 'Space out horizontally (equal gaps)'], ['vdist', 'Space out vertically (equal gaps)']]
        .map(([k, label]) => ({ label, disabled: (k === 'hdist' || k === 'vdist') && M.selection().length < 3,
          onclick: () => M.arrange(k, M.selection().map(p => Object.assign({ path: p }, Canvas.rect(p))).filter(r => r.w !== undefined)) })).concat([null]) : []),
      { label: 'Select all in this panel', key: 'Ctrl+A', onclick: () => { M.selectSiblings(); this.selectionChanged(); } },
    ]);
  },

  styleClip: null,
  copyStyle() { const w = M.selected(); if (w && M.st.sel.length) { this.styleClip = M.styleOf(w); this.toast('Style copied', 1200); } },
});
