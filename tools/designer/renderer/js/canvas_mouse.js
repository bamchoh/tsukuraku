// Canvas, continued: the mouse - select, drag to move and resize, snapping and guides, drop from
// the palette and into containers. Loaded after canvas.js.
'use strict';

Object.assign(Canvas, {
  // ---- mouse -------------------------------------------------------------
  widgetAt(target) { const el = target.closest ? target.closest('.lv') : null; return el ? U.pathArr(el.dataset.path) : null; },
  // a widget drawn from the screen's template under the mouse, where no widget of the screen is: where it really is
  // (M.templateOrigin), or null. (Those are not hit by the mouse - pointer-events: none -, so found by their boxes:
  // the last one in the page that holds the point is the one on top, the innermost.)
  templateAt(e) {
    const own = this.widgetAt(e.target);
    if (!own || own.length) return null;
    let hit = null;
    for (const el of this.root.querySelectorAll('.lv-template[data-tpath], .lv-template [data-tpath]')) {
      const r = el.getBoundingClientRect();
      if (r.width && r.height && e.clientX >= r.left && e.clientX < r.right && e.clientY >= r.top && e.clientY < r.bottom) hit = el;
    }
    const top = hit && hit.closest('.lv-template');
    return top ? M.templateOrigin(M.screen(), Number(top.dataset.tlayer), U.pathArr(hit.dataset.tpath)) : null;
  },
  // open the template screen with that widget selected (it is edited there, not on the screen that uses it)
  openTemplate(o) { const t = document.getElementById('toast'); if (t) t.hidden = true; Panels.showView('screen'); M.selectScreen(o.index); App.select(o.path); },
  templateMenuItems(e) {
    const o = this.templateAt(e);
    return o ? [{ label: I18N.f('Open the template "{0}"', o.template), key: I18N.t('double-click'), onclick: () => this.openTemplate(o) }] : [];
  },
  // ---- drawing a line / polygon by clicks (#694) ------------------------------
  // The palette's "Line" / "Polygon": each click on the canvas puts a point; a double click or Enter ends it, Esc drops
  // it; a polygon also ends on a click on its first point. Fewer points than it needs (a line 2, a polygon 3): nothing.
  // The points are of the screen (a new widget goes onto the screen, at the top left of its points).
  drawing: null,
  startDraw(kind) {
    this.endDraw(false);
    Panels.showView('screen');
    const scr = M.screen();
    if (!scr || scr.flex) { App.addWidget(kind === 'polygon' ? 'shape' : 'line'); return; }     // (no free places: as before)
    this.drawing = { kind, pts: [], at: null };
    document.getElementById('canvas-wrap').classList.add('hd-drawing');
    App.toast(kind === 'polygon' ? 'Click to put the corners (Shift: straight or at 45 degrees); click the first one, double-click or Enter to end, Esc to stop'
                                 : 'Click to put the points (Shift: straight or at 45 degrees); double-click or Enter to end, Esc to stop', 6000);
    this.drawPreview();
  },
  // the point under the mouse, in screen pixels (on the grid unless Alt is held). Shift: from the point before,
  // straight across, straight down or at 45 degrees (points at y 200 and 201 made a slanted line)
  drawPoint(e) {
    const z = M.st.zoom, rr = this.root.getBoundingClientRect();
    const g = v => (e.altKey ? Math.round(v) : this.snapGrid(Math.round(v)));
    const p = [g((e.clientX - rr.left) / z), g((e.clientY - rr.top) / z)];
    const prev = e.shiftKey && this.drawing && this.drawing.pts[this.drawing.pts.length - 1];
    if (!prev) return p;
    const dx = p[0] - prev[0], dy = p[1] - prev[1], ax = Math.abs(dx), ay = Math.abs(dy);
    if (ay <= ax * 0.414) return [p[0], prev[1]];                    // (under 22.5 degrees: across)
    if (ax <= ay * 0.414) return [prev[0], p[1]];                    // (over 67.5: down)
    const m = Math.max(ax, ay);
    return [prev[0] + Math.sign(dx) * m, prev[1] + Math.sign(dy) * m];
  },
  drawDown(e) {
    const d = this.drawing, p = this.drawPoint(e), z = M.st.zoom;
    e.preventDefault(); e.stopPropagation();
    const near = q => q && Math.hypot(q[0] - p[0], q[1] - p[1]) <= 6 / z;
    if (e.detail >= 2) { this.endDraw(true); return; }                                    // (the first press put the point)
    if (d.kind === 'polygon' && d.pts.length >= 3 && near(d.pts[0])) { this.endDraw(true); return; }
    if (!near(d.pts[d.pts.length - 1])) d.pts.push(p);
    this.drawPreview();
  },
  drawPreview() {
    const d = this.drawing;
    this.root.querySelectorAll('.hd-draw').forEach(n => n.remove());
    if (!d) return;
    const pts = d.at ? d.pts.concat([d.at]) : d.pts, iz = 1 / M.st.zoom;
    const svg = U.svg('svg', { class: 'hd-draw' });
    if (pts.length >= 2) svg.append(U.svg(d.kind === 'polygon' && pts.length >= 3 ? 'polygon' : 'polyline',
      { points: pts.map(p => p.join(',')).join(' '), fill: d.kind === 'polygon' ? 'rgba(79,195,247,.15)' : 'none', stroke: '#4fc3f7', 'stroke-width': 2 * iz, 'stroke-dasharray': 4 * iz + ' ' + 3 * iz }));
    for (const p of d.pts) svg.append(U.svg('circle', { cx: p[0], cy: p[1], r: 4 * iz, fill: '#fff', stroke: '#4fc3f7', 'stroke-width': 2 * iz }));
    this.root.append(svg);
  },
  // ok: make the widget (when there are points enough); else drop what was drawn
  endDraw(ok) {
    const d = this.drawing;
    if (!d) return;
    this.drawing = null;
    document.getElementById('canvas-wrap').classList.remove('hd-drawing');
    this.root.querySelectorAll('.hd-draw').forEach(n => n.remove());
    if (!ok || d.pts.length < (d.kind === 'polygon' ? 3 : 2)) { if (ok) App.toast(d.kind === 'polygon' ? 'A polygon needs 3 corners' : 'A line needs 2 points'); return; }
    const x = Math.min(...d.pts.map(p => p[0])), y = Math.min(...d.pts.map(p => p[1]));
    const points = d.pts.map(p => [p[0] - x, p[1] - y]);
    M.mutate(() => {
      const scr = M.screen();
      scr.children = scr.children || [];
      const w = M.newWidget(d.kind === 'polygon' ? 'shape' : 'line');
      w.x = x; w.y = y; w.points = points;
      if (d.kind === 'polygon') {
        w.shape = 'polygon';
        w.w = Math.max(1, Math.ceil(Math.max(...points.map(p => p[0])))); w.h = Math.max(1, Math.ceil(Math.max(...points.map(p => p[1]))));
      }
      else { delete w.w; delete w.h; }
      scr.children.push(w);
      M.st.sel = [scr.children.length - 1]; M.st.more = [];
    });
  },
  // ---- Try values, "Operate" (App.trialPanel): the widgets act on the values tried, as on the device ----
  // A button does its set / toggle / inc / dec actions (on_click, on_press); a switch, a checkbox or a checkable button
  // flips its tag; a slider or an arc takes the value under the pointer, also while it is dragged. Nothing is edited.
  operate: false,
  operateDown(e) {
    const path = this.widgetAt(e.target); if (!path || !path.length) return;
    e.preventDefault(); e.stopPropagation();
    const w = M.get(path); if (!w) return;
    const T = this.trial, cur = n => this.tagInit(n), b = w.bind, tagOf = k => typeof b === 'string' ? b : b && typeof b === 'object' && b[k] !== undefined ? (typeof b[k] === 'string' ? b[k] : b[k].tag) : '';
    const done = () => { if (App.trialRefill) App.trialRefill(); this.render(); };
    if (['switch', 'checkbox'].includes(w.type) || (w.type === 'button' && w.checkable && tagOf('checked'))) {
      const t = tagOf('checked'); if (t) { const v = cur(t); T[t] = !(v === true || v === 'true' || Number(v) === 1); }
    }
    if (!['slider', 'arc'].includes(w.type)) {
      for (const ev of ['on_press', 'on_click']) {
        const acts = Array.isArray(w[ev]) ? w[ev] : w[ev] && typeof w[ev] === 'object' ? [w[ev]] : [];
        for (const a of acts) {
          if (!a || !a.tag) continue;
          const tt = ((M.st.project && M.st.project.tags) || []).find(x => x.name === a.tag);
          if (a.action === 'set') T[a.tag] = tt && M.valueForTag ? M.valueForTag(tt, a.value) : a.value;
          else if (a.action === 'toggle') T[a.tag] = !(cur(a.tag) === true || Number(cur(a.tag)) === 1);
          else if (a.action === 'inc' || a.action === 'dec') T[a.tag] = (Number(cur(a.tag)) || 0) + (a.action === 'inc' ? 1 : -1) * U.num(a.by, 1);
        }
      }
      done(); return;
    }
    {
      const t = tagOf('value'); if (!t) return;
      // (the widget's element is found again at each move: done() draws the canvas anew)
      const elOf = () => this.root.querySelector('[data-path="' + U.pathStr(path) + '"]'); if (!elOf()) return;
      const cfg = b && typeof b === 'object' && typeof b.value === 'object' ? b.value : {}, mn = U.num(w.min, 0), mx = U.num(w.max, 100);
      const at = ev => {
        const el = elOf(); if (!el) return;
        const r = el.getBoundingClientRect(), vert = this.vertical(w) && w.type === 'slider';
        let k = vert ? (r.bottom - ev.clientY) / r.height : (ev.clientX - r.left) / r.width;
        if (w.type === 'arc') { const a = Math.atan2(ev.clientY - (r.top + r.height / 2), ev.clientX - (r.left + r.width / 2)) * 180 / Math.PI; k = (((a - 135) % 360) + 360) % 360 / 270; }
        k = Math.max(0, Math.min(1, k));
        const v = Math.round(mn + k * (mx - mn));
        T[t] = (v - U.num(cfg.offset, 0)) / (U.num(cfg.scale, 1) || 1); done();
      };
      at(e);
      const mv = ev => at(ev), up = () => { document.removeEventListener('mousemove', mv); document.removeEventListener('mouseup', up); };
      document.addEventListener('mousemove', mv); document.addEventListener('mouseup', up);
    }
  },
  onDown(e) {
    if (e.button !== 0) return;
    if (this.drawing) { this.drawDown(e); return; }
    if (this.trial && this.operate) { this.operateDown(e); return; }
    const z = M.st.zoom;
    if (e.target.classList.contains('hd-rs')) {
      const path = U.pathArr(e.target.parentElement.dataset.hpath), w = M.get(path);
      const el = this.root.querySelector('[data-path="' + e.target.parentElement.dataset.hpath + '"]');
      if (!el || !w) return;
      this.drag = { mode: 'resize', dir: e.target.dataset.dir || 'se', path, w, sx: e.clientX, sy: e.clientY, w0: el.offsetWidth, h0: el.offsetHeight,
                    x0: U.num(w.x, 0), y0: U.num(w.y, 0), pushed: false, snap: this.snapInfo([path]) };
      e.preventDefault(); e.stopPropagation(); return;
    }
    // a point of the selected line / polygon: drag it; Ctrl + click takes it out (#622)
    if (e.target.classList.contains('hd-vx')) {
      const path = U.pathArr(e.target.parentElement.dataset.hpath), w = M.get(path), n = +e.target.dataset.i;
      e.preventDefault(); e.stopPropagation();
      if (!w) return;
      if (e.ctrlKey || e.metaKey) { M.removePoint(path, n); return; }
      const i = M.pointIndexes(w)[n], h = this.handleFor;
      if (i === undefined || !h || !h.points || !h.points[n]) return;
      this.drag = { mode: 'vertex', path, w, i, p0: h.points[n].slice(), o: this.pointsOrigin(h.el), sx: e.clientX, sy: e.clientY, pushed: false, moved: false };
      return;
    }
    // a widget of the template (drawn, not selected here): say whose it is; a double-click opens the template there
    { const o = this.templateAt(e);
      if (o && e.detail >= 2 && !(e.ctrlKey || e.shiftKey || e.metaKey || e.altKey)) { e.preventDefault(); e.stopPropagation(); this.openTemplate(o); return; }
      // (said on the mouse up of a click, not on the press: a band dragged from there said it too - onUp)
      this.tplPress = o ? { o, x: e.clientX, y: e.clientY } : null; }
    let path = this.widgetAt(e.target);
    if (!path) return;
    path = this.underLine(path, e);
    // Alt + click (no drag): the widget under the one selected at that point, round again from the top (a widget
    // behind another could be reached only in the tree). Alt + drag still moves without snapping.
    this.altPick = e.altKey && !(e.ctrlKey || e.shiftKey || e.metaKey) ? { x: e.clientX, y: e.clientY, prev: M.st.sel ? M.st.sel.slice() : null } : null;
    // under the click a widget the device does not show now (drawn as a dotted box): that one (it could not be clicked)
    if (!e.target.classList.contains('hd-rs')) { const hid = this.hiddenAt(e.clientX, e.clientY, path); if (hid) path = hid; }
    // a widget in a group (made by "Group into a panel"): the group, whole - a drag took one out of it; once the group
    // is selected, a click in it selects the widget there (as in any panel selected), and so on inside it
    let grouped = false;
    // (Alt + drag too: the group without snapping - it took the one widget out. Alt + click picks by the point: pickBelow.
    // Ctrl + click too, as Shift + click: the group added to the selection - Ctrl took the one widget, and the
    // selection started again)
    { const g = this.groupOf(path, e.ctrlKey || e.shiftKey || e.metaKey); grouped = g !== path; path = g; }
    // Ctrl + click on a side of the selected line / polygon: a point there (else Ctrl + click selects several)
    if ((e.ctrlKey || e.metaKey) && this.handleFor && this.handleFor.points && U.samePath(M.st.sel, path)) {
      const s = this.sideAt(e);
      if (s) { e.preventDefault(); e.stopPropagation(); M.addPoint(path, s.n, s.pt); return; }
    }
    // the second press of a double-click on a text: type it here. (No dblclick event comes: the first press
    // selects and draws the screen again, so the browser sees two different elements.)
    if (e.detail >= 2 && path.length && !(e.ctrlKey || e.shiftKey || e.metaKey)) {
      const w = M.get(path);
      if (w && ['label', 'button', 'checkbox'].includes(w.type)) { e.preventDefault(); e.stopPropagation(); this.editText(path); return; }
    }
    e.stopPropagation();
    // Shift on a panel's own background: a rectangle dragged from there selects the widgets in the panel (a plain
    // drag there moves the panel, so the widgets of a full panel could be taken together only one by one). A click
    // with no drag: as before (the panel in or out of the selection).
    if (e.shiftKey && path.length && M.isContainer(M.get(path))) {                // (path: the innermost widget under the mouse)
      this.drag = { mode: 'band', in: path, click: path, sx: e.clientX, sy: e.clientY }; e.preventDefault(); return;
    }
    // Ctrl / Shift + click: several widgets (of one parent) at once
    if ((e.ctrlKey || e.shiftKey || e.metaKey) && path.length) { if (M.toggleSelect(path) === 'restarted') App.toast(I18N.t('Only widgets of one panel (or of the screen) can be selected together: a new selection'), 4000); App.selectionChanged(); e.preventDefault(); return; }
    // Ctrl / Shift on the screen's background: a rectangle that adds to the selection (it started a new one)
    if ((e.ctrlKey || e.shiftKey || e.metaKey) && !path.length) { this.drag = { mode: 'band', add: true, sx: e.clientX, sy: e.clientY }; e.preventDefault(); return; }
    // A press inside the panel that is selected: a drag moves the panel (it took the widget under the mouse and knocked it
    // out of place - a full card could be moved only by its few px of padding); a click without a drag selects that widget.
    let inner = null;
    { const sp = M.st.sel, one = M.selection().length === 1;
      if (one && sp && sp.length && path.length > sp.length && U.samePath(path.slice(0, sp.length), sp) && M.isContainer(M.get(sp))) { inner = path; path = sp; } }
    // a click on one of several selected widgets keeps them selected, so that they can be dragged together
    const sels = M.selection(), together = sels.length > 1 && sels.some(p => U.samePath(p, path));
    // A drag from the background of a panel with widgets in it, not selected: a rectangle that selects widgets in it,
    // as on the screen's background (it moved the panel: a big background panel or a group went away under the
    // mouse, with all in it). A click selects the panel; a drag once it is selected moves it.
    { const pw = M.get(path);
      if (!inner && !grouped && path.length && M.isContainer(pw) && Array.isArray(pw.children) && pw.children.length && !sels.some(p => U.samePath(p, path))) {
        this.drag = { mode: 'band', in: path, pick: path, sx: e.clientX, sy: e.clientY }; e.preventDefault(); return;
      } }
    if (!together) App.select(path);
    // on the screen's background: drag a rectangle around the widgets to select
    if (!path.length) { this.drag = { mode: 'band', sx: e.clientX, sy: e.clientY }; e.preventDefault(); return; }
    const parent = M.parent(path), w = M.get(path);
    if (!w) return;
    // in a panel with a layout (flex) the place is its order: a drag puts it before or after the others (it did
    // nothing, and said nothing)
    if (parent && parent.flex) {
      if (!together && !M.flag(w, 'locked')) this.drag = { mode: 'reorder', path, inner, flex: String(parent.flex), sx: e.clientX, sy: e.clientY, moved: false };
      else if (inner) App.select(inner);
      e.preventDefault(); return;
    }
    if ((together ? sels : [path]).some(p => M.flag(M.get(p), 'locked'))) { if (inner) App.select(inner); return; }      // locked: stays where it is
    const items = (together ? sels : [path]).map(p => { const it = M.get(p); return { w: it, x0: U.num(it.x, 0), y0: U.num(it.y, 0) }; });
    this.drag = { mode: 'move', path, inner, w, items, together, sx: e.clientX, sy: e.clientY, pushed: false, moved: false, snap: this.snapInfo(together ? sels : [path]) };
    e.preventDefault();
  },
  // What a drag can snap to: the edges and centres of the other widgets in the same parent, and
  // of the parent itself. Measured once, when the drag starts.
  snapInfo(paths) {
    const rects = paths.map(p => this.rect(p)).filter(Boolean);
    const el = this.root.querySelector('[data-path="' + U.pathStr(paths[0]) + '"]'), host = el && el.offsetParent;
    if (!rects.length || !host) return null;
    const x = Math.min(...rects.map(r => r.x)), y = Math.min(...rects.map(r => r.y));
    const box = { x, y, w: Math.max(...rects.map(r => r.x + r.w)) - x, h: Math.max(...rects.map(r => r.y + r.h)) - y };
    const cp = paths[0].slice(0, -1), parent = M.get(cp), others = [{ x: 0, y: 0, w: host.clientWidth, h: host.clientHeight }];
    (parent.children || []).forEach((c, i) => {
      if (paths.some(p => p[p.length - 1] === i)) return;
      const r = this.rect(cp.concat(i)); if (r && r.w && r.h) others.push(r);
    });
    return { box, others };
  },
  guides(d) {
    const el = this.root.querySelector('[data-path="' + U.pathStr(d.path) + '"]'), host = el && el.offsetParent;
    if (!host || !d.guide) return;
    if (d.guide.gx !== null) host.append(U.el('div', { class: 'hd-guide v', style: { left: d.guide.gx + 'px' } }));
    if (d.guide.gy !== null) host.append(U.el('div', { class: 'hd-guide h', style: { top: d.guide.gy + 'px' } }));
    // the widget it snapped to, outlined (a line across the whole screen did not say which), and how not to snap
    const others = (d.snap && d.snap.others) || [];
    for (const i of new Set([d.guide.ix, d.guide.iy])) if (i) { const o = others[i]; if (o) host.append(U.el('div', { class: 'hd-snap-to', style: { left: o.x + 'px', top: o.y + 'px', width: o.w + 'px', height: o.h + 'px' } })); }
  },
  // a widget dragged from the palette is dropped where the mouse is
  dragType: null,
  onDragOver(e) { if (this.dragType && this.widgetAt(e.target)) { e.preventDefault(); e.dataTransfer.dropEffect = 'copy'; } },
  onDrop(e) {
    const type = this.dragType; this.dragType = null;
    const at = this.widgetAt(e.target);
    if (!type || !at) return;
    e.preventDefault();
    const cp = M.containerPathFor(at.length ? at : []), w0 = M.get(at);
    let into = at.length && !M.isContainer(w0) ? cp : at;                         // dropped on a widget: next to it
    // (inside a group's box, between its members: beside the group, not in it - a click then took the group whole)
    while (into.length && M.flag(M.get(into), 'group')) into = M.containerPathFor(into.slice(0, -1));
    const host = this.root.querySelector('[data-path="' + U.pathStr(into) + '"]') || this.root;
    const r = host.getBoundingClientRect(), z = M.st.zoom, cs = getComputedStyle(host);
    const def = (SCHEMA.types[type] || {}).def || {};
    const hw = typeof def.w === 'number' ? def.w / 2 : 40, hh = typeof def.h === 'number' ? def.h / 2 : 15;   // the mouse is at its middle
    M.st.sel = into;
    M.addWidget(type, into, { x: (e.clientX - r.left) / z - parseFloat(cs.paddingLeft || 0) - parseFloat(cs.borderLeftWidth || 0) - hw,
      y: (e.clientY - r.top) / z - parseFloat(cs.paddingTop || 0) - parseFloat(cs.borderTopWidth || 0) - hh });
  },
  // the right-click menu on a point: take it out (not below the fewest the widget needs)
  vertexMenu(e) {
    const path = U.pathArr(e.target.parentElement.dataset.hpath), w = M.get(path), n = +e.target.dataset.i;
    if (!w) return;
    App.menu(e.clientX, e.clientY, [{ label: 'Delete point', key: 'Ctrl+click', disabled: M.pointIndexes(w).length <= M.pointsMin(w), onclick: () => M.removePoint(path, n) }]);
  },
  // the right-click menu on a side of the selected line / polygon starts with "Add point"
  pointItems(e, path) {
    if (!this.handleFor || !this.handleFor.points || !U.samePath(M.st.sel, path)) return [];
    const s = this.sideAt(e);
    return s ? [{ label: 'Add point', key: 'Ctrl+click', onclick: () => M.addPoint(path, s.n, s.pt) }] : [];
  },
  // the widgets under a point, top first (the screen not counted)
  widgetsAt(x, y) {
    const out = [];
    for (const t of document.elementsFromPoint(x, y)) {
      const h = t.closest && t.closest('#canvas [data-path]'); if (!h || h.closest('.lv-template')) continue;
      const p = U.pathArr(h.dataset.path);
      if (p.length && !out.some(o => U.samePath(o, p))) out.push(p);
    }
    return out;
  },
  pickBelow(ap) {
    const st = this.widgetsAt(ap.x, ap.y); if (!st.length) return;
    const i = ap.prev ? st.findIndex(p => U.samePath(p, ap.prev)) : -1;
    const next = st[(i + 1) % st.length];
    App.select(next);
    if (st.length > 1) App.toast(I18N.f('{0} of {1} widgets here (Alt + click: the next one below)', (i + 1) % st.length + 1, st.length), 1800);
  },
  // A press on the wide band round a line that is beside the line as drawn: a widget under it that is not a panel
  // (a valve lamp at the end of a pipe) is the one meant - the band took it. On the line itself: the line.
  underLine(path, e) {
    const w = M.get(path), el = path.length && this.root.querySelector('[data-path="' + U.pathStr(path) + '"]');
    if (!w || w.type !== 'line' || !el) return path;
    const r = el.getBoundingClientRect(), z = M.st.zoom || 1, x = (e.clientX - r.left) / z, y = (e.clientY - r.top) / z;
    const pts = this.shapePoints(w);
    let dist = Infinity;
    for (let i = 1; i < pts.length; i++) {
      const [ax, ay] = pts[i - 1], [bx, by] = pts[i], dx = bx - ax, dy = by - ay, l2 = dx * dx + dy * dy;
      const t = l2 ? Math.max(0, Math.min(1, ((x - ax) * dx + (y - ay) * dy) / l2)) : 0;
      dist = Math.min(dist, Math.hypot(x - ax - t * dx, y - ay - t * dy));
    }
    if (dist <= Math.max(0, U.num(w.stroke_width, 2)) / 2 + 1.5 / z) return path;
    for (const t of document.elementsFromPoint(e.clientX, e.clientY)) {
      const h = t.closest && t.closest('[data-path]');
      if (!h || h === el || el.contains(h)) continue;
      const p = U.pathArr(h.dataset.path), o = M.get(p);
      if (o && o.type !== 'line' && !M.isContainer(o)) return p;
    }
    return path;
  },
  // the outermost group round `path` that the selection is not in (path itself when there is none)
  // (mod: Ctrl / Shift - a group that is one of the widgets selected is the one meant: taken out of the selection again;
  // it went into it, and the selection started again with the widget there)
  groupOf(path, mod) {
    const sel = M.st.sel || [], sels = mod ? M.selection() : [];
    for (let k = 1; k < path.length; k++) {
      const pre = path.slice(0, k);
      if (!M.flag(M.get(pre), 'group')) continue;
      if (sels.some(s => U.samePath(s, pre))) return pre;
      if (!(sel.length >= k && U.samePath(sel.slice(0, k), pre))) return pre;
    }
    return path;
  },
  // where a widget is drawn, in screen pixels relative to its parent's content (for lining up)
  rect(path) {
    const el = this.root.querySelector('[data-path="' + U.pathStr(path) + '"]');
    if (!el) return null;
    const op = el.offsetParent, z = M.st.zoom || 1;
    if (!op) return { x: el.offsetLeft, y: el.offsetTop, w: el.offsetWidth, h: el.offsetHeight };
    // (from the drawn boxes: a widget placed by "align" is drawn with a translate, which offsetLeft does not see)
    const r = el.getBoundingClientRect(), o = op.getBoundingClientRect();
    const x = Math.round((r.left - o.left) / z - op.clientLeft), y = Math.round((r.top - o.top) / z - op.clientTop);
    // a line: the box of its points (ox, oy: where they start in it; a group, an ungroup put the line back by them)
    const pb = M.pointsBox(M.get(path));
    if (pb) return { x: x + pb.x, y: y + pb.y, w: pb.w, h: pb.h, ox: pb.x, oy: pb.y };
    return { x, y, w: el.offsetWidth, h: el.offsetHeight };
  },
  // where a widget is drawn on the page (a line: its points), for the box select
  clientBox(el, w) {
    const r = el.getBoundingClientRect(), pb = M.pointsBox(w), z = M.st.zoom || 1;
    if (!pb) return r;
    const left = r.left + pb.x * z, top = r.top + pb.y * z;
    return { left, top, right: left + pb.w * z, bottom: top + pb.h * z, width: pb.w * z, height: pb.h * z };
  },
  onMove(e) {
    if (this.drawing && !this.drag) {
      if (!e.target.closest || !e.target.closest('#canvas-wrap')) return;
      this.drawing.at = this.drawPoint(e); this.drawPreview(); return;
    }
    const d = this.drag; if (!d) return;
    if (d.mode === 'band') {
      if (!d.box && Math.abs(e.clientX - d.sx) + Math.abs(e.clientY - d.sy) < 4) return;
      if (!d.box) { d.box = U.el('div', { class: 'hd-band' }); document.body.append(d.box); }
      d.x = Math.min(d.sx, e.clientX); d.y = Math.min(d.sy, e.clientY); d.w = Math.abs(e.clientX - d.sx); d.h = Math.abs(e.clientY - d.sy);
      Object.assign(d.box.style, { left: d.x + 'px', top: d.y + 'px', width: d.w + 'px', height: d.h + 'px' });
      return;
    }
    if (d.mode === 'reorder') { this.reorderMove(d, e); return; }
    const z = M.st.zoom;
    d.alt = e.altKey;
    // (a click is not a move: the hand shakes a pixel or two between press and release - the widget moved by 1 and an
    // undo step was made. A move starts 4 px away, as the band does; then it follows from the press.)
    if (d.mode === 'move' && !d.moved && Math.hypot(e.clientX - d.sx, e.clientY - d.sy) < 4) return;
    let dx = Math.round((e.clientX - d.sx) / z), dy = Math.round((e.clientY - d.sy) / z);
    if (!dx && !dy) return;
    d.guide = null;
    if (d.mode === 'move' && d.snap && !e.altKey) {            // Alt: move freely
      // to the grid first; an edge of another widget close by wins over it
      if (this.grid > 0) { dx = this.snapGrid(d.snap.box.x + dx) - d.snap.box.x; dy = this.snapGrid(d.snap.box.y + dy) - d.snap.box.y; }
      // (5 screen px, at most 4 of the screen's own: at a fitted 45 % it was 11 px, and small moves could not be made)
      const s = M.snap({ x: d.snap.box.x + dx, y: d.snap.box.y + dy, w: d.snap.box.w, h: d.snap.box.h }, d.snap.others, Math.min(5 / z, 4));
      dx += s.dx; dy += s.dy; d.guide = s;
    }
    if (!d.pushed) { M.pushUndo(); d.pushed = true; }
    d.moved = true;
    if (d.mode === 'vertex') {
      // (on a grid the point goes to a line of it, as it is on the screen; Alt: freely)
      const gs = (v, o) => (this.grid > 0 && !e.altKey ? this.snapGrid(o + v) - o : v);
      const p = d.w.points[d.i];
      d.w.points[d.i] = [gs(Math.round(d.p0[0] + dx), d.o.x), gs(Math.round(d.p0[1] + dy), d.o.y)].concat(Array.isArray(p) ? p.slice(2) : []);
    } else if (d.mode === 'move') {
      for (const it of d.items) {
        if (U.num(it.w.x, 0) !== it.x0 + dx) it.w.x = it.x0 + dx;
        if (U.num(it.w.y, 0) !== it.y0 + dy) it.w.y = it.y0 + dy;
        if (it.w.x === 0 && it.w.align === undefined) delete it.w.x;
        if (it.w.y === 0 && it.w.align === undefined) delete it.w.y;
      }
    } else {
      // e / s grow to the right and down; w / n move the left / top edge (the other edge stays where it is)
      const dir = d.dir || 'se', free = d.w.align === undefined || d.w.align === 'top_left';
      const gs = this.grid > 0 && !e.altKey && free ? v => this.snapGrid(v) : v => v;
      // (on a grid the moved edge goes to a line of it)
      // ... and then to an edge or the middle of a neighbour, or the edge of the parent, close by (as a move does; the
      // screen's edge was missed by 3 px: w 796). Alt: neither.
      const sn = free && !e.altKey && d.snap ? d.snap : null, tol = Math.min(5 / z, 4);           // (as a move)
      const near = (v, axis) => {
        if (!sn) return 0;
        let r = null;
        for (const o of sn.others) for (const c of axis ? [o.y, o.y + o.h / 2, o.y + o.h] : [o.x, o.x + o.w / 2, o.x + o.w]) {
          const dd = c - v; if (Math.abs(dd) <= tol && (r === null || Math.abs(dd) < Math.abs(r))) r = dd;
        }
        return r === null ? 0 : Math.round(r);
      };
      const bx = sn ? sn.box.x - d.x0 : 0, by = sn ? sn.box.y - d.y0 : 0;     // (model x -> where it is drawn in the parent)
      d.guide = sn ? { gx: null, gy: null } : null;
      if (dir.includes('e')) { let r = gs(d.x0 + d.w0 + dx); const c = near(r + bx, 0); if (c) { r += c; d.guide.gx = r + bx; } d.w.w = Math.max(4, r - d.x0); }
      if (dir.includes('s')) { let b = gs(d.y0 + d.h0 + dy); const c = near(b + by, 1); if (c) { b += c; d.guide.gy = b + by; } d.w.h = Math.max(4, b - d.y0); }
      if (dir.includes('w')) { let nx = gs(d.x0 + dx); const c = near(nx + bx, 0); if (c) { nx += c; d.guide.gx = nx + bx; } nx = Math.min(nx, d.x0 + d.w0 - 4); d.w.w = d.x0 + d.w0 - nx; d.w.x = nx; }
      if (dir.includes('n')) { let ny = gs(d.y0 + dy); const c = near(ny + by, 1); if (c) { ny += c; d.guide.gy = ny + by; } ny = Math.min(ny, d.y0 + d.h0 - 4); d.w.h = d.y0 + d.h0 - ny; d.w.y = ny; }
      // A widget placed from the right / bottom / middle of its parent: x / y are from there, so a bigger w alone moved
      // its left edge (the handle held stayed put and the other edge went). The edge held follows the mouse: x / y move
      // by the growth (by half of it from the middle).
      if (!free) {
        const al = String(d.w.align || '');
        const hx = /right/.test(al) ? 1 : /^(top_mid|bottom_mid|center)$/.test(al) ? 0.5 : 0;
        const vy = /^bottom/.test(al) ? 1 : /^(left_mid|right_mid|center)$/.test(al) ? 0.5 : 0;
        if (dir.includes('e') && hx) d.w.x = d.x0 + Math.round((d.w.w - d.w0) * hx);
        if (dir.includes('s') && vy) d.w.y = d.y0 + Math.round((d.w.h - d.h0) * vy);
      }
    }
    M.st.dirty = true;
    if (!d.raf) d.raf = requestAnimationFrame(() => {
      d.raf = 0; this.render(); App.status(); if (this.drag === d) this.guides(d);
      // the container it would go into, lit (after the drawing: the elements are new)
      if (d.mode === 'move' && this.drag === d) {
        d.drop = d.alt ? null : this.dropTarget(d);
        d.dropEl = d.drop ? this.root.querySelector('[data-path="' + U.pathStr(d.drop.path) + '"]') : null;
        if (d.dropEl) d.dropEl.classList.add('hd-drop');
        // and said in words, with the way out: Alt (nobody knew it)
        if (d.tip) { d.tip.remove(); d.tip = null; }
        if (d.dropEl) {
          const q = d.dropEl.getBoundingClientRect();
          d.tip = U.el('div', { class: 'hd-drop-tip' }, I18N.t(d.drop.path.length ? 'Into this panel (Alt: not)' : 'Onto the screen (Alt: not)'));
          document.body.append(d.tip);
          Object.assign(d.tip.style, { left: Math.max(0, q.left) + 'px', top: Math.max(0, q.top - 22) + 'px' });
        }
      }
    });
  },
  onUp(e) {
    const tp = this.tplPress; this.tplPress = null;
    if (tp && e && Math.hypot(e.clientX - tp.x, e.clientY - tp.y) < 4) App.toast(I18N.f('Part of the template "{0}": double-click to open it', tp.o.template), 2500);
    const d = this.drag; if (!d) return;
    this.drag = null;
    const ap = this.altPick; this.altPick = null;
    if (ap && !d.box && !d.moved && (d.mode === 'band' || d.mode === 'move' || d.mode === 'reorder')) { this.pickBelow(ap); return; }
    if (d.mode === 'band') {
      if (!d.box) { if (d.pick) App.select(d.pick); else if (d.click) { M.toggleSelect(d.click); App.selectionChanged(); } return; }
      d.box.remove();
      // the widgets of the screen (or of the panel it started on) that the rectangle touches
      const hit = [], cp = d.in || [], par = cp.length ? M.get(cp) : M.screen();
      ((par && par.children) || []).forEach((c, i) => {
        const el = this.root.querySelector('[data-path="' + U.pathStr(cp.concat(i)) + '"]'); if (!el) return;
        const r = this.clientBox(el, c);
        if (M.flag(c, 'locked')) return;
        if (r.width && r.height && r.left < d.x + d.w && r.right > d.x && r.top < d.y + d.h && r.bottom > d.y) hit.push(cp.concat(i));
      });
      // (with Ctrl / Shift: added to what was selected, when that is of the same parent - widgets of one parent only)
      const base = d.add ? M.selection().filter(p => p.length === cp.length + 1 && U.samePath(p.slice(0, -1), cp)) : [];
      const all = base.concat(hit.filter(h => !base.some(b => U.samePath(b, h))));
      if (all.length) { M.st.sel = all[0]; M.st.more = all.slice(1); App.selectionChanged(); }
      return;
    }
    if (d.mode === 'vertex') { if (d.moved) { M.fitPoints(d.w); App.refresh(); } return; }     // (the box takes the points in)
    if (d.mode === 'reorder') { this.reorderUp(d); return; }
    if (d.dropEl) d.dropEl.classList.remove('hd-drop');
    if (d.tip) { d.tip.remove(); d.tip = null; }
    if (d.mode === 'move' && d.moved && d.drop) this.dropInto(d);
    if (d.mode === 'move' && d.moved && d.triedPlace)
      App.toast(I18N.f('Its place follows the tag "{0}" while values are tried: the drag moved its place for when the tag has no value', d.triedPlace), 5000);
    if (d.moved) App.refresh();
    else if (d.inner) App.select(d.inner);            // a click inside the selected panel: the widget there
    else if (d.together) App.select(d.path);          // a plain click on one of several: just that one
  },
  // Reordering in a flex panel: the place among the others the pointer is at (along the row or the column), shown as
  // a line; on release the widget goes there. Out of the panel: it stays, and says how to take it out.
  reorderMove(d, e) {
    if (!d.moved && Math.hypot(e.clientX - d.sx, e.clientY - d.sy) < 4) return;
    d.moved = true;
    const cp = d.path.slice(0, -1), me = d.path[d.path.length - 1], col = /column/.test(d.flex), rev = /reverse/.test(d.flex);
    const pe = this.root.querySelector('[data-path="' + U.pathStr(cp) + '"]');
    const pr = pe && pe.getBoundingClientRect();
    d.out = !pr || e.clientX < pr.left || e.clientX > pr.right || e.clientY < pr.top || e.clientY > pr.bottom;
    // (not a keyboard: it is drawn over the screen where it is aligned, not in the row - its box says nothing of the order)
    const sibs = (M.get(cp).children || []).map((c, i) => ({ i, c, el: this.root.querySelector('[data-path="' + U.pathStr(cp.concat(i)) + '"]') }))
      .filter(s => s.i !== me && s.el && !(s.c && s.c.type === 'keyboard')).map(s => ({ i: s.i, r: s.el.getBoundingClientRect() }));
    if (d.line) { d.line.remove(); d.line = null; }
    if (d.out || !sibs.length) { d.to = null; return; }
    // the one nearest to the pointer, and before or after its middle (wrapped rows: the nearest in both directions)
    let best = null;
    for (const s of sibs) { const dist = Math.hypot(e.clientX - (s.r.left + s.r.width / 2), e.clientY - (s.r.top + s.r.height / 2)); if (!best || dist < best.dist) best = Object.assign({ dist }, s); }
    let after = col ? e.clientY > best.r.top + best.r.height / 2 : e.clientX > best.r.left + best.r.width / 2;
    if (rev) after = !after;
    let to = best.i + (after ? 1 : 0);
    if (to > me) to--;                                          // (counted without the one that moves)
    d.to = to;
    const r = best.r, edgeAfter = rev ? !after : after;
    d.line = U.el('div', { class: 'hd-insert' });
    document.body.append(d.line);
    Object.assign(d.line.style, col
      ? { left: r.left + 'px', width: r.width + 'px', top: (edgeAfter ? r.bottom + 1 : r.top - 3) + 'px', height: '2px' }
      : { top: r.top + 'px', height: r.height + 'px', left: (edgeAfter ? r.right + 1 : r.left - 3) + 'px', width: '2px' });
  },
  reorderUp(d) {
    if (d.line) d.line.remove();
    if (!d.moved) { if (d.inner) App.select(d.inner); return; }
    const me = d.path[d.path.length - 1];
    if (d.out) { App.toast(I18N.t('A widget in a panel with a layout keeps to it: take it out with ⇤ above the tree, or drag it in the tree'), 4500); return; }
    if (d.to !== null && d.to !== undefined && d.to !== me) { M.moveWidget(d.path, d.to - me); App.refresh(); }
  },
  // Dragging one widget: the container its middle is over (the screen, or a panel), when that is not
  // the one it is in now - it goes there on release (Alt: it does not). Only one it fits in, whole: a card
  // moved over another card of its size went into it (its middle was over it).
  dropTarget(d) {
    if (d.together || d.items.length !== 1 || (d.w.align !== undefined && d.w.align !== 'top_left')) return null;
    const el = this.root.querySelector('[data-path="' + U.pathStr(d.path) + '"]');
    if (!el) return null;
    const r = el.getBoundingClientRect(), cx = r.left + r.width / 2, cy = r.top + r.height / 2;
    for (const e of document.elementsFromPoint(cx, cy)) {
      if (!e.classList || !e.classList.contains('lv') || e.dataset.path === undefined) continue;
      const p = U.pathArr(e.dataset.path);
      if (p.length >= d.path.length && U.samePath(p.slice(0, d.path.length), d.path)) continue;   // itself, what is in it
      const w = M.get(p);
      if (p.length && (!M.isContainer(w) || M.flag(w, 'locked'))) continue;
      if (U.samePath(p, d.path.slice(0, -1))) return null;                 // where it is already
      const ce = e.querySelector(':scope > .lv-content') || e, q = ce.getBoundingClientRect();
      if (p.length && (r.left < q.left - 1 || r.top < q.top - 1 || r.right > q.right + 1 || r.bottom > q.bottom + 1)) continue;
      return { path: p, el: ce };
    }
    return null;
  },
  dropInto(d) {
    const t = d.drop, el = this.root.querySelector('[data-path="' + U.pathStr(d.path) + '"]');
    if (!el || !t.el.isConnected) return;
    const z = M.st.zoom, r = el.getBoundingClientRect(), o = t.el.getBoundingClientRect();
    M.moveWidgetInto(d.path, t.path, (r.left - o.left) / z, (r.top - o.top) / z);
  },
});
