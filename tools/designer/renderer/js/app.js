// Application wiring: toolbar, keyboard, host bridge, dialogs. Global `App`, `host`.
'use strict';

// Functions the C++ host binds into the page (window.hml_*). Each returns a Promise.
const host = {
  call(name, ...args) {
    const f = window[name];
    if (typeof f !== 'function') return Promise.resolve({ ok: false, error: 'host function missing: ' + name });
    return f(...args).catch(e => ({ ok: false, error: String(e) }));
  },
  info: () => host.call('hml_info'),
  closeAck: () => host.call('hml_closeAck'),
  quit: () => host.call('hml_quit'),
  readProject: (p, workingCopy) => host.call('hml_readProject', p, !!workingCopy),
  projectStamp: (dir, files) => host.call('hml_projectStamp', dir || '', files || []),
  openFolder: dir => host.call('hml_openFolder', dir || ''),
  installSkill: () => host.call('hml_installSkill'),
  addFont: (dir, which) => host.call('hml_addFont', dir || '', which || 'ja'),
  addIcons: dir => host.call('hml_addIcons', dir || ''),
  writeFiles: (dir, files) => host.call('hml_writeFiles', dir, files),
  openDialog: (kind, dir) => host.call('hml_openDialog', kind, dir || ''),
  saveDialog: (name, dir) => host.call('hml_saveDialog', name, dir || ''),
  pickImage: dir => host.call('hml_pickImage', dir || ''),
  preview: (p, s) => host.call('hml_preview', p, s),
  compare: o => host.call('hml_compare', o),
  saveRecord: (name, text) => host.call('hml_saveRecord', name, text),
  launch: p => host.call('hml_launch', p),
  runLog: from => host.call('hml_runLog', from || 0),
  runStop: () => host.call('hml_runStop'),
  deploy: o => host.call('hml_deploy', o),
  capabilities: p => host.call('hml_capabilities', p),
  directInfo: o => host.call('hml_directInfo', o),
  directDeploy: o => host.call('hml_directDeploy', o),
  deployCheck: o => host.call('hml_deployCheck', o),
  serialPorts: o => host.call('hml_serialPorts', o || {}),
  folderInfo: dir => host.call('hml_folderInfo', dir || ''),
  archiveDir: (file, clean) => host.call('hml_archiveDir', file, !!clean),
  packProject: (dir, file) => host.call('hml_packProject', dir, file),
  copyProjectFiles: (from, to) => host.call('hml_copyProjectFiles', from || '', to),
  localSettings: (p, o) => host.call('hml_localSettings', p || '', o || null),
  keyInfo: o => host.call('hml_keyInfo', o),
  keySend: o => host.call('hml_keySend', o),
  setTitle: t => host.call('hml_setTitle', t),
  settings: o => host.call('hml_settings', o || null),
};

