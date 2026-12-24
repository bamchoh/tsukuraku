// Canvas, continued: the drawing of each widget type (w_<type>) and build(), which calls them.
// A new widget type gets its w_<type> here. Loaded after canvas.js.
'use strict';

Object.assign(Canvas, {
  // ---- widgets -----------------------------------------------------------
  build(w, path, th, parentFlex) {
    const type = w.type || 'panel';
    const el = U.el('div', { class: 'lv lv-' + type, dataset: { path: U.pathStr(path) } });
    const also = !U.samePath(M.st.sel, path) && (M.st.more || []).some(p => U.samePath(p, path)) && M.selection().some(p => U.samePath(p, path));
    if (U.samePath(M.st.sel, path)) el.classList.add('hd-selected');
    else if (also) el.classList.add('hd-selected', 'hd-also');
    if (w.hidden) el.classList.add('lv-hidden');
    // designer-only marks: a locked widget lets clicks through, a hidden one is not drawn (unless it is selected)
    if (M.flag(w, 'locked')) el.classList.add('hd-locked');
    if (M.flag(w, 'hidden') && !el.classList.contains('hd-selected')) el.classList.add('hd-ghost');
    if (w.disabled) el.classList.add('lv-disabled');
    if (!this.condVisible(w)) el.classList.add('lv-cond-hidden');
    this.place(el, w, parentFlex);
    const st = this.style(w);
    const fn = this['w_' + type] || this.w_panel;
    fn.call(this, el, w, st, th, path);
    this.applyStyle(el, st, th, {});
    this.applyBound(el, w);
    // Handles to resize: the corners and the sides, as M.resizeDirs says (a child of a flex panel: the right and the
    // bottom ones - it had none, and a drag from its edge selected its neighbours)
    if (U.samePath(M.st.sel, path) && M.selection().length < 2) {
      const dirs = M.resizeDirs(w, parentFlex);                                         // (locked: none)
      if (dirs) {
        const flex = !!parentFlex && w.type !== 'keyboard', free = !flex && (w.align === undefined || w.align === 'top_left');
        // a line or a polygon: its points get handles of their own, to drag (#622)
        this.handleFor = { el, free, flex, dirs, points: free && M.hasPoints(w) ? this.shapePoints(w) : null };
      }
    }
    return el;
  },

  w_panel(el, w, st, th, path) {
    el.classList.add('lv-card');
    // "overflow": N (#487): the children show up to N px outside the panel, as the runtime draws them; beyond it cut
    const n = U.num(w.overflow, 0);
    if (n) { el.style.overflow = 'visible'; el.style.clipPath = 'inset(-' + Math.min(1024, Math.max(1, Math.trunc(n))) + 'px)'; }
    const c = this.container(el, w, th, 14);
    (w.children || []).forEach((ch, i) => c.append(this.build(ch, path.concat(i), th, w.flex ? w : null)));
  },
  w_container(el, w, st, th, path) { this.w_panel(el, w, st, th, path); },
  w_obj(el, w, st, th, path) { this.w_panel(el, w, st, th, path); },

  labelText(w) {
    if (w.text !== undefined && w.text !== null && !w.bind) return String(M.resolveText(w.text));
    const b = w.bind;
    { const tt = this.triedText(typeof b === 'string' ? b : b && b.text); if (tt !== null) return tt; }
    if (typeof b === 'string') return '{' + b + '}';
    if (b && typeof b === 'object' && b.text !== undefined) {
      const t = b.text;
      if (typeof t === 'string') return '{' + t + '}';
      if (t && t.format) return t.format.replace(/%%/g, '\u0000').replace(/%[-+ 0#]*\d*(?:\.\d+)?(hh|h|ll|l|L|z)?[diouxX]/g, '0')
        .replace(/%[-+ 0#]*\d*(?:\.\d+)?(hh|h|ll|l|L|z)?[fFeEgG]/g, '0.0').replace(/%[-+ 0#]*\d*(?:\.\d+)?s/g, '{' + (t.tag || '') + '}').replace(/\u0000/g, '%');
      if (t && t.tag) return '{' + t.tag + '}';
    }
    return w.text !== undefined ? String(M.resolveText(w.text)) : 'Label';
  },
  w_label(el, w, st) {
    el.textContent = this.labelText(w);
    el.style.whiteSpace = (w.w !== undefined && w.long_mode !== 'scroll' && w.long_mode !== 'circular') ? 'pre-wrap' : 'pre';
    if (w.long_mode === 'dots' || w.long_mode === 'clip') { el.style.overflow = 'hidden'; el.style.textOverflow = w.long_mode === 'dots' ? 'ellipsis' : 'clip'; el.style.whiteSpace = 'nowrap'; }
  },
  w_button(el, w, st, th, path) {
    // (its text: written, or bound as a text; a button bound only by a colour has none - it showed "Label")
    const bindsText = typeof w.bind === 'string' || (w.bind && typeof w.bind === 'object' && w.bind.text !== undefined);
    const lbl = U.el('span', { class: 'lv-btn-label' }, w.text !== undefined ? String(M.resolveText(w.text)) : (bindsText ? this.labelText(w) : ''));
    if (w.style_label) this.applyStyle(lbl, w.style_label, th, {});
    el.append(lbl);
    // what a button holds (an icon and a label of a navigation button) is drawn, and can be selected
    if (Array.isArray(w.children) && w.children.length) {
      const c = this.container(el, w, th, 0);
      c.classList.add('lv-btn-content');
      w.children.forEach((ch, i) => c.append(this.build(ch, path.concat(i), th, w.flex ? w : null)));
    }
    if (w.checked) el.classList.add('lv-checked');
  },
  w_switch(el, w) { el.append(U.el('div', { class: 'lv-knob' })); if (w.checked) el.classList.add('lv-checked'); },
  w_checkbox(el, w) {
    el.append(U.el('div', { class: 'lv-box' + (w.checked ? ' lv-checked' : '') }, w.checked ? '✓' : ''), U.el('span', null, w.text !== undefined ? String(M.resolveText(w.text)) : 'Check'));
  },
  // The number a widget bound by "value" shows, as on the device: the tag's value tried, else its init (0 with none),
  // * scale + offset. undefined: not bound, or to a tag the project does not have.
  boundNumber(w) {
    const tag = this.bindTag(w, 'value'); if (!tag) return undefined;
    const v = this.tagInit(tag); if (v === undefined) return undefined;
    const cfg = w.bind && typeof w.bind === 'object' && typeof w.bind.value === 'object' ? w.bind.value : {};
    const n = (typeof v === 'boolean' ? (v ? 1 : 0) : Number(v)) * U.num(cfg.scale, 1) + U.num(cfg.offset, 0);
    return isNaN(n) ? undefined : n;
  },
  // (bound: the tag's value; not bound: its "value", else its minimum - the device starts at 0, not at the 40 % drawn)
  ratio(w) {
    const mn = U.num(w.min, 0), mx = U.num(w.max, 100), tv = this.boundNumber(w);
    const v = tv !== undefined ? tv : U.num(w.value, mn); return mx === mn ? 0 : Math.max(0, Math.min(1, (v - mn) / (mx - mn))); },
  // taller than wide: LVGL fills it from the bottom (a tank level was drawn as a stripe on its left)
  vertical(w) { const ww = Number(w.w), hh = Number(w.h); return isFinite(ww) && isFinite(hh) && hh > ww; },
  w_bar(el, w, st, th) {
    const ind = U.el('div', { class: 'lv-ind' }), v = this.vertical(w);
    if (v) { el.classList.add('lv-vert'); ind.style.height = (this.ratio(w) * 100) + '%'; } else ind.style.width = (this.ratio(w) * 100) + '%';
    if (w.style_indicator) this.applyStyle(ind, w.style_indicator, th, {});
    el.append(ind);
  },
  w_slider(el, w, st, th) {
    const r = this.ratio(w), v = this.vertical(w);
    const ind = U.el('div', { class: 'lv-ind' }), knob = U.el('div', { class: 'lv-knob' });
    if (v) { el.classList.add('lv-vert'); ind.style.height = (r * 100) + '%'; knob.style.bottom = 'calc(' + (r * 100) + '% - 10px)'; }
    else { ind.style.width = (r * 100) + '%'; knob.style.left = 'calc(' + (r * 100) + '% - 10px)'; }
    if (w.style_indicator) this.applyStyle(ind, w.style_indicator, th, {});
    if (w.style_knob) this.applyStyle(knob, w.style_knob, th, {});
    el.append(ind, knob);
  },
  arcPath(cx, cy, r, a0, a1) {
    const rad = d => d * Math.PI / 180;
    let sweep = ((a1 - a0) % 360 + 360) % 360; if (sweep === 0 && a1 !== a0) sweep = 360;
    if (sweep >= 360) sweep = 359.99;
    const x0 = cx + r * Math.cos(rad(a0)), y0 = cy + r * Math.sin(rad(a0));
    const x1 = cx + r * Math.cos(rad(a0 + sweep)), y1 = cy + r * Math.sin(rad(a0 + sweep));
    return 'M' + x0.toFixed(2) + ' ' + y0.toFixed(2) + ' A' + r + ' ' + r + ' 0 ' + (sweep > 180 ? 1 : 0) + ' 1 ' + x1.toFixed(2) + ' ' + y1.toFixed(2);
  },
  w_arc(el, w, st, th) {
    const a0 = U.num(w.start_angle, 135), a1 = U.num(w.end_angle, 45), rot = U.num(w.rotation, 0);
    const width = U.num(st.arc_width, 10);
    const indSt = w.style_indicator || {};
    const indW = U.num(indSt.arc_width, width);
    const svg = U.svg('svg', { viewBox: '0 0 100 100', preserveAspectRatio: 'none', class: 'lv-svg' });
    const r = 50 - Math.max(width, indW) / 2 * (100 / Math.max(U.num(w.w, 130), 1));
    const sweep = ((a1 - a0) % 360 + 360) % 360 || 360;
    svg.append(U.svg('path', { d: this.arcPath(50, 50, r, a0 + rot, a0 + rot + sweep), fill: 'none', stroke: U.cssColor(st.arc_color, th.grey), 'stroke-width': width, 'vector-effect': 'non-scaling-stroke', 'stroke-linecap': 'round' }));
    svg.append(U.svg('path', { d: this.arcPath(50, 50, r, a0 + rot, a0 + rot + sweep * this.ratio(w)), fill: 'none', stroke: U.cssColor(indSt.arc_color, th.primary), 'stroke-width': indW, 'vector-effect': 'non-scaling-stroke', 'stroke-linecap': 'round' }));
    el.append(svg);
    if (w.adjustable !== false) {
      const ang = (a0 + rot + sweep * this.ratio(w)) * Math.PI / 180;
      const knob = U.el('div', { class: 'lv-knob' });
      knob.style.left = 'calc(' + (50 + r * Math.cos(ang)) + '% - 9px)'; knob.style.top = 'calc(' + (50 + r * Math.sin(ang)) + '% - 9px)';
      if (w.style_knob) this.applyStyle(knob, w.style_knob, th, {});
      el.append(knob);
    }
  },
  w_led(el, w, st, th) {
    const c = U.cssColor(w.color, th.primary);
    el.style.background = c; el.style.boxShadow = '0 0 8px ' + c;
    // on as the device starts it: bound, by the tag's value (tried, else its init); else by "on" (none: off)
    const b = w.bind, cfg = typeof b === 'string' ? b : b && typeof b === 'object' ? (b.on !== undefined ? b.on : b.checked) : undefined;
    const lit = cfg !== undefined ? this.condValue(cfg) : w.on === true;
    if (!lit) { el.style.opacity = 0.35; el.style.boxShadow = 'none'; }
  },
  w_dropdown(el, w) {
    const opts = (Array.isArray(w.options) ? w.options : String(w.options || '').split('\n')).map(o => M.resolveText(o));
    el.append(U.el('span', { class: 'lv-grow' }, opts[U.num(w.selected, 0)] || ''), U.el('span', null, '▾'));
  },
  w_roller(el, w, st, th) {
    const opts = (Array.isArray(w.options) ? w.options : String(w.options || '').split('\n')).map(o => M.resolveText(o));
    const rows = Math.max(1, U.num(w.visible_rows, 3)), sel = U.num(w.selected, 0);
    for (let i = 0; i < rows; i++) {
      const idx = sel - Math.floor(rows / 2) + i;
      const row = U.el('div', { class: 'lv-row' + (idx === sel ? ' lv-sel' : '') }, opts[((idx % opts.length) + opts.length) % opts.length] || '');
      if (idx === sel && w.style_selected) this.applyStyle(row, w.style_selected, th, {});
      el.append(row);
    }
  },
  w_textarea(el, w) {
    const txt = w.text ? String(w.text) : '';
    el.append(U.el('span', { class: txt ? '' : 'lv-placeholder' }, txt || w.placeholder || ''));
    if (w.one_line) el.classList.add('lv-oneline');
  },
  // data displays (textarea based): one line, dashed border while display-only; one that takes input gets a small pen in
  // its corner (the designer's mark only: the device draws both alike, and a setpoint looked like a display - round 6 M10)
  bindTag(w, kind) {
    const b = w.bind;
    if (typeof b === 'string') return b;
    if (b && typeof b === 'object' && b[kind] !== undefined) return typeof b[kind] === 'string' ? b[kind] : (b[kind].tag || '');
    return '';
  },
  fmtSample(fmt) {
    return String(fmt).replace(/%%/g, '\u0000').replace(/%[-+ 0#]*\d*(?:\.\d+)?(hh|h|ll|l|L|z)?[diouxX]/g, '0')
      .replace(/%[-+ 0#]*\d*(?:\.(\d+))?(hh|h|ll|l|L|z)?[fFeEgG]/g, (m, prec) => (0).toFixed(prec === undefined ? 1 : Number(prec)))
      .replace(/%[-+ 0#]*\d*(?:\.\d+)?s/g, '0').replace(/\u0000/g, '%');
  },
  dataDisplay(el, w, body, input) {
    el.classList.add('lv-textarea', 'lv-oneline', 'lv-data');
    el.classList.add(input ? 'lv-input' : 'lv-readonly');
    el.append(body);
  },
  w_numeric_display(el, w) {
    const fmt = w.format || (w.decimals !== undefined ? '%.' + w.decimals + 'f' : '%s');
    // (bound: the tag's value tried, else its init - "0.0" was shown for a tag that starts at 35)
    const tag = this.bindTag(w, 'value'), tv = this.boundNumber(w);
    const text = (tv !== undefined ? this.fmtValue(fmt, tv)
      : tag ? this.fmtSample(fmt) : (w.text || this.fmtSample(fmt))) + (w.unit || '');
    this.dataDisplay(el, w, U.el('span', { class: 'lv-grow lv-num', title: tag ? '{' + tag + '}' : '' }, text), !!w.input);
  },
  w_text_display(el, w) {
    const tag = this.bindTag(w, 'text'), tt = tag ? this.triedText(w.bind.text !== undefined ? w.bind.text : tag) : null;
    const txt = tt !== null ? tt : w.text ? String(w.text) : (tag ? '{' + tag + '}' : '');
    this.dataDisplay(el, w, U.el('span', { class: 'lv-grow' + (txt ? '' : ' lv-placeholder') }, txt || w.placeholder || ''), !!w.input);
  },
  w_password_display(el, w) {
    const n = Math.min(U.num(w.max_length, 6) || 6, 12);
    this.dataDisplay(el, w, U.el('span', { class: 'lv-grow' }, '\u2022'.repeat(n)), w.input !== false);
  },
  // "pivot_x" / "pivot_y" as a CSS transform-origin: a number is px, "30%" a percent; anything else (or none): the
  // centre, as the runtime (src/ui_style.cpp parse_pivot, also its limits)
  pivot(v) {
    if (typeof v === 'number' && Number.isFinite(v)) return Math.max(-10000, Math.min(10000, Math.round(v))) + 'px';
    const m = typeof v === 'string' && /^\s*([-+]?(\d+\.?\d*|\.\d+)([eE][-+]?\d+)?)%$/.exec(v);
    return m ? Math.max(-1000, Math.min(1000, Math.round(parseFloat(m[1])))) + '%' : '50%';
  },
  w_image(el, w) {
    const url = w.src ? U.projectFileUrl(M.st.dir, w.src) : '';                // ('' for a file outside the project: not shown, as on the device)
    if (url) {
      const img = U.el('img', { src: url, draggable: false });
      // "fit": the picture fills the widget's own w / h
      if (w.fit === 'contain' || w.fit === 'stretch' || w.fit === 'center') {
        Object.assign(img.style, { width: '100%', height: '100%', objectFit: w.fit === 'contain' ? 'contain' : w.fit === 'stretch' ? 'fill' : 'none' });
      } else if (w.fit === 'tile') {
        Object.assign(el.style, { backgroundImage: 'url("' + img.src + '")', backgroundRepeat: 'repeat' });
        return;
      }
      if (w.zoom) img.style.transform = 'scale(' + w.zoom + ')';
      if (w.rotation) img.style.transform = (img.style.transform || '') + ' rotate(' + w.rotation + 'deg)';
      // the point it turns around (as the runtime: px or a percent of the picture; else its centre)
      if (w.zoom || w.rotation) img.style.transformOrigin = this.pivot(w.pivot_x) + ' ' + this.pivot(w.pivot_y);
      el.append(img);
    } else el.append(U.el('div', { class: 'lv-img-ph' }, w.src || 'image'));
  },
  w_chart(el, w, st, th) {
    const svg = U.svg('svg', { viewBox: '0 0 100 100', preserveAspectRatio: 'none', class: 'lv-svg' });
    const line = U.cssColor(st.line_color, th.border);
    // (0 .. 255, as the runtime takes them: a number typed too long - 9000001 - drew millions of lines and the designer stood still)
    const div = (v, d) => Math.min(255, Math.max(0, Math.round(U.num(v, d))));
    const hd = div(w.hdiv, 3), vd = div(w.vdiv, 5);
    for (let i = 0; i < hd; i++) { const y = hd === 1 ? 50 : (i / (hd - 1)) * 100; svg.append(U.svg('line', { x1: 0, y1: y, x2: 100, y2: y, stroke: line, 'stroke-width': 1, 'vector-effect': 'non-scaling-stroke' })); }
    for (let i = 0; i < vd; i++) { const x = vd === 1 ? 50 : (i / (vd - 1)) * 100; svg.append(U.svg('line', { x1: x, y1: 0, x2: x, y2: 100, stroke: line, 'stroke-width': 1, 'vector-effect': 'non-scaling-stroke' })); }
    (w.series || []).forEach((s, k) => {
      const pts = [];
      for (let i = 0; i <= 20; i++) { const x = i * 5; const y = 50 - 30 * Math.sin((i / 20) * Math.PI * 2 + k * 1.3) * (1 - k * 0.3); pts.push(x + ',' + y.toFixed(1)); }
      const col = U.cssColor(s.color, k ? th.secondary : th.primary);
      if (w.chart_type === 'bar') pts.forEach((p, i) => { if (i % 2) return; const [x, y] = p.split(','); svg.append(U.svg('rect', { x: +x - 1.5 + k * 1.5, y, width: 1.5, height: 100 - y, fill: col })); });
      else svg.append(U.svg('polyline', { points: pts.join(' '), fill: 'none', stroke: col, 'stroke-width': 2, 'vector-effect': 'non-scaling-stroke' }));
    });
    el.append(svg);
  },
  w_spinner(el, w, st, th) {
    const svg = U.svg('svg', { viewBox: '0 0 100 100', class: 'lv-svg' });
    const width = U.num(st.arc_width, 10);
    svg.append(U.svg('circle', { cx: 50, cy: 50, r: 45, fill: 'none', stroke: U.cssColor(st.arc_color, th.grey), 'stroke-width': width }));
    svg.append(U.svg('path', { d: this.arcPath(50, 50, 45, 0, U.num(w.angle, 60)), fill: 'none', stroke: U.cssColor((w.style_indicator || {}).arc_color, th.primary), 'stroke-width': width, 'stroke-linecap': 'round' }));
    el.append(svg);
  },
  // the letter keys: shift on the left of the bottom letter row, no Close key, and the bottom row is "left, space, right,
  // OK". (The band of the open keyboard - name, value, cross - is not in its h: placeKeyboardBand draws it on top.)
  w_keyboard(el) {
    for (const row of ['1234567890', 'qwertyuiop', 'asdfghjkl']) {
      const r = U.el('div', { class: 'lv-kbrow' });
      for (const ch of row) r.append(U.el('div', { class: 'lv-key' }, ch));
      el.append(r);
    }
    const z = U.el('div', { class: 'lv-kbrow' }, U.el('div', { class: 'lv-key lv-key-shift' }, '⇧'));
    for (const ch of 'zxcvbnm') z.append(U.el('div', { class: 'lv-key' }, ch));
    z.append(U.el('div', { class: 'lv-key' }, '⌫'));
    el.append(z);
    const last = U.el('div', { class: 'lv-kbrow' }, U.el('div', { class: 'lv-key' }, '◀'), U.el('div', { class: 'lv-key lv-key-wide' }, 'space'), U.el('div', { class: 'lv-key' }, '▶'), U.el('div', { class: 'lv-key' }, 'OK'));
    el.append(last);
  },
  // a trend: sample lines in the colours the device uses, the window and the legend
  TREND_COLORS: ['#2196f3', '#ff9800', '#4caf50', '#e91e63', '#9c27b0', '#009688', '#ffc107', '#f44336'],
  w_trend(el, w) {
    const p = M.st.project, g = ((p && p.data_log && p.data_log.groups) || []).find(x => x.name === w.group);
    const list = (Array.isArray(w.tags) && w.tags.length ? w.tags : (g && g.tags) || []).slice(0, 8)
      .map((t, i) => typeof t === 'string' ? { tag: t, color: this.TREND_COLORS[i % 8] } : { tag: t.tag, color: t.color || this.TREND_COLORS[i % 8] });
    const range = U.num(w.range_s, 3600), span = range >= 86400 ? (range / 86400) + ' d' : range >= 3600 ? (range / 3600) + ' h' : (range / 60) + ' min';
    el.append(U.el('div', null, g ? (w.group + '  ·  ' + span + (w.labels && w.labels.live === '' ? '' : '  (' + String(M.resolveText((w.labels && w.labels.live) || 'live')) + ')')) : (w.group ? I18N.f('no data log group "{0}"', w.group) : I18N.t('no data log group chosen'))));
    const W = 300, H = 100, svg = U.svg('svg', { class: 'lv-tr-svg', viewBox: '0 0 ' + W + ' ' + H, preserveAspectRatio: 'none' });
    for (let i = 1; i < 5; i++) svg.append(U.svg('line', { x1: 0, x2: W, y1: i * H / 5, y2: i * H / 5, stroke: 'rgba(158,158,158,.25)', 'stroke-width': 0.5 }));
    list.forEach((t, k) => {
      let d = '';
      for (let x = 0; x <= W; x += 5) d += (x ? 'L' : 'M') + x + ',' + (H / 2 + Math.sin(x / 25 + k * 1.7) * (H / 3 - k * 6)).toFixed(1);
      svg.append(U.svg('path', { d, fill: 'none', stroke: t.color, 'stroke-width': 1.5, 'vector-effect': 'non-scaling-stroke' }));
    });
    // the limits, dashed: at their value where min and max are set, else with what is between them in the middle
    const lims = (Array.isArray(w.limits) ? w.limits : []).filter(l => l && typeof l.value === 'number').slice(0, 8), vals = lims.map(l => l.value);
    let lo = w.min, hi = w.max;
    if (!(typeof lo === 'number' && typeof hi === 'number' && hi > lo)) {
      const a = Math.min(...vals), b = Math.max(...vals), room = (b - a || 2) / 2;
      lo = a - room; hi = b + room;
    }
    const box = U.el('div', { class: 'lv-tr-box' }, svg);
    for (const l of lims.filter(l => l.value >= lo && l.value <= hi)) {
      const at = (hi - l.value) / (hi - lo), c = l.color || '#ffc107';
      box.append(U.el('div', { class: 'lv-tr-limit' + (at < 0.15 ? ' below' : ''), style: { top: (at * 100).toFixed(2) + '%', borderColor: c, color: c } }, U.el('span', null, document.createTextNode(String(M.resolveText(l.label || String(l.value)))))));
    }
    el.append(box);
    el.append(U.el('div', { class: 'lv-rt-foot' }, ...['◀', '▶', '−', '+'].map(s => U.el('span', { class: 'lv-al-btn' }, s)),
      U.el('span', { class: 'lv-al-btn', style: { background: '#ff9800', width: 'auto', padding: '0 14px' } }, (w.labels && w.labels.now) || 'Now'),
      ...list.map(t => U.el('span', { style: { color: t.color, alignSelf: 'center' } }, t.tag))));
  },

  // a bar chart: sample bars with the times under them (the data log is read on the device)
  w_bar_chart(el, w) {
    const p = M.st.project, g = ((p && p.data_log && p.data_log.groups) || []).find(x => x.name === w.group);
    const n = Math.max(1, Math.min(48, U.num(w.bars, 12))), bs = U.num(w.bucket_s, 3600), color = w.color || '#2196f3';
    el.style.display = 'flex'; el.style.gap = '6px'; el.style.alignItems = 'stretch';
    if (!g) { el.append(U.el('div', null, (w.group ? I18N.f('no data log group "{0}"', w.group) : I18N.t('no data log group chosen')))); return; }
    const now = new Date(), start = w.start === 'day' ? 0 : now.getHours() - n + 1;
    for (let i = 0; i < n; i++) {
      const v = Math.round(40 + 35 * Math.sin(i * 0.9) + 20 * ((i * 7) % 3)), h = Math.max(4, Math.min(100, v));
      const t = bs >= 86400 ? (i + 1) + '' : bs >= 3600 ? String(((start + i) % 24 + 24) % 24).padStart(2, '0') : String(i * bs / 60);
      el.append(U.el('div', { style: { flex: '1', display: 'flex', flexDirection: 'column', alignItems: 'center', gap: '2px', minWidth: '0' } },
        U.el('div', { style: { fontSize: '.85em' } }, w.show_values === false ? '' : String(v)),
        U.el('div', { style: { flex: '1', width: '100%', display: 'flex', alignItems: 'flex-end', justifyContent: 'center', position: 'relative' } },
          U.el('div', { style: { width: '70%', height: h + '%', background: color, borderRadius: '2px' } }),
          w.target !== undefined && w.target !== '' ? U.el('div', { style: { position: 'absolute', left: 0, right: 0, bottom: '80%', height: '2px', background: w.target_color || '#ffc107' } }) : null),
        U.el('div', { style: { opacity: '.7', fontSize: '.85em' } }, t)));
    }
  },

  // the book's own recipes as the device will show them (current values: from the tags' init)
  w_recipe_table(el, w) {
    const b = M.recipeBooks().find(x => x.name === w.book);
    const list = U.el('div', { class: 'lv-rt-list' }), right = U.el('div', { class: 'lv-rt-right' });
    el.append(list, right);
    if (!b) { right.append(U.el('div', { class: 'lv-al-empty' }, "no recipe book '" + (w.book || '') + "'")); return; }
    const recs = Array.isArray(b.recipes) ? b.recipes : [], sel = recs[0];
    recs.slice(0, 8).forEach((r, i) => list.append(U.el('div', { class: 'lv-rt-item' + (i === 0 ? ' sel' : '') }, r.name)));
    right.append(U.el('div', null, sel ? sel.name : '-'));
    const h = Math.max(24, U.num(w.row_height, 40));
    const table = U.el('div', { class: 'lv-rt-rows' }, U.el('div', { class: 'lv-rt-row head' }, U.el('span', null, 'Item'), U.el('span', null, 'Recipe'), U.el('span', null, 'Current')));
    for (const item of M.itemTags(b).slice(0, 10)) {
      const t = ((M.st.project && M.st.project.tags) || []).find(x => x.name === item) || {};
      const cur = t.init === undefined ? (t.type === 'string' ? '' : t.type === 'bool' ? 'false' : '0') : String(t.init);
      const val = sel && sel.values && sel.values[item] !== undefined ? String(sel.values[item]) : '-';
      const differs = val !== '-' && val !== cur;
      table.append(U.el('div', { class: 'lv-rt-row', style: { height: h + 'px' } }, U.el('span', null, item),
        U.el('span', { class: differs ? 'diff' : '' }, (differs ? '* ' : '') + val), U.el('span', null, cur)));
    }
    right.append(table, U.el('div', { class: 'lv-rt-foot' }, U.el('span', { class: 'lv-al-btn lv-rt-write' }, 'Write'), U.el('span', { class: 'lv-al-btn' }, 'Read current'),
      U.el('span', { class: 'lv-al-btn' }, 'Save as'), U.el('span', { class: 'lv-al-btn lv-rt-del' }, 'Delete')));
  },

  // ---- alarms: drawn with the project's own alarm definitions as samples
  ALARM_COLORS: { critical: '#f44336', error: '#f44336', alarm: '#f44336', warning: '#ffa000', info: '#2196f3' },
  alarmColor(sev) { return this.ALARM_COLORS[String(sev || '').toLowerCase()] || '#9e9e9e'; },
  // (while values are tried: the alarms whose condition holds with them - none, none shown; it showed a sample always,
  // and a tank level tried at 95 changed nothing)
  alarmSamples() {
    const items = ((M.st.project && M.st.project.alarms && M.st.project.alarms.items) || []).filter(a => a && a.name);
    if (this.trial) return items.filter(a => this.alarmOn(a));
    return items.length ? items : [{ name: 'sample', message: 'Sample alarm', severity: 'warning' }];
  },
  // the condition of an alarm with the values tried (else the initial ones)
  alarmOn(a) {
    if (!a || typeof a.tag !== 'string' || !a.tag) return false;
    const v = this.tagInit(a.tag), num = x => typeof x === 'boolean' ? (x ? 1 : 0) : Number(x);
    const truthy = x => x === true || (typeof x === 'string' ? !['', '0', 'false'].includes(x.trim().toLowerCase()) : num(x) !== 0 && x !== undefined && x !== null);
    const c = a.condition || 'true';
    if (c === 'true') return truthy(v);
    if (c === 'false') return !truthy(v);
    const r = a.value_tag ? this.tagInit(a.value_tag) : a.value;
    if (r === undefined || r === '') return false;
    const x = num(v), y = num(r);
    if (c === 'eq') return String(v) === String(r) || x === y;
    if (c === 'ne') return !(String(v) === String(r) || x === y);
    if (!isFinite(x) || !isFinite(y)) return false;
    return c === 'gt' ? x > y : c === 'lt' ? x < y : c === 'ge' ? x >= y : c === 'le' ? x <= y : false;
  },
  // the frame, the grid, the numbers at the ends of the axes and a sample curve per series
  w_xy_chart(el, w) {
    const NS = 'http://www.w3.org/2000/svg', mk = (tag, attrs) => { const e = document.createElementNS(NS, tag); for (const k in attrs) e.setAttribute(k, attrs[k]); return e; };
    const dec = Math.min(3, Math.max(0, Math.round(U.num(w.decimals, 0))));
    const ok = (lo, hi) => hi > lo ? [lo, hi] : [0, 100];
    const [x0, x1] = ok(U.num(w.x_min, 0), U.num(w.x_max, 100)), [y0, y1] = ok(U.num(w.y_min, 0), U.num(w.y_max, 100));
    const lab = (text, style) => U.el('span', { class: 'lv-xy-end', style: Object.assign({ position: 'absolute', opacity: '.7', whiteSpace: 'nowrap' }, style) }, document.createTextNode(text));
    const left = Math.max(y0.toFixed(dec).length, y1.toFixed(dec).length) * 9 + 6, bottom = 22;
    const svg = mk('svg', { viewBox: '0 0 100 100', preserveAspectRatio: 'none' });
    Object.assign(svg.style, { position: 'absolute', left: left + 'px', top: '0', width: 'calc(100% - ' + left + 'px)', height: 'calc(100% - ' + bottom + 'px)', border: '1px solid rgba(128,128,128,.6)', boxSizing: 'border-box', borderRadius: '4px' });
    const hd = Math.min(20, Math.max(0, Math.round(U.num(w.hdiv, 5)))), vd = Math.min(20, Math.max(0, Math.round(U.num(w.vdiv, 5))));
    for (let i = 1; i < hd + 1; i++) svg.append(mk('line', { x1: 0, x2: 100, y1: 100 * i / (hd + 1), y2: 100 * i / (hd + 1), stroke: 'rgba(128,128,128,.35)', 'stroke-width': .5, 'vector-effect': 'non-scaling-stroke' }));
    for (let i = 1; i < vd + 1; i++) svg.append(mk('line', { y1: 0, y2: 100, x1: 100 * i / (vd + 1), x2: 100 * i / (vd + 1), stroke: 'rgba(128,128,128,.35)', 'stroke-width': .5, 'vector-effect': 'non-scaling-stroke' }));
    const colors = ['#2196f3', '#f44336', '#4caf50', '#ff9800'], all = [w].concat(Array.isArray(w.series) ? w.series.filter(s => s && typeof s === 'object') : []).slice(0, 4);
    all.forEach((s, k) => {
      const pts = Array.from({ length: 40 }, (_, i) => { const t = i / 39 * Math.PI * 2; return [50 + (38 - k * 8) * Math.cos(t) * (1 - .25 * Math.sin(t)), 50 - (34 - k * 7) * Math.sin(t)]; });
      const col = s.color || colors[k];
      if (w.mode === 'dots') pts.forEach(p => svg.append(mk('circle', { cx: p[0], cy: p[1], r: 1.2, fill: col })));
      else svg.append(mk('polyline', { points: pts.map(p => p.join(',')).join(' '), fill: 'none', stroke: col, 'stroke-width': 2, 'vector-effect': 'non-scaling-stroke' }));
    });
    el.style.position = el.style.position || 'relative';
    el.append(svg, lab(y1.toFixed(dec), { left: '0', top: '0' }), lab(y0.toFixed(dec), { left: '0', bottom: bottom + 'px' }),
              lab(x0.toFixed(dec), { left: left + 'px', bottom: '0' }), lab(x1.toFixed(dec), { right: '0', bottom: '0' }));
  },
  // the rows and columns of the screen file; a cell that follows a tag shows the tag's first value (or its name)
  w_table(el, w) {
    const cols = Array.isArray(w.columns) ? w.columns : [], rows = Array.isArray(w.rows) ? w.rows.slice(0, 30) : [];
    const n = Math.min(32, Math.max(cols.length, ...rows.map(r => Array.isArray(r) ? r.length : 0)));
    const txt = v => typeof v === 'string' ? String(M.resolveText(v)) : (v === undefined || v === null ? '' : String(v));
    const cellText = c => {
      if (c === null || typeof c !== 'object') return txt(c);
      const tag = (M.st.project.tags || []).find(t => t.name === c.tag);
      if (!tag) return '{' + (c.tag || '?') + '}';
      const v = tag.init === undefined ? (tag.type === 'string' ? '' : tag.type === 'bool' ? false : 0) : tag.init;
      if (c.map && typeof c.map === 'object') { const k = v === true ? 'true' : v === false ? 'false' : String(v); const hit = c.map[k] !== undefined ? c.map[k] : (v === true ? c.map['1'] : v === false ? c.map['0'] : undefined);
        if (hit !== undefined) return txt(hit); if (c.map.default !== undefined) return txt(c.map.default); }
      // (a format with one conversion, as far as a preview needs it: %d %.1f %s and a text around it)
      return c.format ? this.fmtValue(c.format, v) : String(v);          // ("%d %%": the device shows one %)
    };
    const table = U.el('table', { style: { width: '100%', borderCollapse: 'collapse', fontSize: 'inherit', tableLayout: 'fixed' } });
    const cell = (tag, text, i) => { const col = cols[i], o = col && typeof col === 'object' ? col : {};
      return U.el(tag, { style: { textAlign: ['right', 'center'].includes(o.align) ? o.align : 'left', padding: '5px 6px', border: '1px solid rgba(128,128,128,.35)', overflow: 'hidden',
        fontWeight: 'normal', width: o.width ? o.width + 'px' : null, background: tag === 'th' ? 'rgba(33,150,243,.3)' : 'transparent' } }, document.createTextNode(String(text))); };
    if (w.header !== false) table.append(U.el('tr', null, ...Array.from({ length: n }, (_, i) => cell('th', txt(cols[i] && typeof cols[i] === 'object' ? cols[i].title : cols[i]), i))));
    for (const r of rows) table.append(U.el('tr', null, ...Array.from({ length: n }, (_, i) => cell('td', Array.isArray(r) ? cellText(r[i]) : '', i))));
    el.style.overflow = 'hidden';
    el.append(table);
  },
  // the rollers the mode has, three rows each, a sample date in the middle row
  w_datetime_input(el, w) {
    const mode = ['date', 'time'].includes(w.mode) ? w.mode : 'datetime', sec = !!w.seconds && mode !== 'date';
    const roll = (width, vals) => U.el('div', { class: 'lv-dt-roll', style: { width: width + 'px', border: '1px solid rgba(128,128,128,.5)', borderRadius: '6px', textAlign: 'center',
      lineHeight: '1.9', overflow: 'hidden' } }, ...vals.map((v, i) => U.el('div', { style: i === 1 ? { background: 'rgba(33,150,243,.45)' } : { opacity: '.55' } }, document.createTextNode(v))));
    const sep = t => U.el('span', null, document.createTextNode(t));
    const parts = [];
    if (mode !== 'time') parts.push(roll(84, ['2025', '2026', '2027']), sep('-'), roll(60, ['10', '11', '12']), sep('-'), roll(60, ['20', '21', '22']));
    if (mode === 'datetime') parts.push(sep('\u00a0'));
    if (mode !== 'date') { parts.push(roll(60, ['12', '13', '14']), sep(':'), roll(60, ['04', '05', '06'])); if (sec) parts.push(sep(':'), roll(60, ['08', '09', '10'])); }
    el.style.display = 'flex'; el.style.alignItems = 'center'; el.style.gap = '4px';
    el.append(...parts);
  },
  // the scale, its numbers and zones as the device draws them; the needle at "value" (or a third of the way)
  w_meter(el, w) {
    let min = U.num(w.min, 0), max = U.num(w.max, 100);
    if (!(max > min)) { min = 0; max = 100; }
    const angle = Math.min(360, Math.max(90, U.num(w.angle, 270))), ticks = Math.min(101, Math.max(2, Math.round(U.num(w.ticks, 21))));
    const major = Math.min(100, Math.max(1, Math.round(U.num(w.major_every, 5)))), dec = Math.min(3, Math.max(0, Math.round(U.num(w.decimals, 0))));
    const bv = this.boundNumber(w);
    const value = bv !== undefined ? Math.min(max, Math.max(min, bv)) : w.value === undefined ? min + (max - min) / 3 : Math.min(max, Math.max(min, U.num(w.value, min)));
    const NS = 'http://www.w3.org/2000/svg', R = 100, start = 90 + (360 - angle) / 2;
    const mk = (tag, attrs) => { const e = document.createElementNS(NS, tag); for (const k in attrs) e.setAttribute(k, attrs[k]); return e; };
    const at = (v, r) => { const a = (start + angle * (v - min) / (max - min)) * Math.PI / 180; return [R + r * Math.cos(a), R + r * Math.sin(a)]; };
    const arc = (from, to, r) => { const [x0, y0] = at(from, r), [x1, y1] = at(to, r); return 'M' + x0 + ' ' + y0 + ' A' + r + ' ' + r + ' 0 ' + (angle * (to - from) / (max - min) > 180 ? 1 : 0) + ' 1 ' + x1 + ' ' + y1; };
    const svg = mk('svg', { viewBox: '0 0 200 200', width: '100%', height: '100%', preserveAspectRatio: 'xMidYMid meet' });
    svg.style.color = 'inherit';
    svg.append(mk('path', { d: arc(min, max, 96), fill: 'none', stroke: 'currentColor', 'stroke-width': 3 }));
    const zones = Array.isArray(w.zones) ? w.zones : [];
    const zoneOf = v => zones.find(z => z && v >= U.num(z.from, min) && v <= U.num(z.to, max));
    for (const z of zones) {
      if (!z) continue;
      const f = Math.max(min, U.num(z.from, min)), t = Math.min(max, U.num(z.to, max));
      if (t > f) svg.append(mk('path', { d: arc(f, t, 95), fill: 'none', stroke: z.color || '#e53935', 'stroke-width': 6 }));
    }
    for (let i = 0; i < ticks; i++) {
      const v = min + (max - min) * i / (ticks - 1), big = i % major === 0, z = zoneOf(v), col = z ? (z.color || '#e53935') : 'currentColor';
      const [x0, y0] = at(v, 93), [x1, y1] = at(v, big ? 81 : 87);
      svg.append(mk('line', { x1: x0, y1: y0, x2: x1, y2: y1, stroke: col, 'stroke-width': big ? 2 : 1 }));
      if (big) { const [tx, ty] = at(v, 68); const t = mk('text', { x: tx, y: ty, fill: col, 'font-size': 13, 'text-anchor': 'middle', 'dominant-baseline': 'middle' }); t.textContent = v.toFixed(dec); svg.append(t); }
    }
    const nc = w.needle_color || '#f44336', [nx, ny] = at(value, 78);
    svg.append(mk('line', { x1: R, y1: R, x2: nx, y2: ny, stroke: nc, 'stroke-width': 4, 'stroke-linecap': 'round' }), mk('circle', { cx: R, cy: R, r: 7, fill: nc }));
    if (w.show_value !== false) {
      const t = mk('text', { x: R, y: R + (angle > 300 ? 40 : angle <= 200 ? 50 : 80), fill: 'currentColor', 'font-size': 15, 'text-anchor': 'middle', 'dominant-baseline': 'middle' });
      t.textContent = value.toFixed(dec) + (w.unit ? ' ' + w.unit : '');
      svg.append(t);
    }
    el.style.overflow = 'hidden';
    el.append(svg);
  },
  // a few sample rows: what the columns will look like (the real rows come from the log on the device)
  LOG_COLUMNS: { system: ['time', 'level', 'source', 'message'], operation: ['time', 'user', 'kind', 'target', 'old', 'new'] },
  LOG_SAMPLES: {
    system: [['INFO', 'system', 'project loaded'], ['WARN', 'driver', 'modbus: communication error, reconnecting'], ['ERROR', 'script', "script 'calc': attempt to index a nil value"],
             ['INFO', 'driver', 'modbus 192.168.0.10:502 connected']],
    operation: [['op', 'write', 'setpoint', '40', '45'], ['op', 'screen', 'trend', '', ''], ['admin', 'system', 'backup', '', ''], ['op', 'write', 'run', 'false', 'true']],
  },
  w_log_view(el, w) {
    const src = ['system', 'operation', 'data'].includes(w.source) ? w.source : 'system', lab = w.labels || {};
    const p = M.st.project, grp = ((p && p.data_log && p.data_log.groups) || []).find(g => g.name === w.group);
    const all = src === 'data' ? ['time'].concat(((grp && grp.tags) || []).map(t => typeof t === 'string' ? t : (t && t.tag)).filter(Boolean)) : this.LOG_COLUMNS[src];
    const asked = Array.isArray(w.columns) ? w.columns : typeof w.columns === 'string' ? w.columns.split(',').map(x => x.trim()).filter(Boolean) : [];
    const cols = asked.length ? asked : all;
    const title = c => lab[c] || (src === 'data' && c !== 'time' ? c : c.charAt(0).toUpperCase() + c.slice(1));
    const bar = U.el('div', { style: { display: 'flex', alignItems: 'center', gap: '8px', padding: '0 0 6px 0' } });
    if (src === 'system' && w.filter !== false) bar.append(U.el('span', { class: 'lv-al-dd' }, String(w.min_level || 'info').toUpperCase() + ' ▾'));
    const n = Math.max(1, Math.min(U.num(w.rows, 10), 6));
    bar.append(U.el('span', { style: { flex: '1', textAlign: 'right' } }, '1 - ' + n + ' / 128'), U.el('span', { class: 'lv-al-btn' }, '◀'), U.el('span', { class: 'lv-al-btn' }, '▶'));
    const table = U.el('table', { style: { width: '100%', borderCollapse: 'collapse', fontSize: 'inherit' } });
    const cell = (tag, text, color) => U.el(tag, { style: { textAlign: 'left', padding: '5px 6px', border: '1px solid rgba(128,128,128,.35)', whiteSpace: 'nowrap', overflow: 'hidden',
      textOverflow: 'ellipsis', maxWidth: '0', fontWeight: 'normal', color: color || 'inherit', background: tag === 'th' ? 'rgba(33,150,243,.3)' : 'transparent' } }, document.createTextNode(String(text)));   // (as the device shows it: never translated)
    table.append(U.el('tr', null, ...cols.map(c => cell('th', title(c)))));
    for (let i = 0; i < n; i++) {
      const time = '11-21 10:' + String(59 - i * 3).padStart(2, '0') + ':07';
      let row, color = null;
      if (src === 'data') row = cols.map((c, k) => c === 'time' ? time : (20 + ((i * 7 + k * 3) % 50) / 10).toFixed(1));
      else {
        const s = this.LOG_SAMPLES[src][i % 4];
        const byName = src === 'system' ? { time, level: s[0], source: s[1], message: s[2], count: i % 4 === 1 ? 'x3' : '' }
                                        : { time, user: s[0], screen: 'main', kind: s[1], target: s[2], old: s[3], new: s[4] };
        if (src === 'system') color = s[0] === 'ERROR' ? '#ef9a9a' : s[0] === 'WARN' ? '#ffd54f' : null;
        row = cols.map(c => byName[c] === undefined ? '' : byName[c]);
      }
      table.append(U.el('tr', null, ...row.map(t => cell('td', t, color))));
    }
    el.style.display = 'flex'; el.style.flexDirection = 'column'; el.style.padding = '6px'; el.style.overflow = 'hidden';
    el.append(bar, table);
  },
  // the alarms of the project with sample numbers, as the device lays them out
  w_alarm_summary(el, w) {
    const lab = Object.assign({ empty: 'No alarms', alarm: 'Alarm', count: 'Count', time: 'Time', day: '24 h', week: '7 d', month: '30 d', all: 'All', by_count: 'Count', by_time: 'Time' }, w.labels || {});
    const txt = t => document.createTextNode(String(M.resolveText(t)));
    const days = U.num(w.days, 7), period = days === 1 ? lab.day : days === 7 ? lab.week : days === 30 ? lab.month : days === 0 ? lab.all : days + ' d';
    const byTime = w.sort === 'time', bars = w.bars !== false;
    const items = this.alarmSamples().filter(a => !w.severity || String(a.severity || 'warning').toLowerCase() === String(w.severity).toLowerCase()).slice(0, Math.max(1, Math.min(U.num(w.rows, 10), 6)));
    const sample = items.map((a, i) => ({ a, count: Math.max(1, 12 - i * 4), secs: [754, 2710, 95, 31, 12, 5][i % 6] })).sort((x, y) => byTime ? y.secs - x.secs : y.count - x.count);
    const hms = s => Math.floor(s / 3600) + ':' + String(Math.floor(s / 60) % 60).padStart(2, '0') + ':' + String(s % 60).padStart(2, '0');
    const most = Math.max(1, ...sample.map(x => byTime ? x.secs : x.count));
    const dd = t => { const e = U.el('span', { class: 'lv-al-dd' }); e.append(txt(t), document.createTextNode(' ▾')); return e; };
    const total = U.el('span', { style: { flex: '1', textAlign: 'right' } }, document.createTextNode(sample.reduce((n, x) => n + x.count, 0) + ' / ' + hms(sample.reduce((n, x) => n + x.secs, 0))));
    const line = (cells, style) => U.el('div', { class: 'lv-as-row', style: Object.assign({ display: 'flex', alignItems: 'center', gap: '8px', padding: '0 8px', minHeight: '28px' }, style || {}) }, ...cells);
    const c = (node, w2, align) => U.el('span', { style: w2 ? { width: w2 + 'px', textAlign: align || 'right', flex: 'none' } : { flex: '1', overflow: 'hidden', textOverflow: 'ellipsis', whiteSpace: 'nowrap' } }, node);
    el.style.display = 'flex'; el.style.flexDirection = 'column'; el.style.gap = '4px'; el.style.padding = '6px'; el.style.overflow = 'hidden';
    el.append(U.el('div', { style: { display: 'flex', alignItems: 'center', gap: '8px' } }, dd(period), dd(byTime ? lab.by_time : lab.by_count), total));
    el.append(line([c(txt(lab.alarm)), c(txt(lab.count), 52), c(txt(lab.time), 78), bars ? c(document.createTextNode(''), 96, 'left') : null], { opacity: '.7' }));
    if (!sample.length) el.append(U.el('div', { class: 'lv-al-empty' }, txt(lab.empty)));
    sample.forEach((x, i) => {
      const col = this.alarmColor(x.a.severity || 'warning');
      const bar = bars ? U.el('span', { style: { width: '96px', height: '10px', flex: 'none', background: 'rgba(128,128,128,.3)', borderRadius: '5px', overflow: 'hidden' } },
        U.el('span', { style: { display: 'block', height: '100%', width: Math.round((byTime ? x.secs : x.count) * 100 / most) + '%', background: col } })) : null;
      el.append(line([c(document.createTextNode((i === 0 ? '⚠ ' : '') + String(M.resolveText(x.a.message || x.a.name)))), c(document.createTextNode(String(x.count)), 52), c(document.createTextNode(hms(x.secs)), 78), bar],
        { minHeight: '36px', borderLeft: '5px solid ' + col, borderRadius: '4px', background: col + (i === 0 ? '4d' : '1a') }));
    });
  },
  w_alarm_list(el, w) {
    const history = w.mode === 'history', lab = w.labels || {};
    const cols = Array.isArray(w.columns) && w.columns.length ? w.columns : ['time', 'message', 'state'];
    const h = Math.max(16, U.num(w.row_height, 40));
    const body = U.el('div', { class: 'lv-al-body' });
    const items = this.alarmSamples().filter(a => !w.severity || String(a.severity || 'warning').toLowerCase() === String(w.severity).toLowerCase());
    const rank = a => ({ critical: 4, error: 3, alarm: 3, info: 1 })[String(a.severity || 'warning').toLowerCase()] || 2;
    if (!history && w.order === 'severity') items.sort((a, b) => rank(b) - rank(a));
    // (at least three rows, so that the three states - not acknowledged, acknowledged, cleared - are all shown)
    const rows = items.length ? Math.min(Math.max(items.length * (history ? 2 : 1), 3), Math.max(1, U.num(w.rows, history ? 20 : 50)), 6) : 0;
    if (!items.length) body.append(U.el('div', { class: 'lv-al-empty' }, lab.empty || 'No alarms'));
    const colors = (w.colors && typeof w.colors === 'object') ? w.colors : {};
    const sevColor = s => colors[String(s).toLowerCase()] || colors[s] || this.alarmColor(s);
    const sevWord = s => lab['severity.' + s] != null ? M.resolveText(lab['severity.' + s]) : s;
    for (let i = 0; i < rows; i++) {
      const a = items[i % items.length], sev = a.severity || 'warning', c = sevColor(sev);
      // current: the first is not acknowledged, the second acknowledged, the third cleared
      const kind = history ? 'hist' : ['unacked', 'active', 'cleared'][i % 3];
      const row = U.el('div', { class: 'lv-al-row lv-al-' + kind, style: { height: h + 'px', borderLeftColor: c } });
      if (kind === 'unacked') row.style.background = c;
      else if (kind === 'active') row.style.background = c + '66';
      else if (kind === 'cleared' && colors.cleared) row.style.background = colors.cleared;
      else if (kind === 'hist' && colors.history) row.style.background = colors.history;
      if ((kind === 'unacked' || kind === 'active') && colors.text) row.style.color = colors.text;
      if ((kind === 'cleared' || kind === 'hist') && colors.history_text) row.style.color = colors.history_text;
      const hh = String(10 + (i % 10)).padStart(2, '0');
      const time = history ? '11-19 ' + hh + ':0' + (i % 6) + ':12' : hh + ':0' + (i % 6) + ':12';
      for (const col of cols) {
        if (col === 'time') row.append(U.el('span', null, time));
        else if (col === 'severity') row.append(U.el('span', null, '⚠ ' + sevWord(sev)));
        else if (col === 'equipment') row.append(U.el('span', null, a.equipment ? String(M.resolveText(a.equipment)) : ''));
        else if (col === 'message') row.append(U.el('span', { class: 'lv-grow' }, String(M.resolveText(a.message || a.name))));
        else if (col === 'state') row.append(U.el('span', null, history ? (i % 2 ? (lab.cleared_event || 'cleared') : (lab.raised || 'raised'))
          : kind === 'unacked' ? '🔔 ' + (lab.unacked || 'UNACK') : kind === 'cleared' ? '🔔 ' + (lab.cleared || 'CLEARED') : '✓ ' + (lab.active || 'ACTIVE')));
      }
      body.append(row);
    }
    el.append(body);
    if (history) el.append(U.el('div', { class: 'lv-al-foot' }, U.el('span', { class: 'lv-al-btn' }, '◀'), U.el('span', null, '1 / 3'),
      U.el('span', { class: 'lv-al-btn' }, '▶'), w.severity ? null : U.el('span', { class: 'lv-al-dd' }, (lab.all || 'All') + ' ▾')));
  },
  // the place of the runtime's sign: a dashed box with the symbol as it comes when a device is away (empty on the device
  // while all is well)
  w_comm_badge(el) {
    el.style.outline = '1px dashed rgba(128,128,128,0.7)';
    el.style.display = 'flex'; el.style.alignItems = 'center'; el.style.justifyContent = 'center';
    el.append(U.el('span', { style: 'background:#c62828;color:#fff;border-radius:4px;padding:4px 6px;opacity:0.6;line-height:1' }, '⚠'));
  },
  w_alarm_banner(el, w) {
    const a = this.alarmSamples()[0];
    if (!a) { el.append(U.el('span', { class: 'lv-grow' }, (w.labels && w.labels.idle) || 'No alarms')); return; }    // (no alarm with the values tried: as the device)
    const c = this.alarmColor(a.severity || 'warning');
    el.style.background = c;
    el.append(U.el('span', { class: 'lv-grow' }, '⚠ 10:00:12  ' + String(M.resolveText(a.message || a.name)) + (this.alarmSamples().length > 1 ? '  (+' + (this.alarmSamples().length - 1) + ')' : '')));
  },

  // ---- shape and line: the vector drawing of the runtime (src/shape_view.cpp), as SVG in pixels of the widget ----
  // a colour key: "none" or empty = no colour; unset = `absent`
  shapeColor(w, k, absent, th) {
    if (w[k] === undefined) return absent;
    const s = String(w[k]).trim().toLowerCase();
    return s === '' || s === 'none' ? null : U.cssColor(w[k], th.text);
  },
  // a bound colour (map of a tag's value; none fits: the colour of the JSON)
  shapeBound(w, kind, own) {
    const b = w.bind && typeof w.bind === 'object' ? w.bind[kind] : undefined;
    const m = this.mapped(b);
    return m === undefined ? own : (String(m).toLowerCase() === 'none' ? null : U.cssColor(m, own));
  },
  // the dashes as the runtime takes them (no negative number, not all zero); an odd count is repeated by SVG itself
  shapeDash(w) {
    const d = w.stroke_dasharray;
    if (!Array.isArray(d) || !d.length) return undefined;
    const n = d.map(Number);
    return n.every(x => isFinite(x) && x >= 0) && n.some(x => x > 0) ? n.join(' ') : undefined;
  },
  // a number of a shape as the runtime reads it (src/jsonutil.cpp jscalar_to_number, also jnum and Value::as_number):
  // a number as it is, true 1, a text as atof (no number in it: 0; "nan" / "inf" as C reads them), anything else `d`
  shapeAtof(v, d) {
    if (typeof v === 'number') return v;
    if (typeof v === 'boolean') return v ? 1 : 0;
    if (typeof v !== 'string') return d;
    const n = parseFloat(v);
    if (!isNaN(n)) return n;
    const t = v.trim().toLowerCase().replace(/^\+/, '');
    return /^-?nan/.test(t) ? NaN : /^inf/.test(t) ? Infinity : /^-inf/.test(t) ? -Infinity : 0;
  },
  // the fill level 0 .. 1 (the value tried, else "value", else full), as the runtime reads the numbers (src/shape_view.cpp
  // jnum, Value::as_number, level): shapeAtof; NaN counts as 0; a min / max that is not finite is 0
  shapeLevel(w) {
    const atof = (v, d) => this.shapeAtof(v, d);
    const fin = x => isFinite(x) ? x : 0;
    const mn = fin(atof(w.min, 0)), mx = fin(atof(w.max, 100));
    const tag = this.bindTag(w, 'value'), cfg = w.bind && typeof w.bind === 'object' && typeof w.bind.value === 'object' ? w.bind.value : {};
    // (a tag's value: its number, a text tag's text as atof - Value::as_number; then scale and offset)
    const tried = tag && this.trial && tag in this.trial;
    const v0 = tried ? atof(this.trial[tag], 0) * U.num(cfg.scale, 1) + U.num(cfg.offset, 0) : atof(w.value, mx);
    const v = isNaN(v0) ? 0 : v0;                                      // (no number counts as 0)
    if (!(mx > mn)) return v >= mx ? 1 : 0;
    return Math.max(0, Math.min(1, (v - mn) / (mx - mn)));
  },
  // the points as the runtime reads them (src/shape_view.cpp create): only a list of two or more counts (the rest of it is
  // left out); a coordinate as shapeAtof (anything not a number, a text or true / false: 0), one that is not finite 0
  shapePoints(w) {
    const c = v => { const n = this.shapeAtof(v, 0); return isFinite(n) ? n : 0; };
    return Array.isArray(w.points) ? w.points.filter(p => Array.isArray(p) && p.length >= 2).map(p => [c(p[0]), c(p[1])]) : [];
  },
  // The size of a shape in px, or undefined where the layout decides it ("100%", "content": the box of the element).
  // A polygon or a line without w / h is as big as its points (from 0, 0), as on the device; a rect or an ellipse
  // without them 130 x 130 (canvas_style.js defaultSize, LVGL's own).
  shapeBox(el, w, pts, fromPoints) {
    const side = (v, i, css) => {
      if (typeof v === 'number') return v;
      if (v !== undefined || !fromPoints) return undefined;
      const n = Math.max(1, Math.ceil(Math.max(0, ...pts.map(p => p[i]))));
      el.style[css] = n + 'px';
      return n;
    };
    return [side(w.w, 0, 'width'), side(w.h, 1, 'height')];
  },
  // SVG geometry: a number is an attribute; a length of a box the layout sizes is CSS (calc of a percentage: the
  // browser resolves it against the SVG, which fills the element)
  shapeGeo(g, attrs) {
    const out = {}, css = [];
    for (const [k, v] of Object.entries(g)) if (typeof v === 'number') out[k] = v; else css.push(k + ':' + v);
    if (css.length) out.style = css.join(';');
    return Object.assign(out, attrs);
  },
  w_shape(el, w, st, th) {
    const kind = ['ellipse', 'polygon', 'pie'].includes(w.shape) ? w.shape : 'rect';
    const pts = this.shapePoints(w);
    const [W, H] = this.shapeBox(el, w, pts, kind === 'polygon');
    const fill = this.shapeBound(w, 'fill', this.shapeColor(w, 'fill', null, th)), empty = this.shapeColor(w, 'empty_fill', null, th);
    const strokeC = this.shapeBound(w, 'stroke', this.shapeColor(w, 'stroke', th.text, th));
    const sw = Math.max(0, U.num(w.stroke_width, 1)), hasStroke = !!strokeC && sw > 0;
    // (the stroke sits inside the box: its centre line is half a width in)
    const inset = hasStroke && kind !== 'polygon' ? sw / 2 : 0;
    const rx = Math.max(0, U.num(w.rx, 0)), ry = Math.max(0, U.num(w.ry, rx));
    // a part `frac` of a side plus px: a number when the side is known, else CSS for the browser
    const len = (S, frac, px) => S !== undefined ? S * frac + px : 'calc(' + frac * 100 + '% + ' + px + 'px)';
    const room = (W === undefined || W - 2 * inset > 0) && (H === undefined || H - 2 * inset > 0);
    // a pie (#688): from start_angle to end_angle (degrees, 0 = right, clockwise; the same angle = the whole), as
    // src/shape_view.cpp. Drawn on a circle of radius 1 stretched over the box inside the stroke (the stroke not stretched).
    const a0 = U.num(w.start_angle, 270), sweep = (() => { const v = ((U.num(w.end_angle, a0) - a0) % 360); return v <= 0 ? v + 360 : v; })();
    const pie = (from, sw, attrs) => {
      if (!room || !(sw > 0)) return null;
      const r = t => [Math.cos(t * Math.PI / 180), Math.sin(t * Math.PI / 180)].map(v => Math.round(v * 1e6) / 1e6);
      const unit = Object.assign({ 'vector-effect': 'non-scaling-stroke' }, attrs);
      const inner = sw >= 360 ? U.svg('ellipse', Object.assign({ cx: 0, cy: 0, rx: 1, ry: 1 }, unit))
        : U.svg('path', Object.assign({ d: 'M0,0 L' + r(from).join(',') + ' A1,1 0 ' + (sw > 180 ? 1 : 0) + ',1 ' + r(from + sw).join(',') + ' Z' }, unit));
      return U.svg('svg', this.shapeGeo({ x: inset, y: inset, width: len(W, 1, -2 * inset), height: len(H, 1, -2 * inset) }, { viewBox: '-1 -1 2 2', preserveAspectRatio: 'none', overflow: 'visible' }), inner);
    };
    const outline = attrs => {
      if (kind === 'pie') return pie(a0, sweep, attrs);
      if (kind === 'ellipse') return room ? U.svg('ellipse', this.shapeGeo({ cx: len(W, 0.5, 0), cy: len(H, 0.5, 0), rx: len(W, 0.5, -inset), ry: len(H, 0.5, -inset) }, attrs)) : null;
      if (kind === 'polygon') return pts.length >= 2 ? U.svg('polygon', Object.assign({ points: pts.map(p => p.join(',')).join(' ') }, attrs)) : null;
      return room ? U.svg('rect', this.shapeGeo({ x: inset, y: inset, width: len(W, 1, -2 * inset), height: len(H, 1, -2 * inset), rx, ry }, attrs)) : null;
    };
    // (no viewBox: a unit is a px of the element, as the runtime draws - a polygon's points are not stretched to w / h)
    const svg = U.svg('svg', { class: 'lv-svg' });
    if (kind === 'pie' && (fill || empty)) {
      // the level is a share of the sweep, from the start angle on (a full circle below 1: slices of it)
      const level = this.shapeLevel(w), whole = Math.min(sweep, 359.99), done = level >= 1 ? sweep : whole * level;
      if (empty && level < 1) { const o = pie(a0 + done, whole - done, { fill: empty, stroke: 'none' }); if (o) svg.append(o); }
      if (fill && level > 0) { const o = pie(a0, done, { fill, stroke: 'none' }); if (o) svg.append(o); }
    }
    else if (fill || empty) {
      // the level counts against the box inside the stroke (rect / ellipse) or the box of the points (polygon), along
      // y (fill_from bottom / top) or x (left / right), as src/shape_view.cpp (#687)
      const level = this.shapeLevel(w), big = 0x4000;
      const from = ['top', 'left', 'right'].includes(w.fill_from) ? w.fill_from : 'bottom';
      const across = from === 'left' || from === 'right', far = from === 'bottom' || from === 'right', ax = across ? 0 : 1, S = across ? W : H;
      // the x / y of the level, `px` past it
      let lineAt;
      if (kind === 'polygon') {
        const lo = pts.length ? Math.floor(Math.min(...pts.map(p => p[ax]))) : 0, hi = pts.length ? Math.ceil(Math.max(...pts.map(p => p[ax]))) : 0;
        const n = Math.round(level * (hi - lo));
        lineAt = px => (far ? hi - n : lo + n) + px;
      }
      else {
        const r = hasStroke ? Math.round(sw) : 0;
        lineAt = px => S !== undefined ? (far ? S - r - Math.round(level * (S - 2 * r)) : r + Math.round(level * (S - 2 * r))) + px
          : far ? len(S, 1 - level, (2 * level - 1) * r + px) : len(S, level, (1 - 2 * level) * r + px);
      }
      const id = 'shp' + (this.shapeSeq = (this.shapeSeq || 0) + 1);
      // a part clipped to the band from v0 on 2 * big along the axis (each band reaches far past the box on its open side)
      const part = (c, name, v0) => {
        const o = outline({ fill: c, stroke: 'none', 'clip-path': 'url(#' + id + name + ')' });
        if (!o) return;
        const g = across ? { x: v0, y: -big, width: 2 * big, height: 2 * big } : { x: -big, y: v0, width: 2 * big, height: 2 * big };
        svg.append(U.svg('clipPath', { id: id + name }, U.svg('rect', this.shapeGeo(g))), o);
      };
      // (from the far side the fill is past the line and the empty part before it; from the near side the other way)
      const after = lineAt(0), before = lineAt(-2 * big);
      if (empty && level < 1) part(empty, 'e', level > 0 ? (far ? before : after) : -big);
      if (fill && level > 0) part(fill, 'f', level < 1 ? (far ? after : before) : -big);
    }
    if (hasStroke) {
      // (miter limit 4, as the runtime: src/shape_view.cpp sets 4 on the vector draw, LVGL's default too, handed to ThorVG;
      // SVG's default is 4 as well, but it is said here rather than left to the default)
      const o = outline({ fill: 'none', stroke: strokeC, 'stroke-width': sw, 'stroke-linejoin': ['round', 'bevel'].includes(w.stroke_linejoin) ? w.stroke_linejoin : 'miter', 'stroke-miterlimit': 4, 'stroke-dasharray': this.shapeDash(w) });
      if (o) svg.append(o);
    }
    el.append(svg);
  },
  w_line(el, w, st, th) {
    const pts = this.shapePoints(w);
    this.shapeBox(el, w, pts, true);
    const strokeC = this.shapeBound(w, 'stroke', this.shapeColor(w, 'stroke', th.text, th));
    const sw = Math.max(0, U.num(w.stroke_width, 2));
    const svg = U.svg('svg', { class: 'lv-svg' });          // (no viewBox: the points are px, not stretched to w / h)
    el.append(svg);
    if (!strokeC || !(sw > 0) || pts.length < 2) return;
    // the arrow head: length and width as the runtime (src/shape_view.cpp arrow_length / arrow_width)
    const hl = Math.max(3 * sw, 8), hw = Math.max(2.5 * sw, 6) / 2;
    // the head at the last point of `poly`, along the last segment that is not of zero length, and `poly` cut to its
    // base (a segment shorter than the head: cut to nothing); null: no such segment (src/shape_view.cpp arrow_at_end)
    const headAt = poly => {
      const tip = poly[poly.length - 1];
      let i = poly.length - 1, len = 0, dx = 0, dy = 0;
      while (i > 0) { i--; dx = tip[0] - poly[i][0]; dy = tip[1] - poly[i][1]; len = Math.hypot(dx, dy); if (len > 1e-4) break; }
      if (!(len > 1e-4)) return null;
      dx /= len; dy /= len;
      const cut = Math.min(hl, len);
      return { tip, base: [tip[0] - dx * hl, tip[1] - dy * hl], cut: poly.slice(0, i + 1).concat([[tip[0] - dx * cut, tip[1] - dy * cut]]) };
    };
    // as the runtime (draw_line): both heads from the points as they are; then the line is cut for the end head, and
    // what is left of it for the start head (a short line with two heads: the end cut leaves no segment, so no second cut)
    const he = w.marker_end === 'arrow' ? headAt(pts) : null;
    const hs = w.marker_start === 'arrow' ? headAt(pts.slice().reverse()) : null;
    let poly = pts.slice();
    if (he) poly = headAt(poly).cut;
    if (hs) { const c = headAt(poly.slice().reverse()); if (c) poly = c.cut.reverse(); }
    const id = 'arw' + (this.shapeSeq = (this.shapeSeq || 0) + 1);
    if (he || hs) svg.append(U.svg('defs', null, U.svg('marker', { id, markerUnits: 'userSpaceOnUse', orient: 'auto', refX: 0, refY: 0, markerWidth: 2 * hl, markerHeight: 2 * hw, overflow: 'visible' },
      U.svg('path', { d: 'M0,0 L' + -hl + ',' + -hw + ' L' + -hl + ',' + hw + ' Z', fill: strokeC }))));
    svg.append(U.svg('polyline', { points: poly.map(p => p.join(',')).join(' '), fill: 'none', stroke: strokeC, 'stroke-width': sw,
      'stroke-linecap': ['round', 'square'].includes(w.stroke_linecap) ? w.stroke_linecap : 'butt', 'stroke-linejoin': ['round', 'bevel'].includes(w.stroke_linejoin) ? w.stroke_linejoin : 'miter',
      'stroke-miterlimit': 4, 'stroke-dasharray': this.shapeDash(w) }));
    // (a head is a marker at the end of an invisible segment from its base to its tip: the direction is the segment's own)
    for (const h of [he, hs]) if (h) svg.append(U.svg('polyline', { points: h.base.join(',') + ' ' + h.tip.join(','), fill: 'none', stroke: 'none', 'marker-end': 'url(#' + id + ')' }));
    // (last: the drawn line stays the first polyline) a wider line nobody sees, to click: a 2 px line at 75 % was 1.5 px to hit, and 1 px beside it selected nothing)
    svg.append(U.svg('polyline', { class: 'lv-hit', points: pts.map(p => p.join(',')).join(' '), fill: 'none', stroke: 'transparent',
      'stroke-width': Math.max(sw, 12 / (M.st.zoom || 1)), 'stroke-linecap': 'butt', 'pointer-events': 'stroke' }));   // (butt: round ends reached over a lamp at the end)
  },
});
