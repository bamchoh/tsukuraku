// Tags and their addresses from what a PLC programming tool exports (no DOM: tested with node).
//   L5X                          Rockwell Studio 5000            -> enip
//   TIA Portal PLC tag table     Siemens (Openness XML, or the
//                                exported table pasted as text)   -> s7
//   GX Works labels / comments   Mitsubishi (CSV / TSV)           -> slmp
//   PLCopen XML                  CODESYS and others               -> opcua_client
// PLCI.parse(text, fileName, opts) -> { format, driver, label, items, error }; every item is
//   { name, plc, type, dtype, addr, access, length, comment, reason }
// name: a tag name the project can use, plc: the name in the PLC, type: the tag type (bool, int,
// float, string), dtype / addr / access / length: the row of the driver's map (for opcua_client addr is
// the node id, made from opts.node: {path} = GVL.Var, {name} = Var). An item with a
// reason cannot be imported (a type the driver does not read, no address ...): it is listed with it.
'use strict';

const PLCI = {
  formats: {
    l5x: { label: 'Rockwell L5X (Studio 5000)', driver: 'enip' },
    tia: { label: 'Siemens TIA Portal tag table', driver: 's7' },
    gxworks: { label: 'Mitsubishi GX Works labels / device comments', driver: 'slmp' },
    plcopen: { label: 'PLCopen XML (CODESYS ...)', driver: 'opcua_client' },
  },
  maxArray: 1000,          // elements of one array listed one by one; a longer array is one item with a reason
  maxItems: 100000,        // in all: a small file with arrays in arrays named millions of tags (the page ran out of memory)
  // the list of a file's items: more than maxItems stops the reading with what to do
  list() {
    const a = [], push = a.push, max = this.maxItems;
    a.push = function (...x) {
      if (this.length + x.length > max) throw new Error('more than ' + max + ' tags in the file: export a part of the program (a program or some tags)');
      return push.apply(this, x);
    };
    return a;
  },

  // ---- a small XML reader: elements, attributes, text, CDATA (no DTD) ----------------
  // -> { name, attrs, children, text } of the root; names without their namespace prefix
  xml(text) {
    const s = String(text || '').replace(/^﻿/, '');
    const ent = v => v.replace(/&(#x[0-9a-f]+|#\d+|lt|gt|amp|quot|apos);/gi, (m, e) => {
      const l = e.toLowerCase();
      if (l[0] === '#') { const n = l[1] === 'x' ? parseInt(l.slice(2), 16) : parseInt(l.slice(1), 10); return Number.isFinite(n) ? String.fromCodePoint(n) : m; }
      return { lt: '<', gt: '>', amp: '&', quot: '"', apos: "'" }[l];
    });
    const local = n => n.slice(n.indexOf(':') + 1);
    const root = { name: '', attrs: {}, children: [], text: '' };
    const stack = [root];
    let i = 0;
    while (i < s.length) {
      const lt = s.indexOf('<', i);
      if (lt < 0) break;
      if (lt > i) stack[stack.length - 1].text += ent(s.slice(i, lt));
      if (s.startsWith('<!--', lt)) { const e = s.indexOf('-->', lt + 4); if (e < 0) throw new Error('a comment is not closed'); i = e + 3; continue; }
      if (s.startsWith('<![CDATA[', lt)) { const e = s.indexOf(']]>', lt + 9); if (e < 0) throw new Error('a CDATA section is not closed'); stack[stack.length - 1].text += s.slice(lt + 9, e); i = e + 3; continue; }
      if (s[lt + 1] === '?' || s[lt + 1] === '!') {
        // a declaration, <!DOCTYPE ...> (with [ ... ] inside)
        let e = lt + 2, depth = 0;
        for (; e < s.length; e++) { if (s[e] === '[') depth++; else if (s[e] === ']') depth--; else if (s[e] === '>' && depth <= 0) break; }
        i = e + 1; continue;
      }
      // a tag: find its end outside quotes
      let e = lt + 1, q = '';
      for (; e < s.length; e++) { const c = s[e]; if (q) { if (c === q) q = ''; } else if (c === '"' || c === "'") q = c; else if (c === '>') break; }
      if (e >= s.length) throw new Error('a tag is not closed');
      const body = s.slice(lt + 1, e);
      i = e + 1;
      if (body[0] === '/') {
        const name = local(body.slice(1).trim());
        if (stack.length < 2 || stack[stack.length - 1].name !== name) throw new Error('</' + name + '> does not close what is open');
        stack.pop(); continue;
      }
      const self = body.endsWith('/');
      const m = /^([^\s/]+)/.exec(body);
      if (!m) throw new Error('a tag without a name');
      const node = { name: local(m[1]), attrs: {}, children: [], text: '' };
      const re = /([^\s=/]+)\s*=\s*("([^"]*)"|'([^']*)')/g;
      let a;
      while ((a = re.exec(body.slice(m[1].length)))) node.attrs[local(a[1])] = ent(a[3] !== undefined ? a[3] : a[4]);
      stack[stack.length - 1].children.push(node);
      if (!self) stack.push(node);
    }
    if (stack.length > 1) throw new Error('<' + stack[stack.length - 1].name + '> is not closed');
    const top = root.children[0];
    if (!top) throw new Error('not XML');
    return top;
  },
  kid(n, name) { return n && n.children.find(c => c.name === name); },
  kids(n, name) { return n ? n.children.filter(c => c.name === name) : []; },
  // every element of that name below n (depth first)
  all(n, name, out) {
    out = out || [];
    for (const c of (n && n.children) || []) { if (c.name === name) out.push(c); this.all(c, name, out); }
    return out;
  },

  // ---- names ------------------------------------------------------------------------
  // a tag name the project can use: letters, digits and _ (other characters become _)
  tagName(s) {
    let n = String(s || '').replace(/^Program:/i, '').replace(/[[\].:,\s/\\-]+/g, '_').replace(/[^A-Za-z0-9_]/g, '_').replace(/_+/g, '_').replace(/^_+|_+$/g, '');
    if (!n) n = 'tag';
    if (/^[0-9]/.test(n)) n = '_' + n;
    return n;
  },

  // ---- which format -----------------------------------------------------------------
  detect(text, fileName) {
    const s = String(text || '').replace(/^﻿/, '').trimStart(), f = String(fileName || '').toLowerCase();
    if (f.endsWith('.l5x') || /<RSLogix5000Content[\s>]/.test(s.slice(0, 4000))) return 'l5x';
    if (/<SW\.Tags\.PlcTag(Table)?[\s>]/.test(s)) return 'tia';
    if (/plcopen\.org\/xml\/tc6/.test(s.slice(0, 4000))) return 'plcopen';
    if (s[0] === '<') return '';
    const head = s.split(/\r?\n/).slice(0, 5).join('\n');
    if (/logical\s*address|logische\s*adresse/i.test(head)) return 'tia';
    if (/label\s*name|ラベル名|device\s*name|デバイス名|^"?device"?[\t,]|^"?デバイス"?[\t,]/im.test(head)) return 'gxworks';
    return '';
  },

  parse(text, fileName, opts) {
    const format = this.detect(text, fileName);
    const res = { format, driver: format ? this.formats[format].driver : '', label: format ? this.formats[format].label : '', items: [], error: '' };
    if (!format) { res.error = 'Not a file this can read: an L5X (Studio 5000), a TIA Portal tag table (XML, or the table pasted as text), GX Works labels / device comments (CSV) or PLCopen XML'; return res; }
    try { res.items = this[format](text, opts || {}); }
    catch (e) { res.error = String(e.message || e); res.items = []; }
    if (!res.error && !res.items.length) res.error = 'There are no tags in it';
    return res;
  },

  // ---- Rockwell L5X -> enip ---------------------------------------------------------
  // Controller tags and program tags (Program:Main.X), members of user types (UDT) and of
  // TIMER / COUNTER, the elements of arrays. Alias tags are read through their own name.
  l5xAtomic: { BOOL: ['bool', 'bool'], BIT: ['bool', 'bool'], SINT: ['int', 'sint'], INT: ['int', 'int'], DINT: ['int', 'dint'], LINT: ['int', 'lint'],
    USINT: ['int', 'usint'], UINT: ['int', 'uint'], UDINT: ['int', 'udint'], ULINT: ['int', 'ulint'], REAL: ['float', 'real'], LREAL: ['float', 'lreal'], STRING: ['string', 'string'] },
  l5xBuiltin: {
    TIMER: [['PRE', 'DINT'], ['ACC', 'DINT'], ['EN', 'BOOL'], ['TT', 'BOOL'], ['DN', 'BOOL']],
    COUNTER: [['PRE', 'DINT'], ['ACC', 'DINT'], ['CU', 'BOOL'], ['CD', 'BOOL'], ['DN', 'BOOL'], ['OV', 'BOOL'], ['UN', 'BOOL']],
    CONTROL: [['LEN', 'DINT'], ['POS', 'DINT'], ['EN', 'BOOL'], ['DN', 'BOOL'], ['ER', 'BOOL']],
  },
  l5x(text) {
    const root = this.xml(text);
    if (root.name !== 'RSLogix5000Content') throw new Error('not an L5X file (no RSLogix5000Content)');
    const ctrl = this.kid(root, 'Controller');
    if (!ctrl) throw new Error('the L5X has no Controller (export the whole controller, or a program, a routine or a tag)');
    const types = {};
    for (const dt of this.kids(this.kid(ctrl, 'DataTypes'), 'DataType')) {
      types[dt.attrs.Name] = this.kids(this.kid(dt, 'Members'), 'Member')
        .filter(m => m.attrs.Hidden !== 'true')
        .map(m => ({ name: m.attrs.Name, type: m.attrs.DataType, dim: m.attrs.Dimension, access: m.attrs.ExternalAccess, comment: this.l5xText(m) }));
    }
    const items = this.list();
    const desc = n => this.l5xText(n);
    const add = (plc, type, dims, access, comment, depth) => {
      // an array: its elements one by one (up to maxArray)
      const d = String(dims || '').trim().split(/[\s,]+/).map(Number).filter(n => n > 0);
      if (d.length) {
        const count = d.reduce((a, b) => a * b, 1);
        if (count > this.maxArray) { items.push({ plc, reason: 'an array of ' + count + ' elements: map the elements you need by hand' }); return; }
        const idx = new Array(d.length).fill(0);
        for (let k = 0; k < count; k++) {
          add(plc + '[' + idx.join(',') + ']', type, '', access, comment, depth);
          for (let j = d.length - 1; j >= 0; j--) { if (++idx[j] < d[j]) break; idx[j] = 0; }
        }
        return;
      }
      const ro = /read\s*only/i.test(access || '');
      if (/^none$/i.test(access || '')) { items.push({ plc, comment, reason: 'External Access is None: the HMI cannot read it' }); return; }
      const at = this.l5xAtomic[String(type).toUpperCase()];
      if (at) { items.push({ plc, type: at[0], dtype: at[1], addr: plc, access: ro ? 'ro' : '', comment }); return; }
      const members = types[type] || this.l5xBuiltin[String(type).toUpperCase()];
      if (members && depth < 8) {
        for (const m of members) {
          const mm = Array.isArray(m) ? { name: m[0], type: m[1] } : m;
          add(plc + '.' + mm.name, mm.type, mm.dim, ro ? 'Read Only' : (mm.access || access), mm.comment || comment, depth + 1);
        }
        return;
      }
      items.push({ plc, comment, reason: 'type ' + type + ' is not read by the driver (map its members by hand)' });
    };
    const tags = (list, prefix) => {
      for (const t of this.kids(list, 'Tag')) {
        const name = prefix + t.attrs.Name;
        if (t.attrs.TagType === 'Alias') {
          items.push({ plc: name, reason: 'an alias (of ' + (t.attrs.AliasFor || '?') + '): its type is not in the file - map it by hand' });
          continue;
        }
        if (t.attrs.Usage === 'InOut') { items.push({ plc: name, reason: 'an InOut parameter (a reference to another tag)' }); continue; }
        const access = t.attrs.Constant === 'true' ? 'Read Only' : t.attrs.ExternalAccess;
        add(name, t.attrs.DataType, t.attrs.Dimensions, access, desc(t), 0);
      }
    };
    tags(this.kid(ctrl, 'Tags'), '');
    for (const p of this.kids(this.kid(ctrl, 'Programs'), 'Program')) tags(this.kid(p, 'Tags'), 'Program:' + p.attrs.Name + '.');
    return items.map(it => Object.assign({ name: this.tagName(it.plc) }, it));
  },
  l5xText(n) {
    const d = this.kid(n, 'Description');
    if (!d) return '';
    const loc = this.kid(d, 'LocalizedDescription');          // several languages: the first
    return ((loc ? loc.text : d.text) || '').trim();
  },

  // ---- Siemens TIA Portal -> s7 -----------------------------------------------------
  // The tag table (PLC tags with an absolute address: I, Q, M). Data blocks are not in it.
  tiaTypes: { BOOL: ['bool', 'bool'], BYTE: ['int', 'uint8'], USINT: ['int', 'uint8'], SINT: ['int', 'int8'], CHAR: ['int', 'uint8'],
    WORD: ['int', 'uint16'], UINT: ['int', 'uint16'], INT: ['int', 'int16'], DWORD: ['int', 'uint32'], UDINT: ['int', 'uint32'],
    DINT: ['int', 'int32'], REAL: ['float', 'float'], TIME: ['int', 'int32'], S5TIME: ['int', 'uint16'], DATE: ['int', 'uint16'] },
  tia(text) {
    const s = String(text || '').replace(/^﻿/, '').trimStart();
    const rows = [];
    if (s[0] === '<') {
      const root = this.xml(s);
      for (const t of this.all(root, 'SW.Tags.PlcTag')) {
        const a = this.kid(t, 'AttributeList') || { children: [] }, v = k => { const n = this.kid(a, k); return n ? n.text.trim() : ''; };
        let comment = '';
        for (const ml of this.all(t, 'MultilingualText')) {
          if (ml.attrs.CompositionName !== 'Comment') continue;
          const texts = this.all(ml, 'Text').map(x => x.text.trim()).filter(Boolean);
          comment = texts[0] || '';
        }
        rows.push({ name: v('Name'), type: v('DataTypeName'), addr: v('LogicalAddress'), writable: v('ExternalWritable'), comment });
      }
    } else {
      // the table copied from TIA Portal (or its .xlsx export saved as CSV): Name, Path, Data Type, Logical Address, Comment, ...
      const lines = s.split(/\r?\n/).filter(l => l.trim()), cells = l => this.cells(l);
      const hi = lines.findIndex(l => /logical\s*address|logische\s*adresse/i.test(l));
      const head = cells(lines[hi]).map(c => c.toLowerCase());
      const col = re => head.findIndex(h => re.test(h));
      const cn = col(/^name$/), ct = col(/data\s*type|datentyp/), ca = col(/logical\s*address|logische\s*adresse/), cc = col(/^comment$|^kommentar$/), cw = col(/writ|schreib/);
      if (cn < 0 || ct < 0 || ca < 0) throw new Error('the table needs the columns Name, Data Type and Logical Address');
      for (const l of lines.slice(hi + 1)) {
        const c = cells(l);
        if (!c[cn]) continue;
        rows.push({ name: c[cn], type: c[ct] || '', addr: c[ca] || '', writable: cw >= 0 ? c[cw] : '', comment: cc >= 0 ? c[cc] || '' : '' });
      }
    }
    return rows.map(r => {
      const plc = r.name.replace(/^"|"$/g, ''), addr = r.addr.replace(/^%/, '').toUpperCase().replace(/\s+/g, ''), comment = r.comment;
      const base = { name: this.tagName(plc), plc, comment };
      if (!addr) return Object.assign(base, { reason: 'no address' });
      const tt = this.tiaTypes[String(r.type).replace(/^"|"$/g, '').toUpperCase()];
      if (!tt) return Object.assign(base, { reason: 'type ' + r.type + ' is not read by the driver' });
      if (!/^(I|E|Q|A|M)(X?\d+\.[0-7]|[BWD]\d+)$/.test(addr)) return Object.assign(base, { reason: 'address ' + r.addr + ' is not one of I, Q, M (peripheral and DB addresses are mapped by hand)' });
      return Object.assign(base, { type: tt[0], dtype: tt[1], addr, access: /^(false|falsch|0)$/i.test(r.writable || '') ? 'ro' : '' });
    });
  },

  // ---- Mitsubishi GX Works -> slmp --------------------------------------------------
  // Global labels (GX Works3: Label Name, Data Type, Class, Assign (Device/Label), ...; GX Works2:
  // Class, Label Name, Data Type, Constant, Device, Address, Comment) or device comments (Device
  // Name, Comment). Japanese headings too. A label without a device cannot be read over SLMP.
  slmpHex: ['X', 'Y', 'B', 'W', 'SB', 'SW', 'DX', 'DY'],
  slmpBit: ['X', 'Y', 'M', 'L', 'F', 'V', 'B', 'S', 'SM', 'SB', 'TS', 'TC', 'SS', 'SC', 'CS', 'CC', 'DX', 'DY'],
  gxTypes: [
    [/^(bit|ビット)$/i, 'bool', ''],
    [/^(word\s*\[signed\]|ワード\s*\[符号付き\]|int)$/i, 'int', 'int16'],
    [/^(word\s*\[unsigned\]|ワード\s*\[符号なし\]|bit\s*string\s*\[16-?bit\]|ビット列\s*\[16ビット\]|word)$/i, 'int', 'uint16'],
    [/^(double\s*word\s*\[signed\]|ダブルワード\s*\[符号付き\]|dint)$/i, 'int', 'int32'],
    [/^(double\s*word\s*\[unsigned\]|ダブルワード\s*\[符号なし\]|bit\s*string\s*\[32-?bit\]|ビット列\s*\[32ビット\]|dword)$/i, 'int', 'uint32'],
    [/^(float\s*\(single\s*precision\)|float\s*\[single\s*precision\]|単精度実数|real)$/i, 'float', 'float'],
    [/^(time|時間)$/i, 'int', 'int32'],
  ],
  gxDevice(s) {
    const m = /^(SM|SD|SB|SW|DX|DY|ZR|TS|TC|TN|SS|SC|SN|CS|CC|CN|X|Y|M|L|F|V|B|S|D|W|R|Z)([0-9A-F]+)(\.[0-9A-F])?$/.exec(String(s || '').toUpperCase().replace(/\s+/g, ''));
    if (!m) return null;
    const hex = this.slmpHex.includes(m[1]);
    if (!hex && !/^\d+$/.test(m[2])) return null;
    return { dev: m[1], n: parseInt(m[2], hex ? 16 : 10), hex, bit: this.slmpBit.includes(m[1]), dot: m[3] || '' };
  },
  gxFormat(d, n) { return d.dev + (d.hex ? n.toString(16).toUpperCase() : String(n)); },
  gxworks(text) {
    const lines = String(text || '').replace(/^﻿/, '').split(/\r?\n/).filter(l => l.trim());
    const hi = lines.findIndex(l => /label\s*name|ラベル名|device\s*name|デバイス名|^"?device"?[\t,]|^"?デバイス"?[\t,]/i.test(l));
    if (hi < 0) throw new Error('no heading line (Label Name / Device Name)');
    const head = this.cells(lines[hi]).map(c => c.toLowerCase());
    const col = re => head.findIndex(h => re.test(h));
    const cl = col(/label\s*name|ラベル名/), ct = col(/data\s*type|データ型/);
    let cd = col(/assign|割付/);
    if (cd < 0) cd = col(/^device(\s*name)?$|^デバイス(名)?$/);
    let cc = col(/comment|コメント/);
    if (cc < 0) cc = col(/display\s*target|表示対象/);         // GX Works3: the comment in the language shown
    if (cd < 0) throw new Error('no column of the devices (Assign (Device/Label) / Device)');
    const items = this.list();
    for (const l of lines.slice(hi + 1)) {
      const c = this.cells(l), devText = (c[cd] || '').trim(), plc = (cl >= 0 ? c[cl] : '') || devText;
      if (!plc) continue;
      const comment = cc >= 0 ? (c[cc] || '') : '';
      const base = { name: this.tagName(plc), plc, comment };
      const d = this.gxDevice(devText);
      if (!d) { items.push(Object.assign(base, { reason: devText ? 'device ' + devText + ' is not one SLMP reads' : 'no device assigned (SLMP reads devices: assign one in GX Works)' })); continue; }
      // the type: from the label's data type, or from the device (bit or word)
      let type = 'int', dtype = 'int16', length, arr = 0;
      if (ct >= 0 && c[ct]) {
        let t = c[ct].trim();
        const am = /\((\d+)\.\.(\d+)\)\s*$/.exec(t);              // Word [Signed](0..9): an array
        if (am) { arr = Number(am[2]) - Number(am[1]) + 1; t = t.slice(0, am.index).trim(); }
        const sm = /^(string|文字列)\s*\((\d+)\)$/i.exec(t);
        const g = this.gxTypes.find(x => x[0].test(t));
        if (sm) { type = 'string'; dtype = 'string'; length = Number(sm[2]); }
        else if (g) { type = g[1]; dtype = g[2]; }
        else { items.push(Object.assign(base, { reason: 'type ' + c[ct] + ' is not read by the driver' })); continue; }
      }
      if (d.bit || d.dot) { type = 'bool'; dtype = ''; }
      else if (type === 'bool') { items.push(Object.assign(base, { reason: 'a bit label on a word device: write the bit, e.g. D10.3' })); continue; }
      const one = (name, plcName, n) => {
        const it = { name, plc: plcName, type, dtype, addr: this.gxFormat(d, n) + d.dot, access: '', comment };
        if (length) it.length = length;
        return it;
      };
      if (arr > 1) {
        if (arr > this.maxArray) { items.push(Object.assign(base, { reason: 'an array of ' + arr + ' elements: map the elements you need by hand' })); continue; }
        const step = type === 'bool' ? 1 : dtype === 'int32' || dtype === 'uint32' || dtype === 'float' ? 2 : type === 'string' ? Math.ceil(length / 2) : 1;
        if (d.dot) { items.push(Object.assign(base, { reason: 'an array of bits of a word: map them by hand' })); continue; }
        for (let k = 0; k < arr; k++) items.push(one(this.tagName(plc + '_' + k), plc + '[' + k + ']', d.n + k * step));
      } else items.push(one(base.name, plc, d.n));
    }
    return items;
  },

  // ---- PLCopen XML (TC6) -> opcua_client ---------------------------------------------
  // Global variable lists (also those CODESYS puts in addData) and the variables of programs,
  // read by name over OPC UA. The node id comes from a pattern: CODESYS publishes a variable of the
  // symbol configuration as ns=4;s=|var|<device>.Application.GVL.Var.
  nodePattern: 'ns=4;s=|var|CODESYS Control Win V3 x64.Application.{path}',
  plcopenAtomic: { BOOL: 'bool', SINT: 'int', INT: 'int', DINT: 'int', LINT: 'int', USINT: 'int', UINT: 'int', UDINT: 'int', ULINT: 'int',
    BYTE: 'int', WORD: 'int', DWORD: 'int', LWORD: 'int', TIME: 'int', REAL: 'float', LREAL: 'float', STRING: 'string', WSTRING: 'string' },
  plcopen(text, opts) {
    const root = this.xml(text);
    if (root.name !== 'project') throw new Error('not a PLCopen XML file (no project)');
    const pattern = String(opts.node || this.nodePattern);
    if (!/\{(path|name)\}/.test(pattern)) throw new Error('the OPC UA node id needs {path} or {name} (else every tag gets the same node)');
    const types = {};
    for (const dt of this.all(root, 'dataType')) {
      const bt = this.kid(dt, 'baseType'), first = bt && bt.children[0];
      if (first) types[dt.attrs.name] = first;                   // struct, enum, array, a type ...
    }
    const doc = v => { const d = this.kid(v, 'documentation'); return d ? this.all(d, 'xhtml').map(x => x.text).join(' ').trim() || d.text.trim() : ''; };
    const items = this.list(), seen = new Set();
    const add = (path, name, t, comment, ro, depth) => {
      if (!t) { items.push({ plc: path, reason: 'no type' }); return; }
      const k = t.name;
      if (k === 'derived') {
        const d = types[t.attrs.name];
        if (!d) { items.push({ plc: path, comment, reason: 'type ' + t.attrs.name + ' is not in the file' }); return; }
        return add(path, name, d, comment, ro, depth);
      }
      if (k === 'struct') {
        if (depth >= 8) { items.push({ plc: path, reason: 'nested too deep' }); return; }
        for (const m of this.kids(t, 'variable')) add(path + '.' + m.attrs.name, m.attrs.name, (this.kid(m, 'type') || { children: [] }).children[0], doc(m) || comment, ro, depth + 1);
        return;
      }
      if (k === 'enum') { items.push({ plc: path, type: 'int', dtype: '', addr: this.node(pattern, path, name), access: ro ? 'ro' : '', comment }); return; }
      if (k === 'array') {
        const dims = this.kids(t, 'dimension').map(d => [Number(d.attrs.lower), Number(d.attrs.upper)]);
        const base = (this.kid(t, 'baseType') || { children: [] }).children[0];
        const count = dims.reduce((a, [l, u]) => a * (u - l + 1), 1);
        if (!dims.length || dims.some(([l, u]) => !Number.isFinite(l) || !Number.isFinite(u) || u < l)) { items.push({ plc: path, reason: 'an array with bounds that are not numbers' }); return; }
        if (count > this.maxArray) { items.push({ plc: path, reason: 'an array of ' + count + ' elements: map the elements you need by hand' }); return; }
        const idx = dims.map(([l]) => l);
        for (let n = 0; n < count; n++) {
          add(path + '[' + idx.join(',') + ']', name + '[' + idx.join(',') + ']', base, comment, ro, depth + 1);
          for (let j = dims.length - 1; j >= 0; j--) { if (++idx[j] <= dims[j][1]) break; idx[j] = dims[j][0]; }
        }
        return;
      }
      const at = this.plcopenAtomic[k.toUpperCase()];
      if (!at) { items.push({ plc: path, comment, reason: 'type ' + k + ' is not read by the driver' }); return; }
      items.push({ plc: path, type: at, dtype: '', addr: this.node(pattern, path, name), access: ro ? 'ro' : '', comment });
    };
    const docs = {};                                              // a comment from any copy of the list
    for (const g of this.all(root, 'globalVars')) for (const v of this.kids(g, 'variable')) { const d = doc(v); if (d) docs[(g.attrs.name ? g.attrs.name + '.' : '') + v.attrs.name] = d; }
    const vars = (list, prefix) => {
      const ro = list.attrs.constant === 'true';
      for (const v of this.kids(list, 'variable')) {
        const path = prefix + v.attrs.name;
        if (seen.has(path)) continue;                             // (CODESYS writes a list twice: in instances and in addData)
        seen.add(path);
        add(path, v.attrs.name, (this.kid(v, 'type') || { children: [] }).children[0], doc(v) || docs[path] || '', ro, 0);
      }
    };
    for (const g of this.all(root, 'globalVars')) if (g.attrs.name) vars(g, g.attrs.name + '.');
    for (const g of this.all(root, 'globalVars')) if (!g.attrs.name) vars(g, '');
    for (const pou of this.all(root, 'pou')) {
      if (pou.attrs.pouType !== 'program') continue;
      const iface = this.kid(pou, 'interface');
      for (const kind of ['inputVars', 'outputVars', 'inOutVars', 'localVars']) for (const l of this.kids(iface, kind)) vars(l, pou.attrs.name + '.');
    }
    return items.map(it => Object.assign({ name: this.tagName(it.plc) }, it));
  },
  node(pattern, path, name) { return pattern.replace(/\{path\}/g, path).replace(/\{name\}/g, name); },

  // the cells of a line: tabs, or commas with "quoted, cells"
  cells(line) {
    const src = String(line || '');
    const sep = src.includes('\t') ? '\t' : ',';
    const out = [];
    let cur = '', q = false;
    for (let i = 0; i < src.length; i++) {
      const ch = src[i];
      if (q) { if (ch === '"' && src[i + 1] === '"') { cur += '"'; i++; } else if (ch === '"') q = false; else cur += ch; }
      else if (ch === '"') q = true; else if (ch === sep) { out.push(cur.trim()); cur = ''; } else cur += ch;
    }
    out.push(cur.trim());
    return out;
  },
};