const App = {
  info: {}, refreshTimer: 0,

  // The side panels: their borders are dragged to another width (kept on this PC); a double-click
  // gives the default (the width of the window decides it, see style.css) back.
  splitters() {
    const KEY = 'hml.panels', saved = (() => { try { return JSON.parse(localStorage.getItem(KEY) || '{}') || {}; } catch (_) { return {}; } })();
    const sides = { left: document.getElementById('left'), right: document.getElementById('right') };
    const apply = () => { for (const k of ['left', 'right']) sides[k].style.width = typeof saved[k] === 'number' ? saved[k] + 'px' : ''; };
    apply();
    for (const [id, side] of [['split-left', 'left'], ['split-right', 'right']]) {
      const sp = document.getElementById(id);
      if (!sp) continue;
      sp.addEventListener('mousedown', e => {
        if (e.button !== 0) return;
        e.preventDefault();
        const x0 = e.clientX, w0 = sides[side].getBoundingClientRect().width;
        sp.classList.add('dragging');
        const move = ev => {
          const w = Math.round(Math.max(160, Math.min(Math.min(640, window.innerWidth * 0.45), w0 + (side === 'left' ? ev.clientX - x0 : x0 - ev.clientX))));
          saved[side] = w; apply();
        };
        const up = () => {
          document.removeEventListener('mousemove', move); document.removeEventListener('mouseup', up);
          sp.classList.remove('dragging');
          try { localStorage.setItem(KEY, JSON.stringify(saved)); } catch (_) {}
          if (M.st.project && Panels.view === 'screen') { if (this.fitted) this.refit(); else Canvas.render(); }
        };
        document.addEventListener('mousemove', move); document.addEventListener('mouseup', up);
      });
      sp.addEventListener('dblclick', () => { delete saved[side]; apply(); try { localStorage.setItem(KEY, JSON.stringify(saved)); } catch (_) {} this.refit(); });
    }
  },

  async init() {
    this.splitters();
    Canvas.init(); Tree.init(); Props.init(); Panels.init();
    const q = id => document.getElementById(id);
    q('b-new').onclick = () => this.newProjectDialog();
    q('b-open').onclick = () => this.openDialog();
    q('b-recent').onclick = () => this.recentDialog();
    q('b-keys').onclick = () => this.shortcutsDialog();
    // "more": opens under its button; a choice or a click anywhere else closes it
    const more = q('more-menu');
    q('b-more').onclick = e => { e.stopPropagation(); more.hidden = !more.hidden; };
    document.addEventListener('click', () => { more.hidden = true; });
    document.addEventListener('keydown', e => { if (e.key === 'Escape') more.hidden = true; });
    q('canvas-wrap').addEventListener('dragover', e => Canvas.onDragOver(e));
    q('canvas-wrap').addEventListener('drop', e => Canvas.onDrop(e));
    q('b-save').onclick = () => this.save(false);
    q('b-saveas').onclick = () => this.save(true);
    q('b-undo').onclick = () => M.undo();
    q('b-redo').onclick = () => M.redo();
    q('b-compare').onclick = () => this.compareDialog(null);
    q('b-saveas2').onclick = () => q('b-saveas').click();             // (in the ... menu when the window is narrow)
    // the grid: kept on this PC; 0 = none
    const gsel = q('sel-grid');
    try { Canvas.grid = Math.max(0, Number(localStorage.getItem('hml.grid')) || 0); } catch (_) { Canvas.grid = 0; }
    const gridOptions = () => {
      gsel.innerHTML = '';
      for (const g of [0, 5, 8, 10, 16, 20]) gsel.append(U.el('option', { value: g, selected: g === Canvas.grid }, g ? I18N.f('Grid {0}', g) : I18N.t('No grid')));
    };
    gridOptions(); this.gridOptions = gridOptions;
    gsel.onchange = () => { Canvas.grid = Number(gsel.value) || 0; try { localStorage.setItem('hml.grid', String(Canvas.grid)); } catch (_) {} Canvas.render(); };
    q('b-trial').onclick = () => this.trialPanel();
    q('b-zoom-in').onclick = () => this.zoom(M.st.zoom * 1.25);
    q('b-zoom-out').onclick = () => this.zoom(M.st.zoom / 1.25);
    q('b-zoom-fit').onclick = () => this.zoomFit();
    q('b-json').onclick = () => this.jsonDialog();
    q('b-preview').onclick = () => this.preview();
    q('b-run').onclick = () => this.run();
    q('runlog-stop').onclick = () => this.runStop();
    q('runlog-close').onclick = () => this.runLogShow(false);
    q('runlog-copy').onclick = () => { navigator.clipboard.writeText(q('runlog-text').textContent).then(() => this.toast('Copied.'), () => this.toast('Could not copy.')); };
    q('status-run').onclick = () => this.runLogShow(q('runlog').hidden);
    q('b-deploy').onclick = () => this.deployDialog();
    q('b-ai').onclick = () => this.aiDialog();
    // files changed from outside (an AI assistant, a text editor): looked for when the window
    // gets the focus back, and every few seconds while it has it
    window.addEventListener('focus', () => this.checkOutside());
    setInterval(() => { if (document.hasFocus()) this.checkOutside(); }, 3000);
    q('sel-screen').onchange = e => { Panels.showView('screen'); M.selectScreen(Number(e.target.value)); };
    q('t-dup').onclick = () => M.duplicateSelection();
    q('t-del').onclick = () => M.deleteSelection();
    q('status-prob').onclick = () => this.problemsDialog();
    q('b-replace').onclick = () => this.replaceDialog();
    q('t-up').onclick = () => M.moveWidget(M.st.sel, -1);
    q('t-down').onclick = () => M.moveWidget(M.st.sel, 1);
    // (in or out of a panel from the tree: the widget stays where it is drawn - it jumped by the panel's place)
    const drawnIn = (path, into) => {
      const el = document.querySelector('#canvas [data-path="' + U.pathStr(path) + '"]');
      const box = into.length ? document.querySelector('#canvas [data-path="' + U.pathStr(into) + '"] > .lv-content') : document.querySelector('#canvas > .lv-content');
      if (!el || !box) return undefined;
      const a = el.getBoundingClientRect(), b = box.getBoundingClientRect(), z = M.st.zoom || 1;
      return { x: (a.left - b.left) / z, y: (a.top - b.top) / z };
    };
    q('t-in').onclick = () => { const p = M.st.sel; if (!p || !p.length) return; M.reparentWidget(p, 'in', drawnIn(p, p.slice(0, -1).concat(p[p.length - 1] - 1))); };
    q('t-out').onclick = () => { const p = M.st.sel; if (!p || p.length < 2) return; M.reparentWidget(p, 'out', drawnIn(p, p.slice(0, -2))); };
    document.addEventListener('keydown', e => this.onKey(e));
    // The right button: the designer's own menu on a widget (canvas, tree); a text field keeps the browser's (cut, copy,
    // paste); anywhere else nothing - the browser's menu (back, reload, save as, print ...) has nothing to do with the designer.
    document.addEventListener('contextmenu', e => {
      if (e.defaultPrevented) return;
      const t = e.target;
      const editable = t && t.closest && t.closest('input:not([type=checkbox]):not([type=radio]):not([type=color]):not([type=range]), textarea, [contenteditable]:not([contenteditable=false])');
      if (!editable) e.preventDefault();
    });
    window.addEventListener('resize', U.debounce(() => { this.status(); this.refit(); }, 200));

    this.info = (await host.info()) || {};
    // the language of the designer: what was chosen before, else the system's
    const saved = (await host.settings()) || {};
    I18N.init(saved.lang);
    this.recent = Array.isArray(saved.recent) ? saved.recent.filter(p => typeof p === 'string') : [];
    // (what the settings file holds is cleaned like a library from outside: somebody may have edited it)
    this.library = M.libraryImport(JSON.stringify(Array.isArray(saved.library) ? saved.library : []), []).parts;
    const langSel = q('sel-lang');
    for (const [code, name] of Object.entries(I18N.LANGS)) langSel.append(U.el('option', { value: code, selected: code === I18N.lang }, name));
    langSel.onchange = () => { I18N.set(langSel.value); host.settings({ lang: I18N.lang }); this.staticTexts(); this.doRefresh(); };
    this.staticTexts();
    if (this.info.argvProject) await this.open(this.info.argvProject);
    else { M.newProject('New HMI', 800, 480); M.st.dirty = false; await this.offerRecovery(); }
    this.refresh();
    if (!this.info.runtime) this.toast('hml_runtime not found next to the designer: Preview / Run are unavailable');
  },

  // The texts that are part of the page itself (toolbar, tabs): shown in the chosen language.
  // a fingerprint as the device shows it, to be compared by eye: "SHA256:" and groups of four
  fpRead(fp) {
    const s = String(fp || ''), i = s.indexOf(':');
    return i < 0 ? s : s.slice(0, i + 1) + ' ' + (s.slice(i + 1).match(/.{1,4}/g) || []).join(' ');
  },

  staticTexts() {
    if (this.gridOptions) this.gridOptions();                // (its words are made in the language shown)
    for (const b of document.querySelectorAll('#toolbar button, #left-tabs button, #center-tabs button, #runlog-head button, #runlog-head b')) {
      if (b.dataset.i18n === undefined) b.dataset.i18n = b.textContent;
      if (/[A-Za-z]/.test(b.dataset.i18n)) b.textContent = I18N.t(b.dataset.i18n);       // (not the arrow / symbol buttons)
    }
    for (const b of document.querySelectorAll('#toolbar [title], #center-tabs [title], #tree-tools [title], #runlog-head [title], .splitter[title]')) {
      if (b.dataset.i18nTitle === undefined) b.dataset.i18nTitle = b.title;
      b.title = I18N.t(b.dataset.i18nTitle);
    }
    this.runLogState();
    const scr = document.querySelector('#toolbar label');                                 // "Screen <select>"
    if (scr && scr.firstChild && scr.firstChild.nodeType === 3) {
      if (scr.dataset.i18n === undefined) scr.dataset.i18n = scr.firstChild.textContent;
      scr.firstChild.textContent = I18N.t(scr.dataset.i18n.trim()) + ' ';
    }
  },

  // ---- refresh -----------------------------------------------------------
  refresh() {
    if (this.refreshTimer) return;
    this.refreshTimer = setTimeout(() => { this.refreshTimer = 0; this.doRefresh(); }, 0);
  },
  doRefresh() {
    const ae = document.activeElement, fk = ae && ae.dataset ? ae.dataset.fk : null;
    this.problems = M.problems();
    this.autosave();
    { const tb = document.getElementById('trial'); if (tb && tb.dataset.scr !== String(M.st.cur) && this.trialRefill) this.trialRefill(); }
    this.renderTabs();
    Canvas.render(); Tree.render(); Props.render(); Panels.render(); this.toolbar(); this.status();
    this.emptyHint();
    if (fk) { const e = document.querySelector('[data-fk="' + CSS.escape(fk) + '"]'); if (e) e.focus(); }
  },
  // An empty screen says what to do next (a new project starts with one).
  emptyHint() {
    const wrap = document.getElementById('canvas-wrap'), scr = M.screen();
    let h = document.getElementById('canvas-empty');
    if (!scr || (scr.children || []).length || scr.template) { if (h) h.remove(); return; }
    if (!h) { h = U.el('div', { id: 'canvas-empty' }); wrap.append(h); }
    h.innerHTML = '';
    h.append(U.el('b', null, I18N.t('This screen is empty')),
      U.el('span', null, I18N.t('Click a widget in the list at the left, or drag it here. "Ready-made buttons" already do something.')));
  },
  select(path) { M.st.sel = path; M.st.more = []; this.selectionChanged(); },
  selectionChanged() { Canvas.render(); Tree.render(); Props.render(); this.status(); },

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
    const walk = w => { const b = w.bind; if (typeof b === 'string') add(b); else if (b && typeof b === 'object') Object.values(b).forEach(add);
      (w.children || []).forEach(walk); };
    if (scr) walk(scr);
    // (and what its template shows: a header, a navigation - drawn on the canvas, they follow the values too)
    if (scr && scr.template !== undefined) for (const layer of M.templateChain(scr).layers) walk(layer);
    return [...names].filter(Boolean).sort();
  },
  trialPanel() {
    const old = document.getElementById('trial');
    if (old) { old.remove(); Canvas.trial = null; document.getElementById('b-trial').classList.remove('on'); Canvas.render(); return; }
    Canvas.trial = {};
    document.getElementById('b-trial').classList.add('on');
    const box = U.el('div', { id: 'trial' });
    const tags = (M.st.project && M.st.project.tags) || [];
    const fill = () => {
      box.innerHTML = '';
      box.dataset.scr = String(M.st.cur);
      const names = this.screenTags();
      box.append(U.el('div', { class: 'trial-head' }, U.el('b', null, I18N.t('Try values')),
        U.el('button', { class: 'mini', title: I18N.t('Back to the initial values'), onclick: () => { Canvas.trial = {}; fill(); Canvas.render(); } }, I18N.t('Reset')),
        U.el('button', { class: 'mini', title: I18N.t('Close'), onclick: () => this.trialPanel() }, '×')));
      if (!names.length) box.append(U.el('div', { class: 'hint' }, I18N.t('No widget of this screen is bound to a tag.')));
      for (const n of names) {
        const t = tags.find(x => x.name === n) || {};
        const cur = n in Canvas.trial ? Canvas.trial[n] : Canvas.tagInit(n);
        const set = v => { Canvas.trial[n] = v; Canvas.render(); };
        let ed;
        if (t.type === 'bool') ed = U.el('input', { type: 'checkbox', checked: !!cur, onchange: e => set(e.target.checked) });
        else if (t.type === 'string') ed = U.el('input', { type: 'text', value: cur === undefined ? '' : cur, oninput: e => set(e.target.value) });
        else ed = U.el('input', { type: 'number', step: 'any', value: cur === undefined ? '' : cur, oninput: e => { if (e.target.value !== '' && !isNaN(Number(e.target.value))) set(Number(e.target.value)); } });
        box.append(U.el('label', { class: 'row', title: t.type ? n + ' (' + t.type + ')' : n + ' (?)' }, U.el('span', null, n), ed));
      }
    };
    fill();
    this.trialRefill = fill;
    const r = document.getElementById('canvas-wrap').getBoundingClientRect();
    box.style.top = (r.top + 8) + 'px'; box.style.right = (window.innerWidth - r.right + 18) + 'px';
    document.body.append(box);
    Canvas.render();
  },

  // ---- copy and paste (also from one screen to another) -------------------
  clip: null,
  copy() {
    const ws = M.copySelection();
    if (!ws.length) return false;
    this.clip = ws;
    this.toast(I18N.f('{0} widget(s) copied', ws.length), 1200);
    return true;
  },
  cut() { if (this.copy()) M.deleteSelection(); },
  paste() { if (this.clip) M.paste(this.clip); },

  // ---- screen tabs: the screens being worked on, above the canvas -----------
  tabs: [],                                         // the files of the open screens
  renderTabs() {
    const bar = document.getElementById('screen-tabs'), st = M.st;
    bar.hidden = Panels.view !== 'screen' || !st.screens.length;
    bar.innerHTML = '';
    if (bar.hidden) return;
    const files = st.screens.map(s => s.file), cur = st.screens[st.cur];
    this.tabs = this.tabs.filter(f => files.includes(f));
    if (cur && !this.tabs.includes(cur.file)) this.tabs.push(cur.file);
    for (const f of this.tabs) {
      const i = files.indexOf(f), s = st.screens[i];
      bar.append(U.el('div', { class: 'stab' + (i === st.cur ? ' active' : ''), title: s.file,
        onmousedown: e => { if (e.button === 1) { e.preventDefault(); this.closeTab(f); } },
        onclick: () => { if (i !== M.st.cur) M.selectScreen(i); } },
        U.el('span', null, (st.project.start_screen === s.data.name ? '● ' : '') + s.data.name),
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
  },
  // a new screen, on the template chosen in the Screens tab (as its "Add screen" does)
  async newScreen() {
    const n = await this.prompt('New screen name', 'screen' + (M.st.screens.length + 1));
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
  widgetMenu(e, path) {
    // a right click on something that is not selected selects it first
    if (!M.selection().some(p => U.samePath(p, path)) && !(path.length === 0 && U.samePath(M.st.sel, []))) this.select(path);
    const n = M.selection().length, none = n === 0;
    this.menu(e.clientX, e.clientY, [
      { label: 'Cut', key: 'Ctrl+X', disabled: none, onclick: () => this.cut() },
      { label: 'Copy', key: 'Ctrl+C', disabled: none, onclick: () => this.copy() },
      { label: 'Paste', key: 'Ctrl+V', disabled: !this.clip, onclick: () => this.paste() },
      { label: 'Duplicate', key: 'Ctrl+D', disabled: none, onclick: () => M.duplicateSelection() },
      { label: 'Delete', key: 'Del', disabled: none, onclick: () => M.deleteSelection() },
      null,
      { label: 'Copy style', key: 'Ctrl+Alt+C', disabled: none, onclick: () => this.copyStyle() },
      { label: 'Paste style', key: 'Ctrl+Alt+V', disabled: none || !this.styleClip, onclick: () => M.pasteStyle(this.styleClip) },
      null,
      M.flag(M.selected(), 'locked') ? { label: 'Unlock', disabled: none, onclick: () => M.setFlag('locked', false) } : { label: 'Lock (cannot be clicked on the canvas)', disabled: none, onclick: () => M.setFlag('locked', true) },
      M.flag(M.selected(), 'hidden') ? { label: 'Show on the canvas', disabled: none, onclick: () => M.setFlag('hidden', false) } : { label: 'Hide on the canvas (designer only)', disabled: none, onclick: () => M.setFlag('hidden', true) },
      { label: 'Show all / unlock all', disabled: !M.anyFlag('hidden') && !M.anyFlag('locked'), onclick: () => M.clearFlag() },
      null,
      { label: 'Bring to front', disabled: none, onclick: () => M.orderSelection('front') },
      { label: 'Send to back', disabled: none, onclick: () => M.orderSelection('back') },
      null,
      { label: 'Select all in this panel', key: 'Ctrl+A', onclick: () => { M.selectSiblings(); this.selectionChanged(); } },
    ]);
  },

  styleClip: null,
  copyStyle() { const w = M.selected(); if (w && M.st.sel.length) { this.styleClip = M.styleOf(w); this.toast('Style copied', 1200); } },

  // ---- texts to and from a spreadsheet (translators work in one) ---------------------
  textsCsvDialog() {
    const ta = U.el('textarea', { class: 'csv', spellcheck: false, value: M.textsCsv() });
    const out = U.el('div');
    const body = U.el('div', null, U.el('div', { class: 'hint' }, 'One text per line: id, then one column per language (the first line names them). Copy this into a spreadsheet for the translators, or paste their lines here (commas or tabs) and press Import: the texts are replaced, new languages are added.'), ta, out);
    this.modal({ title: 'Texts: import / export', body, buttons: [
      { label: 'Copy', onclick: () => { ta.select(); try { document.execCommand('copy'); } catch (_) {} return false; } },
      { label: 'Close' },
      { label: 'Import', primary: true, onclick: () => {
        const r = M.importTextsCsv(ta.value);
        out.innerHTML = '';
        if (r.errors.length) { out.append(U.el('div', { class: 'warn' }, I18N.t('Nothing was imported:')), U.el('pre', null, r.errors.join('\n'))); return false; }
        this.toast(I18N.f('{0} text(s) imported', r.count), 2500);
      } }] });
  },

  // ---- recipes to and from a spreadsheet ----------------------------------------
  recipesCsvDialog(bi) {
    const b = M.recipeBooks()[bi];
    if (!b) return;
    const ta = U.el('textarea', { class: 'csv', spellcheck: false, value: M.recipesCsv(bi) });
    const out = U.el('div');
    const body = U.el('div', null, U.el('div', { class: 'hint' }, 'One recipe per line: name, then one value per item. Copy this into a spreadsheet, or paste lines from one here (commas or tabs) and press Import: the recipes of the book are replaced. Cells that a spreadsheet would read as a formula get a leading apostrophe.'), ta, out);
    this.modal({ title: I18N.f('Recipes "{0}": import / export', b.name), body, buttons: [
      { label: 'Copy', onclick: () => { ta.select(); try { document.execCommand('copy'); } catch (_) {} return false; } },
      { label: 'Close' },
      { label: 'Import', primary: true, onclick: () => {
        const r = M.importRecipesCsv(bi, ta.value);
        out.innerHTML = '';
        if (r.errors.length) { out.append(U.el('div', { class: 'warn' }, I18N.t('Nothing was imported:')), U.el('pre', null, r.errors.join('\n'))); return false; }
        this.toast(I18N.f('{0} recipe(s) imported', r.count), 2500);
      } }] });
  },

  // ---- tags to and from a spreadsheet -------------------------------------------
  tagsCsvDialog() {
    const ta = U.el('textarea', { class: 'csv', spellcheck: false, value: M.exportTags() });
    const out = U.el('div');
    const body = U.el('div', null,
      U.el('div', { class: 'hint' }, 'One tag per line: name, type, init, min, max. Copy this into a spreadsheet, or paste lines from one here (commas or tabs) and press Import. A tag that already exists is updated; nothing is deleted.'),
      ta, out);
    this.modal({ title: 'Tags: import / export', body, buttons: [
      { label: 'Copy', onclick: () => { ta.select(); try { document.execCommand('copy'); } catch (_) {} return false; } },
      { label: 'Close' },
      { label: 'Import', primary: true, onclick: () => {
        const r = M.importTags(ta.value);
        out.innerHTML = '';
        if (r.errors.length) { out.append(U.el('div', { class: 'warn' }, I18N.t('Nothing was imported:')), U.el('pre', null, r.errors.join('\n'))); return false; }
        this.toast(I18N.f('{0} tag(s) added, {1} updated', r.added, r.updated), 2500);
      } },
      { label: 'From a PLC file …', onclick: () => { setTimeout(() => this.plcImportDialog(), 0); } }] });
  },

  // ---- tags and their addresses from a PLC program's export (plc_import.js) -------
  // Bytes of a file as text: UTF-8 / UTF-16 by their BOM, else UTF-8, else Shift_JIS (GX Works2)
  decodeText(buf) {
    const b = new Uint8Array(buf);
    if (b[0] === 0xFF && b[1] === 0xFE) return new TextDecoder('utf-16le').decode(b);
    if (b[0] === 0xFE && b[1] === 0xFF) return new TextDecoder('utf-16be').decode(b);
    try { return new TextDecoder('utf-8', { fatal: true }).decode(b); }
    catch (_) { try { return new TextDecoder('shift_jis').decode(b); } catch (e) { return new TextDecoder('utf-8').decode(b); } }
  },
  plcImportDialog() {
    let parsed = null, chosen = new Set(), q = '';
    const LIMIT = 500;                                   // rows drawn at once (a filter finds the others)
    const out = U.el('div'), list = U.el('div', { class: 'plc-list' });
    const ta = U.el('textarea', { class: 'csv', spellcheck: false, placeholder: I18N.t('… or paste the exported text here') });
    const drvSel = U.el('select');
    const ro = U.el('input', { type: 'checkbox', checked: true });
    let last = null;                                     // [text, file name]: read again when the node pattern changes
    // (the pattern: kept on this PC - the name of the device in it is typed once)
    let keptNode = '';
    try { keptNode = localStorage.getItem('hml.plcopen.node') || ''; } catch (_) {}
    const nodeInp = U.el('input', { type: 'text', value: keptNode || PLCI.nodePattern, style: { flex: 1 }, onchange: () => {
      try { localStorage.setItem('hml.plcopen.node', nodeInp.value); } catch (_) {}
      if (last) read(last[0], last[1]);
    } });
    const nodeRow = U.el('div', { hidden: true }, U.el('div', { class: 'row' }, U.el('span', null, I18N.t('OPC UA node id') + ' '), nodeInp),
      U.el('div', { class: 'hint' }, I18N.t('{path} = GVL.Var, {name} = Var. CODESYS: put the name of the device in, and the variables in the Symbol Configuration (only those are published)')));
    const filter = U.el('input', { type: 'search', placeholder: I18N.t('filter'), oninput: e => { q = e.target.value.toLowerCase(); draw(); } });
    const file = U.el('input', { type: 'file', accept: '.l5x,.xml,.csv,.txt,.tsv', onchange: () => {
      const f = file.files && file.files[0];
      if (!f) return;
      const rd = new FileReader();
      rd.onload = () => { ta.value = ''; read(this.decodeText(rd.result), f.name); };
      rd.readAsArrayBuffer(f);
    } });
    ta.addEventListener('input', () => { clearTimeout(ta._t); ta._t = setTimeout(() => read(ta.value, ''), 300); });
    const visible = () => parsed.items.map((it, i) => i).filter(i => { const it = parsed.items[i]; return !q || (it.plc + ' ' + (it.name || '') + ' ' + (it.addr || '') + ' ' + (it.comment || '')).toLowerCase().includes(q); });
    const read = (text, name) => {
      last = [text, name];
      parsed = PLCI.parse(text, name, { node: nodeInp.value });
      nodeRow.hidden = parsed.format !== 'plcopen';
      chosen = new Set(parsed.items.map((it, i) => it.reason ? -1 : i).filter(i => i >= 0));
      drvSel.innerHTML = '';
      const drivers = (M.st.project && M.st.project.drivers) || [];
      drivers.forEach((d, i) => { if (d.type === parsed.driver) drvSel.append(U.el('option', { value: String(i) }, (d.name || d.type) + ' (#' + (i + 1) + ')')); });
      drvSel.append(U.el('option', { value: '-1' }, I18N.f('a new {0} driver', parsed.driver || '?')));
      draw();
    };
    const draw = () => {
      out.innerHTML = ''; list.innerHTML = '';
      if (!parsed) return;
      if (parsed.error) { out.append(U.el('div', { class: 'warn' }, I18N.t(parsed.error))); return; }
      const bad = parsed.items.filter(it => it.reason).length;
      out.append(U.el('div', { class: 'row' }, U.el('b', null, I18N.t(parsed.label)), U.el('span', { class: 'dim' }, '·'), U.el('span', { class: 'dim' }, I18N.f('{0} tag(s), {1} cannot be imported', parsed.items.length, bad)),
        U.el('span', { class: 'grow' }), U.el('span', null, I18N.t('into') + ' '), drvSel));
      const vis = visible();
      const all = U.el('input', { type: 'checkbox', title: I18N.t('all / none (of those shown)'), checked: vis.some(i => chosen.has(i)), onchange: e => {
        for (const i of vis) if (!parsed.items[i].reason) { if (e.target.checked) chosen.add(i); else chosen.delete(i); }
        draw();
      } });
      out.append(U.el('div', { class: 'row' }, filter, U.el('span', { class: 'dim' }, I18N.f('{0} chosen', chosen.size))));
      const tbl = U.el('table', { class: 'grid' });
      tbl.append(U.el('tr', null, U.el('th', null, all), ...['in the PLC', 'tag', 'type', 'address', 'comment'].map(h => U.el('th', null, I18N.t(h)))));
      for (const i of vis.slice(0, LIMIT)) {
        const it = parsed.items[i];
        if (it.reason) { tbl.append(U.el('tr', { class: 'dim' }, U.el('td'), U.el('td', null, it.plc), U.el('td', { colspan: 4 }, '⚠ ' + I18N.t(it.reason)))); continue; }
        const cb = U.el('input', { type: 'checkbox', checked: chosen.has(i), onchange: e => { if (e.target.checked) chosen.add(i); else chosen.delete(i); } });
        tbl.append(U.el('tr', null, U.el('td', null, cb), U.el('td', null, it.plc), U.el('td', null, it.name), U.el('td', null, it.type + (it.dtype ? ' (' + it.dtype + ')' : '')),
          U.el('td', null, it.addr + (it.access === 'ro' ? ' · ro' : '')), U.el('td', { class: 'dim' }, it.comment || '')));
      }
      list.append(tbl);
      if (vis.length > LIMIT) list.append(U.el('div', { class: 'hint' }, I18N.f('{0} more: narrow the filter to see them', vis.length - LIMIT)));
      setTimeout(() => filter.focus(), 0);
    };
    const body = U.el('div', { class: 'plc-import' },
      U.el('div', { class: 'hint' }, I18N.t('Read the tags and their addresses from what the PLC software exports: an L5X of Studio 5000 (EtherNet/IP), a tag table of TIA Portal (XML, or the table copied as text; S7), the global labels or device comments of GX Works (CSV; SLMP), PLCopen XML of CODESYS and others (OPC UA). Choose the tags, then Import: the tags are made and the rows go into the driver\'s map. Ctrl+Z undoes it.')),
      U.el('div', { class: 'row' }, file), ta, nodeRow, out, list,
      U.el('label', { class: 'row' }, ro, I18N.t('Read only (ro): make the rows that write rw afterwards (and put them in write_ranges, where the driver has it)')));
    this.modal({ title: 'Tags from a PLC file', body, buttons: [
      { label: 'Close' },
      { label: 'Import', primary: true, onclick: () => {
        if (!parsed) { out.innerHTML = ''; out.append(U.el('div', { class: 'warn' }, I18N.t('No file is read yet: choose an export of the PLC software, or paste its text.'))); return false; }
        if (parsed.error) return false;
        const items = [...chosen].sort((a, b) => a - b).map(i => parsed.items[i]);
        if (!items.length) { this.toast(I18N.t('No tag is chosen'), 2500); return false; }
        const r = M.importPlc(parsed.driver, Number(drvSel.value), items, ro.checked);
        this.toast(I18N.f('{0} tag(s) added, {1} updated', r.added, r.updated) + ' · ' + I18N.f('{0} row(s) in {1}', r.rows, parsed.driver)
          + (r.renamed.length ? ' · ' + I18N.f('renamed: {0}', r.renamed.slice(0, 5).map(x => x[0] + ' → ' + x[1]).join(', ')) : ''), 6000);
      } }] });
  },

  // The rows of a table (a driver's map, alarms, ...) to and from a spreadsheet.
  rowsCsvDialog(obj, tdef) {
    const ta = U.el('textarea', { class: 'csv', spellcheck: false, value: M.exportRows(obj[tdef.key], tdef.columns) });
    const out = U.el('div');
    const hasTag = tdef.columns.some(c => c.k === 'tag');
    const make = U.el('input', { type: 'checkbox', checked: true });
    const body = U.el('div', null,
      U.el('div', { class: 'hint' }, I18N.f('One row per line: {0}. Copy this into a spreadsheet, or paste lines from one here (commas or tabs) and press Import: the lines replace the rows of the table. The first line may name the columns in another order.', tdef.columns.map(c => c.k).join(', '))),
      ta, hasTag ? U.el('label', { class: 'row' }, make, I18N.t('Also make the tags that are not in the project yet (their type from dtype)')) : null, out);
    this.modal({ title: I18N.f('{0}: import / export', I18N.t(tdef.label)), body, buttons: [
      { label: 'Copy', onclick: () => { ta.select(); try { document.execCommand('copy'); } catch (_) {} return false; } },
      { label: 'Close' },
      { label: 'Import', primary: true, onclick: () => {
        const r = M.importRows(obj, tdef.key, tdef.columns, ta.value, hasTag && make.checked);
        out.innerHTML = '';
        if (r.errors.length) { out.append(U.el('div', { class: 'warn' }, I18N.t('Nothing was imported:')), U.el('pre', null, r.errors.slice(0, 50).join('\n'))); return false; }
        if (!r.rows.length) { out.append(U.el('div', { class: 'warn' }, I18N.t('There is no row to import.'))); return false; }
        const missing = r.unknownTags.filter(n => !r.made.includes(n));
        this.toast(I18N.f('{0} row(s) imported', r.rows.length) + (r.made.length ? ' · ' + I18N.f('{0} tag(s) made', r.made.length) : '')
          + (missing.length ? ' · ' + I18N.f('{0} tag(s) are not in the project yet: {1}', missing.length, missing.slice(0, 5).join(', ')) : ''), 5000);
      } }] });
  },

  // ---- unsaved work is kept aside, in case the designer is closed or crashes ------
  recKey(path) { return 'hml.recover:' + String(path || '').replace(/\\/g, '/').toLowerCase(); },
  autosave(now) {
    clearTimeout(this._autoTimer);
    const run = () => {
      try {
        const st = M.st, key = this.recKey(st.path);
        if (this._recKey && this._recKey !== key) localStorage.removeItem(this._recKey);
        this._recKey = key;
        if (st.dirty && st.project) localStorage.setItem(key, JSON.stringify({ time: Date.now(), project: st.project, screens: st.screens }));
        else localStorage.removeItem(key);
      } catch (_) { /* no storage, or full: there is just no safety copy */ }
    };
    if (now) run(); else this._autoTimer = setTimeout(run, 1500);
  },
  // called after a project was opened (or at start, without one): offer what was not saved
  async offerRecovery() {
    let rec = null;
    const key = this.recKey(M.st.path);
    try { rec = JSON.parse(localStorage.getItem(key) || 'null'); } catch (_) { rec = null; }
    if (!rec || !rec.project || !Array.isArray(rec.screens) || !rec.screens.length) return;
    // (Esc / closing the box decides nothing: the copy stays and is offered again - it threw the unsaved work away)
    const r = await this.ask(I18N.f('Changes that were not saved were found ({0}). Restore them?', new Date(rec.time).toLocaleString()), 'Restore', 'Discard them', false, null);
    if (r === true) {
      const st = M.st;
      st.project = rec.project; st.screens = rec.screens; st.cur = 0; st.sel = []; st.more = []; st.undo = []; st.redo = []; st.dirty = true;
      this.doRefresh();
    } else if (r === false) { try { localStorage.removeItem(key); } catch (_) {} }
  },

  // ---- tags: rename with everything that uses the tag, and where it is used ------
  renameTag(i, name) {
    const n = M.renameTag(i, name);
    if (n < 0) { this.toast(I18N.t('A tag name is letters, digits and _ (no dot, no space): left as it was'), 3500); this.doRefresh(); return; }
    if (n) this.toast(I18N.f('{0} place(s) that use the tag were changed with it', n), 2500);
  },
  usesDialog(name) {
    const uses = M.tagUses().get(name) || [];
    const body = U.el('div', { class: 'prob-list' });
    let close = null;
    for (const u of uses) {
      body.append(U.el('div', { class: 'item', onclick: () => { close(); this.gotoProblem(u.loc); } },
        U.el('div', null, this.whereText(u.loc)), U.el('div', { class: 'where' }, I18N.label(u.what))));
    }
    close = this.modal({ title: I18N.f('Tag "{0}" is used here ({1})', name, uses.length), body, buttons: [{ label: 'Close' }] });
  },
  // a place in the project, in words: Screen "main" › label "x" / Drivers
  whereText(pr) {
    const scr = pr.screen !== undefined ? M.st.screens[pr.screen] : null;
    if (!scr) return I18N.t({ tags: 'Tags', drivers: 'Drivers', scripts: 'Scripts', logs: 'Logs', users: 'Users', recipes: 'Recipes', texts: 'Texts', project: 'Project' }[pr.view] || '')
      + (pr.view === 'drivers' && pr.index !== undefined ? ' › ' + ((M.st.project.drivers[pr.index] || {}).name || (M.st.project.drivers[pr.index] || {}).type || '')
        : pr.view === 'scripts' && pr.index !== undefined ? ' › ' + ((M.st.project.scripts[pr.index] || {}).name || '') : '');
    let w = scr.data; for (const i of pr.path) w = (w.children || [])[i];
    return I18N.t('Screen') + ' "' + scr.data.name + '"' + (pr.path.length && w ? ' › ' + Tree.label(w, false) : '');
  },

  // ---- the library of parts (kept in the settings of the designer) --------------
  library: [],
  async saveLibrary() { await host.settings({ library: this.library }); },
  async addToLibrary() {
    if (!M.selection().length) { this.toast('Select the widgets to keep first.', 2500); return; }
    const first = M.selected() || {};
    const name = await this.prompt('Name of the part', U.safeName(first.id || first.text || first.type || 'part', 'part'));
    if (!name) return;
    const part = M.libraryPartFromSelection(name);
    if (!part) { this.toast('This cannot be kept as a part.', 2500); return; }
    const i = this.library.findIndex(p => p.name === part.name);
    if (i >= 0) { if (!(await this.ask(I18N.f('The library has a part "{0}". Replace it?', part.name), 'Replace the part', 'Keep the old one'))) return; this.library[i] = part; }
    else if (this.library.length >= M.LIBRARY_MAX) { this.toast('The library is full.', 2500); return; }
    else this.library.push(part);
    await this.saveLibrary();
    this.toast(I18N.f('Part "{0}" kept in the library ({1} widget(s))', part.name, part.widgets.length), 2500);
    this.doRefresh();
  },
  useLibraryPart(i) {
    const part = this.library[i];
    if (!part || !M.screen()) return;
    Panels.showView('screen');
    const n = M.pastePart(part);
    if (n) this.toast(I18N.f('{0} widget(s) added from "{1}"', n, part.name), 1500);
  },
  async removeLibraryPart(i) {
    const part = this.library[i];
    if (!part || !(await this.ask(I18N.f('Remove the part "{0}" from the library?', part.name), 'Remove', 'Keep it', true))) return;
    this.library.splice(i, 1);
    await this.saveLibrary();
    this.doRefresh();
  },
  libraryDialog() {
    const ta = U.el('textarea', { id: 'lib-text', rows: 16, spellcheck: false, style: { width: '640px', maxWidth: '80vw' }, value: M.libraryExport(this.library) });
    const out = U.el('div', { id: 'lib-out' });
    const body = U.el('div', null,
      U.el('div', { class: 'hint' }, 'The library as text. Copy it into a file to pass it on; paste the text of a library here and press Import to add its parts (a part with the same name is replaced). It is read as data only.'),
      ta, out);
    this.modal({ title: 'Library: import / export', body, buttons: [
      { label: 'Copy', onclick: () => { ta.select(); try { document.execCommand('copy'); } catch (_) {} return false; } },
      { label: 'Close' },
      { label: 'Import', primary: true, onclick: async () => {
        const r = M.libraryImport(ta.value, this.library);
        out.innerHTML = '';
        if (!r.added && !r.replaced) { out.append(U.el('div', { class: 'warn' }, I18N.t('Nothing was imported:')), U.el('pre', null, (r.errors.length ? r.errors : ['no parts']).join('\n'))); return false; }
        this.library = r.parts;
        await this.saveLibrary();
        this.doRefresh();
        const more = r.errors.concat(r.dropped.map(d => 'left out - ' + d));
        if (more.length) { out.append(U.el('div', { class: 'warn' }, I18N.f('{0} part(s) added, {1} replaced. Not everything was taken:', r.added, r.replaced)), U.el('pre', null, more.slice(0, 50).join('\n'))); return false; }
        this.toast(I18N.f('{0} part(s) added, {1} replaced', r.added, r.replaced), 2500);
      } }] });
  },

  // ---- find and replace: tag names and texts ---------------------------------
  // The list under the fields is what will change; nothing changes before "Replace".
  replaceDialog(preset) {
    if (!M.st.project) return;
    const opt = Object.assign({ what: 'tags', find: '', replace: '', whole: false, matchCase: true, scope: 'screen', createTags: false, definitions: false }, preset);
    const sel = (id, options, v) => { const s = U.el('select', { id }); for (const [val, text] of options) s.append(U.el('option', { value: val, selected: val === v }, I18N.t(text))); return s; };
    const chk = (id, text, v) => { const box = U.el('input', { type: 'checkbox', id, checked: !!v }); const l = U.el('label', { class: 'rep-chk' }, box, ' ' + I18N.t(text)); l.box = box; return l; };
    const what = sel('rep-what', [['tags', 'Tag names'], ['texts', 'Texts']], opt.what);
    const scope = sel('rep-scope', [['screen', 'This screen'], ['screens', 'All screens'], ['project', 'The whole project']], opt.scope);
    const find = U.el('input', { type: 'text', id: 'rep-find', value: opt.find, placeholder: 'Find' });
    const repl = U.el('input', { type: 'text', id: 'rep-with', value: opt.replace, placeholder: 'Replace with' });
    const whole = chk('rep-whole', 'Only the whole name / text', opt.whole), mcase = chk('rep-case', 'Match case', opt.matchCase);
    const create = chk('rep-create', 'Make the tags the new names need (copies of the old ones)', opt.createTags);
    const defs = chk('rep-defs', 'Rename in the tag list too', opt.definitions);
    const count = U.el('div', { id: 'rep-count', class: 'rep-count' }), list = U.el('div', { id: 'rep-list', class: 'prob-list' });
    const read = () => ({ what: what.value, find: find.value, replace: repl.value, scope: scope.value, whole: whole.box.checked, matchCase: mcase.box.checked,
                          createTags: what.value === 'tags' && create.box.checked, definitions: what.value === 'tags' && scope.value === 'project' && defs.box.checked });
    const show = () => {
      const o = read();
      create.hidden = o.what !== 'tags';
      defs.hidden = o.what !== 'tags' || o.scope !== 'project';
      const plan = M.replacePlan(o);
      count.textContent = !o.find ? I18N.t('Type what to find. The places that will change are listed here first.') : I18N.f('{0} place(s) will change', plan.length);
      list.innerHTML = '';
      // (what the user wrote is shown as text, never as markup)
      for (const c of plan.slice(0, 300))
        list.append(U.el('div', { class: 'item rep-item' }, U.el('div', null, U.el('span', { class: 'rep-old' }, c.before), ' → ', U.el('span', { class: 'rep-new' }, c.after)),
          U.el('div', { class: 'where' }, this.whereText(c.loc) + (c.what ? ' · ' + I18N.label(c.what) : ''))));
      if (plan.length > 300) list.append(U.el('div', { class: 'rep-count' }, I18N.f('... and {0} more', plan.length - 300)));
    };
    for (const e of [what, scope, find, repl]) { e.oninput = show; e.onchange = show; }
    for (const e of [whole, mcase, create, defs]) e.box.onchange = show;
    const body = U.el('div', { class: 'replace-dlg' }, U.el('div', { class: 'rep-line' }, what, scope), U.el('div', { class: 'rep-line' }, find, U.el('span', null, '→'), repl),
      U.el('div', { class: 'rep-line' }, whole, mcase), create, defs, count, list);
    this.modal({ title: 'Find and replace', body, buttons: [{ label: 'Close' }, { label: 'Replace', primary: true, onclick: () => {
      const o = read();
      if (!M.replacePlan(o).length) { this.toast('Nothing to replace.', 2000); return false; }
      const r = M.replaceApply(o);
      setTimeout(() => this.replaceResult(r), 0);          // (after this dialog is closed)
    } }] });
    show();
  },
  // What a replacement did. New problems are shown at once, with the way back.
  replaceResult(r) {
    const msg = I18N.f('{0} place(s) changed', r.changed) + (r.created ? ' · ' + I18N.f('{0} tag(s) made', r.created) : '') + (r.skipped ? ' · ' + I18N.f('{0} left as they were', r.skipped) : '');
    if (!r.newProblems.length) { this.toast(msg, 4000); return; }
    const body = U.el('div', null, U.el('div', { class: 'rep-count' }, msg), U.el('div', { class: 'prob-list', id: 'rep-problems' },
      ...r.newProblems.slice(0, 200).map(pr => U.el('div', { class: 'item' }, U.el('div', null, I18N.t(pr.text)), U.el('div', { class: 'where' }, this.whereText(pr))))));
    this.modal({ title: I18N.f('Replaced - but there are {0} new problem(s)', r.newProblems.length), body,
                 buttons: [{ label: 'Undo the replacement', onclick: () => { M.undo(); this.toast('Undone.', 2000); } }, { label: 'Keep it', primary: true }] });
  },
  // The whole project for a display of another size.
  resizeDialog() {
    if (!M.st.project) return;
    const d = M.display();
    const w = U.el('input', { type: 'number', id: 'size-w', value: d.w, min: 64, max: 8192 }), h = U.el('input', { type: 'number', id: 'size-h', value: d.h, min: 64, max: 8192 });
    const body = U.el('div', null, U.el('div', { class: 'rep-line' }, w, U.el('span', null, '×'), h),
      U.el('div', { class: 'hint' }, 'Every screen is scaled: positions, sizes, spacings; fonts become the nearest size there is. Sizes in % stay. Look at the screens afterwards - texts may need another font. One step that can be undone.'));
    this.modal({ title: I18N.f('Convert the project to another display size (now {0} × {1})', d.w, d.h), body, buttons: [{ label: 'Cancel' }, { label: 'Convert', primary: true, onclick: () => {
      if (!M.resizeProject(Number(w.value), Number(h.value))) { this.toast('Give another size (64 to 8192).', 2500); return false; }
      this.toast(I18N.f('{0} screen(s) converted', M.st.screens.length), 3000);
    } }] });
  },

  // The colours written on the screens, for the other theme (dark <-> light).
  themeDialog() {
    if (!M.st.project) return;
    const dark = !(M.st.project.theme && M.st.project.theme.dark === false);
    const body = U.el('div', null, U.el('div', { class: 'hint' }, 'Every colour written on the screens is turned over in lightness and keeps its hue: dark panels become light, white text dark. Colours that stand out (a green lamp, a red button) stay. The theme switches too. Look at the screens afterwards; Undo takes it back.'));
    this.modal({ title: dark ? 'Convert the project to a light theme' : 'Convert the project to a dark theme', body, buttons: [{ label: 'Cancel' }, { label: 'Convert', primary: true, onclick: () => {
      const n = M.convertTheme(!dark);
      this.toast(I18N.f('{0} colour(s) changed', n || 0), 3000);
    } }] });
  },

  // ---- problems: what will not work on the device --------------------------
  problems: [],
  problemsDialog() {
    const list = this.problems;
    if (!list.length) return;
    const body = U.el('div', { class: 'prob-list' });
    let close = null;
    for (const pr of list) {
      const where = this.whereText(pr);
      // (a tag that is used but not defined: made here, without going to the Tags tab)
      const add = pr.addTag ? U.el('button', { class: 'mini', onclick: e => { e.stopPropagation(); close(); M.addNamedTag(pr.addTag.name, pr.addTag.type);
        this.toast(I18N.f('Tag "{0}" was added ({1}). Connect it to a device in the Tags tab', pr.addTag.name, pr.addTag.type), 4000); } }, I18N.f('Add tag "{0}"', pr.addTag.name)) : null;
      body.append(U.el('div', { class: 'item', onclick: () => { close(); this.gotoProblem(pr); } },
        U.el('div', null, I18N.t(pr.text)), U.el('div', { class: 'where' }, where, add ? ' ' : null, add)));
    }
    close = this.modal({ title: I18N.f('Problems ({0})', list.length), body, buttons: [{ label: 'Close' }] });
  },
  gotoProblem(pr) {
    if (pr.screen !== undefined) {
      Panels.showView('screen');
      M.st.cur = pr.screen; M.st.sel = pr.path; M.st.more = [];
    } else if (pr.view === 'project') {
      Panels.showView('screen'); Panels.show('project');
    } else {
      if (pr.view === 'drivers' && pr.index !== undefined) Panels.driverSel = pr.index;
      if (pr.view === 'scripts' && pr.index !== undefined) Panels.scriptSel = pr.index;
      Panels.showView(pr.view);
    }
    this.doRefresh();
    // the widget of the problem into view (it may be on another screen, or outside this one)
    if (pr.screen !== undefined && pr.path) setTimeout(() => {
      const el = document.querySelector('#canvas [data-path="' + U.pathStr(pr.path) + '"]');
      if (el) el.scrollIntoView({ block: 'nearest', inline: 'nearest' });
    }, 0);
  },
  // A widget from the palette: on the screen itself it goes into the middle of what is in view (not
  // into the top left corner, which may be scrolled away); the next ones a little lower right, so
  // that they do not hide each other. Into a panel: as before.
  addWidget(type) {
    Panels.showView('screen');
    const scr = M.screen();
    if (!scr || scr.flex || M.containerPathFor(M.st.sel).length) { M.addWidget(type, M.st.sel); return; }
    const z = M.st.zoom;
    let { w: W, h: H } = M.display();
    let c = document.getElementById('canvas').getBoundingClientRect();
    const v = document.getElementById('canvas-wrap').getBoundingClientRect();
    // a popup: its own box is where its widgets are placed (the middle of the screen put them outside it)
    const box = scr.popup ? document.querySelector('#canvas .lv-popup-box > .lv-content') : null;
    if (box) { c = box.getBoundingClientRect(); W = c.width / z; H = c.height / z; }
    const l = Math.max(c.left, v.left), r = Math.min(c.right, v.right), t = Math.max(c.top, v.top), b = Math.min(c.bottom, v.bottom);
    let cx = W / 2, cy = H / 2;
    if (r > l && b > t && z > 0) { cx = ((l + r) / 2 - c.left) / z; cy = ((t + b) / 2 - c.top) / z; }
    const w0 = M.newWidget(type), ww = typeof w0.w === 'number' ? w0.w : 120, hh = typeof w0.h === 'number' ? w0.h : 40;
    let x = Math.round(cx - ww / 2), y = Math.round(cy - hh / 2);
    const taken = (px, py) => (scr.children || []).some(o => o && o.x === px && o.y === py);
    for (let i = 0; i < 12 && taken(x, y); i++) { x += 16; y += 16; }
    x = Math.max(0, Math.min(x, Math.max(0, W - ww))); y = Math.max(0, Math.min(y, Math.max(0, H - hh)));
    M.addWidget(type, M.st.sel, { x: Canvas.snapGrid(x), y: Canvas.snapGrid(y) });
  },

  toolbar() {
    const st = M.st, sel = document.getElementById('sel-screen');
    sel.innerHTML = '';
    st.screens.forEach((s, i) => sel.append(U.el('option', { value: i, selected: i === st.cur }, s.data.name)));
    document.getElementById('b-undo').disabled = !st.undo.length;
    document.getElementById('b-redo').disabled = !st.redo.length;
    document.getElementById('zoom-label').textContent = Math.round(st.zoom * 100) + '%';
    const name = !st.path ? I18N.t('(unsaved)') : st.archive ? U.basename(st.path) : U.basename(U.dirname(st.path)) + '/project.json';
    const title = (st.dirty ? '● ' : '') + (st.project ? st.project.title || '' : '') + '  —  ' + name;
    document.getElementById('title-label').textContent = title;
    host.setTitle('Tsukuraku Designer — ' + title);
    const noRt = !this.info.runtime;
    document.getElementById('b-preview').disabled = noRt; document.getElementById('b-run').disabled = noRt;
    // (greyed with only a toast at the start: the reason, and what to do, stay on the buttons)
    if (noRt) for (const id of ['b-preview', 'b-run']) document.getElementById(id).title = I18N.t('Not available: hml_runtime is not next to hml_designer. Keep the designer and the runtime together, as in the release package.');
  },
  status(msg) {
    const el = document.getElementById('status-text');
    if (msg) { el.textContent = msg; return; }
    const prob = document.getElementById('status-prob'), n = this.problems.length;
    prob.textContent = n ? '⚠ ' + I18N.f('{0} problem(s)', n) : I18N.t('no problems');
    prob.className = n ? '' : 'none';
    prob.title = n ? I18N.t('Show what will not work on the device') : '';
    const w = M.selected(), d = M.display(), many = M.selection().length;
    let s = d.w + '×' + d.h;
    if (many > 1) s += '  |  ' + I18N.f('{0} widgets selected', many);
    else if (w) {
      if (M.st.sel.length) s += '  |  ' + I18N.value(w.type || 'panel') + ' #' + U.pathStr(M.st.sel) + '  x=' + U.num(w.x, 0) + ' y=' + U.num(w.y, 0) + (w.w !== undefined ? ' w=' + w.w : '') + (w.h !== undefined ? ' h=' + w.h : '') + (w.align ? ' align=' + w.align : '');
      else s += '  |  ' + I18N.t('Screen') + ' "' + (w.name || '') + '"';
    }
    if (M.st.path) s += '  |  ' + M.st.path;
    el.textContent = s;
  },
  toast(msg, ms) {
    const t = document.getElementById('toast');
    t.textContent = I18N.t(msg); t.hidden = false;
    clearTimeout(this._toast); this._toast = setTimeout(() => { t.hidden = true; }, ms || 3500);
  },

  // ---- modal -------------------------------------------------------------
  modal(opt) {
    const m = document.getElementById('modal');
    document.getElementById('modal-title').textContent = I18N.t(opt.title || '');
    const body = document.getElementById('modal-body'); body.innerHTML = '';
    if (opt.body) body.append(opt.body);
    const btns = document.getElementById('modal-buttons'); btns.innerHTML = '';
    this.modalDismiss = opt.onDismiss || null;              // (Esc closes the box: the one who asked is told)
    this.modalCanClose = opt.canClose || null;
    const close = () => { m.hidden = true; };
    for (const b of opt.buttons || [{ label: 'Close' }]) {
      btns.append(U.el('button', { class: b.primary ? 'primary' : b.danger ? 'danger' : '', dataset: { label: b.label }, onclick: async () => { this.modalDismiss = null; if (!b.onclick || (await b.onclick()) !== false) close(); } }, I18N.t(b.label)));
    }
    m.hidden = false;
    const first = body.querySelector('input,textarea,select'); if (first) { first.focus(); if (first.select) first.select(); }
    return close;
  },
  prompt(title, def) {
    return new Promise(resolve => {
      const inp = U.el('input', { type: 'text', value: def || '', style: { width: '100%' }, onkeydown: e => { if (e.key === 'Enter') { ok(); } } });
      let done = false;
      const ok = () => { if (done) return; done = true; close(); resolve(inp.value.trim() || null); };
      const close = this.modal({ title, body: inp, buttons: [{ label: 'Cancel', onclick: () => { if (!done) { done = true; resolve(null); } } }, { label: 'OK', primary: true, onclick: () => { ok(); return false; } }] });
    });
  },

  // ---- project files -----------------------------------------------------
  // A question in the designer's own box (the browser's confirm() is titled "this page says" and only has OK / Cancel,
  // which did not answer "Restore them?"). yes / no name what the buttons do; danger: the yes button is red.
  // Resolves true for yes; no, Esc and closing the box resolve false.
  // dismissed: what Esc / closing the box answers (default false; null = "not decided" for a question whose no loses something)
  ask(question, yes, no, danger, dismissed) {
    return new Promise(resolve => {
      let done = false;
      const answer = v => { if (!done) { done = true; resolve(v); } };
      this.modal({ title: 'Please confirm', body: U.el('div', { class: 'ask-text' }, I18N.t(question)), onDismiss: () => answer(dismissed === undefined ? false : dismissed), buttons: [
        { label: no || 'Cancel', onclick: () => answer(false) },
        { label: yes || 'OK', primary: !danger, danger: !!danger, onclick: () => answer(true) }] });
    });
  },
  async confirmDiscard() {
    if (!M.st.dirty) return true;
    if (!(await this.ask('The project has changes that are not saved. Discard them?', 'Discard the changes', 'Keep editing', true))) return false;
    M.st.dirty = false; this.autosave(true);                   // thrown away on purpose: no safety copy
    return true;
  },
  // The close button of the window: the host holds the window and asks here first (hml_closeAck says the page is alive;
  // without it the host closes after a moment, so that a broken page cannot keep the window open).
  async closeRequested() {
    host.closeAck();
    if (!M.st.dirty) { host.quit(); return; }
    const choice = await new Promise(resolve => {
      this.modal({ title: 'Close the designer', body: U.el('div', { class: 'ask-text' }, I18N.t('The project has changes that are not saved.')),
        onDismiss: () => resolve('cancel'), buttons: [
          { label: 'Cancel', onclick: () => resolve('cancel') },
          { label: 'Close without saving', danger: true, onclick: () => resolve('discard') },
          { label: 'Save and close', primary: true, onclick: () => resolve('save') }] });
    });
    if (choice === 'cancel') return;
    if (choice === 'save' && !(await this.save(false))) return;     // (not saved - a name not given: stay)
    if (choice === 'discard') { M.st.dirty = false; this.autosave(true); }
    host.quit();
  },

  async newProjectDialog() {
    if (!(await this.confirmDiscard())) return;
    const title = U.el('input', { type: 'text', value: 'My HMI' });
    const w = U.el('input', { type: 'number', value: 800 }), h = U.el('input', { type: 'number', value: 480 });
    // a preset also brings the touch correction of that display (kept while the size stays as it set it)
    let chosen = null;
    const presets = U.el('div', { class: 'row' }, U.el('label', null, I18N.t('presets')),
      U.el('select', { onchange: e => { chosen = SCHEMA.displayPresets[Number(e.target.value)] || null; if (chosen) { w.value = chosen.width; h.value = chosen.height; } } },
        U.el('option', { value: '' }, I18N.t('(choose to apply)')), ...SCHEMA.displayPresets.map((p, i) => U.el('option', { value: i }, p.name))));
    const body = U.el('div', null, U.el('div', { class: 'row' }, U.el('label', null, I18N.label('title')), title),
      U.el('div', { class: 'row' }, U.el('label', null, I18N.t('width × height')), w, U.el('span', null, '×'), h), presets,
      U.el('div', { class: 'hint' }, 'You will be asked where to save the project: as one file (name.hmlproj, easy to carry around), or as a folder (choose "Project folder" in the dialog: project.json with screens/ and assets/ next to it).'));
    // Japanese (and other non-Latin) text needs a font in the project: offered here, on by default
    // when the designer itself is shown in Japanese
    // The built-in font has the letters of English only: ä, é, ł, the euro sign, Cyrillic or Japanese
    // need a font in the project. Offered here; Japanese by default when the designer is shown in Japanese.
    const has = !!(this.info && this.info.fontsDir);
    const jp = U.el('select', { disabled: !has, dataset: { fk: 'new.font' } },
      U.el('option', { value: '' }, I18N.t('Built-in (English letters only)')),
      U.el('option', { value: 'europe' }, I18N.t('European languages (Noto Sans, 0.2 MB)')),
      U.el('option', { value: 'ja', selected: I18N.lang === 'ja' && has }, I18N.t('Japanese (Noto Sans JP, 1.2 MB)')),
      U.el('option', { value: 'sc' }, I18N.t('Simplified Chinese (Noto Sans SC, 1.7 MB)')));
    body.append(U.el('div', { class: 'row' }, U.el('label', null, 'Font'), jp),
      U.el('div', { class: 'hint' }, I18N.t('Letters that the font of the project does not have are shown as empty boxes. "European languages": Latin with all accents (ä é ñ ł ő ş …), Greek, Cyrillic, the euro sign. It can be added later on the Project tab.')));
    this.modal({ title: 'New project', body, buttons: [{ label: 'Cancel' }, { label: 'Create', primary: true, onclick: async () => {
      M.newProject(title.value.trim() || 'New HMI', Number(w.value) || 800, Number(h.value) || 480);
      if (chosen && chosen.touch && Number(w.value) === chosen.width && Number(h.value) === chosen.height) M.st.project.display.touch = U.clone(chosen.touch);
      this.refresh();
      setTimeout(() => this.zoomFit(), 50);          // (the whole screen in view, as after opening a project)
      if ((await this.save(true)) && jp.value && (await this.addBundledFont(jp.value))) await this.save(false);
    } }] });
  },

  async openDialog() {
    if (!(await this.confirmDiscard())) return;
    const p = await host.openDialog('project', M.st.path ? U.dirname(M.st.path) : '');
    if (p) await this.open(p);
  },
  async open(path) {
    const r = await host.readProject(path);
    if (!r || !r.ok) { this.toast(I18N.t('open failed: ' + (r && r.error))); return; }
    try { M.loadFromHost(r); } catch (e) { this.toast('parse error: ' + e.message, 6000); return; }
    this.rememberTrust();
    await this.loadLocal();
    this.remember(path);
    await this.offerRecovery();
    this.refresh();
    await this.takeStamp();
    setTimeout(() => this.zoomFit(), 50);
  },

  // ---- changes made to the project's files from outside -------------------------------
  stamp: null, checking: null,
  async readStamp() {
    const st = M.st;
    if (!st.path || !st.dir) return null;
    const r = await host.projectStamp(st.dir, st.screens.map(s => s.file));
    return r && r.ok ? r.stamp : null;
  },
  async takeStamp() { this.stamp = await this.readStamp(); },
  // (one check at a time: a second caller gets the one that is running)
  checkOutside() {
    if (!this.checking) this.checking = this.checkOutsideNow().finally(() => { this.checking = null; });
    return this.checking;
  },
  async checkOutsideNow() {
    if (this.stamp === null || !M.st.path || !document.getElementById('modal').hidden) return;
    {
      const now = await this.readStamp();
      if (now === null || now === this.stamp) return;
      this.stamp = now;                                   // asked once per change
      if (!M.st.dirty) { await this.reloadFromDisk(); return; }
      this.modal({ title: 'The project was changed outside the designer',
        body: U.el('div', { class: 'hint' }, 'Its files were changed by another program, and there are changes here that are not saved. Loading the files discards the changes made here; keeping them means the next Save overwrites the files.'),
        buttons: [{ label: 'Keep my changes' }, { label: 'Load the files', primary: true, onclick: () => { this.reloadFromDisk(); } }] });
    }
  },
  // Read the files again, staying on the same screen. A project file (.hmlproj) is read from its
  // working folder and left unsaved: Save puts the outside changes into the file.
  async reloadFromDisk() {
    const st = M.st, cur = st.screens[st.cur] && st.screens[st.cur].data.name, view = Panels.view, wasArchive = st.archive;
    const r = await host.readProject(st.path, true);
    if (!r || !r.ok) { this.toast('reload failed: ' + (r && r.error), 6000); return; }
    try { M.loadFromHost(r); } catch (e) { this.toast('The files were changed, but cannot be read: ' + e.message, 8000); return; }
    this.rememberTrust();                            // (changed from outside: what it can do may be another list now)
    const i = M.st.screens.findIndex(s => s.data.name === cur);
    if (i >= 0) M.st.cur = i;
    if (wasArchive) M.st.dirty = true;
    await this.loadLocal();
    this.refresh();
    if (view && Panels.showView) Panels.showView(view);
    await this.takeStamp();
    this.toast('The project was changed outside the designer: loaded again', 4000);
  },

  // Put the Japanese font that comes with the designer into the project (assets/fonts/) and
  // make it the project's font. The project must have a folder: it is saved first.
  async addBundledFont(which) {
    const st = M.st;
    if (!st.project) return false;
    if (!st.path && !(await this.save(false))) return false;
    const r = await host.addFont(st.dir, which || 'ja');
    if (!r || !r.ok) { this.toast(I18N.t('failed: ' + (r && r.error)), 6000); return false; }
    M.mutate(() => { st.project.font = Object.assign({}, st.project.font, { file: r.rel }); });
    this.toast(I18N.f('font added: {0}', r.rel), 4000);
    return true;
  },

  // Put the preset icons that come with the designer into the project (assets/icons/<size>/<name>.png).
  async addBundledIcons() {
    const st = M.st;
    if (!st.project) return false;
    if (!st.path && !(await this.save(false))) return false;
    const r = await host.addIcons(st.dir);
    if (!r || !r.ok) { this.toast(I18N.t('failed: ' + (r && r.error)), 6000); return false; }
    this.toast(I18N.f('icons added: {0}', r.rel + '/<size>/<name>.png'), 4000);
    return true;
  },

  // ---- "AI": what an AI assistant needs to make screens for this project ---------------
  aiPrompt() {
    const st = M.st, i = this.info || {};
    const ja = I18N.lang === 'ja';
    const skill = i.skillDir ? i.skillDir.replace(/\\/g, '/') + '/SKILL.md' : '(skill folder not found)';
    const lines = ja ? [
      'ツクラク（Tsukuraku）のプロジェクトの画面を作ってください。',
      'まず次の手引きを読み、それに従ってください: ' + skill,
      'プロジェクトのフォルダー: ' + (st.dir || '（プロジェクトを保存してから、もう一度このダイアログを開いてください）'),
      'ランタイム: ' + (i.runtime || '(hml_runtime が見つかりません)'),
      'フォント（プロジェクトにないときに入れるもの。欧州の言語用と日本語用）: ' + (i.fontsDir || '(見つかりません)'),
      'アイコン（プロジェクトにないときに入れるもの）: ' + (i.iconsDir || '(見つかりません)'),
      '',
      '作りたい画面: （ここに書く。例: 上に今のアラーム、下に温度のトレンド、右に今の値を大きく。メイン画面から行けるように）',
    ] : [
      'Please make a screen for a Tsukuraku project.',
      'First read this guide and follow it: ' + skill,
      'Project folder: ' + (st.dir || '(save the project first, then open this dialog again)'),
      'Runtime: ' + (i.runtime || '(hml_runtime not found)'),
      'Fonts (to put into the project when it has none: one for European languages, one for Japanese): ' + (i.fontsDir || '(not found)'),
      'Icons (to put into the project when it has none): ' + (i.iconsDir || '(not found)'),
      '',
      'The screen I want: (write it here, e.g. current alarms on top, a temperature trend below, large values on the right; reachable from the main screen)',
    ];
    return lines.join('\n');
  },
  aiDialog() {
    const i = this.info || {}, st = M.st;
    const text = U.el('textarea', { rows: 8, class: 'mono', style: { width: '100%' }, spellcheck: false, value: this.aiPrompt(), dataset: { fk: 'ai.prompt' } });
    const body = U.el('div', { class: 'deploy' },
      U.el('div', { class: 'hint' }, 'An AI assistant that can read and write files on this PC (Claude Code, the Claude desktop app ...) can make screens for this project. Give it the text below: it names the guide (skill) that comes with the designer, the project folder and the runtime it checks its work with. The runtime check opens no window and contacts no device.'),
      text,
      U.el('div', { class: 'row' },
        U.el('button', { class: 'mini', onclick: async () => { text.select(); try { await navigator.clipboard.writeText(text.value); } catch (e) { document.execCommand('copy'); } this.toast('copied', 1200); } }, 'Copy'),
        U.el('button', { class: 'mini', disabled: !i.skillDir, onclick: () => host.openFolder(i.skillDir) }, 'Open the skill folder'),
        U.el('button', { class: 'mini', disabled: !i.skillDir, onclick: async () => { const r = await host.installSkill(); this.toast(r && r.ok ? I18N.f('installed in {0}', r.path) : 'failed: ' + (r && r.error), 5000); } }, 'Install the skill for Claude Code')),
      U.el('div', { class: 'hint' }, st.dirty ? 'Save first: the assistant reads the files, not what is open here.' : 'While the assistant works, keep the designer open: when it changes the files, the designer loads them again (it asks first if there are unsaved changes here).'),
      st.archive ? U.el('div', { class: 'hint' }, 'This project is one file (.hmlproj): the assistant works in its working folder shown above. Press Save afterwards to put its changes into the file.') : null);
    this.modal({ title: 'Make screens with an AI assistant', body, buttons: [{ label: 'Close' }] });
  },
  // ---- recently used projects (kept in the designer's settings on this PC)
  recent: [],
  remember(path) {
    if (!path) return;
    const same = p => p.replace(/\\/g, '/').toLowerCase() === path.replace(/\\/g, '/').toLowerCase();
    this.recent = [path].concat(this.recent.filter(p => !same(p))).slice(0, 10);
    host.settings({ recent: this.recent });
  },
  SHORTCUTS: [
    ['Ctrl+N / Ctrl+O / Ctrl+S', 'New / open / save (Ctrl+Shift+S: save as)'], ['Ctrl+Z / Ctrl+Y', 'Undo / redo'],
    ['Ctrl+1 … Ctrl+8', 'Screen editor, tags, drivers, scripts, logs, users, recipes, texts'], ['Ctrl+Tab / Ctrl+Shift+Tab', 'Next / previous screen tab'],
    ['Drag on the background', 'Select the widgets inside the rectangle'], ['Right click', 'Menu: copy, paste, order …'],
    ['Ctrl+click, Shift+click', 'Add a widget to the selection, or take it out'], ['Ctrl+A', 'Select everything in the same panel'],
    ['Ctrl+C / Ctrl+X / Ctrl+V', 'Copy / cut / paste widgets (also onto another screen)'], ['Ctrl+Alt+C / Ctrl+Alt+V', 'Copy / paste the style (look) of a widget'], ['Ctrl+D', 'Duplicate'], ['Del', 'Delete'],
    ['← ↑ → ↓', 'Move by 1 px (with Shift: 10 px)'], ['Drag onto a panel / out of it', 'Put the widget into the panel / take it out (it stays where it is seen)'], ['Alt + drag', 'Move without snapping to other widgets, nor into a panel'], ['Esc', 'Clear the selection / close a dialog'],
    ['Double-click a label / button', 'Edit its text on the canvas (Enter: keep, Esc: leave)'],
    ['Ctrl + wheel, Ctrl+ / Ctrl- / Ctrl+0', 'Zoom the canvas around the pointer / in / out / fit'],
    ['F1', 'This list'],
  ],
  shortcutsDialog() {
    const tb = U.el('table', { class: 'keys' });
    for (const [k, what] of this.SHORTCUTS) tb.append(U.el('tr', null, U.el('td', { class: 'k' }, I18N.t(k)), U.el('td', null, I18N.t(what))));
    this.modal({ title: 'Keyboard shortcuts', body: tb, buttons: [{ label: 'Close' }] });
  },
  recentDialog() {
    const body = U.el('div', { class: 'recent' });
    let close = null;
    if (!this.recent.length) body.append(U.el('div', { class: 'hint' }, 'No project was opened yet.'));
    for (const p of this.recent) {
      body.append(U.el('div', { class: 'item', onclick: async () => { if (!(await this.confirmDiscard())) return; close(); await this.open(p); } },
        U.el('div', null, U.basename(/project\.json$/i.test(p) ? U.dirname(p) : p)), U.el('div', { class: 'where' }, p)));
    }
    close = this.modal({ title: 'Recent projects', body, buttons: [{ label: 'Close' }] });
  },
  async save(as) {
    const st = M.st;
    if (!st.project) return false;
    if (!st.path || as) {
      // one file by default (<name>.hmlproj); a project that is a folder stays one unless the
      // other form is picked in the dialog
      const suggested = (st.path && !st.archive) ? 'project.json' : (st.path ? U.basename(st.path) : U.safeName(st.project.title, 'project') + '.hmlproj');
      let p = await host.saveDialog(suggested, st.path ? U.dirname(st.path) : '');
      if (!p) return false;
      const from = st.dir;
      let dir, name;
      if (U.isProjectFile(p)) {
        const a = await host.archiveDir(p, true);                 // its working folder on this PC
        if (!a || !a.ok) { this.toast(I18N.t('save failed: ' + (a && a.error)), 6000); return false; }
        dir = a.dir; name = a.name;
      } else {
        p = await this.ownFolder(p);
        if (!p) return false;
        dir = U.dirname(p); name = U.basename(dir);
      }
      // the project moves: its images and other files come along
      if (from) {
        const c = await host.copyProjectFiles(from, dir);
        if (!c || !c.ok) { this.toast(I18N.t('save failed: ' + (c && c.error)), 6000); return false; }
      }
      st.path = p; st.dir = dir; st.archive = U.isProjectFile(p); st.name = name;
    }
    const r = await host.writeFiles(st.dir, M.filesToWrite());
    if (!r || !r.ok) { this.toast(I18N.t('save failed: ' + (r && r.error)), 6000); return false; }
    if (st.archive) {
      const z = await host.packProject(st.dir, st.path);
      if (!z || !z.ok) { this.toast(I18N.t('save failed: ' + (z && z.error)), 6000); return false; }
    }
    st.dirty = false;
    if (as) await this.loadLocal();
    this.refresh();
    await this.takeStamp();
    this.toast('saved ' + st.path, 1500);
    this.remember(st.path);
    this.autosave(true);
    return true;
  },
  // A project is its folder (project.json, screens/, assets/), and the folder's name is the
  // project's name on the target. Saving into a folder that already holds other things mixes
  // the two up: offer a folder of its own. Returns the path to save to, or null (cancelled).
  async ownFolder(path) {
    const dir = U.dirname(path);
    const info = await host.folderInfo(dir);
    if (!info || !info.ok || !info.others) return path;
    const base = U.safeName(M.st.project && M.st.project.title, 'hmi-project');
    const name = U.el('input', { type: 'text', value: base, spellcheck: false });
    const body = U.el('div', { class: 'deploy' },
      U.el('div', { class: 'warn' }, 'This folder already contains ' + info.others + ' other item(s): ' + info.names.join(', ') + (info.others > info.names.length ? ', …' : '')),
      U.el('div', { class: 'hint' }, 'A project should have a folder of its own: project.json, screens/ and assets/ are created in it, and its name is the name of the project on the target.'),
      U.el('div', { class: 'row' }, U.el('label', null, 'new folder'), name),
      U.el('div', { class: 'hint' }, 'Letters, digits, . _ - only (it is also used as the folder name on the target).'));
    return new Promise(resolve => {
      let done = false;
      const finish = v => { if (!done) { done = true; resolve(v); } };
      this.modal({ title: 'Save the project in its own folder?', body, buttons: [
        { label: 'Cancel', onclick: () => finish(null) },
        { label: 'Save here anyway', onclick: () => finish(path) },
        { label: 'Create the folder', primary: true, onclick: () => {
          const n = name.value.trim();
          if (!/^[A-Za-z0-9_][A-Za-z0-9_.-]*$/.test(n)) { this.toast('folder name: letters, digits, . _ - (not starting with . or -)'); return false; }
          finish(dir.replace(/[\\/]+$/, '') + '/' + n + '/project.json');
        } }] });
    });
  },
  async pickImage() {
    if (!M.st.dir) { this.toast('save the project first (images are copied into its assets/ folder)'); return null; }
    const r = await host.pickImage(M.st.dir);
    return r && r.ok ? r.rel : null;
  },

  // ---- preview / run -----------------------------------------------------
  // ---- a project that came from somewhere else -------------------------------------------
  // Run and Preview start the project on this PC: its scripts run, its drivers connect and
  // write. What a project can do (hml_runtime --capabilities) is shown before a project is
  // started here for the first time, and again when that list has changed while the project
  // was not open here. A project made or changed in this designer is the user's own: what they
  // add to it is not asked about.
  async rememberTrust() {
    const st = M.st;
    st.trusted = false;
    if (!st.path) return;
    const c = await host.capabilities(M.runPath());
    const saved = (await host.settings()) || {};
    st.trusted = !!(c && c.ok && saved.approved && saved.approved[st.path] === c.fingerprint);
  },
  async mayStart() {
    const st = M.st;
    const c = await host.capabilities(M.runPath());
    if (!c || !c.ok) return true;                    // (an older runtime: it cannot tell)
    const saved = (await host.settings()) || {};
    const approved = (saved.approved && typeof saved.approved === 'object') ? saved.approved : {};
    const agree = () => { approved[st.path] = c.fingerprint; host.settings({ approved }); st.trusted = true; };
    const nothing = !(c.devices.length || c.sends.length || c.listens.length || c.automatic.length);
    if (st.trusted || nothing || approved[st.path] === c.fingerprint) { agree(); return true; }
    return new Promise(resolve => {
      const list = (title, items) => items.length ? [U.el('h4', null, title), U.el('ul', null, ...items.map(x => U.el('li', null, I18N.t(x))))] : [];
      const body = U.el('div', { class: 'deploy' },
        U.el('div', { class: 'hint' }, 'This project was not started on this PC before. A project is a program: starting it runs what is listed here, on this PC and on the devices it connects to. Start it only if you know where it comes from.'),
        ...list('Writes to devices', c.devices), ...list('Sends data out', c.sends), ...list('Opens ports for others', c.listens), ...list('Runs by itself', c.automatic),
        c.unattended_writes ? U.el('div', { class: 'warn' }, 'It writes to devices and runs things by itself: values can reach a device without anybody pressing a button.') : null);
      this.modal({ title: 'Start this project?', body, buttons: [
        { label: 'Cancel', onclick: () => resolve(false) },
        { label: 'Start', primary: true, onclick: () => { agree(); resolve(true); } }] });
    });
  },

  async preview() {
    if (!(await this.save(false))) return;
    if (!(await this.mayStart())) return;            // (the preview runs the project for a moment, too)
    const scr = M.screen(); if (!scr) return;
    const body = U.el('div', null, U.el('div', { class: 'hint' }, 'Rendering with hml_runtime…'));
    const close = this.modal({ title: 'Preview: ' + scr.name, body, buttons: [{ label: 'Close' }] });
    const r = await host.preview(M.runPath(), scr.name);
    body.innerHTML = '';
    if (r && r.ok && r.image) {
      const img = U.el('img', { class: 'preview', src: r.image });
      img.style.width = Math.round(M.display().w * Math.min(1, (window.innerWidth * 0.85) / M.display().w)) + 'px';
      body.append(img);
      if (r.log && /WARN|ERROR/.test(r.log)) body.append(U.el('pre', null, r.log.split('\n').filter(l => /WARN|ERROR/.test(l)).join('\n')));
    } else {
      body.append(U.el('div', { class: 'warn' }, 'Preview failed: ' + ((r && r.error) || 'unknown error')), U.el('pre', null, (r && r.log) || ''));
    }
  },
  // ---- this PC's own settings for the project (project.local.json next to it) -----------
  // Things that differ per machine, like the name of a serial port: used when the project runs
  // here (Run / Preview), never deployed. The target has its own such file.
  local: {},
  async loadLocal() {
    this.local = {};
    if (!M.st.path) return;
    const r = await host.localSettings(M.runPath());
    if (r && r.ok && r.settings) this.local = r.settings;
  },
  localDriverSetting(i, name) {
    const d = this.local && this.local.drivers && this.local.drivers[M.driverKey(i)];
    return d && d[name] !== undefined ? d[name] : '';
  },
  async setLocalDriverSetting(i, name, value) {
    if (!M.st.path) { this.toast('save the project first'); return; }
    const next = M.withLocalDriverSetting(this.local, M.driverKey(i), name, value);
    const r = await host.localSettings(M.runPath(), next);
    if (!r || !r.ok) { this.toast('cannot save the local settings: ' + (r && r.error), 6000); return; }
    this.local = r.settings || {};
    this.refresh();
  },
  // Pick a serial port: those of the target (asked over SSH with the Deploy connection settings)
  // go into the project, those of this PC into this PC's local settings.
  async serialPortDialog(i) {
    const d = M.st.project.drivers[i];
    const saved = (await host.settings()) || {};
    const dep = (saved.deploy && M.st.path && saved.deploy[M.st.path]) || null;
    const body = U.el('div', { class: 'deploy' }, U.el('div', { class: 'hint' }, 'Looking for serial ports …'));
    const close = this.modal({ title: 'Serial ports', body, buttons: [{ label: 'Close' }] });
    const r = await host.serialPorts(dep ? Object.assign({}, dep, { project: M.runPath(), name: M.st.name }) : {});
    body.innerHTML = '';
    const list = (ports, onPick) => {
      if (!ports.length) return U.el('div', { class: 'hint' }, 'No serial port was found.');
      const tbl = U.el('table', { class: 'grid' });
      for (const p of ports) {
        const pick = name => U.el('button', { class: 'mini', onclick: () => { onPick(name); close(); } }, name);
        tbl.append(U.el('tr', null, U.el('td', null, pick(p.device)), U.el('td', null, p.description || ''),
          U.el('td', null, p.stable ? pick(p.stable) : '')));
      }
      return tbl;
    };
    body.append(U.el('h4', null, 'On the target' + (r && r.targetName ? ' (' + r.targetName + ')' : '')),
      U.el('div', { class: 'hint' }, 'Goes into the project ("device"): the name the port has where the project will run.'));
    if (r && Array.isArray(r.target)) {
      body.append(list(r.target, name => M.mutate(() => { d.device = name; })));
      if (r.target.some(p => p.stable)) body.append(U.el('div', { class: 'hint' }, 'The long name on the right stays the same when adapters are plugged in another order; /dev/ttyUSB0 may become /dev/ttyUSB1.'));
    }
    else body.append(U.el('div', { class: r && r.targetError ? 'warn' : 'hint' }, r && r.targetError ? 'Cannot ask the target: ' + r.targetError
      : 'The target is not known yet: enter its address once in the Deploy dialog (and deploy), then its ports are listed here.'));
    body.append(U.el('h4', null, 'On this PC'),
      U.el('div', { class: 'hint' }, 'For running the project here (Run / Preview). Stored on this PC only (project.local.json), not deployed.'),
      list((r && r.local) || [], name => this.setLocalDriverSetting(i, 'device', name)));
  },

  // ---- deploy to a target over SSH ----------------------------------------
  // The connection settings are kept per project in the designer's own settings file (they
  // describe this PC and its network, not the project); '*' holds the last ones used.
  async deployDialog() {
    const st = M.st;
    if (!st.project) return;
    const saved = (await host.settings()) || {};
    const all = (saved.deploy && typeof saved.deploy === 'object' && !Array.isArray(saved.deploy)) ? saved.deploy : {};
    const rts = this.info.targetRuntimes || [];
    const found = rts.find(p => /aarch64|arm/i.test(p)) || rts[0] || '';   // a Raspberry Pi build first
    // Direct is the default (no SSH server, no keys on the PC). The method is remembered per project only: the last one
    // used for another project does not carry over.
    const lastAny = Object.assign({}, all['*'] || {});
    delete lastAny.method;
    const d = Object.assign({ method: 'direct', directPort: 4856, host: '', user: '', port: 22, key: '', remoteDir: 'hml', runtime: '', sendRuntime: false, restart: true, activate: true },
      lastAny, (st.path && all[st.path]) || {});
    const text = (v, ph, cls) => U.el('input', { type: 'text', value: v || '', placeholder: ph || '', class: cls || '', spellcheck: false });
    const check = v => U.el('input', { type: 'checkbox', checked: !!v });
    const f = {
      method: U.el('select', null, U.el('option', { value: 'direct', selected: d.method !== 'ssh' }, I18N.t('Direct (to the runtime, no SSH)')),
        U.el('option', { value: 'ssh', selected: d.method === 'ssh' }, I18N.t('SSH (ssh / scp)'))),
      directPort: U.el('input', { type: 'number', value: d.directPort || 4856, min: 1, max: 65535, class: 'short' }),
      host: text(d.host, '192.168.0.10 or raspberrypi.local'), user: text(d.user, 'pi'),
      port: U.el('input', { type: 'number', value: d.port || 22, min: 1, max: 65535, class: 'short' }),
      key: text(d.key, 'default key (~/.ssh/id_*)'), remoteDir: text(d.remoteDir, 'hml'),
      sendRuntime: check(d.sendRuntime), runtime: text(d.runtime || found, 'hml_runtime built for the target (Linux)'), restart: check(d.restart !== false),
      activate: check(d.activate !== false),
    };
    const row = (label, ...c) => U.el('div', { class: 'row' }, U.el('label', null, label), ...c);
    const browse = (kind, inp) => U.el('button', { class: 'mini', onclick: async () => { const p = await host.openDialog(kind, U.dirname(inp.value || '')); if (p) { inp.value = p; update(); } } }, '…');
    f.clearLocal = check(false);                     // never remembered: it removes settings made on the target
    const dest = U.el('div', { class: 'hint' });
    const only = (method, el) => { el.dataset.method = method; return el; };
    // what "send runtime" needs: which file, and (Direct) the permission on the target - shown while it is ticked
    const rtHelp = U.el('div', { class: 'rt-help' },
      U.el('div', { class: 'hint' }, 'Which file: the hml_runtime of the release package for the target, of the same version as this designer - Raspberry Pi (64 bit): tsukuraku-<version>-linux-aarch64.tar.gz, a PC with Linux: ...-linux-x64.tar.gz. Unpack it and choose hml_runtime in it. The target tries it once before it replaces its own; the one before stays as hml_runtime.prev.'),
      U.el('div', { class: 'warn', dataset: { rt: 'dev' } }, 'This file is a build of the source tree (its version is "dev"), not a release: only for trying a change.'),
      only('direct', U.el('div', { class: 'hint' }, 'The target shows the runtime when it arrives: press Install there. (For a target nobody stands at: allow this designer once on its screen - System > Deploy, tap this designer, Runtime, Allow - and it is put in place without a question.)')),
      only('ssh', U.el('div', { class: 'hint' }, 'Over SSH nothing needs to be allowed on the target. Keep "restart runtime" ticked: the new runtime starts with this deploy.')));
    const out = U.el('div');
    const info = U.el('div', { class: 'check' });   // what the target has now (Check)
    let last = null;                                 // the last check result
    const show = v => (typeof v === 'string' ? JSON.stringify(v) : v === null || v === undefined ? '(not set)' : String(v));
    // The settings saved on the target (system settings screens -> project.local.json) win over
    // project.json there: show them next to what the project says, before anything is sent.
    const renderCheck = () => {
      info.innerHTML = '';
      const r = last;
      if (!r) return;
      if (!r.ok) { info.append(U.el('div', { class: 'warn' }, 'Check failed: ' + (r.error || 'unknown error'))); return; }
      const state = !r.exists ? 'This project has not been deployed to ' + r.target + ' yet.'
        : !r.running ? 'hml_runtime is not running on the target.'
        : r.runsThis ? 'The target is running this project.'
        : 'The target is running another project: ' + (r.runningProject || r.running)
          + (f.activate.checked ? '. This deploy switches it to this project.' : '. "run on target" is not ticked: it will keep running that one.');
      info.append(U.el('div', { class: r.exists && r.running && !r.runsThis && !f.activate.checked ? 'warn' : 'hint' }, state));
      if (!r.exists) return;
      const diff = r.local.filter(x => !x.same), same = r.local.length - diff.length;
      info.append(U.el('h4', null, 'Local settings on the target'));
      if (!r.local.length) info.append(U.el('div', { class: 'hint' }, 'None: every driver setting comes from this project.'));
      else {
        if (diff.length) {
          info.append(U.el('div', { class: f.clearLocal.checked ? 'hint' : 'warn' }, f.clearLocal.checked
            ? 'These will be removed by this deploy; the project\'s values take effect.'
            : 'These were changed on the target and stay in effect after a deploy (the project\'s values are not used):'));
          info.append(U.el('table', { class: f.clearLocal.checked ? 'gone' : '' },
            U.el('tr', null, U.el('th', null, 'driver'), U.el('th', null, 'setting'), U.el('th', null, 'on the target'), U.el('th', null, 'in this project')),
            ...diff.map(x => U.el('tr', null, U.el('td', null, x.driver), U.el('td', null, x.key),
              U.el('td', { class: 'val diff' }, show(x.target)), U.el('td', { class: 'val' }, x.unknown ? '(no such driver)' : show(x.project))))));
        }
        if (same) info.append(U.el('div', { class: 'hint' }, (diff.length ? 'Also ' : '') + same + ' setting(s) saved on the target with the same value as this project'
          + (diff.length ? '.' : ': nothing differs, but they would not follow a change made here.')));
      }
      const fl = r.files, n = fl.changed.length + fl.added.length;
      info.append(U.el('h4', null, 'Files'));
      if (!n && !fl.extra.length) info.append(U.el('div', { class: 'hint' }, 'The target has the same files as this project' + (st.dirty ? ' (as last saved).' : '.')));
      else {
        const list = (title, names) => names.length ? [U.el('div', { class: 'hint' }, title), U.el('ul', null, ...names.slice(0, 12).map(x => U.el('li', null, x)),
          names.length > 12 ? U.el('li', null, '… ' + (names.length - 12) + ' more') : null)] : [];
        info.append(...list('Changed (' + fl.changed.length + '):', fl.changed), ...list('New (' + fl.added.length + '):', fl.added),
          ...list('Only on the target, not removed by a deploy (' + fl.extra.length + '):', fl.extra));
      }
      if (r.localUsers) info.append(U.el('div', { class: f.clearLocal.checked ? 'hint' : 'warn' }, f.clearLocal.checked
        ? 'The ' + r.localUsers + ' user(s) edited on the target will be removed by this deploy; the project\'s users take effect.'
        : 'Users were edited on the target (' + r.localUsers + ' user(s)): they stay in effect after a deploy, the project\'s user list is not used there.'));
      if (st.dirty) info.append(U.el('div', { class: 'hint' }, 'Unsaved changes are not part of this comparison (Deploy saves first).'));
    };
    // Direct: who the target says it is (nothing is sent). A target seen for the first time, or
    // another one than before at this address, has to be confirmed by the user.
    const directLook = async () => {
      const v = values();
      info.innerHTML = '';
      if (!v.host) { out.append(U.el('div', { class: 'warn' }, 'Enter the target (host) first.')); return null; }
      info.append(U.el('div', { class: 'hint' }, 'Asking ' + v.host + ':' + v.directPort + ' …'));
      const r = await host.directInfo(v);
      info.innerHTML = '';
      if (!r || !r.ok) { info.append(U.el('div', { class: 'warn' }, 'Check failed: ' + ((r && r.error) || 'unknown error'))); return null; }
      info.append(U.el('h4', null, 'This designer'), U.el('pre', null, this.fpRead(r.mine)),
        U.el('div', { class: 'hint' }, 'A target that sees this designer for the first time asks its operator: on its screen switch on System > Deploy > Add a designer, deploy, and accept it there if it shows this fingerprint.'),
        U.el('h4', null, 'The target'), U.el('pre', null, this.fpRead(r.device)),
        U.el('div', { class: r.known ? 'hint' : 'warn' }, r.known ? 'This is the target that was confirmed before.'
          : r.changed ? 'This is NOT the target that was confirmed before at this address (reinstalled, or another device). Deploy only if its screen (System > Deploy) shows this fingerprint.'
          : 'This target is new to this designer. Deploy only if its screen (System > Deploy) shows this fingerprint.'));
      return r;
    };
    const directDeploy = async () => {
      const v = values();
      const look = await directLook();
      if (!look) return;
      let trust = '';
      if (!look.known) {
        const yes = await new Promise(res => {
          const bar = U.el('div', { class: 'row' },
            U.el('button', { class: 'mini', onclick: () => res(true) }, 'The target shows the same fingerprint: deploy'),
            U.el('button', { class: 'mini', onclick: () => res(false) }, 'Cancel'));
          info.append(bar);
        });
        info.lastChild.remove();
        if (!yes) return;
        trust = look.device;
      }
      out.append(U.el('div', { class: 'hint' }, 'Deploying to ' + v.host + ':' + v.directPort + ' … (a target that does not know this designer yet waits for its operator)'));
      const r = await host.directDeploy(Object.assign({}, v, { project: M.runPath(), name: st.name, trust, runtime: v.sendRuntime ? v.runtime : '', clearLocal: f.clearLocal.checked }));
      if (r && r.ok) f.clearLocal.checked = false;
      out.innerHTML = '';
      if (r && r.ok) out.append(U.el('div', { class: r.warning ? 'warn' : 'ok' }, r.warning ? 'Deployed, but: ' + r.warning : 'Deployed.'));
      else out.append(U.el('div', { class: 'warn' }, 'Deploy failed: ' + ((r && r.error) || 'unknown error')));
      if (r && r.log) out.append(U.el('pre', null, r.log));
    };
    const runCheck = async () => {
      const v = values();
      if (direct()) { last = null; if (v.host) await directLook(); else renderCheck(); return; }
      if (!v.host || !v.user || !st.path) { last = null; renderCheck(); return; }
      info.innerHTML = ''; info.append(U.el('div', { class: 'hint' }, 'Checking ' + v.user + '@' + v.host + ' …'));
      last = await host.deployCheck(Object.assign({}, v, { project: M.runPath(), name: st.name }));
      renderCheck();
    };
    const name = () => (st.path ? (st.name || U.basename(U.dirname(st.path))) : I18N.t('(unsaved)'));
    const direct = () => f.method.value === 'direct';
    const update = () => {
      for (const el of body.querySelectorAll('[data-method]')) el.style.display = el.dataset.method === f.method.value ? '' : 'none';   // (rows are flex: "hidden" alone does not hide them)
      f.runtime.disabled = !f.sendRuntime.checked;
      rtHelp.style.display = f.sendRuntime.checked ? '' : 'none';
      // (a build of the source tree - <root>/build-*/bin/ - is what the designer finds by itself: it says "dev")
      rtHelp.querySelector('[data-rt="dev"]').style.display = /[\\/]build[^\\/]*[\\/]bin[\\/]/i.test(f.runtime.value) ? '' : 'none';
      if (direct()) { dest.textContent = I18N.f('Project → {0} (TLS) → replaces the project the target runs', (f.host.value.trim() || 'host') + ':' + (Number(f.directPort.value) || 4856)) + (f.sendRuntime.checked ? ',  ' + I18N.t('runtime → replaces the runtime of the target') : ''); return; }
      const dir = (f.remoteDir.value.trim() || 'hml').replace(/\/+$/, '');
      dest.textContent = 'Project → ' + (f.user.value.trim() || 'user') + '@' + (f.host.value.trim() || 'host') + ':' + dir + '/projects/' + name() + '/'
        + (f.sendRuntime.checked ? ',  runtime → ' + dir + '/hml_runtime' : '');
      f.runtime.disabled = !f.sendRuntime.checked;
    };
    for (const k of Object.keys(f)) f[k].addEventListener('input', () => update());
    // What a beginner needs is on top: the address of the target and, for Direct, the two steps on its screen.
    // The rest is folded away: "Options" (what else to do) and "Connection" (how to reach the target). A
    // section opens by itself when what it holds is in use (a runtime remembered to be sent, SSH).
    const fold = (title, open, ...c) => U.el('details', { class: 'sec deploy-fold', open }, U.el('summary', null, I18N.t(title)), U.el('div', { class: 'sec-body' }, ...c));
    const body = U.el('div', { class: 'deploy' },
      U.el('div', { class: 'row deploy-host' }, U.el('label', null, 'target (host)'), f.host),
      only('direct', U.el('ol', { class: 'deploy-steps' },
        U.el('li', null, I18N.t('On the target\'s screen: System > Deploy > switch on Receive projects.')),
        U.el('li', null, I18N.t('The first time from this PC: press Deploy here, then Accept on the target. (A target that knows other designers already: switch on Add a designer there first.)')))),
      only('ssh', U.el('div', { class: 'hint' }, 'Over SSH: the user and the key are under Connection below.')),
      fold('Options', !!d.sendRuntime,
        row('send runtime', f.sendRuntime, f.runtime, browse('targetRuntime', f.runtime)),
        rtHelp,
        row('local settings', f.clearLocal, U.el('span', { class: 'dim' }, 'remove the settings changed on the target (project.local.json)')),
        only('ssh', row('run on target', f.activate, U.el('span', { class: 'dim' }, 'make this the project the target shows (it keeps doing so after a reboot)'))),
        only('ssh', row('restart runtime', f.restart, U.el('span', { class: 'dim' }, 'restart hml_runtime on the target after installing')))),
      fold('Connection', d.method === 'ssh',
        row('method', f.method),
        only('ssh', row('user', f.user)), only('ssh', row('port', f.port)),
        only('direct', row('port', f.directPort)),
        only('ssh', row('private key', f.key, browse('key', f.key),
          U.el('button', { class: 'mini', title: 'Register this key on the target (the target\'s screen must be in key management mode: System > Keys)', onclick: () => registerKey() }, 'Register…'))),
        only('ssh', row('remote folder', f.remoteDir)),
        dest,
        only('ssh', U.el('div', { class: 'hint' }, 'Uses ssh / scp with key authentication (no password prompt). logs/ on the target are kept.')),
        only('direct', U.el('div', { class: 'hint' }, 'Sends the project to the runtime itself over an encrypted connection: no SSH server is needed on the target. logs/ and the settings made on the target are kept; the runtime restarts.'))),
      out, info);
    // (the SSH check is drawn again with the ticks; Direct shows the two fingerprints there, which stay)
    f.clearLocal.addEventListener('input', () => { if (!direct()) renderCheck(); });
    f.method.addEventListener('input', () => { last = null; info.innerHTML = ''; out.innerHTML = ''; });
    f.activate.addEventListener('input', () => { if (!direct()) renderCheck(); });
    update();
    const values = () => ({
      method: f.method.value, directPort: Number(f.directPort.value) || 4856,
      host: f.host.value.trim(), user: f.user.value.trim(), port: Number(f.port.value) || 22, key: f.key.value.trim(),
      remoteDir: f.remoteDir.value.trim() || 'hml', runtime: f.runtime.value.trim(), sendRuntime: f.sendRuntime.checked, restart: f.restart.checked,
      activate: f.activate.checked,
    });
    let busy = false;
    // Register the key on a target that does not know it yet (a new PC, a lost key): the target
    // accepts keys only while its screen is in key management mode, and its operator confirms.
    const registerKey = async () => {
      if (busy) return;
      const v = values();
      out.innerHTML = '';
      if (!v.host) { out.append(U.el('div', { class: 'warn' }, 'Enter the target (host) first.')); return; }
      busy = true;
      const k = await host.keyInfo({ key: v.key });
      if (!k || !k.ok) { busy = false; out.append(U.el('div', { class: 'warn' }, 'Register key: ' + ((k && k.error) || 'failed'))); return; }
      if (k.key && k.key !== v.key) { f.key.value = k.key; update(); }
      const keyPort = Number(st.project && st.project.key_management && st.project.key_management.port) || 4855;
      if (k.created) out.append(U.el('div', { class: 'hint' }, 'A new key was created: ' + k.key));
      out.append(
        U.el('div', { class: 'hint' }, 'Sending the key to ' + v.host + ' (port ' + keyPort + '). On the target\'s screen open System > Keys, turn Key management on, and accept the key if it shows this fingerprint:'),
        U.el('pre', null, k.fingerprint),
        U.el('div', { class: 'hint' }, 'Waiting for the answer on the target …'));
      const r = await host.keySend({ host: v.host, keyPort, pub: k.pub, fingerprint: k.fingerprint });
      busy = false;
      out.lastChild.remove();
      if (r && r.ok) out.append(U.el('div', { class: 'ok' }, r.result === 'already' ? 'The target already has this key.' : 'The key was accepted on the target.'));
      else out.append(U.el('div', { class: 'warn' }, 'Register key: ' + ((r && r.error) || 'failed')));
      if (r && r.ok) runCheck();
    };
    runCheck();                                      // with remembered settings: look at the target right away
    this.modal({ title: 'Deploy to target', body, canClose: () => !busy, buttons: [{ label: 'Close', onclick: () => !busy },
      { label: 'Check', onclick: async () => { if (!busy) { busy = true; out.innerHTML = ''; await runCheck(); busy = false; } return false; } },
      // what changed against what the target runs now (the screens before / after, the rest as a list)
      { label: 'What changed …', onclick: () => { if (!busy) setTimeout(() => this.compareDialog(values(), () => this.deployDialog()), 0); } },
      { label: 'Deploy', primary: true, onclick: async () => {
      if (busy) return false;
      const v = values();
      out.innerHTML = '';
      if (direct() ? !v.host : (!v.host || !v.user)) { out.append(U.el('div', { class: 'warn' }, direct() ? 'Enter the target (host) first.' : 'Enter the target (host) and the user.')); return false; }
      if (!(await this.save(false))) return false;
      update();
      all['*'] = v; all[st.path] = v;
      host.settings({ deploy: all });
      busy = true;
      if (direct()) { await directDeploy(); busy = false; return false; }
      info.innerHTML = '';
      out.append(U.el('div', { class: 'hint' }, 'Deploying to ' + v.user + '@' + v.host + ' …'));
      const r = await host.deploy(Object.assign({}, v, { project: M.runPath(), name: st.name, runtime: v.sendRuntime ? v.runtime : '', clearLocal: f.clearLocal.checked }));
      if (r && r.ok) { f.clearLocal.checked = false; await runCheck(); }   // what the target has now
      busy = false;
      out.innerHTML = '';
      if (r && r.ok) out.append(U.el('div', { class: r.warning ? 'warn' : 'ok' }, r.warning ? 'Deployed, but: ' + r.warning : 'Deployed.'));
      else out.append(U.el('div', { class: 'warn' }, 'Deploy failed: ' + ((r && r.error) || 'unknown error')));
      if (r && r.log) out.append(U.el('pre', null, r.log));
      return false;
    } }] });
  },
  // ---- what changed: this project as saved, against an older version of it ----------------
  // target: the options of the deploy dialog - "what it runs now" is offered first; back: reopens that dialog.
  // The screens that changed are shown before / after (rendered by hml_runtime, the places that differ marked), the rest
  // of the changes as a list; "Save record" writes both into one HTML page (a record of what was sent).
  async compareDialog(target, back) {
    const st = M.st;
    if (!st.path) { this.toast(I18N.t('Save the project first'), 3000); return; }
    if (st.dirty && !(await this.save(false))) return;          // (what is compared is the project as saved)
    const sel = U.el('select', { dataset: { fk: 'cmp.source' } });
    if (target && target.host) {
      sel.append(U.el('option', { value: 'device' }, I18N.f('What {0} runs now (asked from the target)', target.host)));
    }
    sel.append(U.el('option', { value: 'git' }, I18N.t('The last commit (Git)')), U.el('option', { value: 'file' }, I18N.t('Another project file …')));
    sel.value = target && target.host ? 'device' : 'git';
    const out = U.el('div', { class: 'cmp-out' });
    let result = null, label = '', seq = 0;            // seq: the newest comparison (an older one that ends later is dropped)
    const shots = [];                                       // for the record: { name, state, why, before, after } (data URLs, marked)
    const load = src => new Promise(res => { if (!src) { res(null); return; } const im = new Image(); im.onload = () => res(im); im.onerror = () => res(null); im.src = src; });
    const canvasOf = im => { const c = U.el('canvas', { class: 'cmp-img' }); if (im) { c.width = im.width; c.height = im.height; c.getContext('2d').drawImage(im, 0, 0); } return c; };
    const mark = (c, boxes) => {
      const g = c.getContext('2d');
      g.lineWidth = 3; g.strokeStyle = '#ff1744';
      for (const b of boxes) g.strokeRect(b.x - 2, b.y - 2, b.w + 4, b.h + 4);
    };
    const draw = async (r, my) => {
      if (my !== seq) return;
      out.innerHTML = ''; shots.length = 0;
      if (!r || !r.ok) { out.append(U.el('div', { class: 'warn' }, I18N.t('Could not compare:') + ' ' + I18N.t((r && r.error) || 'unknown error'))); return; }
      const screens = CMP.screens(r.old, r.new).filter(s => s.state !== 'same');
      const changes = CMP.changes(r.old.project, r.new.project);
      label = r.label;
      out.append(U.el('div', { class: 'hint' }, I18N.f('Before: {0}. After: this project as saved.', I18N.t(r.label))),
        U.el('div', { class: 'hint' }, I18N.f('{0} screen(s) changed, {1} other change(s).', screens.length, changes.length)));
      if (!screens.length && !changes.length) out.append(U.el('div', { class: 'ok' }, I18N.t('Nothing changed.')));
      for (const s of screens) {
        const [bi, ai] = await Promise.all([load(s.old && s.old.image), load(s.new && s.new.image)]);
        if (my !== seq) return;
        const bc = canvasOf(bi), ac = canvasOf(ai);
        if (bi && ai && bi.width === ai.width && bi.height === ai.height) {
          const w = bi.width, h = bi.height;
          const boxes = CMP.boxes(bc.getContext('2d').getImageData(0, 0, w, h).data, ac.getContext('2d').getImageData(0, 0, w, h).data, w, h);
          mark(bc, boxes); mark(ac, boxes);
        }
        const what = s.state === 'added' ? I18N.t('new screen') : s.state === 'removed' ? I18N.t('removed') : s.why.map(x => I18N.t(x)).join(', ');
        out.append(U.el('div', { class: 'cmp-screen', dataset: { screen: s.name } },
          U.el('h4', null, s.name + '  ', U.el('span', { class: 'dim' }, what)),
          U.el('div', { class: 'cmp-pair' },
            U.el('figure', null, U.el('figcaption', null, I18N.t('Before')), bi ? bc : U.el('div', { class: 'dim cmp-none' }, I18N.t('(not there)'))),
            U.el('figure', null, U.el('figcaption', null, I18N.t('After')), ai ? ac : U.el('div', { class: 'dim cmp-none' }, I18N.t('(not there)'))))));
        shots.push({ name: s.name, what, before: bi ? bc.toDataURL('image/png') : '', after: ai ? ac.toDataURL('image/png') : '' });
      }
      if (changes.length) {
        out.append(U.el('h4', null, I18N.t('Other changes')));
        out.append(U.el('table', { class: 'grid cmp-changes' }, U.el('tr', null, ...['area', 'change', 'name', 'what'].map(h => U.el('th', null, I18N.t(h)))),
          ...changes.map(c => U.el('tr', null, U.el('td', null, I18N.t(c.area)), U.el('td', { class: 'cmp-' + c.kind }, I18N.t(c.kind)), U.el('td', null, c.name), U.el('td', { class: 'dim' }, c.detail)))));
      }
      result = { screens: shots, changes };
    };
    const run = async () => {
      let old = { kind: sel.value };
      if (sel.value === 'device') old = Object.assign({}, target, { kind: 'device', project: M.runPath(), name: st.name });
      if (sel.value === 'file') {
        const p = await host.openDialog('project', U.dirname(st.path || ''));
        if (!p) return;
        old = { kind: 'file', path: p };
      }
      const my = ++seq;
      out.innerHTML = '';
      out.append(U.el('div', { class: 'hint' }, I18N.t('Rendering both versions …')));
      result = null;
      const r = await host.compare({ project: M.runPath(), old });
      await draw(r, my);
    };
    const esc = s => String(s).replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]);
    const record = async () => {
      if (!result) { this.toast(I18N.t('Compare first'), 2500); return; }
      const now = new Date(), two = n => String(n).padStart(2, '0');
      const stamp = now.getFullYear() + two(now.getMonth() + 1) + two(now.getDate()) + '-' + two(now.getHours()) + two(now.getMinutes());   // (local time)
      const title = I18N.f('Deploy record: {0}', st.name || U.basename(U.dirname(st.path)));
      const html = '<!doctype html><html><head><meta charset="utf-8"><title>' + esc(title) + '</title><style>'
        + 'body{font-family:system-ui,sans-serif;margin:24px;color:#222}h1{font-size:20px}h2{font-size:16px;margin-top:28px}'
        + '.pair{display:flex;gap:16px;flex-wrap:wrap}figure{margin:0}figcaption{font-size:12px;color:#666}img{max-width:46vw;border:1px solid #ccc}'
        + 'table{border-collapse:collapse}td,th{border:1px solid #ccc;padding:3px 8px;font-size:13px;text-align:left}.meta td:first-child{color:#666}</style></head><body>'
        + '<h1>' + esc(title) + '</h1><table class="meta">'
        + '<tr><td>' + esc(I18N.t('date')) + '</td><td>' + esc(now.toLocaleString()) + '</td></tr>'
        + '<tr><td>' + esc(I18N.t('project')) + '</td><td>' + esc(st.path) + '</td></tr>'
        + (target && target.host ? '<tr><td>' + esc(I18N.t('target')) + '</td><td>' + esc(target.host) + '</td></tr>' : '')
        + '<tr><td>' + esc(I18N.t('Before')) + '</td><td>' + esc(I18N.t(label)) + '</td></tr>'
        + '<tr><td>' + esc(I18N.t('approved by')) + '</td><td>&nbsp;</td></tr></table>'
        + (result.screens.length ? '' : '<p>' + esc(I18N.t('No screen changed.')) + '</p>')
        + result.screens.map(s => '<h2>' + esc(s.name) + ' <small>' + esc(s.what) + '</small></h2><div class="pair">'
          + '<figure><figcaption>' + esc(I18N.t('Before')) + '</figcaption>' + (s.before ? '<img src="' + s.before + '">' : esc(I18N.t('(not there)'))) + '</figure>'
          + '<figure><figcaption>' + esc(I18N.t('After')) + '</figcaption>' + (s.after ? '<img src="' + s.after + '">' : esc(I18N.t('(not there)'))) + '</figure></div>').join('')
        + (result.changes.length ? '<h2>' + esc(I18N.t('Other changes')) + '</h2><table><tr><th>' + ['area', 'change', 'name', 'what'].map(h => esc(I18N.t(h))).join('</th><th>') + '</th></tr>'
          + result.changes.map(c => '<tr><td>' + esc(I18N.t(c.area)) + '</td><td>' + esc(I18N.t(c.kind)) + '</td><td>' + esc(c.name) + '</td><td>' + esc(c.detail) + '</td></tr>').join('') + '</table>' : '')
        + '</body></html>\n';
      const r = await host.saveRecord('deploy-record-' + stamp + '.html', html);
      if (r && r.ok) this.toast(I18N.f('Saved: {0}', r.path), 4000);
      else if (r && r.error && r.error !== 'cancelled') this.toast(r.error, 4000);
    };
    const body = U.el('div', { class: 'cmp' }, U.el('div', { class: 'row' }, U.el('label', null, I18N.t('before')), sel), out);
    sel.addEventListener('change', () => run());
    this.modal({ title: 'What changed', body, buttons: [
      { label: 'Close', onclick: () => { if (back) setTimeout(back, 0); } },
      { label: 'Save record …', onclick: () => { record(); return false; } },
      { label: 'Compare', primary: true, onclick: () => { run(); return false; } }] });
    run();
  },

  async run() {
    if (!(await this.save(false))) return;
    if (!(await this.mayStart())) return;
    const r = await host.launch(M.runPath());       // (a runtime started before is closed first)
    if (!r || !r.ok) { this.toast('run failed: ' + (r && r.error)); return; }
    this.runLogStart(r.run);
  },

  // ---- log of the runtime that Run started --------------------------------
  // The host keeps what the runtime prints; the page asks for the new lines while it runs.
  runLog: { run: 0, next: 0, running: false, code: 0, timer: 0, busy: false },
  runLogStart(run) {
    const L = this.runLog;
    L.run = run; L.next = 0; L.running = true; L.code = 0;
    document.getElementById('runlog-text').textContent = '';
    this.runLogShow(true);
    this.runLogState();
    clearInterval(L.timer);
    L.timer = setInterval(() => this.runLogPoll(), 300);
  },
  runLogShow(on) {
    document.getElementById('runlog').hidden = !on;
    if (on) { const t = document.getElementById('runlog-text'); t.scrollTop = t.scrollHeight; }
  },
  async runLogPoll() {
    const L = this.runLog;
    if (L.busy) return;
    L.busy = true;
    const r = await host.runLog(L.next);
    L.busy = false;
    if (!r || !r.ok || r.run !== L.run) return;      // (another Run started meanwhile)
    if (r.text) this.runLogAppend(r.text);
    L.next = r.next;
    if (L.running !== r.running || L.code !== r.code) { L.running = r.running; L.code = r.code; this.runLogState(); }
    if (!r.running) { clearInterval(L.timer); L.timer = 0; }
  },
  runLogAppend(text) {
    const box = document.getElementById('runlog-text');
    const atEnd = box.scrollTop + box.clientHeight >= box.scrollHeight - 4;
    const frag = document.createDocumentFragment();
    for (const raw of text.replace(/\r/g, '').replace(/\n$/, '').split('\n')) {
      const line = raw.replace(/\x1b\[[0-9;]*m/g, '');                       // (colours of the OPC UA library)
      const cls = /\bERROR\b|\[Error\]|\berror\//.test(line) ? 'err' : /\bWARN\b|\[Warn\]|\bwarn\//.test(line) ? 'warn' : '';
      const d = document.createElement('div');
      if (cls) d.className = cls;
      d.textContent = line || ' ';
      frag.append(d);
    }
    box.append(frag);
    while (box.childElementCount > 5000) box.firstChild.remove();
    if (atEnd) box.scrollTop = box.scrollHeight;
  },
  runLogState() {
    const L = this.runLog, st = document.getElementById('runlog-state'), sb = document.getElementById('status-run');
    if (!st || !sb) return;
    const text = !L.run ? '' : L.running ? I18N.t('running') : I18N.f('ended (exit code {0})', L.code);
    st.textContent = text;
    sb.hidden = !L.run;
    sb.textContent = (L.running ? '▶ ' : '■ ') + I18N.t('Runtime') + ': ' + text;
    sb.className = L.running ? 'on' : 'dim';
    sb.title = I18N.t('Show or hide the log of the runtime');
    document.getElementById('runlog-stop').disabled = !L.running;
  },
  async runStop() {
    await host.runStop();
    this.runLogPoll();
  },

  // ---- json --------------------------------------------------------------
  jsonDialog() {
    const scr = M.screen(); if (!scr) return;
    const ta = U.el('textarea', { class: 'json mono', value: JSON.stringify(scr, null, 2) });
    this.modal({ title: 'Screen JSON: ' + M.st.screens[M.st.cur].file, body: ta, buttons: [{ label: 'Cancel' }, { label: 'Apply', primary: true, onclick: () => {
      try { const o = U.parseLooseJson(ta.value); if (!o.children) o.children = []; if (!o.name) o.name = scr.name; M.mutate(() => { M.st.screens[M.st.cur].data = o; M.st.sel = []; }); }
      catch (e) { this.toast('JSON: ' + e.message, 5000); return false; }
    } }] });
  },

  // ---- zoom --------------------------------------------------------------
  // fitted: the zoom is the one of Fit - then a change of the room (a panel's width, the window) fits again;
  // after the user chose a zoom it stays
  zoom(z, fitted) { M.st.zoom = Math.max(0.2, Math.min(4, z)); this.fitted = !!fitted; Canvas.render(); this.toolbar(); },
  refit() { if (this.fitted && Panels.view === 'screen' && M.screen()) this.zoomFit(); },
  zoomFit() {
    const wrap = document.getElementById('canvas-wrap'), d = M.display();
    if (wrap.hidden) return;   // Tags / Drivers view is showing: nothing to fit
    // the screen and what reaches outside it, with the room around (32 px a side)
    const o = M.screen() ? Canvas.outside(M.screen(), d.w, d.h) : { l: 0, t: 0, r: 0, b: 0 };
    const z = Math.min((wrap.clientWidth - 80) / (d.w + o.l + o.r), (wrap.clientHeight - 80) / (d.h + o.t + o.b));
    this.zoom(Math.max(0.2, Math.min(2, Math.floor(z * 20) / 20)), true);
  },

  // ---- keyboard ----------------------------------------------------------
  onKey(e) {
    const inInput = /^(INPUT|TEXTAREA|SELECT)$/.test(e.target.tagName) || e.target.isContentEditable;
    const ctrl = e.ctrlKey || e.metaKey;
    // a clickable row / tile that has the focus (U.el gives it role="button"): Enter or Space presses it
    if ((e.key === 'Enter' || e.key === ' ') && !inInput && e.target && e.target.getAttribute && e.target.getAttribute('role') === 'button' && e.target.tagName !== 'BUTTON') {
      e.preventDefault(); e.target.click(); return;
    }
    // the browser's own keys do nothing here: F5 / Ctrl+R reloaded the page (the undo history gone), Ctrl+P printed it,
    // Alt+Left went back, Ctrl+F / Ctrl+G searched the page, Ctrl+U showed its source (Ctrl +/- zoom the canvas, below)
    const k = e.key.toLowerCase();
    if (e.key === 'F5' || e.key === 'BrowserRefresh' || e.key === 'BrowserBack' || e.key === 'BrowserForward' || e.key === 'F3' || e.key === 'F7'
        || (ctrl && ['r', 'p', 'f', 'g', 'u', 'j', 'h'].includes(k))
        || (e.altKey && (e.key === 'ArrowLeft' || e.key === 'ArrowRight'))) { e.preventDefault(); return; }
    if (ctrl && e.key.toLowerCase() === 's') { e.preventDefault(); this.save(e.shiftKey); return; }
    if (ctrl && e.key.toLowerCase() === 'o') { e.preventDefault(); this.openDialog(); return; }
    if (e.key === 'Escape' && document.getElementById('ctx-menu')) { this.closeMenu(); return; }
    if (ctrl && (e.key === 'Tab' || e.key === 'PageDown' || e.key === 'PageUp') && Panels.view === 'screen') {
      e.preventDefault(); this.nextTab(e.key === 'PageUp' || (e.key === 'Tab' && e.shiftKey) ? -1 : 1); return;
    }
    if (e.key === 'F1') { e.preventDefault(); this.shortcutsDialog(); return; }
    if (ctrl && e.key.toLowerCase() === 'n') { e.preventDefault(); this.newProjectDialog(); return; }
    if (ctrl && /^[12345678]$/.test(e.key)) { e.preventDefault(); Panels.showView(['screen', 'tags', 'drivers', 'scripts', 'logs', 'users', 'recipes', 'texts'][Number(e.key) - 1]); return; }
    if (ctrl && e.key.toLowerCase() === 'z' && !inInput) { e.preventDefault(); if (e.shiftKey) M.redo(); else M.undo(); return; }
    if (ctrl && e.key.toLowerCase() === 'y' && !inInput) { e.preventDefault(); M.redo(); return; }
    if (!document.getElementById('modal').hidden) {
      // (a box that is busy - a deploy, a check - says so with canClose: Esc would hide its result)
      if (e.key === 'Escape' && !(this.modalCanClose && !this.modalCanClose())) { document.getElementById('modal').hidden = true; const f = this.modalDismiss; this.modalDismiss = null; if (f) f(); }
      return;
    }
    if (inInput || Panels.view !== 'screen') return;   // widget shortcuts only act on the canvas
    // Ctrl + / Ctrl - / Ctrl 0: the canvas, not the whole window (as Ctrl + wheel over the canvas)
    if (ctrl && (e.key === '+' || e.key === '=' || e.key === ';')) { e.preventDefault(); this.zoom(M.st.zoom * 1.25); return; }
    if (ctrl && (e.key === '-' || e.key === '_')) { e.preventDefault(); this.zoom(M.st.zoom / 1.25); return; }
    if (ctrl && e.key === '0') { e.preventDefault(); this.zoomFit(); return; }
    const sel = M.st.sel, key = e.key.toLowerCase();
    if (ctrl && e.altKey && key === 'c') { e.preventDefault(); this.copyStyle(); return; }
    if (ctrl && e.altKey && key === 'v') { e.preventDefault(); if (this.styleClip) M.pasteStyle(this.styleClip); return; }
    if (ctrl && key === 'd') { e.preventDefault(); M.duplicateSelection(); return; }
    if (ctrl && key === 'a') { e.preventDefault(); M.selectSiblings(); this.selectionChanged(); return; }
    if (ctrl && (key === 'c' || key === 'x')) {
      if (String(window.getSelection() || '')) return;            // text is marked somewhere: the normal copy
      e.preventDefault(); if (key === 'c') this.copy(); else this.cut(); return;
    }
    if (ctrl && key === 'v') { e.preventDefault(); this.paste(); return; }
    if (e.key === 'Delete' || e.key === 'Backspace') { if (sel && sel.length) { e.preventDefault(); M.deleteSelection(); } return; }
    if (e.key === 'Escape') { this.select(null); return; }
    if (/^Arrow/.test(e.key) && sel && sel.length) {
      e.preventDefault();
      const step = e.shiftKey ? 10 : 1;
      M.nudgeSelection(e.key === 'ArrowLeft' ? -step : e.key === 'ArrowRight' ? step : 0, e.key === 'ArrowUp' ? -step : e.key === 'ArrowDown' ? step : 0);
    }
  },
};

window.addEventListener('DOMContentLoaded', () => App.init());
