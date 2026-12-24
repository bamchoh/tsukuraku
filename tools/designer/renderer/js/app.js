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
  // (the title of the system's dialog in the designer's language)
  openDialog: (kind, dir) => host.call('hml_openDialog', kind, dir || '', I18N.t({ runtime: 'Locate hml_runtime', key: 'Choose the SSH private key',
    targetRuntime: 'Choose the hml_runtime built for the target (Linux)' }[kind] || 'Open a project')),
  saveDialog: (name, dir) => host.call('hml_saveDialog', name, dir || '', I18N.t('Save the project')),
  pickImage: dir => host.call('hml_pickImage', dir || ''),
  preview: (p, s, sets) => host.call('hml_preview', p, s, sets || []),
  compare: o => host.call('hml_compare', o),
  saveRecord: (name, text) => host.call('hml_saveRecord', name, text),
  launch: p => host.call('hml_launch', p),
  runLog: from => host.call('hml_runLog', from || 0),
  runStop: () => host.call('hml_runStop'),
  deploy: o => host.call('hml_deploy', o),
  capabilities: p => host.call('hml_capabilities', p),
  usability: p => host.call('hml_usability', p),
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
    // the height of the widget tree (the properties get the rest)
    const tree = document.getElementById('tree'), st = document.getElementById('split-tree');
    const setTree = () => { tree.style.flexBasis = typeof saved.tree === 'number' ? saved.tree + 'px' : ''; };
    setTree();
    if (st) {
      st.addEventListener('mousedown', e => {
        if (e.button !== 0) return;
        e.preventDefault();
        const y0 = e.clientY, h0 = tree.getBoundingClientRect().height, side = tree.parentElement.getBoundingClientRect().height;
        st.classList.add('dragging');
        const move = ev => { saved.tree = Math.round(Math.max(60, Math.min(side - 120, h0 + ev.clientY - y0))); setTree(); };
        const up = () => {
          document.removeEventListener('mousemove', move); document.removeEventListener('mouseup', up);
          st.classList.remove('dragging');
          try { localStorage.setItem(KEY, JSON.stringify(saved)); } catch (_) {}
        };
        document.addEventListener('mousemove', move); document.addEventListener('mouseup', up);
      });
      st.addEventListener('dblclick', () => { delete saved.tree; setTree(); try { localStorage.setItem(KEY, JSON.stringify(saved)); } catch (_) {} });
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
    q('b-usability').onclick = () => this.usabilityToggle();
    q('b-zoom-in').onclick = () => this.zoomStep(1);
    q('b-zoom-out').onclick = () => this.zoomStep(-1);
    { const zl = q('zoom-label'); zl.title = I18N.t('Click: 100 %'); zl.style.cursor = 'pointer'; zl.onclick = () => this.zoomKeep(1); }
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
    q('t-dup').onclick = () => M.duplicateSelection(Canvas.grid);
    q('t-del').onclick = () => M.deleteSelection();
    q('status-prob').onclick = () => this.problemsDialog();
    q('b-replace').onclick = () => this.replaceDialog();
    q('t-up').onclick = () => M.moveWidget(M.st.sel, -1);
    q('t-down').onclick = () => M.moveWidget(M.st.sel, 1);
    // (in or out of a panel from the tree: the widget stays where it is drawn - it jumped by the panel's place)
    const drawnIn = (path, into) => this.drawnIn(path, into);
    q('t-in').onclick = () => { const p = M.st.sel; if (!p || !p.length) return; M.reparentWidget(p, 'in', drawnIn(p, p.slice(0, -1).concat(p[p.length - 1] - 1))); };
    q('t-out').onclick = () => { const p = M.st.sel; if (!p || p.length < 2) return; M.reparentWidget(p, 'out', drawnIn(p, p.slice(0, -2))); };
    document.addEventListener('keydown', e => this.onKey(e));
    // a field being typed in: since its focus, its last change taken, or an undo (for Ctrl+Z: see fieldAtRest)
    document.addEventListener('focusin', e => { if (e.target) e.target.hdTyped = false; }, true);
    document.addEventListener('change', e => { if (e.target) e.target.hdTyped = false; }, true);
    document.addEventListener('input', e => { if (e.target) e.target.hdTyped = true; }, true);
    // Text with letters typed, pasted or from an IME into a number field: the browser empties the field and says nothing,
    // and an empty field reads as "cleared" (a widget's x jumped to 0). Not let in, in every number field of the page.
    document.addEventListener('beforeinput', e => {
      const f = e.target;
      if (!f || f.tagName !== 'INPUT' || f.type !== 'number') return;
      const t = e.data != null ? e.data : e.dataTransfer ? e.dataTransfer.getData('text') : '';
      if (!t || !/[^0-9eE+\-.]/.test(t)) return;
      e.preventDefault();
      // (full-width digits of a Japanese IME: put in as the same number)
      const half = t.replace(/[０-９．－＋]/g, c => String.fromCharCode(c.charCodeAt(0) - 0xFEE0)).replace(/[ー−]/g, '-');
      if (!/[^0-9eE+\-.]/.test(half)) document.execCommand('insertText', false, half);
      else this.toast(I18N.t('Not a number: left as it was'), 2500);
    }, true);
    // every button of the toolbar is a command: what is being typed is taken before it runs (see takeTyped)
    document.addEventListener('click', e => { if (e.target && e.target.closest && e.target.closest('#toolbar button, #more-menu button, #center-tabs button, #left-tabs button, #status-prob')) this.takeTyped(); }, true);
    // while a box is open the focus stays in it
    document.addEventListener('focusin', e => {
      if (!this.boxOpen() || !this.boxes.length) return;
      const m = document.getElementById('modal-box');
      if (e.target && e.target.nodeType === 1 && !m.contains(e.target)) { const all = this.boxFocusable(); (all[0] || m).focus(); }
    });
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
    this.recentTitles = {};
    this.startFailed = typeof saved.startFailed === 'string' ? saved.startFailed : '';
    if (saved.recentTitles && typeof saved.recentTitles === 'object')
      for (const p of this.recent) if (typeof saved.recentTitles[p] === 'string') this.recentTitles[p] = saved.recentTitles[p].slice(0, 200);
    // (what the settings file holds is cleaned like a library from outside: somebody may have edited it)
    this.library = M.libraryImport(JSON.stringify(Array.isArray(saved.library) ? saved.library : []), []).parts;
    const langSel = q('sel-lang');
    for (const [code, name] of Object.entries(I18N.LANGS)) langSel.append(U.el('option', { value: code, selected: code === I18N.lang }, name));
    langSel.onchange = () => { I18N.set(langSel.value); host.settings({ lang: I18N.lang }); this.staticTexts(); this.doRefresh(); if (this.trialRefill && document.getElementById('trial')) this.trialRefill(); };   // (Try values too: it stayed in the old language)
    this.staticTexts();
    await this.startProject(this.info.argvProject);
    this.refresh();
    await this.offerOrphans();
    if (!this.info.runtime) this.toast('hml_runtime not found next to the designer: Preview / Run are unavailable');
  },

  // The project the designer starts with: the one it was started with, else the one used last (Recent projects), else
  // an empty one. (The last one that is gone or cannot be read: a short note - once - and the empty project - no box. The last
  // one open in another designer window: the empty project, as a second window is mostly for another project.) A project that cannot be
  // opened is said in a box that stays, with an empty project behind it (there was a toast of 3.5 s and a designer
  // without a project, where a click on the palette threw; review 5, D-U9).
  async startProject(path) {
    if (path && (await this.open(path))) return;
    let last = !path && this.recent[0];
    if (last) {                                  // (open in another designer window: not opened a second time, no note)
      const lock = await host.projectLock(this.recKey(last));
      if (lock && lock.ok && lock.other) { await host.projectLock(''); last = null; }
    }
    if (last && (await this.open(last))) { if (this.startFailed) this.startSettings({ startFailed: '' }); return; }
    if (last) await host.projectLock('');         // (not opened: its lock let go - another window said "open in another window")
    M.newProject('New HMI', 800, 480); M.markClean(); this.base = ''; this.second = false; this.stamp = null; this.declined = null; this.halfSaved = null;
    this.doRefresh();
    setTimeout(() => this.zoomFit(), 50);          // (the whole screen in view, as after New and Open: at 100 % its right side was cut)
    if (path) await this.notice('The project cannot be opened', path + '\n\n' + I18N.t(this.openError));
    else if (last && last !== this.startFailed) {  // (said once: it stays first in Recent and was said at every start)
      this.toast(I18N.f('The last project could not be opened: {0}', last), 5000);
      this.startSettings({ startFailed: last });
    }
    await this.offerRecovery();
  },

  startFailed: '',                               // the last project that could not be opened at a start (said once)
  startSettings(v) { this.startFailed = v.startFailed; host.settings(v); },

  // The texts that are part of the page itself (toolbar, tabs): shown in the chosen language.
  staticTexts() {
    if (this.gridOptions) this.gridOptions();                // (its words are made in the language shown)
    for (const b of document.querySelectorAll('#toolbar button, #left-tabs button, #center-tabs button, #runlog-head button, #runlog-head b')) {
      const t = b.querySelector(':scope > span') || b;                                    // (a page's button: an icon and its name)
      if (b.dataset.i18n === undefined) b.dataset.i18n = t.textContent;
      if (/[A-Za-z]/.test(b.dataset.i18n)) t.textContent = I18N.t(b.dataset.i18n);       // (not the arrow / symbol buttons)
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
    this.refreshTimer = setTimeout(() => { this.refreshTimer = 0; this.doRefresh(true); }, 0);
  },
  // The problems of the project: worked out when they are asked for, once for what the project is now - not at every
  // refresh (a look at every widget, tag and row of the project: at every key in a field that shows its value at
  // once). After a change the status bar shows the new count a moment later (problemsSoon); whoever reads
  // `App.problems`, and a refresh that is called for by name, has them at once.
  get problems() {
    if (this.probStale || !this.probList) {
      const all = M.findings();
      this.probList = all.filter(x => !x.advice);
      this.advList = all.filter(x => x.advice);             // (advice: it works - said, not counted as a problem)
      this.probStale = false;
    }
    return this.probList;
  },
  get advice() { return this.problems && this.advList || []; },
  set problems(list) { this.probList = list; this.advList = []; this.probStale = false; },
  problemsSoon() {
    clearTimeout(this.probTimer);
    this.probTimer = setTimeout(() => { this.probTimer = 0; if (this.probStale) this.status(); }, 200);
  },
  // later: called by refresh() - after a change, a key in a field. The problems are counted a moment later then.
  doRefresh(later) {
    const ae = document.activeElement, fk = ae && ae.dataset ? ae.dataset.fk : null;
    let caret = null;                                        // (the cursor in a text field stays where it was)
    try { if (fk && typeof ae.selectionStart === 'number') caret = [ae.selectionStart, ae.selectionEnd, ae.value]; } catch (_) { caret = null; }
    this.probStale = true;
    this.probLater = later === true && !!this.probList;
    if (!this.probLater) { clearTimeout(this.probTimer); this.probTimer = 0; }
    this.autosave();
    // (another screen, or a tag bound or unbound on this one: the rows again - a tag bound while it was open never came,
    // and to get it the panel was closed and opened, which dropped every value tried)
    { const tb = document.getElementById('trial'); if (tb && this.trialRefill && (tb.dataset.scr !== String(M.st.cur) || tb.dataset.names !== this.screenTags().join('\n'))) this.trialRefill(); }
    this.renderTabs();
    Canvas.render(); Tree.render(); Props.render(); Panels.render(); this.toolbar(); this.status();
    this.emptyHint();
    if (fk) {
      const e = document.querySelector('[data-fk="' + CSS.escape(fk) + '"]');
      if (e && e !== ae) { e.focus(); if (caret && e.value === caret[2]) { try { e.setSelectionRange(caret[0], caret[1]); } catch (_) { /* (a field without a cursor) */ } } }
    }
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
    if (!scr) { M.addWidget(type, M.st.sel); return; }
    const z = M.st.zoom;
    // (its size: what it says; a label is as big as its text - 120 x 40 for one found no room in a card)
    const w0 = M.newWidget(type), txt = type === 'label' ? String(w0.text || 'Label') : '';
    // ("100%": of the container it goes into - a trend, 800 wide, was looked for room as if 120 wide, and covered all)
    const dim = (v, total, dflt) => typeof v === 'number' ? v : /^\d+(\.\d+)?%$/.test(String(v || '')) && total > 0 ? Math.round(total * parseFloat(v) / 100) : dflt;
    const ww0 = txt ? Math.max(24, txt.length * 8) : 120, hh0 = txt ? 20 : 40;
    let ww = dim(w0.w, 0, ww0), hh = dim(w0.h, 0, hh0);
    // where the widgets of a container are placed: its content box (a popup: its own box - the middle of the screen put
    // them outside it)
    const contentOf = p => {
      const e = p.length ? document.querySelector('#canvas [data-path="' + U.pathStr(p) + '"]') : scr.popup ? document.querySelector('#canvas .lv-popup-box') : null;
      return e ? e.querySelector(':scope > .lv-content') || e : null;
    };
    // what is drawn in a container's content box c (scope: its element), in its px: a panel with widgets in it is ground,
    // the widgets in it are not; what the device does not show now is not drawn either
    // (tmpl: the widgets of the screen's templates too - drawn without a path - the badge went over the frame's clock)
    const drawn = (scope, c, tmpl) => [...scope.querySelectorAll(tmpl ? '[data-path], .lv-template, .lv-template .lv' : '[data-path]')].filter(e => e.dataset.path !== '' &&
      !e.querySelector(e.closest('.lv-template') ? '.lv' : '[data-path]') && !e.matches('.lv-hidden, .lv-cond-hidden, .lv-keyboard, .hd-ghost')).map(e => {
      const q = e.getBoundingClientRect();
      return { l: (q.left - c.left) / z, t: (q.top - c.top) / z, r: (q.right - c.left) / z, b: (q.bottom - c.top) / z };
    });
    // (the place of the connection sign: the top right - in the header row, if there is one - beside what is there; it was
    // put where the least was covered, mid-screen over a text display)
    if (type === 'comm_badge' && !scr.popup) {
      const home = z > 0 ? M.commBadgeHome(p => { const e = contentOf(p); return e ? e.getBoundingClientRect().height / z : 0; }) : M.commBadgeHome();
      const he = contentOf(home), d = M.display(), cv = document.getElementById('canvas');
      const c = he ? he.getBoundingClientRect() : cv.getBoundingClientRect();
      M.addCommBadge(home, he ? c.width / z : d.w, he ? c.height / z : d.h, z > 0 ? drawn(he || cv, c, !he) : []);
      return;
    }
    // The container: the selected panel (or the one the selected widget is in) - when the new widget fits in it; else
    // the one around it. (Panel clicked three times: each went into the one before, as big as it, and was cut.)
    let cp = M.containerPathFor(M.st.sel);
    // (a group is no panel to put things in: beside it - a widget went into the group selected, and moved with it)
    while (cp.length && M.flag(M.get(cp), 'group')) cp = M.containerPathFor(cp.slice(0, -1));
    while (cp.length) {
      const e = contentOf(cp), q = e && e.getBoundingClientRect();
      if (q && dim(w0.w, q.width / z, ww0) <= q.width / z + 0.5 && dim(w0.h, q.height / z, hh0) <= q.height / z + 0.5) break;
      cp = M.containerPathFor(cp.slice(0, -1));
    }
    const box = cp.length ? M.get(cp) : scr;
    if (box.flex) { M.addWidget(type, cp); return; }
    const ce = contentOf(cp);
    let c = document.getElementById('canvas').getBoundingClientRect(), { w: W, h: H } = M.display();
    if (ce) { c = ce.getBoundingClientRect(); W = c.width / z; H = c.height / z; }
    ww = dim(w0.w, W, ww0); hh = dim(w0.h, H, hh0);
    const v = document.getElementById('canvas-wrap').getBoundingClientRect();
    const l = Math.max(c.left, v.left), r = Math.min(c.right, v.right), t = Math.max(c.top, v.top), b = Math.min(c.bottom, v.bottom);
    let cx = W / 2, cy = H / 2;
    if (r > l && b > t && z > 0) { cx = ((l + r) / 2 - c.left) / z; cy = ((t + b) / 2 - c.top) / z; }
    const fit = (px, py) => [Math.max(0, Math.min(px, Math.max(0, W - ww))), Math.max(0, Math.min(py, Math.max(0, H - hh)))];
    let [x, y] = fit(Math.round(cx - ww / 2), Math.round(cy - hh / 2));
    // A spot where it covers nothing that is drawn, the nearest to the middle of what is seen of the container: it was put
    // in the middle, over what was there (in a panel: 10,10 / 22,22 / 34,34). A panel with widgets in it is ground, the
    // widgets in it are not; what the device does not show now is not drawn either. None: the middle, as before.
    const obstacles = drawn(ce || document.getElementById('canvas'), c);
    const free = (px, py) => !obstacles.some(o => px < o.r + 4 && px + ww > o.l - 4 && py < o.b + 4 && py + hh > o.t - 4);
    if (!free(x, y)) {
      const vl = Math.max(0, (l - c.left) / z), vt = Math.max(0, (t - c.top) / z), vr = Math.min(W, (r - c.left) / z), vb = Math.min(H, (b - c.top) / z);
      let best = null;
      for (let py = Math.ceil(vt / 8) * 8; py + hh <= vb; py += 8)
        for (let px = Math.ceil(vl / 8) * 8; px + ww <= vr; px += 8) {
          // (no spot free: the one that covers the least - a wide trend went over the middle, where the readouts were)
          const cover = obstacles.reduce((a, o) => a + Math.max(0, Math.min(px + ww, o.r) - Math.max(px, o.l)) * Math.max(0, Math.min(py + hh, o.b) - Math.max(py, o.t)), 0);
          const d = (px + ww / 2 - cx) ** 2 + (py + hh / 2 - cy) ** 2;
          if (!best || (free(px, py) ? 0 : 1) < best.f || ((free(px, py) ? 0 : 1) === best.f && (cover < best.cover || (cover === best.cover && d < best.d))))
            best = { x: px, y: py, d, cover, f: free(px, py) ? 0 : 1 };
        }
      if (best && (best.f === 0 || best.cover > 0)) { x = best.x; y = best.y; }
      else { const taken = (px, py) => (box.children || []).some(o => o && o.x === px && o.y === py); for (let i = 0; i < 12 && taken(x, y); i++) { x += 16; y += 16; } [x, y] = fit(x, y); }
    }
    M.addWidget(type, cp, { x: Canvas.snapGrid(x), y: Canvas.snapGrid(y) });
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
    document.getElementById('b-save').classList.toggle('unsaved', !!st.dirty);     // (the mark is seen in a narrow window too, where the title is not shown)
    host.setTitle('Tsukuraku Designer — ' + title);
    const noRt = !this.info.runtime;
    document.getElementById('b-preview').disabled = noRt; document.getElementById('b-run').disabled = noRt;
    // (greyed with only a toast at the start: the reason, and what to do, stay on the buttons)
    document.getElementById('b-usability').disabled = noRt;
    if (noRt) for (const id of ['b-preview', 'b-run', 'b-usability']) document.getElementById(id).title = I18N.t('Not available: hml_runtime is not next to hml_designer. Keep the designer and the runtime together, as in the release package.');
  },
  status(msg) {
    const el = document.getElementById('status-text');
    if (msg) { el.textContent = msg; return; }
    // (after a change that came from a field: the count of before stays for a moment - problemsSoon)
    if (this.probLater && this.probStale) { this.probLater = false; this.problemsSoon(); }
    const prob = document.getElementById('status-prob'), n = (this.probStale && this.probTimer ? this.probList : this.problems).length, adv = (this.advList || []).length;
    prob.textContent = n ? '⚠ ' + I18N.f('{0} problem(s)', n) : adv ? I18N.f('no problems, {0} advice', adv) : I18N.t('no problems');
    prob.className = n ? '' : adv ? 'none advice' : 'none';
    prob.title = n ? I18N.t('Show what will not work on the device') : adv ? I18N.t('Show the advice') : '';
    if (this.usabilityShow) this.usabilityShow();
    const w = M.selected(), d = M.display(), many = M.selection().length;
    let s = d.w + '×' + d.h;
    if (many > 1) s += '  |  ' + I18N.f('{0} widgets selected', many);
    else if (w) {
      const fp = M.st.sel.length ? M.flexPlace(M.st.sel) : null;
      if (M.st.sel.length) s += '  |  ' + Tree.typeName(w.type || 'panel') + ' #' + U.pathStr(M.st.sel) + '  ' + (fp ? I18N.f('placed by flex ({0} of {1})', fp.n, fp.of) : 'x=' + U.num(w.x, 0) + ' y=' + U.num(w.y, 0)) + (w.w !== undefined ? ' w=' + w.w : '') + (w.h !== undefined ? ' h=' + w.h : '') + (w.align ? ' align=' + w.align : '');
      else s += '  |  ' + I18N.t('Screen') + ' "' + (w.name || '') + '"';
    }
    // (while a drag snaps: how not to - App.status may be run again during the drag, by the problems' timer)
    const dg = Canvas.drag && Canvas.drag.mode === 'move' && Canvas.drag.guide;
    if (dg && (dg.gx !== null || dg.gy !== null)) s += '  |  ' + I18N.t('Alt + drag: no snapping');
    if (M.st.path) s += '  |  ' + M.st.path;
    el.textContent = s;
  },
  // avoid: a rect (getBoundingClientRect) the toast must not cover - the row just edited: then it is shown at the top
  toast(msg, ms, avoid) {
    const t = document.getElementById('toast');
    t.textContent = I18N.t(msg); t.hidden = false;
    t.classList.remove('top');
    if (avoid) { const r = t.getBoundingClientRect(); if (r.top < avoid.bottom + 8 && r.bottom > avoid.top - 8) t.classList.add('top'); }
    clearTimeout(this._toast); this._toast = setTimeout(() => { t.hidden = true; }, ms || 3500);
  },

  // ---- modal -------------------------------------------------------------
  // Every box of the designer (a dialog, a question, a notice) is shown by this one function, and they all behave
  // the same way (review 5, D-U3 / D-U7: a box was one <div> that the next box wrote over - whoever had asked was
  // never answered -, and the keyboard went on working behind it):
  //   - one box is shown at a time, the newest. A box that comes while another is open goes on top of it; the one
  //     below - with everything typed into it - is shown again when the top one is closed. Nothing is replaced.
  //   - the keyboard stays in the box: Tab goes round its fields and buttons; no shortcut of the designer acts behind it.
  //   - Esc is the box's own "no": onDismiss when the box has one, else its Cancel / Close button (cancel: true marks
  //     another one). A box that is busy (canClose says no, or one of its buttons is still at work) stays.
  //   - Enter presses the highlighted button - never a red one, and not one marked noEnter (Deploy, Replace, Convert:
  //     they change a machine or the whole project) - from a field of
  //     one line or when nothing in the box has the focus. On a button, Enter presses that button, as everywhere.
  //   - a button that throws work away is red (danger) and is never the highlighted one: danger wins over primary.
  // opt: { title, body, buttons: [{ label, primary, danger, cancel, noEnter, onclick }], onDismiss, canClose }.
  // onclick may return false (or a Promise of it) to keep the box open. Returns the function that closes this box.
  boxes: [],
  boxOpen() { return !document.getElementById('modal').hidden; },
  modal(opt) {
    const m = document.getElementById('modal');
    if (m.hidden && this.boxes.length) this.closeBoxes();      // (hidden from outside: nobody is left without an answer)
    const top = this.boxes[this.boxes.length - 1];
    const box = { opt, buttons: opt.buttons || [{ label: 'Close' }], pressing: 0, closed: false, focus: null, back: top ? null : document.activeElement };
    if (top) top.focus = document.activeElement;
    this.boxes.push(box);
    this.showBox(box, true);
    return () => this.closeBox(box);
  },
  showBox(box, first) {
    const m = document.getElementById('modal'), opt = box.opt;
    document.getElementById('modal-title').textContent = I18N.t(opt.title || '');
    const body = document.getElementById('modal-body'); body.replaceChildren();
    if (opt.body) body.append(opt.body);
    const btns = document.getElementById('modal-buttons'); btns.replaceChildren();
    for (const b of box.buttons) {
      const el = U.el('button', { class: b.danger ? 'danger' : b.primary ? 'primary' : '', dataset: { label: b.label }, onclick: () => this.pressBox(box, b) }, I18N.t(b.label));
      b.el = el;
      btns.append(el);
    }
    m.hidden = false;
    // the focus: where it was in this box; else its first field; else the button Enter may press; else its "no"
    if (!first && box.focus && box.focus.isConnected && m.contains(box.focus)) { box.focus.focus(); return; }
    const field = [...body.querySelectorAll('input,textarea,select')].find(f => !f.disabled && f.type !== 'hidden' && f.offsetParent !== null);
    if (field) { field.focus(); if (first && field.select && !field.readOnly) field.select(); return; }
    const b = this.enterButton(box) || this.cancelButton(box) || box.buttons.find(x => !x.danger && !x.noEnter);
    if (b && b.el) b.el.focus(); else document.getElementById('modal-box').focus();
  },
  enterButton(box) { return box.buttons.find(b => b.primary && !b.danger && !b.noEnter) || null; },
  cancelButton(box) { return box.buttons.find(b => b.cancel) || box.buttons.find(b => !b.primary && !b.danger && /^(Cancel|Close)$/.test(b.label)) || null; },
  async pressBox(box, b) {
    if (box.closed) return;
    box.pressing++;
    let keep = false;
    try { keep = !!b.onclick && (await b.onclick()) === false; } finally { box.pressing--; }
    if (!keep) this.closeBox(box);
  },
  closeBox(box) {
    if (box.closed) return;
    box.closed = true;
    const i = this.boxes.indexOf(box), wasTop = i === this.boxes.length - 1;
    if (i >= 0) this.boxes.splice(i, 1);
    if (!wasTop) return;
    const next = this.boxes[this.boxes.length - 1];
    if (next) { this.showBox(next, false); return; }
    document.getElementById('modal').hidden = true;
    document.getElementById('modal-body').replaceChildren();    // (what was typed into it is no field of the page any more)
    document.getElementById('modal-buttons').replaceChildren();
    if (box.back && box.back.isConnected && box.back !== document.body && box.back.focus) box.back.focus();
  },
  // Esc, or a box that has to go: the one who asked is told
  dismissBox(box) {
    const opt = box.opt;
    if (box.closed || box.pressing || (opt.canClose && !opt.canClose())) return;
    if (opt.onDismiss) { this.closeBox(box); opt.onDismiss(); return; }
    const b = this.cancelButton(box);
    if (b) this.pressBox(box, b); else this.closeBox(box);
  },
  // every box away, the newest first, each one answered as by Esc (the tests; a box hidden from outside)
  closeBoxes() {
    for (const box of this.boxes.slice().reverse()) {
      if (box.closed) continue;
      box.closed = true;
      try { if (box.opt.onDismiss) box.opt.onDismiss(); else { const b = this.cancelButton(box); if (b && b.onclick) b.onclick(); } } catch (_) { /* (the box is gone all the same) */ }
    }
    this.boxes.length = 0;
    document.getElementById('modal').hidden = true;
    document.getElementById('modal-body').replaceChildren();
    document.getElementById('modal-buttons').replaceChildren();
  },
  // what can take the focus in the box, in the order of Tab
  boxFocusable() {
    return [...document.getElementById('modal-box').querySelectorAll('button, input, select, textarea, summary, a[href], [tabindex], [role="button"]')]
      .filter(f => !f.disabled && f.type !== 'hidden' && f.tabIndex >= 0 && f.offsetParent !== null);
  },
  // a key while a box is open: the box's own keys, and nothing of the designer behind it
  boxKey(e, ctrl) {
    const box = this.boxes[this.boxes.length - 1], m = document.getElementById('modal-box');
    if (!box) { if (e.key === 'Escape') document.getElementById('modal').hidden = true; return; }
    if (e.isComposing || e.keyCode === 229) return;              // (a key of the input method: Enter takes the word, Esc drops it)
    if (e.key === 'Escape') { e.preventDefault(); this.dismissBox(box); return; }
    if (e.key === 'Tab' && !ctrl && !e.altKey) {
      if (e.defaultPrevented) return;                            // (a code field: Tab is two spaces)
      const all = this.boxFocusable(), at = all.indexOf(document.activeElement);
      if (!all.length) { e.preventDefault(); m.focus(); return; }
      if (at < 0 || (e.shiftKey && at === 0) || (!e.shiftKey && at === all.length - 1)) { e.preventDefault(); all[e.shiftKey ? all.length - 1 : 0].focus(); }
      return;
    }
    if (e.key === 'Enter' && !ctrl && !e.altKey && !e.shiftKey) {
      const t = e.target, tag = t && t.tagName;
      const line = tag === 'INPUT' && !/^(checkbox|radio|button|submit|file|color|range)$/.test(t.type);
      if (!(line || !m.contains(t) || t === m) || e.defaultPrevented) return;      // (a button, a list, a text of several lines: their own Enter)
      const b = this.enterButton(box);
      if (!b || box.pressing || (b.el && b.el.disabled)) return;
      e.preventDefault();
      if (line) { t.blur(); if (t.isConnected) t.focus(); }                        // (what was typed is taken first, as when the field is left)
      this.pressBox(box, b);
      return;
    }
    // the designer's own shortcuts, and what the browser would do with them, are off (typing and its keys - Ctrl+C / V
    // / Z in a field - are not the designer's and go on)
    const k = e.key.toLowerCase();
    if (e.key === 'F1' || (ctrl && (['s', 'o', 'n'].includes(k) || /^[0-9]$/.test(e.key) || e.key === 'Tab' || e.key === 'PageDown' || e.key === 'PageUp'))) e.preventDefault();
  },
  // `check(text)`: null when the text can be taken, else { error, suggest }: the box stays open with the error under the
  // field (and a button that puts `suggest` in), and OK does nothing until the text can be taken
  prompt(title, def, check) {
    return new Promise(resolve => {
      const err = U.el('div', { class: 'warn', hidden: true });
      const show = r => {
        err.replaceChildren(); err.hidden = !r;
        if (!r) return;
        err.append(I18N.t(r.error));
        if (r.suggest) err.append(' ', U.el('button', { class: 'mini', onclick: () => { inp.value = r.suggest; show(null); inp.focus(); } }, I18N.f('Name it "{0}"', r.suggest)));
      };
      const inp = U.el('input', { type: 'text', value: def || '', style: { width: '100%' }, oninput: () => show(null) });
      let done = false;
      const answer = v => { if (!done) { done = true; resolve(v); } };
      const ok = () => {
        const v = inp.value.trim(), r = check ? check(v) : null;
        if (r) { show(r); inp.focus(); return false; }
        answer(v || null);
      };
      this.modal({ title, body: check ? U.el('div', null, inp, err) : inp, buttons: [{ label: 'Cancel', onclick: () => answer(null) }, { label: 'OK', primary: true, onclick: ok }] });
    });
  },

  SHORTCUTS: [
    ['Ctrl+N / Ctrl+O / Ctrl+S', 'New / open / save (Ctrl+Shift+S: save as)'], ['Ctrl+Z / Ctrl+Y', 'Undo / redo (in a field too, once what is typed is taken)'],
    ['Ctrl+1 … Ctrl+9', 'Screen editor, tags, drivers, scripts, logs, users, recipes, texts, project settings'], ['Ctrl+Tab / Ctrl+Shift+Tab', 'Next / previous screen tab'],
    ['Drag on the background', 'Select the widgets inside the rectangle'], ['Shift + drag on a panel', 'Select the widgets of the panel inside the rectangle'], ['Right click', 'Menu: copy, paste, order …'],
    ['Ctrl+click, Shift+click', 'Add a widget to the selection, or take it out'], ['Ctrl+A', 'Select everything in the same panel'],
    ['Ctrl+C / Ctrl+X / Ctrl+V', 'Copy / cut / paste widgets (also onto another screen)'], ['Ctrl+Alt+C / Ctrl+Alt+V', 'Copy / paste the style (look) of a widget'], ['Ctrl+D', 'Duplicate'], ['Ctrl+Shift+D', 'Duplicate with tag numbers + 1'], ['Del', 'Delete'],
    ['← ↑ → ↓', 'Move by 1 px (with Shift: 10 px); with a grid: to its next line (with Shift: 1 px)'], ['Drag onto a panel / out of it', 'Put the widget into the panel / take it out (it stays where it is seen)'], ['Alt + drag', 'Move without snapping to other widgets, nor into a panel'], ['Alt + click', 'Select the widget under the selected one there (again: the next one below)'], ['Esc', 'Select the panel the widget is in (on the screen: none) / close a dialog'],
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
  // + / -: the next of the usual steps (x 1.25 from the fitted zoom went 45, 56, 70, 88, 110 %: 100 % could not be had),
  // around the selected widget (it went out of view) or the middle of the view
  ZOOMS: [0.2, 0.25, 0.33, 0.5, 0.67, 0.75, 1, 1.25, 1.5, 2, 3, 4],
  // where the widget at `path` is drawn in the content of the container `into` (screen px): for a move from one
  // container to another that keeps it where it is seen
  drawnIn(path, into) {
    const el = document.querySelector('#canvas [data-path="' + U.pathStr(path) + '"]');
    const box = into.length ? document.querySelector('#canvas [data-path="' + U.pathStr(into) + '"] > .lv-content') : document.querySelector('#canvas > .lv-content');
    // (not drawn - hidden in the designer, or in a panel that is - or moved by a value tried: no place to keep, x / y
    // are left as they are; a box of zeros wrote -300)
    if (!el || !box || !el.getClientRects().length || !box.getClientRects().length || Canvas.trial) return undefined;
    const a = el.getBoundingClientRect(), b = box.getBoundingClientRect(), z = M.st.zoom || 1;
    return { x: (a.left - b.left) / z, y: (a.top - b.top) / z };
  },
  zoomNext(z, dir) { const zs = this.ZOOMS; return dir > 0 ? zs.find(s => s > z + 0.005) : zs.slice().reverse().find(s => s < z - 0.005); },
  zoomStep(dir) {
    const next = this.zoomNext(M.st.zoom, dir);
    if (next) this.zoomKeep(next);
  },
  zoomKeep(z1) {
    const wrap = Canvas.wrap, root = Canvas.root;
    if (!wrap || wrap.hidden || !root) { this.zoom(z1); return; }
    const sel = M.st.sel && M.st.sel.length ? root.querySelector('[data-path="' + U.pathStr(M.st.sel) + '"]') : null;
    const w = wrap.getBoundingClientRect(), s = sel ? sel.getBoundingClientRect() : null;
    const seen = s && s.right > w.left && s.left < w.right && s.bottom > w.top && s.top < w.bottom;
    const px = seen ? s.left + s.width / 2 : w.left + w.width / 2, py = seen ? s.top + s.height / 2 : w.top + w.height / 2;
    const z0 = M.st.zoom, r0 = root.getBoundingClientRect(), cx = (px - r0.left) / z0, cy = (py - r0.top) / z0;
    this.zoom(z1);
    const r1 = root.getBoundingClientRect();
    wrap.scrollLeft += r1.left + cx * M.st.zoom - px;
    wrap.scrollTop += r1.top + cy * M.st.zoom - py;
  },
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

  // ---- what is being typed ------------------------------------------------
  // Most fields take their text when they are left (the Lua of an event, a tag's initial value, tag / list / long
  // text fields). A command that reads the project while such a field still has the cursor - Save, Deploy, Run,
  // Preview, New, Open, the close button of the window, a look at the files - read it without that text: Ctrl+S said
  // "saved" and wrote the old value, the close button closed without asking (review 5, D-U1). So ONE function takes
  // the field first, as if it had been left, and everything that reads the project calls it: App.command (every
  // shortcut and every button of the toolbar), save, confirmDiscard, closeRequested, checkOutside.
  // The cursor stays in the field. A field of a box is not taken (its box has its own "Apply"): what is being typed
  // there is returned ([{ where, text }]) - for the close button it counts as not saved.
  takeTyped() {
    const f = document.activeElement;
    if (f && f !== document.body && !f.closest('#modal') && (/^(INPUT|TEXTAREA|SELECT)$/.test(f.tagName) || f.isContentEditable)) {
      f.blur();
      if (f.isConnected && !f.isContentEditable) f.focus();
    }
    return this.typing().filter(t => t.inBox);
  },
  command(fn) { this.takeTyped(); return fn(); },

  // ---- keyboard ----------------------------------------------------------
  fieldAtRest(t) {
    if (!t || t.isContentEditable) return false;
    if (t.tagName === 'SELECT') return true;
    if (t.tagName === 'INPUT' && ['checkbox', 'radio', 'color', 'range', 'button'].includes(t.type)) return true;
    return (t.tagName === 'INPUT' || t.tagName === 'TEXTAREA') && !t.hdTyped;
  },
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
    // a box is open: its own keys, and no shortcut acts behind it (they did: Ctrl+S saved behind a question, F1 took the
    // place of a box that somebody waited on - review 5, D-U3)
    if (this.boxOpen()) { this.boxKey(e, ctrl); return; }
    // (the commands of the keyboard go through App.command: what is being typed into a field is taken first)
    if (ctrl && e.key.toLowerCase() === 's') { e.preventDefault(); this.command(() => this.save(e.shiftKey)); return; }
    if (ctrl && e.key.toLowerCase() === 'o') { e.preventDefault(); this.command(() => this.openDialog()); return; }
    if (e.key === 'Escape' && document.getElementById('ctx-menu')) { this.closeMenu(); return; }
    // drawing a line / polygon by clicks: Enter ends it, Esc drops it, nothing else acts meanwhile (#694)
    if (Canvas.drawing && !inInput) {
      if (e.key === 'Enter' || e.key === 'Escape') { e.preventDefault(); Canvas.endDraw(e.key === 'Enter'); }
      else if (e.key === 'Backspace' || e.key === 'Delete') { e.preventDefault(); Canvas.drawing.pts.pop(); Canvas.drawPreview(); }
      return;
    }
    if (ctrl && (e.key === 'Tab' || e.key === 'PageDown' || e.key === 'PageUp') && Panels.view === 'screen') {
      e.preventDefault(); this.command(() => this.nextTab(e.key === 'PageUp' || (e.key === 'Tab' && e.shiftKey) ? -1 : 1)); return;
    }
    if (e.key === 'F1') { e.preventDefault(); this.command(() => this.shortcutsDialog()); return; }
    if (ctrl && e.key.toLowerCase() === 'n') { e.preventDefault(); this.command(() => this.newProjectDialog()); return; }
    if (ctrl && /^[123456789]$/.test(e.key)) { e.preventDefault(); this.command(() => Panels.showView(['screen', 'tags', 'drivers', 'scripts', 'logs', 'users', 'recipes', 'texts', 'project'][Number(e.key) - 1])); return; }
    // Ctrl+Z / Ctrl+Y in a field: what is being typed there is undone by the field itself; when nothing is (a select, a
    // check box, a text as it was taken - after Enter) the edit is undone, as on the canvas (it did nothing there)
    const editKeys = !inInput || this.fieldAtRest(e.target);
    if (ctrl && e.key.toLowerCase() === 'z' && editKeys) { e.preventDefault(); if (e.shiftKey) M.redo(); else M.undo(); return; }
    if (ctrl && e.key.toLowerCase() === 'y' && editKeys) { e.preventDefault(); M.redo(); return; }
    if (inInput || Panels.view !== 'screen') return;   // widget shortcuts only act on the canvas
    // Ctrl + / Ctrl - / Ctrl 0: the canvas, not the whole window (as Ctrl + wheel over the canvas)
    if (ctrl && (e.key === '+' || e.key === '=' || e.key === ';')) { e.preventDefault(); this.zoomStep(1); return; }
    if (ctrl && (e.key === '-' || e.key === '_')) { e.preventDefault(); this.zoomStep(-1); return; }
    if (ctrl && e.key === '0') { e.preventDefault(); this.zoomFit(); return; }
    const sel = M.st.sel, key = e.key.toLowerCase();
    if (ctrl && e.altKey && key === 'c') { e.preventDefault(); this.copyStyle(); return; }
    if (ctrl && e.altKey && key === 'v') { e.preventDefault(); if (this.styleClip) M.pasteStyle(this.styleClip); return; }
    if (ctrl && key === 'd') { e.preventDefault(); if (e.shiftKey) this.duplicateNext(); else M.duplicateSelection(Canvas.grid); return; }
    if (ctrl && key === 'a') { e.preventDefault(); M.selectSiblings(); this.selectionChanged(); return; }
    if (ctrl && (key === 'c' || key === 'x')) {
      if (String(window.getSelection() || '')) return;            // text is marked somewhere: the normal copy
      e.preventDefault(); if (key === 'c') this.copy(); else this.cut(); return;
    }
    if (ctrl && key === 'v') { e.preventDefault(); this.paste(); return; }
    if (e.key === 'Delete' || e.key === 'Backspace') { if (sel && sel.length) { e.preventDefault(); M.deleteSelection(); } return; }
    // Esc: the panel the selected widget is in (a panel filled with its widgets could hardly be clicked); on the screen
    // itself: nothing selected
    if (e.key === 'Escape') { this.select(sel && sel.length > 1 && !(M.st.more || []).length ? sel.slice(0, -1) : null); return; }
    if (/^Arrow/.test(e.key) && sel && sel.length) {
      e.preventDefault();
      const sx = e.key === 'ArrowLeft' ? -1 : e.key === 'ArrowRight' ? 1 : 0, sy = e.key === 'ArrowUp' ? -1 : e.key === 'ArrowDown' ? 1 : 0;
      const g = Canvas.grid;
      if (g > 0 && !e.shiftKey) {
        // a grid on: to its next line (the first one selected; the others keep their places to it) - two presses took
        // x 296 to 298, off the grid. Shift: 1 px, off it on purpose.
        const w = M.get(sel) || {}, x = U.num(w.x, 0), y = U.num(w.y, 0);
        const next = (v, s) => (s > 0 ? Math.floor(v / g) * g + g : s < 0 ? Math.ceil(v / g) * g - g : v);
        M.nudgeSelection(next(x, sx) - x, next(y, sy) - y);
      } else {
        const step = g > 0 ? 1 : e.shiftKey ? 10 : 1;
        M.nudgeSelection(sx * step, sy * step);
      }
    }
  },
};

window.addEventListener('DOMContentLoaded', () => App.init());
