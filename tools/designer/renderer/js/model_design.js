// Project model (part of `M`, loaded after model.js): the look of the screens - converting to
// another theme, the library of parts, templates, copying a style, designer-only marks of a widget.
'use strict';

Object.assign(M, {
  // ---- the band of an open screen keyboard (field name, typed value, range), as src/ui_input.cpp places it -------------
  // It comes on top of the keys, outside the keyboard's h: size_keyboard() lets the keys give up height where keys and
  // band do not fit the screen (an aligned keyboard keeps its bottom edge), place_keyboard() brings the keys into the
  // display (#962), put_band() puts the band above them, below them where there is no room above (a top keyboard).
  // top, h: where the keyboard is drawn (its own y / h, px on the screen); H: the screen's height. About 64 px high
  // (4 + the box row 36 + 2 + a 14 px line + 4; more with a large field font).
  KB_BAND_H: 64,
  keyboardBand(top, h, H, align) {
    const bandH = this.KB_BAND_H;
    let keysTop = top, keysH = h;
    if (keysH + bandH > H) {
      keysH = Math.max(H - bandH, 0);
      const a = String(align || 'top_left').toLowerCase();
      if (a.startsWith('bottom')) keysTop = top + h - keysH;
      else if (a === 'center' || a === 'left_mid' || a === 'right_mid') keysTop = top + Math.round((h - keysH) / 2);
    }
    if (keysTop + keysH > H) keysTop = Math.max(H - keysH, 0);
    if (keysTop < 0) keysTop = 0;
    const bandY = keysTop - bandH >= 0 ? keysTop - bandH : keysTop + keysH;
    return { keysTop, keysH, bandY, bandH };
  },

  // ---- another theme: the colours written on the screens, for a light or a dark theme ------------
  // A colour is turned over in lightness and keeps its hue: a dark panel becomes a light one, white
  // text dark text. Colours that stand out (saturated, of middle lightness: a green lamp, a red
  // button, the blue of a selection) stay as they are - they read on both. Only "#rgb" / "#rrggbb"
  // strings under a key that names a colour are touched (bg_color, text_color, color, colors, the
  // maps of a bind to a colour, the zones of a meter ...); palette names stay.
  invertColor(hex) {
    const m = /^#([0-9a-f]{3}|[0-9a-f]{6})$/i.exec(String(hex).trim());
    if (!m) return hex;
    let h = m[1];
    if (h.length === 3) h = h.split('').map(c => c + c).join('');
    const r = parseInt(h.slice(0, 2), 16) / 255, g = parseInt(h.slice(2, 4), 16) / 255, b = parseInt(h.slice(4, 6), 16) / 255;
    const max = Math.max(r, g, b), min = Math.min(r, g, b), l = (max + min) / 2, d = max - min;
    const s = d === 0 ? 0 : d / (1 - Math.abs(2 * l - 1));
    if (s > 0.35 && l > 0.3 && l < 0.7) return hex;                      // an accent: reads on both
    let hue = 0;
    if (d) hue = max === r ? ((g - b) / d) % 6 : max === g ? (b - r) / d + 2 : (r - g) / d + 4;
    const l2 = 1 - l, c = (1 - Math.abs(2 * l2 - 1)) * s, x = c * (1 - Math.abs((hue % 2 + 2) % 2 - 1)), o = l2 - c / 2;
    const [r1, g1, b1] = hue < 1 ? [c, x, 0] : hue < 2 ? [x, c, 0] : hue < 3 ? [0, c, x] : hue < 4 ? [0, x, c] : hue < 5 ? [x, 0, c] : [c, 0, x];
    const to = v => Math.round(Math.min(1, Math.max(0, v + o)) * 255).toString(16).padStart(2, '0');
    return '#' + to(r1) + to(g1) + to(b1);
  },
  // -> the number of colours changed; false when there is nothing to do (already that theme)
  convertTheme(dark) {
    const st = this.st;
    if (!st.project) return false;
    const now = !(st.project.theme && st.project.theme.dark === false);
    if (now === !!dark) return false;
    let changed = 0;
    const visit = (o, inColor) => {
      if (Array.isArray(o)) { o.forEach((v, i) => { if (typeof v === 'string') { const n = inColor ? this.invertColor(v) : v; if (n !== v) { o[i] = n; changed++; } } else visit(v, inColor); }); return; }
      if (!o || typeof o !== 'object') return;
      for (const k of Object.keys(o)) {
        const c = inColor || /colou?r|^zones$/i.test(k);
        const v = o[k];
        if (typeof v === 'string') { if (c) { const n = this.invertColor(v); if (n !== v) { o[k] = n; changed++; } } }
        else visit(v, c);
      }
    };
    // A button's text is white unless written: on a background that became light it must turn dark,
    // where the background is written - also per state, where a bind gives the background.
    const light = c => { const m = /^#([0-9a-f]{6})$/i.exec(this.invertColor(this.invertColor(c)) || '');
      if (!m) return false;
      const v = parseInt(m[1], 16), r = (v >> 16) & 255, g = (v >> 8) & 255, b = v & 255;
      return (0.299 * r + 0.587 * g + 0.114 * b) / 255 > 0.6; };
    const textOn = c => light(c) ? '#1f2933' : '#ffffff';
    const buttons = o => {
      if (Array.isArray(o)) { o.forEach(buttons); return; }
      if (!o || typeof o !== 'object') return;
      if (o.type === 'button' && !dark) {
        const st0 = o.style || {};
        if (typeof st0.bg_color === 'string' && !st0.text_color && light(st0.bg_color)) { o.style = Object.assign({}, st0, { text_color: textOn(st0.bg_color) }); changed++; }
        const bb = o.bind && typeof o.bind === 'object' ? o.bind.bg_color : null;
        if (bb && typeof bb === 'object' && bb.map && typeof bb.map === 'object' && !o.bind.text_color && !(o.style && o.style.text_color)) {
          const map = {};
          let any = false;
          for (const k of Object.keys(bb.map)) { map[k] = typeof bb.map[k] === 'string' ? textOn(bb.map[k]) : '#ffffff'; any = any || map[k] !== '#ffffff'; }
          if (any) { o.bind = Object.assign({}, o.bind, { text_color: Object.assign({}, bb, { map }) }); changed++; }
        }
      }
      if (Array.isArray(o.children)) o.children.forEach(buttons);
    };
    this.mutate(() => {
      for (const s of st.screens) { visit(s.data, false); buttons(s.data); }
      st.project.theme = Object.assign({}, st.project.theme, { dark: !!dark });
    });
    return changed;
  },

  // ---- the library: groups of widgets kept for use in any project ---------------
  // A part is { name, widgets: [...] }: plain data, kept in the settings of the designer (not in
  // the project: the runtime and older designers never see it). What comes from outside - a file
  // somebody sent - goes through libraryClean(): nothing but data gets in.
  LIBRARY_MAX: 200, LIBRARY_WIDGETS_MAX: 2000,
  // true for a path that leaves the project folder (absolute, a drive, "..", a share)
  pathLeavesProject(p) { return U.pathLeavesProject(p); },
  // -> { part, dropped: [what was left out] }, or { part: null, error }
  libraryClean(raw) {
    const dropped = [];
    if (!raw || typeof raw !== 'object' || Array.isArray(raw)) return { part: null, error: 'a part is { "name": ..., "widgets": [...] }' };
    const name = String(raw.name === undefined || raw.name === null ? '' : raw.name).replace(/[\u0000-\u001f\u007f]/g, ' ').trim().slice(0, 64);
    if (!name) return { part: null, error: 'a part has no name' };
    if (!Array.isArray(raw.widgets) || !raw.widgets.length) return { part: null, error: 'part "' + name + '" has no widgets' };
    let count = 0, tooMany = false;
    const value = (v, depth) => {
      if (v === null || typeof v === 'boolean') return v;
      if (typeof v === 'number') return isFinite(v) ? v : undefined;
      if (typeof v === 'string') return v.length > 20000 ? v.slice(0, 20000) : v;
      if (typeof v !== 'object' || depth > 24) return undefined;          // (functions, symbols, what is nested too deep)
      if (Array.isArray(v)) return v.slice(0, 5000).map(x => value(x, depth + 1)).filter(x => x !== undefined);
      const out = {};
      for (const k of Object.keys(v)) {
        if (k === '__proto__' || k === 'constructor' || k === 'prototype') { dropped.push('key ' + k); continue; }
        if (k === 'src' && typeof v[k] === 'string' && this.pathLeavesProject(v[k])) { dropped.push('image ' + v[k].slice(0, 80)); continue; }
        const x = value(v[k], depth + 1);
        if (x !== undefined) out[k] = x;
      }
      return out;
    };
    const widget = (w, depth) => {
      if (!w || typeof w !== 'object' || Array.isArray(w) || typeof w.type !== 'string' || !w.type || depth > 20) { dropped.push('something that is no widget'); return undefined; }
      if (++count > this.LIBRARY_WIDGETS_MAX) { tooMany = true; return undefined; }
      const kids = Array.isArray(w.children) ? w.children.map(c => widget(c, depth + 1)).filter(Boolean) : undefined;
      const out = value(Object.assign({}, w, { children: undefined }), 0) || {};
      delete out.children;
      if (kids && kids.length) out.children = kids;
      return out;
    };
    const widgets = raw.widgets.map(w => widget(w, 0)).filter(Boolean);
    if (tooMany) return { part: null, error: 'part "' + name + '" has more than ' + this.LIBRARY_WIDGETS_MAX + ' widgets' };
    if (!widgets.length) return { part: null, error: 'part "' + name + '" has no widgets' };
    return { part: { name, widgets }, dropped };
  },
  // The selected widgets as a part: copies, moved so that the group begins at 0, 0.
  libraryPartFromSelection(name) {
    const ws = this.copySelection();
    if (!ws.length) return null;
    const free = ws.filter(w => !w.align || w.align === 'top_left');
    if (free.length === ws.length) {
      const x0 = Math.min(...ws.map(w => U.num(w.x, 0))), y0 = Math.min(...ws.map(w => U.num(w.y, 0)));
      for (const w of ws) { w.x = U.num(w.x, 0) - x0; w.y = U.num(w.y, 0) - y0; }
    }
    return this.libraryClean({ name, widgets: ws }).part;
  },
  libraryExport(parts) { return U.toJson({ hml_library: 1, parts: parts || [] }); },
  // The text of a library file into a list of parts. A part with a name that is there already
  // takes its place. Read as JSON and nothing else. -> { parts, added, replaced, errors, dropped }
  libraryImport(text, existing) {
    const parts = (existing || []).slice(), errors = [], dropped = [];
    let added = 0, replaced = 0, data;
    try { data = U.parseJson(text); } catch (e) { return { parts, added, replaced, dropped, errors: ['not a library file: ' + e.message] }; }
    const list = Array.isArray(data) ? data : data && Array.isArray(data.parts) ? data.parts : null;
    if (!list) return { parts, added, replaced, dropped, errors: ['not a library file: no "parts"'] };
    for (const raw of list) {
      const r = this.libraryClean(raw);
      if (!r.part) { errors.push(r.error); continue; }
      for (const d of r.dropped) dropped.push(r.part.name + ': ' + d);
      const i = parts.findIndex(p => p.name === r.part.name);
      if (i >= 0) { parts[i] = r.part; replaced++; }
      else if (parts.length >= this.LIBRARY_MAX) errors.push('the library is full (' + this.LIBRARY_MAX + ' parts): "' + r.part.name + '" is left out');
      else { parts.push(r.part); added++; }
    }
    return { parts, added, replaced, errors, dropped };
  },
  // Put a part where a paste would go. -> the number of widgets
  pastePart(part) {
    const r = this.libraryClean(part);
    if (!r.part || !this.screen()) return 0;
    this.paste(r.part.widgets);
    return r.part.widgets.length;
  },

  // ---- templates: a screen built on another one ("template": "<screen>") ----------
  // The screens a screen is built on, the outermost first, and why the chain ends early ('' = it does not).
  templateChain(scr) {
    const layers = [], seen = [scr && scr.name];
    let problem = '', next = scr && scr.template;
    if (next !== undefined && (typeof next !== 'string' || !next)) return { layers, problem: 'template: the name of a screen' };
    while (next) {
      const t = this.st.screens.find(s => s.data.name === next);
      if (next === seen[0] && seen.length === 1) { problem = 'a screen is not its own template'; break; }
      if (!t) { problem = 'unknown template "' + next + '"'; break; }
      if (seen.includes(next)) { problem = 'the templates form a ring (' + next + ')'; break; }
      if (t.data.popup) { problem = 'the template "' + next + '" is a popup'; break; }
      if (seen.length > 8) { problem = 'more than 8 templates on top of each other'; break; }
      seen.push(next);
      layers.unshift(t.data);
      next = typeof t.data.template === 'string' ? t.data.template : '';
    }
    return { layers, problem };
  },
  // A widget the canvas draws on `scr` from its templates: the screen it really belongs to and its path there
  // (layer: its index in templateChain(scr).layers; path: its path in that screen) -> { template, index, path } or null
  // (a click on it opens that screen there: it is not selected on the screen that uses the template)
  templateOrigin(scr, layer, path) {
    const t = this.templateChain(scr).layers[layer];
    if (!t || !Array.isArray(path) || !path.length) return null;
    let w = t;
    for (const i of path) { w = w && Array.isArray(w.children) ? w.children[i] : undefined; if (!w) return null; }
    const index = this.st.screens.findIndex(s => s.data === t);
    return index < 0 ? null : { template: t.name, index, path: path.slice() };
  },
  // the names in "${name}" of the texts of the templates of a screen (without the built-in "screen")
  templatePlaceholders(scr) {
    const out = new Set();
    const visit = v => {
      if (typeof v === 'string') { for (const m of v.matchAll(/\$\{([^}]*)\}/g)) out.add(m[1]); }
      else if (v && typeof v === 'object') for (const x of Array.isArray(v) ? v : Object.values(v)) visit(x);
    };
    for (const layer of this.templateChain(scr).layers) visit(layer.children);
    out.delete('screen');
    return [...out];
  },
  // a widget tree of a template with its "${name}" filled by what the screen gives
  templateFill(v, scr) {
    const args = { screen: scr.name };
    if (scr.template_args && typeof scr.template_args === 'object' && !Array.isArray(scr.template_args))
      for (const [k, x] of Object.entries(scr.template_args)) if (['string', 'number', 'boolean'].includes(typeof x)) args[k] = String(x);
    const fill = x => {
      if (typeof x === 'string') return x.includes('${') ? x.replace(/\$\{([^}]*)\}/g, (m, k) => (Object.prototype.hasOwnProperty.call(args, k) ? args[k] : '')) : x;
      if (Array.isArray(x)) return x.map(fill);
      if (x && typeof x === 'object') { const o = {}; for (const k of Object.keys(x)) o[k] = fill(x[k]); return o; }
      return x;
    };
    return fill(v);
  },
  templateProblems() {
    const out = [];
    this.st.screens.forEach((s, si) => {
      const scr = s.data, loc = { screen: si, path: [] }, say = text => out.push(Object.assign({ text: 'screen "' + scr.name + '": ' + text }, loc));
      const args = scr.template_args;
      if (args !== undefined && scr.template === undefined) say('template_args without a template');
      if (args !== undefined && (!args || typeof args !== 'object' || Array.isArray(args))) say('template_args is { "name": value }');
      if (scr.template === undefined) return;
      const chain = this.templateChain(scr);
      if (chain.problem) { say(chain.problem); return; }
      const given = args && typeof args === 'object' && !Array.isArray(args) ? args : {}, wanted = this.templatePlaceholders(scr);
      for (const k of Object.keys(given)) {
        if (!['string', 'number', 'boolean'].includes(typeof given[k])) say('template_args: "' + k + '" is a text, a number or true / false');
        if (!wanted.includes(k) && k !== 'screen') say('template_args: "' + k + '" is not used by the template');
      }
      for (const k of wanted) if (!(k in given)) say('the template has ${' + k + '}: give it under "template_args" (it is shown as nothing)');
    });
    return out;
  },

  // ---- style: copy the look of one widget onto others ------------------------
  styleOf(w) { const o = {}; for (const k of Object.keys(w || {})) if (/^style/.test(k)) o[k] = U.clone(w[k]); return o; },
  pasteStyle(styles) {
    const sels = this.selection();
    if (!styles || !sels.length) return;
    this.mutate(() => {
      for (const p of sels) {
        const w = this.get(p);
        for (const k of Object.keys(w)) if (/^style/.test(k)) delete w[k];
        Object.assign(w, U.clone(styles));
      }
    });
  },

  // ---- designer-only marks on a widget: "designer": { "locked": true, "hidden": true } ----
  // locked: cannot be clicked or moved on the canvas (a background). hidden: not drawn on the
  // canvas, to reach what is below. The runtime does not look at them.
  flag(w, k) { return !!(w && w.designer && w.designer[k]); },
  setFlag(k, on) {
    const sels = this.selection();
    if (!sels.length) return;
    this.mutate(() => {
      for (const p of sels) {
        const w = this.get(p);
        if (on) { w.designer = w.designer || {}; w.designer[k] = true; }
        else if (w.designer) { delete w.designer[k]; if (!Object.keys(w.designer).length) delete w.designer; }
      }
    });
  },
  anyFlag(k) { let f = false; const walk = w => { if (this.flag(w, k)) f = true; (w.children || []).forEach(walk); }; if (this.screen()) walk(this.screen()); return f; },
  clearFlag(k) {
    this.mutate(() => {
      // no k: hidden and locked ("Show all / unlock all") - not group: it took every group apart, unsaid
      const ks = k ? [k] : ['hidden', 'locked'];
      const walk = w => { if (w.designer) { for (const x of ks) delete w.designer[x]; if (!Object.keys(w.designer).length) delete w.designer; } (w.children || []).forEach(walk); };
      walk(this.screen());
    });
  },
});
