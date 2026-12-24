// Approximate rendering of a screen with HTML/CSS/SVG, selection, drag to move, drag to resize.
// The real look comes from the Preview button (hml_runtime renders the screen headless).
// This file: the canvas itself (init, theme, render, thumbnails, text editing in place). The rest of
// Canvas is in canvas_style.js (look and placement), canvas_widgets.js (each widget type) and
// canvas_mouse.js (mouse), which add their members with Object.assign.
'use strict';

const Canvas = {
  root: null, wrap: null, drag: null,
  grid: 0,                                          // the grid in screen pixels (0: none); App keeps it per PC
  snapGrid(v) { return this.grid > 0 ? Math.round(v / this.grid) * this.grid : v; },

  init() {
    this.root = document.getElementById('canvas');
    this.wrap = document.getElementById('canvas-wrap');
    this.root.addEventListener('mousedown', e => this.onDown(e));
    this.wrap.addEventListener('mousedown', e => {
      if (e.target !== this.wrap && e.target !== this.wrap.firstElementChild) return;
      if (this.drawing) { this.endDraw(true); return; }       // (a click beside the screen ends the drawing)
      App.select(null);
      if (e.button === 0) { this.drag = { mode: 'band', sx: e.clientX, sy: e.clientY }; e.preventDefault(); }
    });
    this.root.addEventListener('contextmenu', e => {
      if (e.target.classList.contains('hd-vx')) { e.preventDefault(); this.vertexMenu(e); return; }
      const path = this.widgetAt(e.target); if (path) { e.preventDefault(); App.widgetMenu(e, path, this.templateMenuItems(e).concat(this.pointItems(e, path)), { x: e.clientX, y: e.clientY }); }
    });
    // Ctrl + wheel over the canvas: the canvas zooms, around the point under the pointer (elsewhere
    // the designer keeps the zoom of the whole window). Not passive: the window must not zoom too.
    this.wrap.addEventListener('wheel', e => {
      if (!e.ctrlKey || this.wrap.hidden) return;
      e.preventDefault();
      const z0 = M.st.zoom, r0 = this.root.getBoundingClientRect();
      const cx = (e.clientX - r0.left) / z0, cy = (e.clientY - r0.top) / z0;      // the screen's own pixels
      // by the steps of + / - (it went 1.25 -> 1.45 ...): a notch of a mouse wheel is one step; a touchpad's pinch,
      // many small deltas, adds up to one (a pause or the other way starts again)
      const dy = e.deltaY * (e.deltaMode === 1 ? 40 : e.deltaMode === 2 ? 400 : 1), now = Date.now();
      if (!this._wheel || now - this._wheel.t > 400 || Math.sign(dy) !== Math.sign(this._wheel.acc)) this._wheel = { acc: 0, t: now };
      this._wheel.acc += dy; this._wheel.t = now;
      if (Math.abs(this._wheel.acc) < 50) return;
      const z1 = App.zoomNext(z0, this._wheel.acc < 0 ? 1 : -1);
      this._wheel.acc = 0;
      if (!z1) return;
      App.zoom(z1);
      const r1 = this.root.getBoundingClientRect();
      this.wrap.scrollLeft += r1.left + cx * z1 - e.clientX;
      this.wrap.scrollTop += r1.top + cy * z1 - e.clientY;
    }, { passive: false });
    document.addEventListener('mousemove', e => this.onMove(e));
    document.addEventListener('mouseup', e => this.onUp(e));
  },

  theme() {
    const t = (M.st.project && M.st.project.theme) || {};
    const dark = t.dark !== false;
    return {
      dark,
      primary: U.cssColor(t.primary, '#2196f3'),
      secondary: U.cssColor(t.secondary, '#ff9800'),
      font: U.num(t.font, 16),
      scr: dark ? '#15171a' : '#eaeff3',
      card: dark ? '#282b30' : '#ffffff',
      text: dark ? '#e0e3e8' : '#2c3137',
      grey: dark ? '#3a3e45' : '#dfe4e8',
      border: dark ? '#44484f' : '#d0d7dd',
      muted: dark ? '#8a93a0' : '#6b7580',
    };
  },

  render() {
    this.handleFor = null;
    this.renderScreen();
    this.placeHandles();
    this.placeHidden();
    this.placeKeyboardBand();
    this.placeUsability();
    if (this.drawing) this.drawPreview();         // (a line being drawn by clicks: still shown)
  },
  // The resize handles of the selected widget: on a layer of their own above the screen (inside the
  // widget a panel's rounded, clipped edge cut most of them away), at the same size at any zoom.
  placeHandles() {
    const h = this.handleFor;
    if (!h || !h.el.isConnected) return;
    const z = M.st.zoom, r = h.el.getBoundingClientRect(), rr = this.root.getBoundingClientRect();
    const box = U.el('div', { class: 'hd-handles', dataset: { hpath: h.el.dataset.path } });
    // (a widget less than 30 px on the screen: the handles go outside it - on it they covered it, and a
    // drag to move it resized it, a double click to edit its text hit a handle)
    const padX = r.width < 30 ? 8 / z : 0, padY = r.height < 30 ? 8 / z : 0;
    Object.assign(box.style, { left: (r.left - rr.left) / z - padX + 'px', top: (r.top - rr.top) / z - padY + 'px',
      width: r.width / z + 2 * padX + 'px', height: r.height / z + 2 * padY + 'px' });
    for (const dir of h.dirs)
      box.append(U.el('div', { class: 'hd-rs hd-rs-' + dir, dataset: { dir }, title: 'drag to resize' }));
    this.root.append(box);
    if (h.points) this.placeVertices(h);
  },
  // What the device does not show now ("hidden", or a visible binding false with the values tried) is not drawn (two
  // labels of one place read as one): a dotted box says where it is, so that nothing is put over it unseen, and a
  // click there selects it (hiddenAt). Clicks go through the box.
  placeHidden() {
    if (this.thumbing) return;
    const z = M.st.zoom, rr = this.root.getBoundingClientRect();
    for (const el of this.root.querySelectorAll('.lv-hidden, .lv-cond-hidden')) {
      if (el.matches('.hd-selected') || el.querySelector('.hd-selected') || (el.parentElement && el.parentElement.closest('.lv-hidden, .lv-cond-hidden'))) continue;
      const r = el.getBoundingClientRect(); if (!r.width || !r.height) continue;
      const m = U.el('div', { class: 'hd-hidden-mark' });
      Object.assign(m.style, { left: (r.left - rr.left) / z + 'px', top: (r.top - rr.top) / z + 'px', width: r.width / z + 'px', height: r.height / z + 'px' });
      this.root.append(m);
    }
  },
  // The band of an open keyboard (the field's name, the value typed, the cross; its range below): on the device it comes on
  // top of the keys, outside the keyboard's h (src/ui_input.cpp: lcd35's 212 px keys take 276 of 320 px with it). Drawn
  // where M.keyboardBand puts it while the keyboard is (selected, so) drawn - dashed: it is there only while a value is
  // typed. Clicks go through it; the selection box and handles stay those of the keyboard's own x / y / w / h.
  placeKeyboardBand() {
    if (this.thumbing) return;
    const z = M.st.zoom, rr = this.root.getBoundingClientRect(), H = M.display().h;
    for (const el of this.root.querySelectorAll('.lv-keyboard.hd-selected')) {
      const r = el.getBoundingClientRect(); if (!r.width || !r.height) continue;
      const ps = el.dataset.path, w = (ps ? M.get(ps.split('.').map(Number)) : null) || {};
      const b = M.keyboardBand(Math.round((r.top - rr.top) / z), Math.round(r.height / z), H, w.align);
      const band = U.el('div', { class: 'hd-kbband' },
        U.el('div', { class: 'lv-kbband' }, U.el('div', { class: 'lv-kbname' }, 'Name'), U.el('div', { class: 'lv-kbbox' }, '123'), U.el('div', { class: 'lv-key lv-kbx' }, '✕')),
        U.el('div', { class: 'lv-kbrange' }, 'Range 0 - 100'));
      Object.assign(band.style, { left: (r.left - rr.left) / z + 'px', top: b.bandY + 'px', width: r.width / z + 'px', height: b.bandH + 'px' });
      this.root.append(band);
    }
  },
  // The hidden widget at a point of the screen inside the widget the click found (its parent, or the screen): the
  // last one drawn, as the device would put it on top. null: none there.
  hiddenAt(x, y, inside) {
    let found = null;
    for (const el of this.root.querySelectorAll('.lv-hidden, .lv-cond-hidden')) {
      const p = U.pathArr(el.dataset.path || ''); if (!p.length || p.length <= inside.length || !U.samePath(p.slice(0, inside.length), inside)) continue;
      const r = el.getBoundingClientRect();
      if (x >= r.left && x <= r.right && y >= r.top && y <= r.bottom && !M.flag(M.get(p), 'locked')) found = p;
    }
    return found;
  },
  // The usability check's marks (#368; App.usab): an orange dashed box on each widget of this screen it found, a number,
  // the reasons on hover; a line to the other widget of "close" / "danger". Lighter while the project has changes the
  // check has not seen. Clicks go through to the widgets.
  placeUsability() {
    const u = App.usab, scr = M.screen();
    if (!u || !u.on || !scr || this.thumbing) return;
    const mine = App.usabilityItems().filter(x => x.screen === scr.name);
    if (!mine.length) return;
    const layer = U.el('div', { class: 'us-layer' + (M.st.dirty ? ' us-old' : '') });
    const byWidget = new Map();
    for (const it of mine) {
      const k = (it.template || '') + '|' + it.path;
      if (!byWidget.has(k)) byWidget.set(k, []);
      byWidget.get(k).push(it);
    }
    let n = 0;
    for (const items of byWidget.values()) {
      const it = items[0], [x, y, w, h] = it.box, danger = items.some(i => i.rule === 'danger');
      n++;
      const tip = items.map(i => I18N.t(i.text)).join('\n');
      const mark = U.el('div', { class: 'us-mark' + (danger ? ' us-danger' : ''), style: { left: x + 'px', top: y + 'px', width: w + 'px', height: h + 'px' } },
        U.el('span', { class: 'us-num', title: tip }, String(n)));
      layer.append(mark);
      for (const i of items) if (i.other && i.other.box) {
        const [ox, oy, ow, oh] = i.other.box, ax = x + w / 2, ay = y + h / 2, bx = ox + ow / 2, by = oy + oh / 2;
        const len = Math.hypot(bx - ax, by - ay), ang = Math.atan2(by - ay, bx - ax) * 180 / Math.PI;
        layer.append(U.el('div', { class: 'us-line', style: { left: ax + 'px', top: ay + 'px', width: len + 'px', transform: 'rotate(' + ang + 'deg)' } }));
      }
    }
    this.root.append(layer);
  },
  // The points of a selected line or polygon (#622): a handle on each, to drag; Ctrl + click on one takes it out,
  // Ctrl + click on a side puts one in (the right-click menu does both too). Over the resize handles.
  // (the points count from the top left of the widget's inside, where its SVG is: canvas_widgets.js)
  pointsOrigin(el) {
    const z = M.st.zoom, r = el.getBoundingClientRect(), rr = this.root.getBoundingClientRect();
    return { x: (r.left - rr.left) / z + el.clientLeft, y: (r.top - rr.top) / z + el.clientTop };
  },
  placeVertices(h) {
    const o = this.pointsOrigin(h.el);
    const box = U.el('div', { class: 'hd-vxs', dataset: { hpath: h.el.dataset.path }, style: { left: o.x + 'px', top: o.y + 'px' } });
    h.points.forEach((p, i) => box.append(U.el('div', { class: 'hd-vx', dataset: { i: String(i) }, title: 'drag to move the point; Ctrl + click: delete it',
      style: { left: p[0] + 'px', top: p[1] + 'px' } })));
    this.root.append(box);
  },
  // the side of the selected line / polygon near the mouse -> { n, pt } (put a point in after the n-th, at pt), or null
  sideAt(e) {
    const h = this.handleFor;
    if (!h || !h.points || h.points.length < 2) return null;
    const z = M.st.zoom, rr = this.root.getBoundingClientRect(), o = this.pointsOrigin(h.el);
    const x = (e.clientX - rr.left) / z - o.x, y = (e.clientY - rr.top) / z - o.y;
    const w = M.get(U.pathArr(h.el.dataset.path)), pts = h.points, n = pts.length;
    const sides = w && w.type === 'line' ? n - 1 : n;                    // (a polygon closes: last to first)
    const reach = Math.max(6 / z, U.num(w && w.stroke_width, 1) / 2 + 2);
    let best = null;
    for (let i = 0; i < sides; i++) {
      const a = pts[i], b = pts[(i + 1) % n], dx = b[0] - a[0], dy = b[1] - a[1], l2 = dx * dx + dy * dy;
      const t = l2 ? Math.max(0, Math.min(1, ((x - a[0]) * dx + (y - a[1]) * dy) / l2)) : 0;
      const px = a[0] + t * dx, py = a[1] + t * dy, d = Math.hypot(x - px, y - py);
      if (d <= reach && (!best || d < best.d)) best = { d, n: i, pt: [px, py] };
    }
    return best;
  },
  // A small picture of screen i, as the canvas draws it (no selection, no grid, no trial values),
  // `width` px wide. Kept until the screen (or its template, or the theme) changes.
  thumbCache: new Map(),
  thumbnail(i, width) {
    const s = M.st.screens[i];
    if (!s) return null;
    const { w: W, h: H } = M.display(), scr = s.data;
    const layers = scr.template !== undefined ? M.templateChain(scr).layers : [];
    const key = JSON.stringify([scr, layers, W, H, width, M.st.project && M.st.project.theme, M.st.dir]);
    const had = this.thumbCache.get(i);
    if (had && had.key === key) return had.el.cloneNode(true);
    const keep = { root: this.root, cur: M.st.cur, sel: M.st.sel, more: M.st.more, grid: this.grid, trial: this.trial, handleFor: this.handleFor, zoom: M.st.zoom };
    const holder = U.el('div'), root = U.el('div', { class: 'lv-root' });
    holder.append(root);
    try {
      this.root = root; this.thumbing = true; M.st.cur = i; M.st.sel = null; M.st.more = []; this.grid = 0; this.trial = null; M.st.zoom = 1;
      this.renderScreen();
    } finally {
      this.root = keep.root; this.thumbing = false; M.st.cur = keep.cur; M.st.sel = keep.sel; M.st.more = keep.more; this.grid = keep.grid;
      this.trial = keep.trial; this.handleFor = keep.handleFor; M.st.zoom = keep.zoom;
    }
    const k = width / W;
    Object.assign(root.style, { transform: 'scale(' + k + ')', transformOrigin: '0 0', position: 'absolute', left: '0', top: '0' });
    const el = U.el('div', { class: 'scr-thumb', style: { width: width + 'px', height: Math.round(H * k) + 'px' } }, root);
    this.thumbCache.set(i, { key, el });
    return el.cloneNode(true);
  },
  // The font the device draws with: the project's "font.file", else LVGL's Montserrat (renderer/fonts, as built into
  // the runtime). The canvas used "Segoe UI": texts 14-27 % narrower than on the device, and lined up by the mouse
  // they overlapped or were cut there. (A font file loads once; the canvas is drawn again when it has come.)
  fontFamily() {
    const p = M.st.project, f = p && p.font && typeof p.font.file === 'string' ? p.font.file : '';
    const url = f ? U.projectFileUrl(M.st.dir, f) : '';
    if (url !== this.fontUrl) {
      this.fontUrl = url; this.fontReady = false;
      if (this.fontFace) { try { document.fonts.delete(this.fontFace); } catch (_) { /* gone */ } this.fontFace = null; }
      if (url && typeof FontFace === 'function') {
        const ff = new FontFace('HMLProjectFont', 'url("' + url + '")');
        this.fontFace = ff;
        ff.load().then(x => { if (this.fontFace !== x) return; document.fonts.add(x); this.fontLine = this.measureLine(); this.fontReady = true; this.render(); }, () => { /* not readable: Montserrat */ });
      }
    }
    return (url && this.fontReady ? '"HMLProjectFont", ' : '') + '"HMLMontserrat", "Segoe UI", sans-serif';
  },
  // How high a line of text is, as a multiple of its size. With a font file the runtime takes what the file says (1.448
  // for the Japanese font that comes with the designer, 1.362 for the European one): a large number stood lower here
  // than on the device. Montserrat, built into the runtime, has about 1.1: 1.2 is kept for it.
  lineHeight() { return this.fontReady && this.fontLine ? this.fontLine : 1.2; },
  measureLine() {
    const e = U.el('div', { style: { position: 'absolute', visibility: 'hidden', font: '1000px "HMLProjectFont"', lineHeight: 'normal' } }, '0');
    document.body.append(e);
    const k = e.offsetHeight / 1000;
    e.remove();
    return k >= 0.5 && k <= 4 ? k : 0;                       // (0: a file that says nonsense - 1.2)
  },
  renderScreen() {
    const root = this.root, scr = M.screen();
    root.innerHTML = '';
    if (!scr) { root.style.display = 'none'; return; }
    root.style.display = '';
    const { w: W, h: H } = M.display(), th = this.theme(), z = M.st.zoom;
    root.style.width = W + 'px'; root.style.height = H + 'px';
    root.style.transform = 'scale(' + z + ')';
    root.style.setProperty('--iz', String(1 / z));          // (handles keep their size on the screen at any zoom)
    root.style.setProperty('--lv-font', this.fontFamily());
    root.style.setProperty('--lv-line', String(this.lineHeight()));
    root.parentElement.style.width = Math.round(W * z) + 'px';
    root.parentElement.style.height = Math.round(H * z) + 'px';
    if (!this.thumbing) this.room(scr, W, H, z);
    root.style.setProperty('--lv-primary', th.primary);
    root.style.setProperty('--lv-secondary', th.secondary);
    root.style.setProperty('--lv-text', th.text);
    root.style.setProperty('--lv-card', th.card);
    root.style.setProperty('--lv-grey', th.grey);
    root.style.setProperty('--lv-border', th.border);
    root.style.setProperty('--lv-muted', th.muted);
    root.style.fontSize = th.font + 'px';
    root.style.color = th.text;
    root.style.background = th.scr;
    // the screen's own style (background colour ...) on top of the theme; the element is
    // reused, so what a removed property had set must go first
    for (const k of ['borderWidth', 'borderColor', 'borderStyle', 'borderRadius', 'opacity', 'boxShadow', 'outline', 'textAlign', 'letterSpacing']) root.style[k] = '';
    root.dataset.path = '';
    if (scr.popup) {
      // a popup: its box over the dimmed screen, where the device shows it
      root.className = 'lv lv-screen lv-popup-back' + (scr.dim === false ? ' nodim' : '');
      root.style.padding = '0';
      const box = U.el('div', { class: 'lv lv-panel lv-popup-box' + (U.samePath(M.st.sel, []) ? ' hd-selected' : ''), dataset: { path: '' } });
      const placed = Object.assign({}, scr, { type: 'panel', w: scr.w !== undefined ? scr.w : '60%', h: scr.h !== undefined ? scr.h : '60%' });
      if (placed.align === undefined && placed.x === undefined && placed.y === undefined) placed.align = 'center';
      this.place(box, placed, null);
      box.style.background = th.card;
      if (scr.style && typeof scr.style === 'object') this.applyStyle(box, scr.style, th, {});
      root.append(box);
      const content = this.container(box, scr, th, 12);
      (scr.children || []).forEach((c, i) => content.append(this.build(c, [i], th, scr.flex ? scr : null)));
      return;
    }
    // a screen built on a template: the template's look and widgets come first. They are drawn
    // as on the device, but belong to the other screen: they are not selected or moved here.
    const chain = scr.template !== undefined ? M.templateChain(scr) : { layers: [] };
    for (const layer of chain.layers) if (layer.style && typeof layer.style === 'object') this.applyStyle(root, layer.style, th, {});
    if (scr.style && typeof scr.style === 'object') this.applyStyle(root, scr.style, th, {});
    root.className = 'lv lv-screen' + (U.samePath(M.st.sel, []) ? ' hd-selected' : '');
    const content = this.container(root, scr, th, 0);
    if (this.grid > 0) {
      // the grid: under the widgets, lines a little lighter (dark theme) or darker (light) than the screen
      const c = th.dark ? 'rgba(255,255,255,.07)' : 'rgba(0,0,0,.08)', g = this.grid;
      root.insertBefore(U.el('div', { class: 'hd-grid', style: {
        backgroundImage: 'linear-gradient(to right, ' + c + ' 1px, transparent 1px), linear-gradient(to bottom, ' + c + ' 1px, transparent 1px)',
        backgroundSize: g + 'px ' + g + 'px' } }), content);
    }
    chain.layers.forEach((layer, li) => {
      (Array.isArray(layer.children) ? layer.children : []).forEach((c, ci) => {
        const e = this.build(M.templateFill(c, scr), ['template'], th, layer.flex ? layer : null);
        e.classList.add('lv-template');
        e.classList.remove('hd-selected', 'hd-also');
        e.dataset.template = layer.name || '';
        e.dataset.tlayer = li;
        // (tpath: where it is in the template screen - a click names that screen, a double-click opens it there)
        for (const x of [e, ...e.querySelectorAll('[data-path]')]) {
          x.dataset.tpath = [ci].concat(x.dataset.path.split('.').slice(1)).join('.');
          delete x.dataset.path; x.classList.remove('hd-selected', 'hd-also');
        }
        content.append(e);
      });
    });
    (scr.children || []).forEach((c, i) => content.append(this.build(c, [i], th, scr.flex ? scr : null)));
  },

  // Room around the screen: 32 px, and on each side as much more as the widgets of the screen reach
  // past that edge - so that what is outside can be seen and grabbed (it is dimmed there).
  room(scr, W, H, z) {
    const room = document.getElementById('canvas-room');
    if (!room) return;
    const { l, t, r, b } = this.outside(scr, W, H);
    const px = v => Math.round(32 + v * z) + 'px';
    // (as much on both sides: the room is centred in the view, and more on one side only moved the screen under the
    // mouse while a widget was dragged out over its edge)
    // (and, when the room grows past the view, scrolled so that the screen stays where it was)
    const lr = Math.max(l, r), tb = Math.max(t, b), pad = [tb, lr, tb, lr].map(px).join(' ');
    if (room.style.padding === pad) return;
    const wrap = this.wrap, sc = document.getElementById('canvas-scale'), same = this.roomZ === z;     // (a zoom places the view itself)
    const before = same && sc && sc.isConnected && wrap && !wrap.hidden ? sc.getBoundingClientRect() : null;
    this.roomZ = z;
    room.style.padding = pad;
    if (before) { const after = sc.getBoundingClientRect(); wrap.scrollLeft += after.left - before.left; wrap.scrollTop += after.top - before.top; }
  },
  // How far the widgets of a screen reach past each edge (screen pixels, 0 when they do not; at most 4000).
  outside(scr, W, H) {
    let l = 0, t = 0, r = 0, b = 0;
    for (const w of (scr && !scr.popup && !scr.flex && Array.isArray(scr.children)) ? scr.children : []) {
      if (!w || (w.align !== undefined && w.align !== 'top_left')) continue;
      const x = w.x === undefined ? 0 : w.x, y = w.y === undefined ? 0 : w.y;
      if (![x, y].every(v => typeof v === 'number' && isFinite(v))) continue;
      const ww = typeof w.w === 'number' ? w.w : 0, hh = typeof w.h === 'number' ? w.h : 0;
      l = Math.max(l, -x); t = Math.max(t, -y); r = Math.max(r, x + ww - W); b = Math.max(b, y + hh - H);
    }
    const c = v => Math.min(4000, v);
    return { l: c(l), t: c(t), r: c(r), b: c(b) };
  },

  // A double-click on a label, button or check box: its text is typed right there. Enter keeps it
  // (Shift+Enter: a new line), Esc leaves it as it was, a click elsewhere keeps it. One undo step.
  // A text "@id" of the texts table: what is typed is its text in the language the canvas shows, and the
  // widget keeps "@id" (the other languages stay).
  editText(path) {
    const w = M.get(path), el = this.root.querySelector('[data-path="' + U.pathStr(path) + '"]');
    if (!w || !el || !['label', 'button', 'checkbox'].includes(w.type) || M.flag(w, 'locked')) return;
    if (w.text !== undefined && typeof w.text !== 'string') return;
    const r = el.getBoundingClientRect(), z = M.st.zoom;
    const fs = parseFloat(getComputedStyle(el).fontSize) || 16;
    const ta = U.el('textarea', { class: 'hd-inline-edit', spellcheck: false });
    const link = M.linkedText(w.text), before = link ? link.value : (w.text === undefined ? '' : w.text);
    ta.value = before;
    if (link) {
      ta.title = I18N.f('The {1} text of "@{0}" (the other languages stay). To change the id itself: the "text" field of the property panel', link.id, link.lang);
      if (!link.value) ta.placeholder = String(M.resolveText(w.text));
    }
    Object.assign(ta.style, { left: r.left + 'px', top: r.top + 'px', width: Math.max(80, r.width) + 'px', height: Math.max(24, r.height) + 'px',
                              fontSize: Math.max(11, fs * z) + 'px' });
    document.body.append(ta);
    ta.focus(); ta.select();
    let done = false;
    const finish = keep => {
      if (done) return;
      done = true;
      document.removeEventListener('mousedown', outside, true);
      ta.remove();
      if (!keep || ta.value === before) return;
      if (link) M.setLinkedText(link.id, link.lang, ta.value);
      else M.mutate(() => { M.get(path).text = ta.value; });
    };
    ta.addEventListener('keydown', e => {
      e.stopPropagation();                                   // (Delete, arrows, Ctrl+Z are the text's here)
      if (e.key === 'Escape') { e.preventDefault(); finish(false); }
      else if (e.key === 'Enter' && !e.shiftKey) { e.preventDefault(); finish(true); }
    });
    ta.addEventListener('blur', () => finish(true));
    // (the canvas stops the default of a press - for its band selection - so the editor may keep the focus)
    const outside = ev => { if (ev.target !== ta) finish(true); };
    document.addEventListener('mousedown', outside, true);
  },
};
