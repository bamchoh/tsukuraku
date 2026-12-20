// Canvas, continued: how a widget looks and where it sits - style properties, default sizes and
// placement, containers, and the values of bound tags ("Try values"). Loaded after canvas.js.
'use strict';

Object.assign(Canvas, {
  // ---- style helpers -----------------------------------------------------
  style(w) { return (w && w.style && typeof w.style === 'object') ? w.style : {}; },
  pad(st, def) {
    const p = U.num(st.pad, def);
    return { l: U.num(st.pad_left, p), r: U.num(st.pad_right, p), t: U.num(st.pad_top, p), b: U.num(st.pad_bottom, p),
             row: U.num(st.pad_row, U.num(st.pad_gap, 10)), col: U.num(st.pad_column, U.num(st.pad_gap, 10)) };
  },
  applyStyle(el, st, th, opt) {
    opt = opt || {};
    const s = el.style;
    if (st.bg_color !== undefined) s.background = U.cssColor(st.bg_color, '');
    if (st.bg_grad_color !== undefined) s.background = 'linear-gradient(' + (st.bg_grad_dir === 'hor' ? 'to right' : 'to bottom') + ',' + U.cssColor(st.bg_color, th.card) + ',' + U.cssColor(st.bg_grad_color, th.card) + ')';
    if (st.bg_opa !== undefined && U.num(st.bg_opa, 100) === 0) s.background = 'transparent';
    const bg = st.bg_image ? U.projectFileUrl(M.st.dir, st.bg_image) : '';     // ('' for a file outside the project: not shown, as on the device)
    if (bg) {
      // over the background colour, centred (or repeated), as the runtime draws it
      s.backgroundImage = 'url("' + bg + '")';
      s.backgroundRepeat = st.bg_image_tiled ? 'repeat' : 'no-repeat';
      s.backgroundPosition = st.bg_image_tiled ? '0 0' : 'center';
    }
    if (st.radius !== undefined) s.borderRadius = U.num(st.radius, 0) + 'px';
    if (st.border_width !== undefined) s.borderWidth = U.num(st.border_width, 0) + 'px';
    if (st.border_color !== undefined) s.borderColor = U.cssColor(st.border_color, th.border);
    if (st.border_width !== undefined || st.border_color !== undefined) s.borderStyle = 'solid';
    if (st.outline_width) s.outline = U.num(st.outline_width, 0) + 'px solid ' + U.cssColor(st.outline_color, th.primary);
    if (st.text_color !== undefined) s.color = U.cssColor(st.text_color, th.text);
    if (st.font !== undefined) s.fontSize = U.num(st.font, th.font) + 'px';
    if (st.text_align) s.textAlign = st.text_align;
    if (st.opa !== undefined) s.opacity = U.num(st.opa, 100) / 100;
    if (st.shadow_width) s.boxShadow = '0 0 ' + U.num(st.shadow_width, 0) + 'px ' + U.cssColor(st.shadow_color, '#000');
    if (st.text_letter_space) s.letterSpacing = st.text_letter_space + 'px';
    // (as the runtime: a box of height "content" grows up to it, the rest scrolls - it was drawn at full height)
    if (st.max_height !== undefined && st.max_height !== '') {
      const v = String(st.max_height);
      s.maxHeight = /%$/.test(v) ? v : U.num(st.max_height, 0) + 'px';
      s.overflow = 'hidden';
    }
    if (opt.pad !== undefined) {
      const p = this.pad(st, opt.pad);
      s.padding = p.t + 'px ' + p.r + 'px ' + p.b + 'px ' + p.l + 'px';
    }
  },

  // ---- placement ---------------------------------------------------------
  defaultSize(type) {
    switch (type) {
      case 'panel': case 'container': case 'obj': case 'shape': return [130, 130];
      case 'slider': case 'bar': return [260, 13];
      case 'arc': case 'spinner': return [130, 130];
      case 'switch': return [52, 26];
      case 'led': return [26, 26];
      case 'chart': return [390, 260];
      case 'dropdown': return [130, null];
      case 'textarea': return [130, 130];
      case 'numeric_display': return [120, null];
      case 'text_display': case 'password_display': return [160, null];
      case 'keyboard': return ['100%', '50%'];
      case 'recipe_table': return ['100%', 300];
      case 'trend': return ['100%', 300];
      case 'bar_chart': return [600, 260];
      case 'alarm_list': return ['100%', 240];
      case 'alarm_summary': return ['100%', 300];
      case 'log_view': return ['100%', 300];
      case 'meter': return [200, 200];
      case 'datetime_input': return [null, null];
      case 'table': return ['100%', 200];
      case 'xy_chart': return [300, 240];
      case 'alarm_banner': return ['100%', 36];
      case 'comm_badge': return [56, 44];
      default: return [null, null];
    }
  },
  place(el, w, parentFlex) {
    const s = el.style;
    const [dw, dh] = this.defaultSize(w.type);
    const cw = U.cssSize(w.w !== undefined ? w.w : dw), ch = U.cssSize(w.h !== undefined ? w.h : dh);
    if (cw) s.width = cw;
    if (ch) s.height = ch;
    if (w.type === 'keyboard') {
      // as on the device: not larger than a finger needs (the letters: 1000 x 340 at 130 dpi; the number pad is smaller still)
      const d = M.st.project && M.st.project.display, k = Math.max(1, U.num(d && d.dpi, 130) / 130);
      s.maxWidth = Math.round(1000 * k) + 'px'; s.maxHeight = Math.round(340 * k) + 'px';
    }
    // (a keyboard is not in the flow of a flex parent: it comes up over the screen where it is aligned, as on the device - #962)
    if (parentFlex && w.type !== 'keyboard') {
      s.position = 'relative';
      if (w.flex_grow) s.flexGrow = w.flex_grow;
      return;
    }
    s.position = 'absolute';
    const x = U.num(w.x, 0), y = U.num(w.y, 0);
    const a = String(w.align || 'top_left').toLowerCase();
    const h = a.includes('left') ? 'l' : a.includes('right') ? 'r' : (a === 'center' || a.endsWith('_mid') || a === 'top' || a === 'bottom') ? 'c' : 'l';
    const v = a.startsWith('top') ? 't' : a.startsWith('bottom') ? 'b' : (a === 'center' || a.includes('_mid') || a === 'left' || a === 'right') ? 'm' : 't';
    let tx = '0', ty = '0';
    if (h === 'l') s.left = x + 'px';
    else if (h === 'r') s.right = (-x) + 'px';
    else { s.left = 'calc(50% + ' + x + 'px)'; tx = '-50%'; }
    if (v === 't') s.top = y + 'px';
    else if (v === 'b') s.bottom = (-y) + 'px';
    else { s.top = 'calc(50% + ' + y + 'px)'; ty = '-50%'; }
    if (tx !== '0' || ty !== '0') s.transform = 'translate(' + tx + ',' + ty + ')';
  },

  // content box of a container (children are positioned relative to the padding edge in LVGL)
  container(el, w, th, defPad) {
    const st = this.style(w), p = this.pad(st, defPad);
    // a box lower or narrower than its padding (a 4 px bar made of a panel): the device draws it at its
    // size; the padding of the page would have made it taller
    if (typeof w.h === 'number' && p.t + p.b > w.h) { const k = Math.max(0, w.h) / (p.t + p.b); p.t = Math.floor(p.t * k); p.b = Math.floor(p.b * k); }
    if (typeof w.w === 'number' && p.l + p.r > w.w) { const k = Math.max(0, w.w) / (p.l + p.r); p.l = Math.floor(p.l * k); p.r = Math.floor(p.r * k); }
    el.style.padding = p.t + 'px ' + p.r + 'px ' + p.b + 'px ' + p.l + 'px';
    const c = U.el('div', { class: 'lv-content' });
    if (w.flex) {
      const f = String(w.flex).toLowerCase();
      c.style.display = 'flex';
      c.style.flexDirection = f.startsWith('column') ? (f.endsWith('reverse') ? 'column-reverse' : 'column') : (f.endsWith('reverse') ? 'row-reverse' : 'row');
      c.style.flexWrap = f.includes('wrap') ? 'wrap' : 'nowrap';
      const map = { start: 'flex-start', center: 'center', end: 'flex-end', space_between: 'space-between', space_around: 'space-around', space_evenly: 'space-evenly' };
      c.style.justifyContent = map[w.flex_main] || 'flex-start';
      c.style.alignItems = map[w.flex_cross] || 'flex-start';
      c.style.alignContent = map[w.flex_track] || 'flex-start';
      c.style.rowGap = p.row + 'px'; c.style.columnGap = p.col + 'px';
    }
    el.append(c);
    return c;
  },

  // Evaluate "visible" / "hidden" bindings against the tags' initial values, so that e.g. the
  // three NORMAL / WARNING / ALARM labels of a demo do not all show at once.
  trial: null,                                      // { tag: value } typed in "Try values" (not saved)
  tagInit(name) {
    if (this.trial && name in this.trial) return this.trial[name];
    const t = ((M.st.project && M.st.project.tags) || []).find(x => x.name === name);
    if (!t) return undefined;
    if (t.init === undefined) return t.type === 'string' ? '' : t.type === 'bool' ? false : 0;
    return t.init;
  },
  condValue(cfg) {
    const tag = typeof cfg === 'string' ? cfg : cfg && cfg.tag;
    const v = this.tagInit(tag);
    if (v === undefined) return true;
    let r;
    const c = typeof cfg === 'object' && cfg ? cfg : {};
    const num = x => typeof x === 'boolean' ? (x ? 1 : 0) : typeof x === 'string' ? (parseFloat(x) || 0) : x;
    const rhs = x => (x && typeof x === 'object') ? this.tagInit(x.tag) : x;   // { tag } compares with that tag's init value
    if (c.eq !== undefined) r = String(v) === String(rhs(c.eq)) || num(v) === num(rhs(c.eq));
    else if (c.ne !== undefined) r = !(String(v) === String(rhs(c.ne)) || num(v) === num(rhs(c.ne)));
    else if (c.gt !== undefined) r = num(v) > num(rhs(c.gt));
    else if (c.lt !== undefined) r = num(v) < num(rhs(c.lt));
    else if (c.ge !== undefined) r = num(v) >= num(rhs(c.ge));
    else if (c.le !== undefined) r = num(v) <= num(rhs(c.le));
    else r = typeof v === 'string' ? v !== '' : !!num(v);
    return c.invert ? !r : r;
  },
  // the value a map gives for a tag's value (bool: "true" / "false"); undefined: none fits
  mapped(cfg) {
    if (!cfg || typeof cfg !== 'object' || !cfg.map) return undefined;
    const v = this.tagInit(cfg.tag);
    if (v === undefined) return undefined;
    const key = typeof v === 'boolean' ? String(v) : String(v), m = cfg.map;
    if (key in m) return m[key];
    if (typeof v === 'number' && String(Math.round(v)) in m) return m[String(Math.round(v))];
    return m.default;
  },
  // bindings the canvas follows with the tags' values (their initial ones, or the ones tried):
  // colours by a map, enabled / disabled, checked / on
  applyBound(el, w) {
    // the short form ("bind": "tag") is the widget's natural kind
    const b = typeof w.bind === 'string' ? { [SCHEMA.naturalBind[w.type] || 'value']: w.bind } : w.bind;
    if (!b || typeof b !== 'object') return;
    const col = (k, set) => { const c = this.mapped(b[k]); if (c !== undefined) set(U.cssColor(c, c)); };
    col('bg_color', c => { const part = b.bg_color.part; const t = part === 'indicator' ? el.querySelector('.lv-ind') : part === 'knob' ? el.querySelector('.lv-knob') : el; if (t) t.style.background = c; });
    col('text_color', c => { el.style.color = c; el.querySelectorAll('span').forEach(s => { s.style.color = c; }); });
    col('border_color', c => { el.style.borderColor = c; });
    if ((b.enabled !== undefined && !this.condValue(b.enabled)) || (b.disabled !== undefined && this.condValue(b.disabled))) el.classList.add('lv-disabled');
    const tried = k => b[k] !== undefined && this.trial && (typeof b[k] === 'string' ? b[k] : b[k].tag) in this.trial;
    if (tried('checked')) el.classList.toggle('lv-checked', this.condValue(b.checked));
    if (tried('on') && w.type === 'led') { const on = this.condValue(b.on), c = U.cssColor(w.color, el.style.background); el.style.opacity = on ? '' : 0.35; el.style.boxShadow = on ? '0 0 8px ' + c : 'none'; }
    // x / y / rotation by a tried value (#689): tag * scale + offset, as the runtime; the place in the JSON without one
    const moved = k => { if (!tried(k)) return null; const c = typeof b[k] === 'string' ? {} : b[k], n = Number(this.trial[typeof b[k] === 'string' ? b[k] : c.tag]) * U.num(c.scale, 1) + U.num(c.offset, 0); return isFinite(n) ? n : null; };
    const nx = moved('x'), ny = moved('y'), nr = moved('rotation');
    // (while it is dragged: where the mouse puts it - drawn at the tried place, it stayed still and its place in the
    // JSON went off unseen, off the screen. onUp says why it jumps back.)
    const d = this.drag, dragged = d && d.mode === 'move' && d.moved && d.items && d.items.some(it => it.w === w);
    if ((nx !== null || ny !== null) && dragged) d.triedPlace = typeof b[nx !== null ? 'x' : 'y'] === 'string' ? b[nx !== null ? 'x' : 'y'] : b[nx !== null ? 'x' : 'y'].tag;
    else if (nx !== null || ny !== null) el.style.translate = (nx !== null ? Math.round(nx) - U.num(w.x, 0) : 0) + 'px ' + (ny !== null ? Math.round(ny) - U.num(w.y, 0) : 0) + 'px';
    if (nr !== null) {
      const piv = v => (typeof v === 'number' ? v + 'px' : typeof v === 'string' && /^-?\d+(\.\d+)?%$/.test(v) ? v : '50%');
      el.style.transformOrigin = piv(w.pivot_x) + ' ' + piv(w.pivot_y);
      el.style.rotate = (nr % 360) + 'deg';
    }
  },
  // a text binding shown with a tried value: its map, or its format (null: no value tried)
  triedText(cfg) {
    const tag = typeof cfg === 'string' ? cfg : cfg && cfg.tag;
    if (!tag || !this.trial || !(tag in this.trial)) return null;
    const v = this.trial[tag], m = this.mapped(cfg);
    if (m !== undefined) return String(M.resolveText(m));
    return this.fmtValue(cfg && cfg.format, v);
  },
  fmtValue(fmt, v) {
    if (!fmt) return typeof v === 'number' && !Number.isInteger(v) ? String(Math.round(v * 100) / 100) : String(v);
    return String(fmt).replace(/%%/g, '\u0000').replace(/%[-+ 0#]*\d*(?:\.(\d+))?(hh|h|ll|l|L|z)?([diouxXfFeEgGs])/, (s, prec, _l, conv) => {
      const n = typeof v === 'boolean' ? (v ? 1 : 0) : Number(v);
      if ('diou'.includes(conv)) return String(Math.trunc(n || 0));
      if ('xX'.includes(conv)) { const h = (Math.trunc(n || 0) >>> 0).toString(16); return conv === 'X' ? h.toUpperCase() : h; }
      if ('fFeEgG'.includes(conv)) return isNaN(n) ? String(v) : n.toFixed(prec === undefined ? 6 : Number(prec)).replace(/^(-?\d+\.\d*?)0+$/, prec === undefined ? '$1' : '$&').replace(/\.$/, '');
      return String(v);
    }).replace(/\u0000/g, '%');
  },
  condVisible(w) {
    const b = w.bind;
    if (!b || typeof b !== 'object') return true;
    if (b.visible !== undefined && !this.condValue(b.visible)) return false;
    if (b.hidden !== undefined && this.condValue(b.hidden)) return false;
    return true;
  },
});
