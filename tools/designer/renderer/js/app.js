// Application wiring: the host bridge, start-up (toolbar, menus), refresh, the status line,
// the modal box, zoom and the keyboard. Global `App`, `host`.
// The rest of `App` is added (Object.assign) by the files loaded after this one:
//   app_screen.js  the screen being worked on: screen map, try values, clipboard, screen tabs, context menu
//   app_tables.js  texts / recipes / tags to and from a spreadsheet, tags from a PLC program's export
//   app_tools.js   tags (rename, where used), library of parts, find and replace, problems, the "AI" box
//   app_files.js   new / open / save, recent projects, recovery, changes from outside, what changed
//   app_run.js     Preview, Run and its log, this PC's own settings, Deploy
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
  projectLock: key => host.call('hml_projectLock', key || ''),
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

  // a text (no file) dragged into a field that takes text
  dropIsText(e) {
    const dt = e.dataTransfer, t = e.target;
    if (!dt || Array.from(dt.types || []).includes('Files')) return false;
    return !!(t && t.closest && t.closest('input, textarea, [contenteditable]'));
  },
  async init() {
    this.splitters();
    this.watchTyping();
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
    // Anything dropped where the designer takes no drop does nothing. (What a browser does by itself with a dropped
    // file or link is to show it in place of the page - a file from anywhere in place of the designer.) The places
    // that take a drop (the canvas, the rows of the tree) have answered before the event gets here; a text dragged
    // into an input goes in as always.
    document.addEventListener('dragover', e => { if (!e.defaultPrevented && !App.dropIsText(e)) { e.preventDefault(); if (e.dataTransfer) e.dataTransfer.dropEffect = 'none'; } });
    document.addEventListener('drop', e => { if (!App.dropIsText(e)) e.preventDefault(); });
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
    else { M.newProject('New HMI', 800, 480); M.st.dirty = false; this.base = ''; this.second = false; await this.offerRecovery(); }
    this.refresh();
    if (!this.info.runtime) this.toast('hml_runtime not found next to the designer: Preview / Run are unavailable');
  },

  // The texts that are part of the page itself (toolbar, tabs): shown in the chosen language.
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

  // ---- json --------------------------------------------------------------
  jsonDialog() {
    const scr = M.screen(); if (!scr) return;
    const ta = U.el('textarea', { class: 'json mono', dataset: { fk: 'screen.json' }, value: JSON.stringify(scr, null, 2) });
    this.modal({ title: 'Screen JSON: ' + M.st.screens[M.st.cur].file, body: ta, buttons: [{ label: 'Cancel' }, { label: 'Apply', primary: true, onclick: () => {
      try { const o = U.parseLooseJson(ta.value); if (!o.children) o.children = []; if (!o.name) o.name = scr.name; const deep = U.widgetDepthProblem(o); if (deep) throw new Error(deep); M.mutate(() => { M.st.screens[M.st.cur].data = o; M.st.sel = []; }); }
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
