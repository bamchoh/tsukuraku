// Canvas, continued: the mouse - select, drag to move and resize, snapping and guides, drop from
// the palette and into containers. Loaded after canvas.js.
'use strict';

Object.assign(Canvas, {
  // ---- mouse -------------------------------------------------------------
  widgetAt(target) { const el = target.closest ? target.closest('.lv') : null; return el ? U.pathArr(el.dataset.path) : null; },
  onDown(e) {
    if (e.button !== 0) return;
    const z = M.st.zoom;
    if (e.target.classList.contains('hd-rs')) {
      const path = U.pathArr(e.target.parentElement.dataset.hpath), w = M.get(path);
      const el = this.root.querySelector('[data-path="' + e.target.parentElement.dataset.hpath + '"]');
      if (!el || !w) return;
      this.drag = { mode: 'resize', dir: e.target.dataset.dir || 'se', path, w, sx: e.clientX, sy: e.clientY, w0: el.offsetWidth, h0: el.offsetHeight,
                    x0: U.num(w.x, 0), y0: U.num(w.y, 0), pushed: false };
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
    const path = this.widgetAt(e.target);
    if (!path) return;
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
    // Ctrl / Shift + click: several widgets (of one parent) at once
    if ((e.ctrlKey || e.shiftKey || e.metaKey) && path.length) { M.toggleSelect(path); App.selectionChanged(); e.preventDefault(); return; }
    // a click on one of several selected widgets keeps them selected, so that they can be dragged together
    const sels = M.selection(), together = sels.length > 1 && sels.some(p => U.samePath(p, path));
    if (!together) App.select(path);
    // on the screen's background: drag a rectangle around the widgets to select
    if (!path.length) { this.drag = { mode: 'band', sx: e.clientX, sy: e.clientY }; e.preventDefault(); return; }
    const parent = M.parent(path), w = M.get(path);
    if (!w || (parent && parent.flex)) return;
    if ((together ? sels : [path]).some(p => M.flag(M.get(p), 'locked'))) return;      // locked: stays where it is
    const items = (together ? sels : [path]).map(p => { const it = M.get(p); return { w: it, x0: U.num(it.x, 0), y0: U.num(it.y, 0) }; });
    this.drag = { mode: 'move', path, w, items, together, sx: e.clientX, sy: e.clientY, pushed: false, moved: false, snap: this.snapInfo(together ? sels : [path]) };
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
    const into = at.length && !M.isContainer(w0) ? cp : at;                       // dropped on a widget: next to it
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
  // where a widget is drawn, in screen pixels relative to its parent's content (for lining up)
  rect(path) {
    const el = this.root.querySelector('[data-path="' + U.pathStr(path) + '"]');
    if (!el) return null;
    const op = el.offsetParent, z = M.st.zoom || 1;
    if (!op) return { x: el.offsetLeft, y: el.offsetTop, w: el.offsetWidth, h: el.offsetHeight };
    // (from the drawn boxes: a widget placed by "align" is drawn with a translate, which offsetLeft does not see)
    const r = el.getBoundingClientRect(), o = op.getBoundingClientRect();
    return { x: Math.round((r.left - o.left) / z - op.clientLeft), y: Math.round((r.top - o.top) / z - op.clientTop), w: el.offsetWidth, h: el.offsetHeight };
  },
  onMove(e) {
    const d = this.drag; if (!d) return;
    if (d.mode === 'band') {
      if (!d.box && Math.abs(e.clientX - d.sx) + Math.abs(e.clientY - d.sy) < 4) return;
      if (!d.box) { d.box = U.el('div', { class: 'hd-band' }); document.body.append(d.box); }
      d.x = Math.min(d.sx, e.clientX); d.y = Math.min(d.sy, e.clientY); d.w = Math.abs(e.clientX - d.sx); d.h = Math.abs(e.clientY - d.sy);
      Object.assign(d.box.style, { left: d.x + 'px', top: d.y + 'px', width: d.w + 'px', height: d.h + 'px' });
      return;
    }
    const z = M.st.zoom;
    d.alt = e.altKey;
    let dx = Math.round((e.clientX - d.sx) / z), dy = Math.round((e.clientY - d.sy) / z);
    if (!dx && !dy) return;
    d.guide = null;
    if (d.mode === 'move' && d.snap && !e.altKey) {            // Alt: move freely
      // to the grid first; an edge of another widget close by wins over it
      if (this.grid > 0) { dx = this.snapGrid(d.snap.box.x + dx) - d.snap.box.x; dy = this.snapGrid(d.snap.box.y + dy) - d.snap.box.y; }
      const s = M.snap({ x: d.snap.box.x + dx, y: d.snap.box.y + dy, w: d.snap.box.w, h: d.snap.box.h }, d.snap.others, 5 / z);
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
      if (dir.includes('e')) d.w.w = Math.max(4, gs(d.x0 + d.w0 + dx) - d.x0);
      if (dir.includes('s')) d.w.h = Math.max(4, gs(d.y0 + d.h0 + dy) - d.y0);
      if (dir.includes('w')) { const nx = Math.min(gs(d.x0 + dx), d.x0 + d.w0 - 4); d.w.w = d.x0 + d.w0 - nx; d.w.x = nx; }
      if (dir.includes('n')) { const ny = Math.min(gs(d.y0 + dy), d.y0 + d.h0 - 4); d.w.h = d.y0 + d.h0 - ny; d.w.y = ny; }
    }
    M.st.dirty = true;
    if (!d.raf) d.raf = requestAnimationFrame(() => {
      d.raf = 0; this.render(); if (this.drag === d) this.guides(d); App.status();
      // the container it would go into, lit (after the drawing: the elements are new)
      if (d.mode === 'move' && this.drag === d) {
        d.drop = d.alt ? null : this.dropTarget(d);
        d.dropEl = d.drop ? this.root.querySelector('[data-path="' + U.pathStr(d.drop.path) + '"]') : null;
        if (d.dropEl) d.dropEl.classList.add('hd-drop');
      }
    });
  },
  onUp() {
    const d = this.drag; if (!d) return;
    this.drag = null;
    if (d.mode === 'band') {
      if (!d.box) return;
      d.box.remove();
      // the widgets of the screen that the rectangle touches
      const hit = [];
      ((M.screen() && M.screen().children) || []).forEach((c, i) => {
        const el = this.root.querySelector('[data-path="' + i + '"]'); if (!el) return;
        const r = el.getBoundingClientRect();
        if (M.flag(c, 'locked')) return;
        if (r.width && r.height && r.left < d.x + d.w && r.right > d.x && r.top < d.y + d.h && r.bottom > d.y) hit.push([i]);
      });
      if (hit.length) { M.st.sel = hit[0]; M.st.more = hit.slice(1); App.selectionChanged(); }
      return;
    }
    if (d.mode === 'vertex') { if (d.moved) { M.fitPoints(d.w); App.refresh(); } return; }     // (the box takes the points in)
    if (d.dropEl) d.dropEl.classList.remove('hd-drop');
    if (d.mode === 'move' && d.moved && d.drop) this.dropInto(d);
    if (d.moved) App.refresh();
    else if (d.together) App.select(d.path);          // a plain click on one of several: just that one
  },
  // Dragging one widget: the container its middle is over (the screen, or a panel), when that is not
  // the one it is in now - it goes there on release (Alt: it does not).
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
      return { path: p, el: e.querySelector(':scope > .lv-content') || e };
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
