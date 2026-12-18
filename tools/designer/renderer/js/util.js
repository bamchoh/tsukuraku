// Small DOM / JSON helpers shared by the designer modules (classic scripts, global `U`).
'use strict';

const U = {
  // el('div', {class:'x', onclick: fn, title:'..'}, child, 'text', ...)
  el(tag, attrs, ...children) {
    const e = document.createElement(tag);
    // Texts of the user interface are shown in the chosen language (I18N). Only elements that
    // are "chrome" by their nature are looked at - buttons, headings, labels, hints - so that
    // what the user wrote (widget texts on the canvas, names in the tree) is never translated.
    const tr = (typeof I18N !== 'undefined') ? I18N : null;
    const chrome = tr && (U.CHROME_TAGS.includes(tag) || (attrs && typeof attrs.class === 'string' && /(^| )(hint|warn|ok|dim)( |$)/.test(attrs.class)));
    if (attrs) {
      for (let [k, v] of Object.entries(attrs)) {
        if (v === undefined || v === null || v === false) continue;
        if (tr && (k === 'title' || k === 'placeholder') && typeof v === 'string') v = tr.t(v);
        if (k === 'class') e.className = v;
        else if (k === 'style' && typeof v === 'object') Object.assign(e.style, v);
        else if (k.startsWith('on') && typeof v === 'function') e.addEventListener(k.slice(2), v);
        else if (k === 'dataset') Object.assign(e.dataset, v);
        else if (k in e && k !== 'list') { try { e[k] = v; } catch (_) { e.setAttribute(k, v); } }
        else e.setAttribute(k, v);
      }
    }
    // a row or a tile that does something when clicked (the tree, the lists of screens, drivers, scripts, recent projects):
    // reached with Tab and pressed with Enter / Space like a button (onKey in app.js), not by the mouse only
    if (attrs && typeof attrs.onclick === 'function' && /^(div|li|span|tr)$/.test(tag) && attrs.tabindex === undefined) { e.tabIndex = 0; e.setAttribute('role', 'button'); }
    for (const c of children.flat()) {
      if (c === undefined || c === null || c === false) continue;
      e.append(c instanceof Node ? c : document.createTextNode(chrome && typeof c === 'string' ? tr.t(c) : String(c)));
    }
    return e;
  },
  // An SLMP (MELSEC) device address as the runtime reads it (src/slmp.cpp): { dev, number, bit } or null.
  SLMP_DEVICES: [['STS', 0, 1], ['STC', 0, 1], ['STN', 0, 0], ['SM', 0, 1], ['SD', 0, 0], ['SB', 1, 1], ['SW', 1, 0], ['SS', 0, 1], ['SC', 0, 1],
    ['SN', 0, 0], ['DX', 1, 1], ['DY', 1, 1], ['TS', 0, 1], ['TC', 0, 1], ['TN', 0, 0], ['CS', 0, 1], ['CC', 0, 1], ['CN', 0, 0], ['ZR', 1, 0],
    ['D', 0, 0], ['W', 1, 0], ['R', 0, 0], ['Z', 0, 0], ['M', 0, 1], ['X', 1, 1], ['Y', 1, 1], ['B', 1, 1], ['L', 0, 1], ['F', 0, 1], ['V', 0, 1], ['S', 0, 1]],
  slmpAddress(text) {
    const s = String(text === undefined || text === null ? '' : text).replace(/\s+/g, '').toUpperCase();
    if (!s || s.length > 16) return null;
    for (const [name, hex, bit] of U.SLMP_DEVICES) {
      if (!s.startsWith(name) || !/^[0-9A-F]/.test(s.slice(name.length))) continue;
      const m = /^([0-9A-F]+)(?:\.([0-9A-F]+))?$/.exec(s.slice(name.length));
      if (!m || m[1].length > 8 || (!hex && /[A-F]/.test(m[1]))) return null;
      const number = parseInt(m[1], hex ? 16 : 10);
      if (number > 0xFFFFFF) return null;
      if (m[2] !== undefined && (bit || m[2].length > 1)) return null;
      return { dev: name, number, bit: m[2] === undefined ? -1 : parseInt(m[2], 16) };
    }
    return null;
  },
  // A FINS (OMRON) address as the runtime reads it (src/fins.cpp): { area, number, bit } or null.
  finsAddress(text) {
    const s = String(text === undefined || text === null ? '' : text).replace(/\s+/g, '').toUpperCase();
    if (!s || s.length > 16) return null;
    let area, rest, max = 65535;
    let m = /^E(?:M)?([0-9A-F]{1,2})_(.*)$/.exec(s);
    if (/^[0-9]/.test(s)) { area = 'CIO'; rest = s; }
    else if (s[0] === 'E' && s.includes('_')) {
      if (!m || parseInt(m[1], 16) > 0x18) return null;
      area = 'E' + m[1]; rest = m[2];
    }
    else {
      m = /^(CIO|DM|W|H|A|D|T|C)([0-9].*)$/.exec(s);
      if (!m) return null;
      area = m[1] === 'DM' ? 'D' : m[1]; rest = m[2];
      if (area === 'T' || area === 'C') max = 32767;
    }
    m = /^([0-9]{1,6})(?:\.([0-9]{1,2}))?$/.exec(rest);
    if (!m) return null;
    const number = parseInt(m[1], 10);
    if (number > max) return null;
    if (m[2] !== undefined && (parseInt(m[2], 10) > 15 || area === 'T' || area === 'C')) return null;
    return { area, number, bit: m[2] === undefined ? -1 : parseInt(m[2], 10) };
  },
  // An S7 (Siemens) address as the runtime reads it (src/s7.cpp): { area, db, number, bit, size } or null.
  // area: I (also E), Q (also A), M, DB; size: bytes (1 2 4); bit -1 = not a bit.
  s7Address(text) {
    let s = String(text === undefined || text === null ? '' : text).replace(/\s+/g, '').toUpperCase();
    if (s.length > 25) return null;
    if (s[0] === '%') s = s.slice(1);
    let area, db = 0, rest;
    let m = /^DB([0-9]{1,5})\.DB([XBWD].*)$/.exec(s);
    if (m) {
      db = parseInt(m[1], 10);
      if (db < 1 || db > 65535) return null;
      area = 'DB'; rest = m[2];
    }
    else {
      m = /^([IEQAM])(.+)$/.exec(s);
      if (!m) return null;
      area = { I: 'I', E: 'I', Q: 'Q', A: 'Q', M: 'M' }[m[1]]; rest = m[2];
    }
    m = /^([XBWD]?)([0-9]{1,5})(?:\.([0-9]))?$/.exec(rest);
    if (!m) return null;
    const isBit = m[1] === 'X' || m[1] === '';
    const size = m[1] === 'W' ? 2 : m[1] === 'D' ? 4 : 1;
    const number = parseInt(m[2], 10);
    if (number + size - 1 > 65535) return null;
    if (isBit !== (m[3] !== undefined) || (isBit && parseInt(m[3], 10) > 7)) return null;
    return { area, db, number, bit: isBit ? parseInt(m[3], 10) : -1, size };
  },
  // An EtherNet/IP tag name as the runtime reads it (src/enip.cpp): { segments: [{ name, index: [..] }], bit } or null.
  // "Tank_Level", "Program:Main.Count", "Line.Speed", "Values[3]", "Grid[1,2]", "Flags.5" (bit -1 = not a bit).
  enipAddress(text) {
    const s = String(text === undefined || text === null ? '' : text).replace(/\s+/g, '');
    if (!s || s.length > 256) return null;
    const start = c => /[A-Za-z_]/.test(c || ''), inner = c => /[A-Za-z0-9_]/.test(c || ''), digit = c => /[0-9]/.test(c || '');
    const segments = [];
    let i = 0;
    for (;;) {
      const first = !segments.length;
      if (!first && digit(s[i])) {                       // a bit of the integer before it, the last thing
        const m = /^[0-9]{1,2}$/.exec(s.slice(i));
        if (!m || parseInt(m[0], 10) > 63) return null;
        return { segments, bit: parseInt(m[0], 10) };
      }
      if (!start(s[i])) return null;
      const from = i;
      while (i < s.length && (inner(s[i]) || (first && s[i] === ':'))) {
        if (s[i] === ':' && (s[i - 1] === ':' || !inner(s[i + 1]))) return null;
        i++;
      }
      if (i - from > 128) return null;
      const seg = { name: s.slice(from, i), index: [] };
      if (s[i] === '[') {
        i++;
        for (;;) {
          const m = /^[0-9]{1,10}/.exec(s.slice(i));
          if (!m || digit(s[i + m[0].length]) || Number(m[0]) > 4294967295) return null;
          seg.index.push(Number(m[0]));
          i += m[0].length;
          if (s[i] === ',') { i++; if (seg.index.length >= 3) return null; continue; }
          if (s[i] === ']') { i++; break; }
          return null;
        }
      }
      segments.push(seg);
      if (i === s.length) return { segments, bit: -1 };
      if (s[i] !== '.') return null;
      i++;
    }
  },
  // the width of a text in "half-width" units (a CJK character counts 2): for "may not fit"
  textWidth(s) { let n = 0; for (const c of String(s)) n += /[\u1100-\u115F\u2E80-\uA4CF\uAC00-\uD7A3\uF900-\uFAFF\uFE30-\uFE4F\uFF00-\uFF60\uFFE0-\uFFE6]/.test(c) ? 2 : 1; return n; },
  // rows of a pasted table: commas or tabs, "..." with "" inside
  parseTable(text) {
    const rows = [];
    let row = [], cell = '', q = false;
    const src = String(text || '').replace(/^\uFEFF/, '');
    for (let i = 0; i < src.length; i++) {
      const c = src[i];
      if (q) { if (c === '"' && src[i + 1] === '"') { cell += '"'; i++; } else if (c === '"') q = false; else cell += c; continue; }
      if (c === '"') q = true;
      else if (c === ',' || c === '\t') { row.push(cell); cell = ''; }
      else if (c === '\r') continue;
      else if (c === '\n') { row.push(cell); if (row.some(x => x !== '')) rows.push(row); row = []; cell = ''; }
      else cell += c;
    }
    row.push(cell);
    if (row.some(x => x !== '')) rows.push(row);
    return rows;
  },
  CHROME_TAGS: ['button', 'summary', 'h3', 'h4', 'th', 'label'],

  svg(tag, attrs, ...children) {
    const e = document.createElementNS('http://www.w3.org/2000/svg', tag);
    if (attrs) for (const [k, v] of Object.entries(attrs)) if (v !== undefined && v !== null) e.setAttribute(k, v);
    for (const c of children.flat()) if (c) e.append(c);
    return e;
  },

  clone(o) { return o === undefined ? undefined : JSON.parse(JSON.stringify(o)); },

  // How deep a project's JSON and the widgets of a screen may be nested: the limits of the runtime (src/json_safe.hpp
  // kMaxJsonDepth, src/jsonutil.hpp kMaxWidgetDepth). A file nested thousands of levels deep - made by a program, not
  // by a person - is refused with a message here: the tree, the canvas and undo all walk the widgets level by level,
  // and such a file hung the designer or ended it with "Maximum call stack size exceeded".
  MAX_JSON_DEPTH: 200,
  MAX_WIDGET_DEPTH: 64,
  // How deep the lists and objects of a JSON text are nested (brackets in strings are not counted). No recursion.
  jsonDepth(text) {
    let depth = 0, max = 0, inStr = false;
    for (let i = 0; i < text.length; i++) {
      const c = text.charCodeAt(i);
      if (inStr) { if (c === 92) i++; else if (c === 34) inStr = false; continue; }
      if (c === 34) inStr = true;
      else if (c === 91 || c === 123) { if (++depth > max) max = depth; }
      else if (c === 93 || c === 125) depth--;
    }
    return max;
  },
  // JSON.parse for a text from outside (a file, a field somebody pasted into): not nested deeper than the runtime takes
  parseJson(text) {
    text = String(text);
    if (text.charCodeAt(0) === 0xFEFF) text = text.slice(1);
    if (this.jsonDepth(text) > this.MAX_JSON_DEPTH) throw new Error('nested deeper than ' + this.MAX_JSON_DEPTH + ' levels');
    return JSON.parse(text);
  },
  // True when the "children" below w go deeper than `limit` levels. No recursion.
  childrenDeeperThan(w, limit) {
    if (limit === undefined) limit = this.MAX_WIDGET_DEPTH;
    let level = [w];
    for (let depth = 0; level.length; depth++) {
      const next = [];
      for (const x of level) if (x && typeof x === 'object' && Array.isArray(x.children)) for (const c of x.children) next.push(c);
      if (next.length && depth >= limit) return true;
      level = next;
    }
    return false;
  },
  // "" or why a screen (or a list of widgets) is not taken
  widgetDepthProblem(w) {
    return this.childrenDeeperThan(w) ? 'its widgets are nested deeper than ' + this.MAX_WIDGET_DEPTH + ' levels ("children"): the runtime does not build such a screen' : '';
  },

  // JSON with // and /* */ comments (the runtime accepts them too)
  parseLooseJson(text) {
    text = String(text);
    if (text.charCodeAt(0) === 0xFEFF) text = text.slice(1);
    if (this.jsonDepth(text) > this.MAX_JSON_DEPTH) throw new Error('nested deeper than ' + this.MAX_JSON_DEPTH + ' levels');
    try { return JSON.parse(text); } catch (_) { /* fall through */ }
    let out = '', i = 0, inStr = false;
    while (i < text.length) {
      const c = text[i], n = text[i + 1];
      if (inStr) {
        out += c;
        if (c === '\\') { out += n || ''; i += 2; continue; }
        if (c === '"') inStr = false;
        i++; continue;
      }
      if (c === '"') { inStr = true; out += c; i++; continue; }
      if (c === '/' && n === '/') { while (i < text.length && text[i] !== '\n') i++; continue; }
      if (c === '/' && n === '*') { i += 2; while (i < text.length && !(text[i] === '*' && text[i + 1] === '/')) i++; i += 2; continue; }
      out += c; i++;
    }
    return JSON.parse(out);
  },

  toJson(obj) { return JSON.stringify(obj, null, 2) + '\n'; },
  // The whole numbers of a JSON text that are too long to be kept exactly (beyond 2^53, about 15 digits): the designer
  // reads them rounded, and a Save writes the rounded number (9007199254740993 comes back as ...992). -> the first 20
  unsafeNumbers(text) {
    const out = [], re = /"(?:[^"\\]|\\.)*"|(?<![\d.])-?\d{16,}(?![\d.eE])/g;
    for (let m; out.length < 20 && (m = re.exec(String(text || '')));) {
      if (m[0][0] === '"') continue;
      try { if (BigInt(m[0]) !== BigInt(Number(m[0]))) out.push(m[0]); } catch (_) { /* not a number after all */ }
    }
    return out;
  },

  PALETTE: {
    red: '#F44336', pink: '#E91E63', purple: '#9C27B0', deep_purple: '#673AB7', indigo: '#3F51B5',
    blue: '#2196F3', light_blue: '#03A9F4', cyan: '#00BCD4', teal: '#009688', green: '#4CAF50',
    light_green: '#8BC34A', lime: '#CDDC39', yellow: '#FFEB3B', amber: '#FFC107', orange: '#FF9800',
    deep_orange: '#FF5722', brown: '#795548', grey: '#9E9E9E', gray: '#9E9E9E', blue_grey: '#607D8B',
    white: '#FFFFFF', black: '#000000',
  },

  // a colour the device can draw (src/ui_style.cpp color_valid): "#rgb", "#rrggbb" or a palette name; empty is "none
  // given"; "none" for a shape's fill / empty_fill / stroke (they draw nothing then). navy, #12, rgb(): not.
  colorOk(s, key) {
    if (s === undefined || s === '') return true;
    if (typeof s !== 'string') return false;
    if (s === 'none') return ['fill', 'empty_fill', 'stroke'].includes(key);
    return /^#([0-9a-f]{3}|[0-9a-f]{6})$/i.test(s) || Object.prototype.hasOwnProperty.call(U.PALETTE, s);
  },
  cssColor(v, fallback) {
    if (v === undefined || v === null || v === '') return fallback;
    if (typeof v === 'number') return '#' + v.toString(16).padStart(6, '0');
    const s = String(v).trim();
    if (s[0] === '#') return s;
    if (/^[0-9a-fA-F]{6}$/.test(s)) return '#' + s;
    if (/^0x[0-9a-fA-F]{6}$/.test(s)) return '#' + s.slice(2);
    return U.PALETTE[s.toLowerCase()] || fallback;
  },

  // value → "#rrggbb" for <input type=color>
  hex6(v, fallback) {
    const c = U.cssColor(v, fallback) || '#000000';
    if (/^#[0-9a-fA-F]{3}$/.test(c)) return '#' + c[1] + c[1] + c[2] + c[2] + c[3] + c[3];
    return c.slice(0, 7);
  },

  cssSize(v) {
    if (v === undefined || v === null || v === '') return null;
    if (typeof v === 'number') return v + 'px';
    const s = String(v).trim().toLowerCase();
    if (s === 'content') return 'auto';
    if (s === 'full') return '100%';
    if (s.endsWith('%')) return s;
    const n = parseFloat(s);
    return isNaN(n) ? null : n + 'px';
  },

  num(v, d) { const n = typeof v === 'number' ? v : parseFloat(v); return isNaN(n) ? d : n; },

  // "0.2.1" <-> [0,2,1]
  pathStr(p) { return p ? p.join('.') : ''; },
  pathArr(s) { return s === '' || s == null ? [] : String(s).split('.').map(Number); },
  samePath(a, b) { return !!a && !!b && a.length === b.length && a.every((v, i) => v === b[i]); },

  basename(p) { return String(p).replace(/\\/g, '/').split('/').pop(); },
  // a project saved as one file (<name>.hmlproj) rather than as a folder with project.json
  isProjectFile(p) { return /\.hmlproj$/i.test(String(p || '')); },
  // a file / folder name made from a title: letters, digits, . _ - only
  safeName(text, fallback) {
    return (String(text || '').replace(/[^A-Za-z0-9_.-]+/g, '-').replace(/^[-.]+|[-.]+$/g, '') || fallback || 'project').toLowerCase();
  },
  // (the folder of a file at the root of a drive is "Q:/", and of one at the root "/": "Q:" alone means "where the
  // program was started, on drive Q" to Windows - a project saved there went into the designer's working folder)
  dirname(p) {
    const s = String(p).replace(/\\/g, '/'), i = s.lastIndexOf('/');
    if (i < 0) return '.';
    const d = s.slice(0, i);
    return d === '' || /^[A-Za-z]:$/.test(d) ? d + '/' : d;
  },
  // the root of a drive, of a share or of the file system: no folder that has a name
  isRootDir(dir) { return /^(|[A-Za-z]:|\/\/[^/]+(\/[^/]+)?)\/*$/.test(String(dir).replace(/\\/g, '/')); },
  joinPath(a, b) { return String(a).replace(/[\\/]+$/, '') + '/' + String(b).replace(/^[\\/]+/, ''); },
  // One part of a path that Windows takes for a device, not a file: CON, PRN, AUX, NUL, COM0-9, LPT0-9 - whatever
  // follows the first dot, in any case of letters ("con.json", "NUL.txt", "aux .png"). As windows_device_name of the
  // runtime (src/project_archive.cpp).
  windowsDeviceName(part) {
    return /^(CON|PRN|AUX|NUL|CONIN\$|CONOUT\$|(COM|LPT)[0-9¹²³])$/.test(String(part).split('.')[0].replace(/ +$/, '').toUpperCase());
  },
  // true for a path that leaves the project folder (absolute, a drive, a scheme, "..", a share), or names a device
  pathLeavesProject(p) {
    const s = String(p).replace(/\\/g, '/');
    return /^\//.test(s) || /^[A-Za-z]:/.test(s) || /^[a-z][a-z0-9+.-]*:/i.test(s) || s.split('/').some(part => part === '..' || U.windowsDeviceName(part));
  },
  // The file:// address of a file of the project (an image on the canvas), or '' when the path leaves the project folder:
  // the runtime shows only files inside it (image_path in src/ui_style.cpp), and the designer reads no other file
  // either - a project from somebody else could name any file of this PC, or of a share (which gives away who asks).
  // (tests/assets/image_paths.json: the paths both are tested with)
  projectFileUrl(dir, rel) {
    if (!dir || typeof rel !== 'string' || !rel || U.pathLeavesProject(rel)) return '';
    return U.fileUrl(U.joinPath(dir, rel));
  },
  // (# and ? are part of a file name, not the start of the address's fragment / query: images of a project in a
  // folder such as "line #2" were not drawn)
  fileUrl(p) { let s = String(p).replace(/\\/g, '/'); if (!s.startsWith('/')) s = '/' + s; return 'file://' + encodeURI(s).replace(/#/g, '%23').replace(/\?/g, '%3F'); },

  esc(s) { return String(s).replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c])); },

  // keydown handler for code textareas: Tab inserts two spaces instead of leaving the field
  tabKey(e) {
    if (e.key !== 'Tab' || e.shiftKey || e.ctrlKey || e.altKey) return;
    e.preventDefault();
    const t = e.target, a = t.selectionStart, b = t.selectionEnd;
    t.value = t.value.slice(0, a) + '  ' + t.value.slice(b);
    t.selectionStart = t.selectionEnd = a + 2;
    t.dispatchEvent(new Event('input', { bubbles: true }));
  },

  debounce(fn, ms) { let t; return (...a) => { clearTimeout(t); t = setTimeout(() => fn(...a), ms); }; },

  // ---- SHA-256, and PBKDF2 on it: how the PINs of the users are kept (the runtime computes the same: src/users.cpp)
  _sha256K: [0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be,
      0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa,
      0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85,
      0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3,
      0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f,
      0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2],
  _utf8(text) { const out = []; for (const ch of unescape(encodeURIComponent(String(text)))) out.push(ch.charCodeAt(0)); return out; },
  // one block of 64 bytes (bytes[off] ...) into the state h (8 words); w: 64 words to work in
  _sha256Block(h, w, bytes, off) {
    const K = this._sha256K;
    for (let i = 0; i < 16; i++) w[i] = (bytes[off + i * 4] << 24) | (bytes[off + i * 4 + 1] << 16) | (bytes[off + i * 4 + 2] << 8) | bytes[off + i * 4 + 3];
    for (let i = 16; i < 64; i++) {
      const x = w[i - 15], y = w[i - 2];
      const s0 = ((x >>> 7) | (x << 25)) ^ ((x >>> 18) | (x << 14)) ^ (x >>> 3);
      const s1 = ((y >>> 17) | (y << 15)) ^ ((y >>> 19) | (y << 13)) ^ (y >>> 10);
      w[i] = (w[i - 16] + s0 + w[i - 7] + s1) | 0;
    }
    let a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
    for (let i = 0; i < 64; i++) {
      const t1 = (hh + (((e >>> 6) | (e << 26)) ^ ((e >>> 11) | (e << 21)) ^ ((e >>> 25) | (e << 7))) + ((e & f) ^ (~e & g)) + K[i] + w[i]) | 0;
      const t2 = ((((a >>> 2) | (a << 30)) ^ ((a >>> 13) | (a << 19)) ^ ((a >>> 22) | (a << 10))) + ((a & b) ^ (a & c) ^ (b & c))) | 0;
      hh = g; g = f; f = e; e = (d + t1) | 0; d = c; c = b; b = a; a = (t1 + t2) | 0;
    }
    h[0] = (h[0] + a) | 0; h[1] = (h[1] + b) | 0; h[2] = (h[2] + c) | 0; h[3] = (h[3] + d) | 0;
    h[4] = (h[4] + e) | 0; h[5] = (h[5] + f) | 0; h[6] = (h[6] + g) | 0; h[7] = (h[7] + hh) | 0;
  },
  // the rest of a message (bytes) after `before` bytes that are in the state already -> the state at the end (8 words)
  _sha256Finish(state, bytes, before) {
    const b = bytes.slice(), bits = (before + bytes.length) * 8, h = state.slice(), w = new Array(64);
    b.push(0x80);
    while (b.length % 64 !== 56) b.push(0);
    for (let i = 7; i >= 0; i--) b.push(i >= 4 ? Math.floor(bits / 2 ** 32) >>> ((i - 4) * 8) & 0xff : bits >>> (i * 8) & 0xff);
    for (let off = 0; off < b.length; off += 64) this._sha256Block(h, w, b, off);
    return h;
  },
  _sha256IV() { return [0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19]; },
  _hex(words) { return words.map(v => (v >>> 0).toString(16).padStart(8, '0')).join(''); },
  // SHA-256 of a string (UTF-8), as lower-case hex.
  sha256hex(text) { return this._hex(this._sha256Finish(this._sha256IV(), this._utf8(text), 0)); },
  // PBKDF2-HMAC-SHA256 (RFC 8018) of a password and a salt (both UTF-8), 32 bytes as lower-case hex. Slow on purpose:
  // `rounds` times the work of one hash for whoever tries all PINs. (About 30 ms for 20 000 rounds here.)
  pbkdf2Sha256Hex(password, salt, rounds) {
    const bytesOf = h => { const o = []; for (const v of h) o.push(v >>> 24 & 255, v >>> 16 & 255, v >>> 8 & 255, v & 255); return o; };
    let key = this._utf8(password);
    if (key.length > 64) key = bytesOf(this._sha256Finish(this._sha256IV(), key, 0));
    const ipad = new Array(64), opad = new Array(64), w = new Array(64);
    for (let i = 0; i < 64; i++) { const k = key[i] || 0; ipad[i] = k ^ 0x36; opad[i] = k ^ 0x5c; }
    const hi = this._sha256IV(), ho = this._sha256IV();           // the states after the key: the same for every round
    this._sha256Block(hi, w, ipad, 0);
    this._sha256Block(ho, w, opad, 0);
    let u = this._sha256Finish(ho, bytesOf(this._sha256Finish(hi, this._utf8(salt).concat([0, 0, 0, 1]), 64)), 64);
    const t = u.slice();
    // every further round hashes 32 bytes after the key: one block, its padding always the same
    const blk = new Array(64).fill(0);
    blk[32] = 0x80; blk[62] = 0x03;                               // (64 + 32 bytes = 768 bits)
    const put = h => { for (let i = 0; i < 8; i++) { const v = h[i]; blk[i * 4] = v >>> 24 & 255; blk[i * 4 + 1] = v >>> 16 & 255; blk[i * 4 + 2] = v >>> 8 & 255; blk[i * 4 + 3] = v & 255; } };
    const a = new Array(8), b = new Array(8);
    for (let r = 1; r < rounds; r++) {
      put(u);
      for (let i = 0; i < 8; i++) a[i] = hi[i];
      this._sha256Block(a, w, blk, 0);
      put(a);
      for (let i = 0; i < 8; i++) b[i] = ho[i];
      this._sha256Block(b, w, blk, 0);
      for (let i = 0; i < 8; i++) { u[i] = b[i]; t[i] ^= b[i]; }
    }
    return this._hex(t);
  },
};
