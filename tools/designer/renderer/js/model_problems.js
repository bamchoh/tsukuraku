// Project model (part of `M`, loaded after model.js): the problem list - what in the project
// will not work on the device. Calls the checks kept with their subject in the other model_*.js
// files (texts, recipes, users, templates).
'use strict';

Object.assign(M, {
  // The driver types that may have a heartbeat (src/driver.cpp Driver::heartbeat_type).
  HEARTBEAT_TYPES: ['modbus_tcp', 'modbus_rtu', 'modbus_ascii', 'slmp', 'fins', 's7', 'enip', 'ethernet_ip', 'opcua_client'],
  // A row of a driver's map that writes a bit (a coil, a bit device, a bit of a word, a BOOL): a heartbeat there never
  // changes (src/driver_*.cpp writes_tag_as_bit). An OPC UA node's type, and an EtherNet/IP tag's without "dtype", are
  // known from the PLC only.
  heartbeatOnBit(type, r) {
    const t = String(type || ''), dt = String(r.dtype || '').toLowerCase();
    // (a "dtype" of bool is a bit for S7 and EtherNet/IP; Modbus and SLMP take a word for it - src/driver_*.cpp)
    if ((t === 's7' || t === 'enip' || t === 'ethernet_ip') && (dt === 'bool' || dt === 'bit')) return true;
    if (t.startsWith('modbus')) return String(r.area || 'holding').toLowerCase() === 'coil';
    if (t === 'slmp') { const a = U.slmpAddress(r.addr); return !!a && (a.bit >= 0 || U.SLMP_DEVICES.some(x => x[0] === a.dev && x[2])); }
    if (t === 'fins') { const a = U.finsAddress(r.addr); return !!a && a.bit >= 0; }
    if (t === 's7') { const a = U.s7Address(r.addr); return !!a && a.bit >= 0; }
    if (t === 'enip' || t === 'ethernet_ip') { const a = U.enipAddress(r.addr); return !!a && a.bit >= 0; }
    return false;
  },

  // "call" functions (#452; --check says the same): the runtime's own - the keys of the login screen, the plumbing of the
  // system settings screens - which a project cannot use, and three that an action does (the runtime still takes them)
  INTERNAL_FNS: ['user.key', 'user.select', 'user.cancel', 'system.refresh', 'system.leave'],
  FN_ACTIONS: { 'lang.set': '{ "action": "language", "lang": ... }', 'user.login': '{ "action": "login" }', 'user.logout': '{ "action": "logout" }' },
  // The "access" of a row as the runtime reads it (src/driver.cpp map_access): "ro", "rw" or "wo" in any case of the
  // letters; dflt when it has none; one it does not know is "ro" (#452: it was taken as rw)
  rowAccess(r, dflt = 'rw') {
    if (!r || typeof r !== 'object' || r.access === undefined || r.access === null) return dflt;
    const a = typeof r.access === 'string' ? r.access.toLowerCase() : '';
    return ['ro', 'rw', 'wo'].includes(a) ? a : 'ro';
  },
  // The "write_ranges" a Modbus driver's map writes (the problem "no write_ranges" offers them, one click): the rows that
  // are not read-only, on coils and holding registers, as src/driver_modbus.cpp reads them (an area it does not know is
  // holding; a 32-bit dtype is two registers); addresses next to each other are one range. -> ['holding:100-103', 'coil:3']
  writeRangesFromMap(d) {
    const got = { holding: [], coil: [] };
    for (const r of Array.isArray(d && d.map) ? d.map : []) {
      if (!r || typeof r !== 'object' || this.rowAccess(r) === 'ro') continue;
      const a = String(r.area || 'holding').toLowerCase();
      if (['input', 'ir', 'discrete', 'di'].includes(a)) continue;
      const addr = Number(r.addr === undefined ? 0 : r.addr);
      if (!Number.isInteger(addr) || addr < 0 || addr > 65535) continue;
      const coil = a === 'coil', wide = !coil && ['int32', 'uint32', 's32', 'u32', 'float', 'f32', 'real'].includes(String(r.dtype || '').toLowerCase());
      got[coil ? 'coil' : 'holding'].push([addr, Math.min(65535, addr + (wide ? 1 : 0))]);
    }
    const out = [];
    for (const area of ['holding', 'coil']) {
      const merged = [];
      for (const [a, b] of got[area].sort((x, y) => x[0] - y[0])) {
        const last = merged[merged.length - 1];
        if (last && a <= last[1] + 1) last[1] = Math.max(last[1], b); else merged.push([a, b]);
      }
      for (const [a, b] of merged) out.push(area + ':' + a + (b > a ? '-' + b : ''));
    }
    return out;
  },
  // Fills driver i's "write_ranges" from its map (writeRangesFromMap), one undo step.
  fillWriteRanges(i) {
    const d = (this.st.project.drivers || [])[i], list = this.writeRangesFromMap(d);
    if (!d || !list.length) return [];
    this.mutate(() => { d.write_ranges = list; });
    return list;
  },
  // A driver's name is its ID (src/driver.cpp driver_name; #483): its "name", else its type ("driver" without one).
  // Nothing is numbered: two of one name are a problem (findings).
  driverName(d) {
    return (d && typeof d === 'object' && typeof d.name === 'string') ? d.name : (d && typeof d === 'object' && typeof d.type === 'string') ? d.type : 'driver';
  },
  driverNames(drivers) { return (Array.isArray(drivers) ? drivers : []).map(d => M.driverName(d)); },
  // The names 0.11.0 ran the drivers under (src/driver.cpp driver_run_names): driverName, and a later driver of a name
  // taken already <name>#2, <name>#3 ... (every entry counted, a switched-off one too; a "x#2" written is not made
  // twice). The names project.local.json, sys.comm.lost.<name>#2 and the "No connection" alarm of an old project use.
  runDriverNames(drivers) {
    const names = M.driverNames(drivers), taken = new Set(names), seen = new Map();
    return names.map(base => {
      const n = (seen.get(base) || 0) + 1;
      seen.set(base, n);
      if (n === 1) return base;
      let k = n, name;
      for (;;) { name = base + '#' + k; if (!taken.has(name)) break; k++; }
      seen.set(base, k);
      taken.add(name);
      return name;
    });
  },
  // The name a new driver of this type gets (written into the file at once): its type, else <type>2, <type>3 ... - the
  // first that no driver has
  newDriverName(drivers, type) {
    const taken = new Set(M.driverNames(drivers));
    if (!taken.has(type)) return type;
    let n = 2;
    while (taken.has(type + n)) n++;
    return type + n;
  },
  // Every place a driver's table names a tag that makes it a device's (src/data_transfer.cpp tag_table_entries): a row of a
  // PLC-type driver's map, an MQTT subscribe entry (a tag, a field of a message) - every driver, a switched off one too
  // (System > Driver switches it on, on the device). Not an MQTT "publish", not the OPC UA server: they pass a tag on.
  tagTableEntries(drivers) {
    const out = [];
    (Array.isArray(drivers) ? drivers : []).forEach((d, i) => {
      if (!d || typeof d !== 'object') return;
      const type = String(d.type || '').toLowerCase(), add = (tag, table, row) => { if (typeof tag === 'string' && tag) out.push({ tag, driver: i, table, row }); };
      if (M.HEARTBEAT_TYPES.includes(type)) (Array.isArray(d.map) ? d.map : []).forEach((r, ri) => { if (r && typeof r === 'object' && !Array.isArray(r)) add(r.tag, 'map', ri); });
      else if (type === 'mqtt') (Array.isArray(d.subscribe) ? d.subscribe : []).forEach((r, ri) => {
        if (typeof r === 'string') add(r, 'subscribe', ri);
        else if (r && typeof r === 'object' && r.fields && typeof r.fields === 'object' && !Array.isArray(r.fields)) Object.values(r.fields).forEach(t => add(t, 'subscribe', ri));
        else if (r && typeof r === 'object') add(r.tag, 'subscribe', ri);
      });
    });
    return out;
  },
  // The tags of a PLC: in the map of an enabled PLC-type driver (as the runtime gives a tag its device: transfer_tag_drivers)
  plcTags() {
    const out = new Set(), p = this.st.project || {};
    for (const d of Array.isArray(p.drivers) ? p.drivers : [])
      if (d && d.enabled !== false && M.HEARTBEAT_TYPES.includes(d.type) && Array.isArray(d.map))
        for (const r of d.map) if (r && typeof r.tag === 'string' && r.tag) out.add(r.tag);
    return out;
  },

  // ---- problems -------------------------------------------------------------
  // Things in the project that will not work on the device: names that do not exist, and the
  // like. Each entry: { text, screen, path } for a widget or { text, view, index } for a page.
  // advice(): what --check says as advice - it works, and may not be what was meant (findings(): both, the advice
  // with advice: true).
  problems() { return this.findings().filter(x => !x.advice); },
  advice() { return this.findings().filter(x => x.advice); },
  findings() {
    const st = this.st, p = st.project;
    if (!p) return [];
    const out = [];
    const tags = new Set(this.tagNames()), screens = new Set(st.screens.map(s => s.data.name)), scripts = new Set(this.scriptNames());
    const okTag = n => tags.has(n) || /^sys\./.test(n);          // sys.*: made by the runtime (user, system settings)
    const usersOn = this.usersOn(), plcTags = this.plcTags();
    // A constant an action writes ("set", a popup's "set") that the tag does not take as it is written - outside its
    // min / max, a fraction for an int tag: the device does not write it (as --check: Checker::check_value_for). ''
    // when it is fine, or no constant number.
    const tagDefs = new Map((Array.isArray(p.tags) ? p.tags : []).map(t => typeof t === 'string' ? [t, { type: 'float' }] : [t && t.name, t || {}]));
    const constProblem = (tag, v) => {
      const t = tagDefs.get(tag), type = t && (t.type || 'float');
      // what the tag cannot hold (as --check, check_value_for): "abc" for a number, "maybe" for a bool
      if (t && type === 'bool' && !(typeof v === 'boolean' || v === 0 || v === 1 || ['true', 'false', 'on', 'off', '1', '0'].includes(v)))
        return JSON.stringify(v) + ' is not true or false ("' + tag + '" is bool)';
      if (t && (type === 'int' || type === 'float') && (typeof v === 'boolean' || (typeof v === 'string' && (v.trim() === '' || !Number.isFinite(Number(v)))) || (v && typeof v === 'object')))
        return JSON.stringify(v) + ' is not a number ("' + tag + '" is ' + type + ')';
      if (!t || (type !== 'int' && type !== 'float')) return '';
      const n = typeof v === 'number' ? v : typeof v === 'string' && v.trim() !== '' ? Number(v) : NaN;
      if (!Number.isFinite(n)) return '';
      const lo = typeof t.min === 'number' ? t.min : -Infinity, hi = typeof t.max === 'number' ? t.max : Infinity;
      if ((typeof t.min === 'number' || typeof t.max === 'number') && (n < lo || n > hi))
        return JSON.stringify(v) + ' is outside the limits of "' + tag + '" (' + (typeof t.min === 'number' ? t.min : '') + ' .. ' + (typeof t.max === 'number' ? t.max : '') + '): it is not written';
      if (type === 'int' && n !== Math.floor(n)) return JSON.stringify(v) + ' has a fraction, "' + tag + '" is int: it is not written';
      return '';
    };
    // (the problems of the actions of one list: a widget's event, a schedule's "do", the scanner's "on_scan")
    const constProblems = a => {
      const found = [];
      if (!a || typeof a !== 'object') return found;
      if (a.action === 'set' && a.tag && a.value !== undefined) { const t = constProblem(a.tag, a.value); if (t) found.push('set: ' + t); }
      if (a.action === 'popup' && a.set && typeof a.set === 'object')
        for (const [k, v] of Object.entries(a.set)) { const t = constProblem(k, v); if (t) found.push('popup set: ' + t); }
      return found;
    };
    // set / toggle / inc / dec with no tag (an empty one, as "+ action" adds it): as --check, "on_click (set): no tag"
    // (the runtime compares the action in small letters; a tag that is not text it does not check)
    const noTag = (ev, a) => {
      const name = a && typeof a === 'object' && typeof a.action === 'string' ? a.action.toLowerCase() : '';
      return ['set', 'toggle', 'inc', 'dec'].includes(name) && (a.tag === undefined || a.tag === '') ? ev + ' (' + name + '): no tag' : '';
    };

    // what the designer could not read or does not understand in "screens" (it is kept; the runtime does not show it)
    st.screens.forEach((s, i) => { if (s.unread) out.push({ text: 'screen file "' + s.file + '" could not be read (' + (/^broken/.test(s.unread) ? 'not valid JSON' : s.unread) + '): it is shown as an empty screen, and Save asks before it writes over the file', screen: i, path: [] }); });
    if ((st.other || []).length) out.push({ text: '"screens" of project.json has ' + st.other.length + ' entry(ies) that are neither a file name nor a screen: kept as they are, ignored by the runtime', view: 'project' });
    const seenTag = new Set();
    (p.tags || []).forEach((t, i) => {
      if (!t.name) out.push({ text: 'a tag has no name', view: 'tags', index: i });
      else if (seenTag.has(t.name)) out.push({ text: 'tag "' + t.name + '" is defined twice', view: 'tags', index: i });
      else if (!this.validTagName(t.name)) out.push({ text: 'tag "' + t.name + '": a tag name is letters, digits and _ (no dot: a script cannot write it as tag.name); rename it', view: 'tags', index: i });
      seenTag.add(t.name);
    });
    // (addTag: the list of problems offers to make it, once per tag, of the type all its uses ask for: text for the value
    // of a text field or a label shown with %s, bool for what shows / hides / switches - and for a tag an action sets
    // to true / false (it became an int: review 5, FR13) -, text for one an action sets to a text, else int)
    const boolUse = ['visible', 'hidden', 'enabled', 'disabled', 'checked', 'on', 'toggle'];
    const unknown = [], kinds = new Map();
    const widgetAt = loc => { const sc = loc.screen !== undefined ? st.screens[loc.screen] : null; if (!sc) return null; let w = sc.data; for (const i of loc.path || []) w = w && (w.children || [])[i]; return w || null; };
    let refNo = -1;
    this.eachTagRef((name, set, loc, what, soft, written) => {
      refNo++;
      if (soft || okTag(name)) return;
      unknown.push({ name, loc, what, ref: refNo });
      if (typeof written === 'boolean' || (typeof written === 'string' && /^(true|false)$/i.test(written.trim()))) { const kb = kinds.get(name) || new Set(); kb.add('bool'); kinds.set(name, kb); }
      else if (typeof written === 'string' && written.trim() !== '' && !Number.isFinite(Number(written)) && !/^\{.*\}$/.test(written.trim())) { const ks = kinds.get(name) || new Set(); ks.add('string'); kinds.set(name, ks); }
      const w = widgetAt(loc) || {}, t = w.type, k = kinds.get(name) || new Set();
      const spec = w.bind && typeof w.bind === 'object' ? w.bind[what] : null;
      // (the text of a label is a text unless its format asks for a number - %d, %.1f ...: it became an int, D23)
      const fmt = spec && typeof spec === 'object' ? String(spec.format || '') : '';
      if ((['textarea', 'text_display', 'password_display'].includes(t) && ['bind', 'text', 'value'].includes(what))
          || (what === 'text' && (/%s/.test(fmt) || (t === 'label' && !/%[-+ #0-9.]*[a-rt-zA-Z]/.test(fmt))))) k.add('string');
      else if (boolUse.includes(what) || (['switch', 'checkbox', 'led'].includes(t) && what === 'bind')) k.add('bool');
      kinds.set(name, k);
    });
    // (a row of a driver's map that names the tag says its type best, as for the "+" beside that row: a coil became an int.
    // mapped: that row connects it. #1002)
    const said = new Map();
    if (unknown.length) for (const d of p.drivers || []) for (const r of (d && Array.isArray(d.map) ? d.map : []))
      if (r && typeof r === 'object' && r.tag && !said.has(r.tag)) said.set(r.tag, this.mapRowTagType(d.type, r, null));
    const offered = new Set();
    for (const u of unknown) {
      const k = kinds.get(u.name), type = said.get(u.name) || (k.has('string') ? 'string' : k.has('bool') ? 'bool' : 'int');
      const add = this.validTagName(u.name) && !offered.has(u.name) ? Object.assign({ name: u.name, type }, said.has(u.name) ? { mapped: true } : null) : undefined;
      if (add) offered.add(u.name);
      // (useTag: the place, for the dialog to offer the defined tag a misspelled name means - "Level_sp" for "level_sp"
      // - before "Add tag", which made a second tag that never changes. round 6, H4. The close tag is looked for there,
      // not here: problems() runs after every edit)
      out.push(Object.assign({ text: 'unknown tag "' + u.name + '" (' + u.what + ')', addTag: add, useTag: /^sys\./.test(u.name) ? undefined : { from: u.name, ref: u.ref } }, u.loc));
    }
    // A tag of a system settings page ("sys.<page>.<key>") is written by a person on that page only (as --check; the
    // runtime refuses the write): an action that writes one, a widget one enters with that is bound to one.
    // (sys.sound.mute / sys.sound.volume are not a page's: the Sound page is "soundcfg".)
    const pageTag = n => /^sys\.(about|network|display|users|keys|soundcfg|transfers|mail|remote|upload|schedule|monitor|device|deploy|storage|oplog|syslog|driver_[a-z0-9_]+)\./.test(n);
    const bindWrites = (w, what) => {
      const spec = what === 'bind' ? null : w.bind && typeof w.bind === 'object' ? w.bind[what] : null;
      if (spec && typeof spec === 'object' && typeof spec.two_way === 'boolean') return spec.two_way;
      const t = w.type, display = ['numeric_display', 'text_display', 'password_display'].includes(t);
      const entered = t === 'textarea' || (display && (w.input === undefined ? t === 'password_display' : !!w.input));
      const turned = ['slider', 'arc', 'dropdown', 'roller', 'datetime_input'].includes(t);
      const pressed = t === 'switch' || t === 'checkbox' || (t === 'button' && !!w.checkable);
      if (what === 'bind') return entered || turned || pressed;
      if (what === 'text') return entered;
      if (what === 'value') return entered || turned;
      return (what === 'checked' || what === 'on') && pressed;
    };
    this.eachTagRef((name, set, loc, what, soft) => {
      if (soft || !pageTag(name)) return;
      const w = widgetAt(loc);
      if (!['set', 'toggle', 'inc', 'dec', 'popup set'].includes(what) && !(w && bindWrites(w, what))) return;
      out.push(Object.assign({ text: '"' + name + '" (' + what + ') belongs to a page of the system settings: only a person on that page changes it; open the page with the action "system"' }, loc));
    });
    // alarms and data log groups without a name: the runtime skips them (an alarm that silently does not exist)
    (((p.alarms || {}).items) || []).forEach((a, i) => {
      if (a && typeof a === 'object' && !a.name) out.push({ text: 'alarm ' + (i + 1) + ' has no name (the runtime skips it)', view: 'logs' });
      // (as --check, from the table: a delay or a deadband below 0 is no setting, a delay above an hour is an hour)
      for (const v of SCHEMA.valueProblems('alarms.items', a)) out.push({ text: 'alarm "' + (a.name || i + 1) + '": ' + v.text, view: 'logs', advice: v.advice });
      // (as --check, #720: a value written as a text for a tag that is no text is read as the number at its start - "x80"
      // is 0; "enabled" / "ack" that are not true / false)
      if (a && typeof a === 'object') {
        const who = 'alarm "' + (a.name || i + 1) + '": ';
        const textValue = (key, tag) => {
          const v = a[key], def = tagDefs.get(tag);
          if (typeof v !== 'string' || !def) return;
          const type = String(def.type || 'float').toLowerCase();
          if (type === 'string' || type === 'text') return;
          const w = v.toLowerCase();
          if (['true', 'false', 'on', 'off', 'yes', 'no'].includes(w)) return;     // (read as 1 and 0: alarm.cpp text_number)
          if (/^\s*[+-]?(\d+\.?\d*|\.\d+)([eE][+-]?\d+)?\s*$/.test(v)) return;
          const n = parseFloat(v);
          out.push({ text: who + key + ' "' + v + '" is not a number: the tag "' + tag + '" is ' + (def.type || 'float') + ', and it is read as '
            + (Number.isFinite(n) ? String(n) : '0') + ' - write the number without quotes (half-width digits)', view: 'logs' });
        };
        textValue('value', a.tag);
        if (a.suppress_tag !== undefined) textValue('suppress_value', a.suppress_tag);
        for (const k of ['enabled', 'ack'])
          if (a[k] !== undefined && typeof a[k] !== 'boolean') {
            const taken = typeof a[k] === 'number' ? a[k] !== 0 : typeof a[k] === 'string' ? a[k].toLowerCase() === 'true' : true;
            out.push({ text: who + '"' + k + '": ' + JSON.stringify(a[k]) + ' is not true or false: it is taken as ' + taken, view: 'logs' });
          }
        if (a.enabled === false) out.push({ text: who + '"enabled": false - the alarm is switched off: it is never raised', view: 'logs', advice: true });
      }
      // (as --check: a procedure without steps is none; a step needs a text or a picture)
      const pr = a && typeof a === 'object' ? a.procedure : null;
      if (pr && typeof pr === 'object') {
        const steps = Array.isArray(pr.steps) ? pr.steps : [];
        if (!steps.length) out.push({ text: 'alarm "' + (a.name || i + 1) + '": the procedure has no steps (it is not shown)', view: 'logs' });
        else if (steps.some(s => !s || (typeof s === 'object' && !s.text && !s.image))) out.push({ text: 'alarm "' + (a.name || i + 1) + '": a step of the procedure has neither text nor picture', view: 'logs' });
      }
    });
    (((p.data_log || {}).groups) || []).forEach((g, i) => { if (g && typeof g === 'object' && !g.name) out.push({ text: 'data log group ' + (i + 1) + ' has no name (the runtime skips it)', view: 'logs' }); });
    // mail: a server, addresses that are addresses; no password in the project file
    if (p.mail !== undefined) {
      const loc = { view: 'project' }, m = p.mail, say = text => out.push(Object.assign({ text: 'mail: ' + text }, loc));
      const addr = a => typeof a === 'string' && a.length <= 254 && /^[^\s<>,;:"()\[\]\\@\x00-\x20\x7f-\uffff]+@[^\s<>,;:"()\[\]\\@\x00-\x20\x7f-\uffff]+$/.test(a) && !/\.\.|@\.|\.$/.test(a);
      if (!m || typeof m !== 'object' || Array.isArray(m)) say('an object is needed');
      else {
        if (!m.host || typeof m.host !== 'string') say('no mail server (host)');
        else if (!/^[A-Za-z0-9.\-:\[\]]{1,253}$/.test(m.host)) say('"host" is not the name of a server');
        if (m.security !== undefined && !['starttls', 'tls', 'none'].includes(m.security)) say('"security" is starttls, tls or none');
        if (m.port !== undefined && !(Number.isInteger(m.port) && m.port >= 1 && m.port <= 65535)) say('"port" is 1 to 65535');
        if (!addr(m.from)) say('"from" is the mail address of the sender');
        const to = Array.isArray(m.to) ? m.to : typeof m.to === 'string' ? m.to.split(/[\s,;]+/).filter(Boolean) : null;
        if (!to || to.some(a => !addr(a)) || to.length > 20) say('"to" is a mail address, or a list of them (20 at most)');
        else if (!to.length) say('no recipient (to)');
        if (typeof m.password === 'string' && m.password) say('the password is in the project file: everybody who gets the project can read it. Set it on the device instead (System > Mail)');
        if (m.security === 'none') say('"security": "none": the mails can be read on the network');
        if (m.verify === false) say('"verify": false: the certificate of the server is not checked');
      }
    }
    // uploads: a name, a URL we can send to, logs there are; no password in the project file
    if (p.uploads !== undefined) {
      const loc0 = { view: 'project' }, seen = new Set();
      const groups = new Set((((p.data_log || {}).groups) || []).map(g => g && g.name));
      if (!Array.isArray(p.uploads)) out.push(Object.assign({ text: 'uploads: a list is needed' }, loc0));
      else p.uploads.forEach((u, i) => {
        const loc = { view: 'project', index: i }, n = u && u.name ? '"' + u.name + '"' : '#' + (i + 1), say = text => out.push(Object.assign({ text: 'upload ' + n + ': ' + text }, loc));
        if (!u || typeof u !== 'object' || Array.isArray(u)) { say('not an upload'); return; }
        if (typeof u.name !== 'string' || !/^[A-Za-z0-9_-]{1,32}$/.test(u.name)) say('the name: letters, digits, _ and - (32 at most)');
        else if (seen.has(u.name)) say('the name is used twice');
        seen.add(u.name);
        const m = typeof u.url === 'string' ? /^(https?|ftp):\/\/(\[[0-9A-Fa-f:.]+\]|[A-Za-z0-9.-]+)(:\d{1,5})?(\/[\x21-\x7e]*)?$/i.exec(u.url) : null;
        if (!m || /[?#@]/.test(u.url) || /\/\.\.(\/|$)/.test(u.url)) say('"url" is https://server/dir/, http://... or ftp://server/dir/ (no user name, no "?", no "..")');
        else {
          if (!/^https:/i.test(u.url)) say(m[1].toLowerCase() + ':// is not secured: the files can be read on the network (https:// secures them)');
          if (/^ftp:/i.test(u.url) && u.method !== undefined) say('"method" has no meaning for ftp://');
        }
        if (u.method !== undefined && u.method !== 'put' && u.method !== 'post') say('"method" is put or post');
        const logs = Array.isArray(u.logs) ? u.logs : null;
        if (!logs || !logs.length) say('"logs" names what is sent: data:<group>, alarms, operation, system');
        else for (const l of logs) {
          if (typeof l !== 'string' || !(/^data:.+/.test(l) || ['alarms', 'operation', 'system'].includes(l))) say('logs: "' + l + '" is not data:<group>, alarms, operation or system');
          else if (/^data:/.test(l) && !groups.has(l.slice(5))) say('logs: the data log has no group "' + l.slice(5) + '"');
          else if (l === 'alarms' && !(p.alarms && p.alarms.items)) say('logs: the project has no alarms');
          else if ((l === 'operation' || l === 'system') && !(p[l + '_log'] && p[l + '_log'].enabled !== false)) say('logs: the project has no ' + l + ' log');
        }
        if (typeof u.password === 'string' && u.password) say('the password is in the project file: everybody who gets the project can read it. Set it on the device instead (System > Upload)');
        if (u.verify === false) say('"verify": false: the certificate of the server is not checked');
      });
    }
    // transfers: tags, a trigger that is one, no rings
    const xfers = Array.isArray(p.transfers) ? p.transfers : [], xferNames = new Set(), xferNext = new Map();
    for (const t of xfers) if (t && typeof t === 'object' && typeof t.from === 'string' && typeof t.to === 'string') { if (!xferNext.has(t.from)) xferNext.set(t.from, []); xferNext.get(t.from).push(t.to); }
    const xferRing = t => { const seen = new Set(), todo = [t.to]; while (todo.length) { const g = todo.pop(); if (g === t.from) return true; if (seen.has(g)) continue; seen.add(g); for (const n of xferNext.get(g) || []) todo.push(n); } return false; };
    if (p.transfers !== undefined && !Array.isArray(p.transfers)) out.push({ text: 'transfers: a list is needed', view: 'project' });
    xfers.forEach((t, i) => {
      const loc = { view: 'project', index: i }, n = t && t.name ? '"' + t.name + '"' : '#' + (i + 1), bad = text => out.push(Object.assign({ text: 'transfer ' + n + ': ' + text }, loc));
      if (!t || typeof t !== 'object' || Array.isArray(t)) { out.push(Object.assign({ text: 'transfer ' + n + ' is not a transfer' }, loc)); return; }
      if (!t.name) out.push(Object.assign({ text: 'a transfer has no name' }, loc));
      else if (xferNames.has(t.name)) bad('the name is used twice');
      xferNames.add(t.name);
      if (typeof t.from !== 'string' || !t.from) bad('no tag to take the value from');
      if (typeof t.to !== 'string' || !t.to) bad('no tag to write the value to');
      if (typeof t.from !== 'string' || typeof t.to !== 'string' || !t.from || !t.to) return;
      if (t.from === t.to) bad('"from" and "to" are the same tag');
      else if (/^sys\./.test(t.to)) bad('"to" is a tag of the runtime (sys.*): a transfer does not write those');
      else if (xferRing(t)) bad('part of a ring of transfers (' + t.from + ' -> ' + t.to + ' -> ... -> ' + t.from + '): not run');
      if (t.trigger !== undefined && t.trigger !== 'change' && t.trigger !== 'cyclic') bad('"trigger" is "change" or "cyclic"');
      if (t.every_ms !== undefined && !(typeof t.every_ms === 'number' && t.every_ms >= 100 && t.every_ms <= 86400000)) bad('"every_ms" is 100 to 86400000');
      if (t.every_ms !== undefined && t.trigger !== 'cyclic') bad('"every_ms" has no meaning without the trigger "cyclic"');
      for (const k of ['scale', 'offset']) if (t[k] !== undefined && !(typeof t[k] === 'number' && isFinite(t[k]))) bad('"' + k + '" is a number');
      if (t.out_of_range !== undefined && t.out_of_range !== 'skip' && t.out_of_range !== 'clamp') bad('"out_of_range" is "skip" or "clamp"');
      if (t.when !== undefined && !(typeof t.when === 'string' && t.when) && !(t.when && typeof t.when === 'object' && !Array.isArray(t.when) && typeof t.when.tag === 'string' && t.when.tag &&
          Object.keys(t.when).filter(k => k !== 'tag').length <= 1 && Object.keys(t.when).every(k => ['tag', 'eq', 'ne', 'gt', 'lt', 'ge', 'le'].includes(k)))) bad('"when" is a tag, or { "tag": ..., "eq": ... } (eq ne gt lt ge le)');
    });
    for (const pr of this.templateProblems()) out.push(pr);
    // sound: an output that exists, sounds that can be played
    if (p.sound !== undefined) {
      const loc = { view: 'project' }, so = p.sound;
      if (!so || typeof so !== 'object' || Array.isArray(so)) out.push(Object.assign({ text: 'sound: an object is needed' }, loc));
      else {
        // (output, gpio, volume, alarm_every_s: the table - with the other sections below)
        if (so.output === 'gpio' && so.gpio === undefined) out.push(Object.assign({ text: 'sound: output "gpio" needs the GPIO line of the buzzer' }, loc));
        // (as --check, #719: the sound off from the start - an alarm is not heard, and the screen shows no sign of it)
        if (so.mute === true) out.push(Object.assign({ advice: true, text: 'sound: "mute": true - the sound is off: an alarm is not heard, and the screen shows no sign of it' }, loc));
        else if (typeof so.volume === 'number' && so.volume <= 0) out.push(Object.assign({ advice: true, text: 'sound: "volume": 0 - the sound is silent: an alarm is not heard, and the screen shows no sign of it' }, loc));
        for (const k of ['touch', 'alarm']) {
          const v = so[k];
          if (v === undefined || typeof v === 'boolean' || v === '' || ['click', 'beep', 'alarm'].includes(v)) continue;
          const n = typeof v === 'string' ? v.replace(/\\/g, '/') : '';
          if (!n || n.length > 200 || /^\/|:|[\x00-\x1f]/.test(n) || n.split('/').some(part => part === '..' || part === '.') || !/.\.wav$/i.test(n))
            out.push(Object.assign({ text: 'sound: ' + k + ' "' + v + '" is no built-in sound (click, beep, alarm) and no .wav file inside the project folder' }, loc));
        }
      }
    }
    // schedules: a name, a time that is one, days that are days, something to do
    const schedNames = new Set(), dayNames = ['sun', 'mon', 'tue', 'wed', 'thu', 'fri', 'sat', 'daily', 'weekdays', 'weekend', 'all'];
    (Array.isArray(p.schedules) ? p.schedules : []).forEach((sc, i) => {
      const loc = { view: 'project', index: i }, n = sc && sc.name ? '"' + sc.name + '"' : '#' + (i + 1);
      if (!sc || typeof sc !== 'object') { out.push(Object.assign({ text: 'schedule ' + n + ' is not a schedule' }, loc)); return; }
      if (!sc.name) out.push(Object.assign({ text: 'a schedule has no name' }, loc));
      else if (schedNames.has(sc.name)) out.push(Object.assign({ text: 'schedule ' + n + ' is defined twice' }, loc));
      schedNames.add(sc.name);
      const at = String(sc.at === undefined ? '' : sc.at).trim(), daily = /^([01]\d|2[0-3]):[0-5]\d$/.test(at), once = /^\d{4}-(0[1-9]|1[0-2])-(0[1-9]|[12]\d|3[01])[ T]([01]\d|2[0-3]):[0-5]\d$/.test(at);
      if (!daily && !once) out.push(Object.assign({ text: 'schedule ' + n + ': "at" is HH:MM, or YYYY-MM-DD HH:MM for once' }, loc));
      const days = sc.days === undefined ? [] : Array.isArray(sc.days) ? sc.days : String(sc.days).split(/[ ,]+/).filter(Boolean);
      const bad = days.filter(d => !dayNames.includes(String(d).toLowerCase()));
      if (bad.length) out.push(Object.assign({ text: 'schedule ' + n + ': "' + bad[0] + '" is not a day (mon tue wed thu fri sat sun)' }, loc));
      if (sc.days !== undefined && !days.length) out.push(Object.assign({ text: 'schedule ' + n + ': no day is named' }, loc));
      const acts = Array.isArray(sc.do) ? sc.do : sc.do === undefined ? [] : [sc.do];
      if (!acts.length || acts.some(a => !a || typeof a !== 'object' || !SCHEMA.actions[a.action])) out.push(Object.assign({ text: 'schedule ' + n + ': "do" is an action of a screen, or a list of them' }, loc));
      for (const a of acts) {
        if (a && (a.action === 'goto' || a.action === 'popup') && !a.screen) out.push(Object.assign({ text: 'schedule ' + n + ': ' + a.action + ' without a screen' }, loc));
        else if (a && (a.action === 'goto' || a.action === 'popup') && !screens.has(a.screen)) out.push(Object.assign({ text: 'schedule ' + n + ': unknown screen "' + a.screen + '"' }, loc));
        if (a && ['set', 'toggle', 'inc', 'dec'].includes(a.action) && !a.tag) out.push(Object.assign({ text: 'schedule ' + n + ': ' + a.action + ' without a tag' }, loc));
        if (a && a.action === 'script' && a.name && !scripts.has(a.name)) out.push(Object.assign({ text: 'schedule ' + n + ': unknown script "' + a.name + '"' }, loc));
        if (a && a.action === 'call' && a.fn === 'upload.run' && a.arg && !(p.uploads || []).some(u => u && u.name === a.arg))
          out.push(Object.assign({ text: 'schedule ' + n + ': no upload "' + a.arg + '" (upload.run)' }, loc));
        for (const t of constProblems(a)) out.push(Object.assign({ text: 'schedule ' + n + ': ' + t }, loc));
      }
    });
    if (p.scanner && typeof p.scanner === 'object' && p.scanner.on_scan)
      for (const a of Array.isArray(p.scanner.on_scan) ? p.scanner.on_scan : [p.scanner.on_scan]) {
        if (noTag('on_scan', a)) out.push({ text: 'scanner: ' + noTag('on_scan', a), view: 'project' });
        for (const t of constProblems(a)) out.push({ text: 'scanner: ' + t, view: 'project' });
      }

    if (p.start_screen && !screens.has(p.start_screen)) out.push({ text: 'start screen "' + p.start_screen + '" does not exist', view: 'project' });
    const startPopup = st.screens.find(x => x.data.name === p.start_screen && x.data.popup);
    if (startPopup) out.push({ text: 'the start screen "' + p.start_screen + '" is a popup', view: 'project' });
    const seenScr = new Set();
    let held = false;                                          // a widget with on_press and on_release (held down: a jog)
    st.screens.forEach((s, si) => {
      if (seenScr.has(s.data.name)) out.push({ text: 'screen "' + s.data.name + '" is defined twice', screen: si, path: [] });
      seenScr.add(s.data.name);
      // (as --check: more widgets than the runtime builds; a screen that works and is slow to open on a small device)
      const load = this.openCost(s.data, st.screens.map(x => x.data)), C = SCHEMA.openCost;
      const withT = load.template ? ' with those of its template "' + load.template + '"' : '';
      if (load.widgets > C.max_widgets) out.push({ text: 'the screen has more than ' + C.max_widgets + ' widgets' + withT + ': it is not built', screen: si, path: [] });
      else if (load.ms > C.slow_ms && load.cells)                // (a table is one widget: its cells are what takes the time)
        out.push({ text: 'the screen has ' + load.widgets + ' widgets' + withT + ' and ' + load.cells + ' cells in its tables: a Raspberry Pi 4 needs about '
          + (load.ms / 1000).toFixed(1) + ' s to open it (a cell of a table: about ' + C.cell_ms + ' ms there; a widget: ' + C.widget_ms + ' to ' + C.heavy_ms + ' ms)', screen: si, path: [] });
      else if (load.ms > C.slow_ms)
        out.push({ text: 'the screen has ' + load.widgets + ' widgets' + withT + (load.heavy ? ', ' + load.heavy + ' of them data displays, text fields or meters' : '')
          + ': a Raspberry Pi 4 needs about ' + (load.ms / 1000).toFixed(1) + ' s to open it (a label, a bar, a button: about ' + C.widget_ms
          + ' ms each there; a data display, a text field, a meter: about ' + C.heavy_ms + ' ms)', screen: si, path: [] });
      const visit = (w, path) => {
        const at = { screen: si, path };
        if (w && typeof w === 'object' && 'on_press' in w && 'on_release' in w) held = true;
        // colours the device cannot draw (it draws its own colour instead): in the widget and its styles
        const colours = (o, where) => {
          for (const [k, v] of Object.entries(o)) {
            if (k === 'children' || k === 'bind' || /^on_/.test(k) || v === null || v === undefined) continue;
            if (typeof v === 'object' && !Array.isArray(v)) colours(v, where + k + '.');
            else if ((/_color$/.test(k) || ['color', 'fill', 'empty_fill', 'stroke', 'needle_color', 'target_color'].includes(k)) && !(w.type === 'line' && (k === 'fill' || k === 'empty_fill')) && !U.colorOk(v, k))
              out.push(Object.assign({ text: where + k + ': ' + JSON.stringify(v) + ' is not a colour ("#rrggbb", "#rgb" or a palette name' + (['fill', 'empty_fill', 'stroke'].includes(k) ? ' or "none"' : '') + ')' }, at));
          }
        };
        colours(w, '');
        // a widget that shows the alarms in a project without an "alarms" section (Logs, Alarms not ticked): as --check
        // (check_screens.cpp). With the section and no items it is not said: the runtime still raises the alarms of a
        // lost connection.
        if (['alarm_list', 'alarm_banner', 'alarm_summary'].includes(w.type) && (!p.alarms || typeof p.alarms !== 'object'))
          out.push(Object.assign({ text: w.type + ': the project has no "alarms" (Logs, Alarms: tick "record" and add them)' }, at));
        // min / max the wrong way round (as --check, check_screens.cpp): "No problems" was shown for a bar of 100 .. 0
        if (['chart', 'trend', 'meter', 'bar', 'slider', 'arc', 'shape', 'numeric_display'].includes(w.type) && typeof w.min === 'number' && typeof w.max === 'number' && w.max <= w.min)
          out.push(Object.assign({ text: 'max has to be above min (' + w.min + ' .. ' + w.max + ')' }, at));
        for (const [k, v] of Object.entries(w)) {
          if (!/^on_/.test(k) || !v) continue;
          // a tag set twice in one list goes out once, with the last value: no pulse - advice, the project runs (as --check; #452 P8)
          const sets = {};
          for (const a of Array.isArray(v) ? v : [v])
            if (a && typeof a === 'object' && (a.action === 'set' || a.action === 'toggle') && typeof a.tag === 'string' && a.tag && (sets[a.tag] = (sets[a.tag] || 0) + 1) === 2)
              out.push(Object.assign({ advice: true, text: '"' + a.tag + '" is set twice in one action list (' + k + '): only the last value is written to the device - for a pulse let the PLC program clear the bit, or write 1 in on_press and 0 in on_release' }, at));
          for (const a of Array.isArray(v) ? v : [v]) {
            if (!a || typeof a !== 'object') continue;
            if (a.action === 'goto' && a.screen && !screens.has(a.screen) && !/^__/.test(a.screen)) out.push(Object.assign({ text: 'unknown screen "' + a.screen + '" (goto)' }, at));
            if ((a.action === 'popup' || a.action === 'close') && a.screen) {
              const target = st.screens.find(x => x.data.name === a.screen);
              if (!target) out.push(Object.assign({ text: 'unknown screen "' + a.screen + '" (' + a.action + ')' }, at));
              else if (!target.data.popup) out.push(Object.assign({ text: 'screen "' + a.screen + '" is not a popup (' + a.action + ')' }, at));
            }
            if (a.action === 'popup' && !a.screen) out.push(Object.assign({ text: 'popup without a screen' }, at));
            // (as --check: "no screen"; a ready-made "go to a screen" in a project of one screen has none yet)
            if (a.action === 'goto' && !a.screen) out.push(Object.assign({ text: 'goto without a screen' }, at));
            if (a.action === 'script' && a.name && !scripts.has(a.name)) out.push(Object.assign({ text: 'unknown script "' + a.name + '"' }, at));
            if ((a.action === 'login' || a.action === 'logout') && !usersOn) out.push(Object.assign({ text: 'action "' + a.action + '" needs user management (Users tab)' }, at));
            if (noTag(k, a)) out.push(Object.assign({ text: noTag(k, a) }, at));
            for (const t of constProblems(a)) out.push(Object.assign({ text: t }, at));
            if (a.action === 'call' && this.INTERNAL_FNS.includes(a.fn)) out.push(Object.assign({ text: 'call: ' + a.fn + ' is an internal function: a project cannot use it' }, at));
            else if (a.action === 'call' && this.FN_ACTIONS[a.fn]) out.push(Object.assign({ advice: true, text: 'call: ' + a.fn + ' is the same as the action ' + this.FN_ACTIONS[a.fn] + ': use the action' }, at));
          }
        }
        // a textarea writes its tag at every change (every key): on a PLC's tag every key is a write to the PLC (#452)
        if (w.type === 'textarea' && w.bind) {
          const specs = typeof w.bind === 'string' ? [w.bind] : typeof w.bind === 'object' ? [w.bind.text, w.bind.value] : [];
          const plc = specs.map(s => typeof s === 'string' ? s : s && typeof s === 'object' && s.two_way !== false ? s.tag : '').find(t => t && plcTags.has(t));
          if (plc) out.push(Object.assign({ advice: true, text: 'textarea on "' + plc + '", a tag of a PLC: use a data display with "input": true: a textarea writes the tag at every change' }, at));
        }
        if (U.num(w.level, 0) > 0 && !usersOn) out.push(Object.assign({ text: 'a level is set, but user management is off (Users tab)' }, at));
        for (const t of this.animateProblems(w, tags)) out.push(Object.assign({ text: 'animate: ' + t }, at));
        for (const t of this.heldFeedbackProblems(w)) out.push(Object.assign({ text: t }, at));
        for (const t of this.usabilityProblems(w, false)) out.push(Object.assign({ text: t }, at));
        if (path.length) for (const v of this.pivotProblems(w)) out.push(Object.assign(v, at));
        if (path.length) for (const v of this.flexFitProblems(w)) out.push(Object.assign(v, at));
        for (const t of this.unknownKeys(w, !path.length)) out.push(Object.assign({ text: t }, at));
        // the range and the values of its own keys (the table: as --check)
        if (path.length) for (const v of SCHEMA.valueProblems('widget:' + (Object.prototype.hasOwnProperty.call(SCHEMA.typeAlias, w.type) ? SCHEMA.typeAlias[w.type] : w.type), w))
          out.push(Object.assign({ text: v.text, advice: v.advice }, at));
        (w.children || []).forEach((c, i) => visit(c, path.concat(i)));
      };
      visit(s.data, []);
      // a keyboard on a screen with no field to type into (the screen and its template chain, as the runtime builds
      // them into one screen: ui_widget.cpp has_input): it never comes into use. Not on a template: its keyboard
      // serves the fields of the screens on it. Advice; the runtime's --check does not say it yet.
      const findPath = (root, ok) => {             // the path of the first widget under root that is ok, or null
        const todo = [[root, []]];
        while (todo.length) {
          const [w, at] = todo.shift();
          if (at.length && ok(w)) return at;
          if (Array.isArray(w.children)) w.children.forEach((c, i) => { if (c && typeof c === 'object') todo.push([c, at.concat(i)]); });
        }
        return null;
      };
      const kb = findPath(s.data, w => typeof w.type === 'string' && w.type.toLowerCase() === 'keyboard');
      if (kb && !st.screens.some(x => x.data.template === s.data.name)) {
        const chain = [s.data];
        for (let next = s.data.template; typeof next === 'string' && next && chain.length <= 9;) {
          const t = st.screens.find(x => x.data.name === next);
          if (!t || chain.includes(t.data) || t.data.popup) break;
          chain.push(t.data);
          next = t.data.template;
        }
        // "input" read as the runtime reads it (jsonutil.cpp jbool): true, a number not 0, the text "true" in any case
        const jbool = (v, dflt) => typeof v === 'boolean' ? v : typeof v === 'number' ? v !== 0 : typeof v === 'string' ? v.toLowerCase() === 'true' : dflt;
        const field = w => {
          const ty = typeof w.type === 'string' ? w.type.toLowerCase() : '';
          return ty === 'textarea' || (['password_display', 'numeric_display', 'text_display'].includes(ty) && jbool(w.input, ty === 'password_display'));
        };
        if (!chain.some(c => findPath(c, field)))
          out.push({ advice: true, text: 'a keyboard on a screen with no field to type into (a text field, a data display with "input": true, a password field): it is never used', screen: si, path: kb });
      }
    });
    // ---- the ranges and the values of the table (schema.js; as --check: Checker::check_values): the sections, their
    // lists, the drivers' settings and rows. "advice": the device takes it (the nearest, another name of a value).
    {
      const sec = (place, o, view, name) => { for (const v of SCHEMA.valueProblems(place, o)) out.push({ text: (name || place) + ': ' + v.text, view, advice: v.advice }); };
      const list = (key, place, view, label) => { if (Array.isArray(key)) key.forEach((o, i) => sec(place, o, view, label + ' "' + ((o && o.name) || i + 1) + '"')); };
      for (const s of ['alarms', 'data_log', 'operation_log', 'system_log']) if (p[s] && typeof p[s] === 'object') sec(s, p[s], 'logs');
      if (p.data_log && typeof p.data_log === 'object') list(p.data_log.groups, 'data_log.groups', 'logs', 'data log group');
      if (p.recipes && typeof p.recipes === 'object') sec('recipes', p.recipes, 'recipes');
      list(p.scripts, 'scripts', 'scripts', 'script');
      for (const s of ['screen_saver', 'locale', 'remote', 'mail', 'scanner', 'sound', 'key_management', 'usability']) if (p[s] && typeof p[s] === 'object') sec(s, p[s], 'project');
      if (p.usability !== undefined) for (const t of this.usabilityProblems(p.usability, true)) out.push({ text: (t.startsWith('an object') ? 'usability: ' : '') + t, view: 'project' });
      if (p.mail && typeof p.mail === 'object' && p.mail.alarms && typeof p.mail.alarms === 'object') sec('mail.alarms', p.mail.alarms, 'project', 'mail: alarms');
      list(p.uploads, 'uploads', 'project', 'upload');
      list(p.schedules, 'schedules', 'project', 'schedule');
      if (p.simulation && typeof p.simulation === 'object') list(p.simulation.items, 'simulation.items', 'project', 'simulation item');
      // a driver's name is its ID (src/driver.cpp driver_name; #483)
      const names = M.driverNames(p.drivers);
      (p.drivers || []).forEach((d, i) => {
        if (!d || typeof d !== 'object') return;
        const n = d.name || d.type, at = { view: 'drivers', index: i };
        // (as --check: two drivers of one name - two of a type without "name", a name written twice, a switched-off one too)
        const first = names.indexOf(names[i]);
        if (typeof d.type === 'string' && first < i)
          out.push(Object.assign({ text: n + ': ' + (typeof d.name === 'string' ? '"name": "' + names[i] + '" is also the name of ' : 'no "name", and its type is also the name of ')
            + 'drivers[' + first + '] - a driver\'s name is its ID (its tags, its "No connection" alarm, sys.comm.lost.' + names[i] + ', its settings on the device): give each driver its own "name"' }, at));
        // (as --check: another name of a type, and "sim" - the one way is "simulation"; the runtime reads both for ever)
        if (typeof d.type === 'string' && Object.prototype.hasOwnProperty.call(SCHEMA.driverKeys.alias, d.type))
          out.push(Object.assign({ advice: true, text: n + ': type "' + d.type + '": write "' + SCHEMA.driverKeys.alias[d.type] + '" (another name of it)'
            + (d.name === undefined ? ', with "name": "' + d.type + '" (the name it has now)' : '') }, at));
        if (d.type === 'sim') out.push(Object.assign({ advice: true, text: n + ': a driver of type "sim": write its items under "simulation" (the same items)' }, at));
        // its numbers (D5: an address outside its range - the driver is not started; a time, a count - the nearest is used)
        for (const v of SCHEMA.driverNumberProblems(d)) out.push(Object.assign({ text: n + ': ' + (v.at ? v.at + ': ' : '') + v.text, advice: v.advice }, at));
        // the other values of its settings (an OPC UA server's "security") and of its rows (access, a Modbus area ...)
        const S = SCHEMA.specs('drv:' + d.type), plain = {};
        for (const [k, v] of Object.entries(d)) if (!S[k] || (S[k].min === undefined && S[k].max === undefined)) plain[k] = v;
        for (const v of SCHEMA.valueProblems('drv:' + d.type, plain)) out.push(Object.assign({ text: n + ': ' + v.text, advice: v.advice }, at));
        if (Array.isArray(d.map)) d.map.forEach((r, ri) => {
          const row = {};
          const C = SCHEMA.specs('drv:' + d.type + '.map');
          if (r && typeof r === 'object') for (const [k, v] of Object.entries(r)) if (!C[k] || (C[k].min === undefined && C[k].max === undefined)) row[k] = v;
          for (const v of SCHEMA.valueProblems('drv:' + d.type + '.map', row)) out.push(Object.assign({ text: n + ': map row ' + (ri + 1) + ': ' + v.text, advice: v.advice }, at, { row: ri }));
        });
        for (const t of ['publish', 'subscribe']) if (d.type === 'mqtt' && Array.isArray(d[t])) d[t].forEach((r, ri) => {
          for (const v of SCHEMA.valueProblems('drv:mqtt.' + t, r)) out.push(Object.assign({ text: n + ': ' + t + '[' + ri + ']: ' + v.text, advice: v.advice }, at));
        });
        if (d.type === 'sim') (Array.isArray(d.items) ? d.items : []).forEach((r, ri) => {
          for (const v of SCHEMA.valueProblems('drv:sim.items', r)) out.push(Object.assign({ text: n + ': items[' + ri + ']: ' + v.text, advice: v.advice }, at));
        });
        if (d.comm_alarm && typeof d.comm_alarm === 'object') for (const v of SCHEMA.valueProblems('comm_alarm', d.comm_alarm)) out.push(Object.assign({ text: n + ': comm_alarm: ' + v.text, advice: v.advice }, at));
      });
    }
    // one tag, one device (#483; --check says the same): a tag in the tables of two drivers - read by two, read by one and
    // written by another, an MQTT subscribe and a PLC row - or in two rows of one table. An MQTT publish is fine.
    {
      const drv = i => { const d = p.drivers[i]; return 'drivers[' + i + '] (' + (typeof d.name === 'string' ? d.name : typeof d.type === 'string' ? d.type : '?') + ')'; };
      const first = new Map();
      for (const e of M.tagTableEntries(p.drivers)) {
        const f = first.get(e.tag);
        if (!f) { first.set(e.tag, e); continue; }
        const d = p.drivers[e.driver], at = { view: 'drivers', index: e.driver };
        if (e.table === 'map') at.row = e.row;
        out.push(Object.assign({ text: (d.name || d.type) + ': ' + e.table + '[' + e.row + ']: tag "' + e.tag + '" '
          + (f.driver === e.driver ? 'is already in ' + f.table + '[' + f.row + '] (one tag, one row: give the other row its own tag)'
            : 'is also in ' + drv(f.driver) + ': ' + f.table + '[' + f.row + '] - one tag, one device: give each its own tag (a transfer or a script copies a value from one to the other)') }, at));
      }
    }
    // "access" of a row (#452; as --check): one the runtime does not know is read only - it was taken as rw, written
    const accessSaid = (n, r, at) => {
      if (r.access === undefined || r.access === null) return;
      const a = typeof r.access === 'string' ? r.access.toLowerCase() : '';
      if (!['ro', 'rw', 'wo'].includes(a)) out.push(Object.assign({ text: n + ': access ' + JSON.stringify(r.access) + ' is not ro, rw or wo (it is taken as ro: the value is not written)' }, at));
      else if (a !== r.access) out.push(Object.assign({ advice: true, text: n + ': access "' + r.access + '": write it in small letters ("' + a + '")' }, at));
    };
    (p.drivers || []).forEach((d, i) => {
      if ((d.type === 'opcua_server' || d.type === 'opcua') && Array.isArray(d.tags))
        d.tags.forEach((r, ri) => { if (r && typeof r === 'object') accessSaid((d.name || d.type) + ': tag ' + (ri + 1), r, { view: 'drivers', index: i, row: ri }); });
      // rows of a map the runtime skips (it said so only in its log: the designer showed "no problems")
      if (Array.isArray(d.map)) d.map.forEach((r, ri) => {
        if (!r || typeof r !== 'object') return;
        const at = { view: 'drivers', index: i, row: ri }, n = (d.name || d.type) + ': map row ' + (ri + 1);
        if (!r.tag) out.push(Object.assign({ text: n + ': no tag (the row is skipped)' }, at));
        accessSaid(n, r, at);
        if (/^(modbus|slmp|fins)/.test(d.type) && r.addr === undefined && r.address === undefined && r.device === undefined) out.push(Object.assign({ text: n + ': no address (the row is skipped)' }, at));
        // (round 6 H3; --check says the same) a tag made float on purpose, on a register read as a 16-bit integer, no scale
        if (/^modbus/.test(d.type) && r.tag && (p.tags || []).some(t => t && typeof t === 'object' && t.name === r.tag && t.type === 'float')
            && !['coil', 'discrete', 'di'].includes(String(r.area || '').toLowerCase()) && ['', 'uint16', 'u16', 'int16', 's16'].includes(typeof r.dtype === 'string' ? r.dtype.toLowerCase() : '')
            && (r.scale === undefined || r.scale === 1) && (r.offset === undefined || r.offset === 0))
          out.push(Object.assign({ text: n + ': tag "' + r.tag + '" is float, the register is read as a 16-bit integer (' + (typeof r.dtype === 'string' && r.dtype ? '"dtype": ' + r.dtype : 'no "dtype": uint16')
                                         + '): a real number of the PLC needs "dtype": "float" (two registers); a value in tenths needs a "scale"', advice: true }, at));
      });
      if ((d.type === 'modbus_rtu' || d.type === 'modbus_ascii') && !d.device && !d.host) out.push({ text: (d.name || d.type) + ': no serial port (device) is set', view: 'drivers', index: i });
      if (d.type === 'opcua_server' || d.type === 'opcua') {
        const n = d.name || d.type, at = { view: 'drivers', index: i };
        // ("none" is a choice the field's hint explains, and the runtime warns about: e.g. the demo, tried with UaExpert)
        // a risky setting (review 4 SEC6; --check says the same)
        if (d.security === 'none' && d.allow_insecure_write === true) out.push(Object.assign({ text: n + ': allow_insecure_write with "security": "none": anybody on the network can change the values, and with them what the PLC gets' }, at));
        if (d.security !== 'none' && !(Array.isArray(d.client_certs) && d.client_certs.length)) out.push(Object.assign({ text: n + ': no client is trusted yet (client_certs, or pki/trusted/ on the device): every client is refused' }, at));
        if (d.password) out.push(Object.assign({ text: n + ': the password is in project.json; better enter it on the device (System > Driver)' }, at));
        if (!!d.cert_file !== !!d.key_file) out.push(Object.assign({ text: n + ': cert_file and key_file go together' }, at));
      }
      if (d.type === 'opcua_client') {
        const n = d.name || d.type, at = { view: 'drivers', index: i };
        if (!/^opc\.tcp:\/\//.test(d.endpoint || '')) out.push(Object.assign({ text: n + ': the endpoint is not opc.tcp://host:port' }, at));
        if (d.security === 'none') out.push(Object.assign({ text: n + ': no security: values can be read and changed on the network' }, at));
        else if (d.verify === false) out.push(Object.assign({ text: n + ': the server\'s certificate is not checked (verify off)' }, at));
        else if (!d.server_cert) out.push(Object.assign({ text: n + ': no server certificate to trust (server_cert); put one in pki/trusted/ on the device, or it does not connect' }, at));
        if (d.password) out.push(Object.assign({ text: n + ': the password is in project.json; better enter it on the device (System > Driver)' }, at));
        if (!!d.cert_file !== !!d.key_file) out.push(Object.assign({ text: n + ': cert_file and key_file go together' }, at));
      }
      // a setting that was offered and never used (schema.js driverKeys.unused; --check says the same, as advice)
      for (const [old, now] of Object.entries(SCHEMA.driverKeys.unused))
        if (d[old] === true && SCHEMA.drivers[d.type] && SCHEMA.drivers[d.type].fields.some(f => f.k === now))
          out.push({ text: (d.name || d.type) + ': "' + old + '" among the settings of the driver is not used, and never was: the values the project reads are the ones it always read - remove it (that changes nothing)', view: 'drivers', index: i });
      // nothing says that the connection is lost (review 4 SAF16; --check says the same): no badge and no alarm
      if (['modbus_tcp', 'modbus_rtu', 'modbus_ascii', 'slmp', 'fins', 's7', 'enip', 'ethernet_ip', 'mqtt', 'opcua_client'].includes(d.type) && d.enabled !== false
          && p.comm_warning === false && (!p.alarms || typeof p.alarms !== 'object' || d.comm_alarm === false))
        out.push({ text: (d.name || d.type) + ': a lost connection is said nowhere: the "No connection" badge is off and the driver has no alarm for it', view: 'drivers', index: i });
      // the heartbeat (README: Heartbeat; --check says the same, and whether the row is inside write_ranges): an int tag
      // that this driver writes - a row of its map that is not read-only (Modbus: a holding register or a coil)
      if (M.HEARTBEAT_TYPES.includes(d.type) && typeof d.heartbeat_tag === 'string' && d.heartbeat_tag && tags.has(d.heartbeat_tag)) {
        const n = (d.name || d.type) + ': heartbeat_tag "' + d.heartbeat_tag + '"', at = { view: 'drivers', index: i };
        const t = tagDefs.get(d.heartbeat_tag) || {}, type = t.type || 'float';
        const area = r => String(r.area || 'holding').toLowerCase();
        const written = r => r && typeof r === 'object' && r.tag === d.heartbeat_tag && M.rowAccess(r) !== 'ro'
          && !(String(d.type).startsWith('modbus') && ['input', 'ir', 'discrete', 'di'].includes(area(r)));
        if (type === 'bool' || type === 'string') out.push(Object.assign({ text: n + ' is a ' + type + ' tag: the heartbeat counts 0, 1, 2 ... (an int tag)' }, at));
        else if ((typeof t.min === 'number' && t.min > 0) || (typeof t.max === 'number' && t.max < 1))
          out.push(Object.assign({ text: n + ': its limits (min / max) do not take 0 and 1 - the heartbeat counts 0, 1, 2 ...' }, at));
        else if (!(Array.isArray(d.map) ? d.map : []).some(written))
          out.push(Object.assign({ text: n + ': this driver does not write it - put it in the map of this driver, on a word that is written (access rw or wo)' }, at));
        else if ((Array.isArray(d.map) ? d.map : []).some(r => written(r) && M.heartbeatOnBit(d.type, r)))
          out.push(Object.assign({ text: n + ': the heartbeat must be a word: a bit never changes - map it to a register / word, not a coil or a bit' }, at));
      }
      // risky settings (review 3 SAF-4; --check says the same)
      // (Modbus too - review 4 SEC18; there the rows that can write are the coils and holding registers)
      const modbus = String(d.type || '').startsWith('modbus');
      if (modbus || ['slmp', 'fins', 's7', 'enip', 'ethernet_ip'].includes(d.type)) {
        const n = d.name || d.type, at = { view: 'drivers', index: i };
        if (d.allow_system_write === true) out.push(Object.assign({ text: n + ': allow_system_write: the system areas of the PLC (SM / SD ...) can be written' }, at));
        const writes = r => r && typeof r === 'object' && M.rowAccess(r) !== 'ro' && !(modbus && ['input', 'ir', 'discrete', 'di'].includes(String(r.area || 'holding').toLowerCase()));
        if (d.write_ranges === undefined && (d.map || []).some(writes))
          // (Modbus: the list offers the ranges its map writes - writeRangesFrom, the driver's index)
          out.push(Object.assign({ text: n + ': no write_ranges: a wrong address in the map writes anywhere in the PLC (give the ranges the HMI may write)' },
            at, modbus && M.writeRangesFromMap(d).length ? { writeRangesFrom: i } : {}));
      }
      if (d.type === 'mqtt') {
        const n = d.name || d.type, at = { view: 'drivers', index: i };
        if (!d.host) out.push(Object.assign({ text: n + ': no host is set' }, at));
        if (d.tls === false) out.push(Object.assign({ text: n + ': no TLS: user name, password and values can be read on the network' }, at));
        else if (d.verify === false) out.push(Object.assign({ text: n + ': the broker\'s certificate is not checked (verify off)' }, at));
        if (d.password) out.push(Object.assign({ text: n + ': the password is in project.json; better enter it on the device (System > Driver)' }, at));
        for (const key of ['publish', 'subscribe']) {
          for (const row of Array.isArray(d[key]) ? d[key] : []) {
            const t = (typeof row === 'string' ? '' : (row && row.topic) || '');
            if (/[+#]/.test(t)) out.push(Object.assign({ text: n + ': "' + t + '": wildcards (+ #) are not allowed' }, at));
            if (row && typeof row === 'object' && row.fields !== undefined) {
              if (!t) out.push(Object.assign({ text: n + ': a JSON message (' + key + ') needs a topic' }, at));
              const places = Object.keys(row.fields && typeof row.fields === 'object' ? row.fields : {}).concat(Object.keys(row.const && typeof row.const === 'object' ? row.const : {}), row.ts ? [row.ts] : []);
              for (const k of places) if (!/^\/./.test(k)) out.push(Object.assign({ text: n + ': "' + k + '" is not a place in a message (it starts with /)' }, at));
              if (!places.length || !Object.keys(row.fields || {}).length) out.push(Object.assign({ text: n + ': a JSON message (' + key + ') without tags' }, at));
            }
          }
        }
      }
      if (d.type === 'fins') {
        if (!d.host) out.push({ text: (d.name || d.type) + ': no host is set', view: 'drivers', index: i });
        (Array.isArray(d.map) ? d.map : []).forEach((row, ri) => {
          if (row && row.addr !== undefined && !U.finsAddress(row.addr)) out.push({ text: (d.name || d.type) + ': "' + row.addr + '" is not a device address', view: 'drivers', index: i, row: ri });
        });
      }
      if (d.type === 's7') {
        if (!d.host) out.push({ text: (d.name || d.type) + ': no host is set', view: 'drivers', index: i });
        (Array.isArray(d.map) ? d.map : []).forEach((row, ri) => {
          if (row && row.addr !== undefined && !U.s7Address(row.addr)) out.push({ text: (d.name || d.type) + ': "' + row.addr + '" is not a device address', view: 'drivers', index: i, row: ri });
        });
      }
      if (d.type === 'enip' || d.type === 'ethernet_ip') {
        if (!d.host) out.push({ text: (d.name || d.type) + ': no host is set', view: 'drivers', index: i });
        (Array.isArray(d.map) ? d.map : []).forEach((row, ri) => {
          if (row && row.addr !== undefined && !U.enipAddress(row.addr)) out.push({ text: (d.name || d.type) + ': "' + row.addr + '" is not a tag name', view: 'drivers', index: i, row: ri });
        });
      }
      // (as --check, #715: this side's UDP port - for UDP only; SLMP with it needs 4E)
      if ((d.type === 'slmp' || d.type === 'fins') && d.local_port !== undefined && d.local_port !== '') {
        if (String(d.transport || 'tcp').toLowerCase() !== 'udp') out.push({ advice: true, text: (d.name || d.type) + ': "local_port" is for "transport": "udp" only: it is not used', view: 'drivers', index: i });
        else if (d.type === 'slmp' && String(d.frame || '3e').toLowerCase() !== '4e') out.push({ advice: true, text: (d.name || d.type) + ': "local_port" with "frame": "3e": an answer that comes late can be taken for the next request - use "4e"', view: 'drivers', index: i });
      }
      if (d.type === 'slmp') {
        if (!d.host) out.push({ text: (d.name || d.type) + ': no host is set', view: 'drivers', index: i });
        (Array.isArray(d.map) ? d.map : []).forEach((row, ri) => {
          if (row && row.addr !== undefined && !U.slmpAddress(row.addr)) out.push({ text: (d.name || d.type) + ': "' + row.addr + '" is not a device address', view: 'drivers', index: i, row: ri });
        });
      }
    });
    (p.scripts || []).forEach((s, i) => {
      if (/^screen_/.test(s.trigger || '') && s.screen && !screens.has(s.screen)) out.push({ text: 'script "' + (s.name || '') + '": unknown screen "' + s.screen + '"', view: 'scripts', index: i });
    });
    if (p.alarms && U.num(p.alarms.ack_level, 0) > 0 && !usersOn) out.push({ text: 'alarms: ack_level is set, but user management is off (Users tab)', view: 'logs' });
    // Japanese, Chinese, Korean text and no font for it: the built-in font has Latin letters only
    if (!(p.font && p.font.file)) {
      const cjk = /[\u3000-\u30ff\u3400-\u9fff\uac00-\ud7af\uff00-\uffef]/;
      const where = cjk.test(JSON.stringify(p.texts || {})) ? 'the texts' : st.screens.some(s => cjk.test(JSON.stringify(s.data))) ? 'a screen'
                  : cjk.test(JSON.stringify(p.alarms || {})) ? 'the alarms' : '';
      if (where) out.push({ text: 'Japanese or Chinese text is used (' + where + '), but the project has no font for it: it is shown as empty boxes. Project tab > Font', view: 'project' });
      // ... and it has the letters of English only: no ä, é, ł, no euro sign, no Cyrillic or Greek
      // (of what is above ASCII it has the degree sign and the bullet)
      const beyond = /[\u00a1-\u00af\u00b1-\u024f\u0370-\u04ff\u20a0-\u20bf]/g;
      const found = new Set();
      for (const part of [p.texts, p.alarms, p.title].concat(st.screens.map(s => s.data)))
        for (const ch of (JSON.stringify(part || '').match(beyond) || [])) found.add(ch);
      if (found.size) out.push({ text: 'Letters that the built-in font does not have are used (' + [...found].slice(0, 8).join(' ') + (found.size > 8 ? ' …' : '')
        + '): they are shown as empty boxes. Project tab > Font > "Add the font for European languages"', view: 'screen' });
    }
    for (const w of this.userProblems()) out.push({ text: w, view: 'users' });
    // the corner that opens the system settings (#452; as --check): one the runtime does not know is none
    const sa = p.system_access && typeof p.system_access === 'object' ? p.system_access : {}, corners = ['top_left', 'top_right', 'bottom_left', 'bottom_right', 'none'];
    const hold = sa.hold === undefined ? 'top_left' : String(sa.hold).toLowerCase();
    if (!corners.includes(hold)) out.push({ text: 'system_access: hold "' + sa.hold + '" is not top_left, top_right, bottom_left, bottom_right or none (it is taken as none: no corner opens the system settings)', view: 'project' });
    // a PLC and no users (#452; as --check): anybody at the device opens the system settings
    if (!usersOn && (Array.isArray(p.drivers) ? p.drivers : []).some(d => d && d.enabled !== false && M.HEARTBEAT_TYPES.includes(d.type))) {
      const s = typeof sa.hold_s === 'number' ? Math.min(10, Math.max(2, sa.hold_s)) : 3;
      out.push({ advice: true, view: 'users', text: 'the project talks to a PLC and has no users: without users anybody who '
        + (corners.includes(hold) && hold !== 'none' ? 'holds the ' + hold + ' corner for ' + s + ' s' : 'presses a button with { "action": "system" }')
        + ' opens the system settings (the driver\'s settings, Deploy, Storage ...) - add users where that matters (Users tab)' });
    }
    // held buttons and no heartbeat (as --check, check.cpp): if the HMI freezes, or its connection goes, while one is held,
    // only the PLC can take the ON back - and it needs a heartbeat to see that (README: Heartbeat)
    if (held) {
      const plcs = (Array.isArray(p.drivers) ? p.drivers : []).map((d, i) => [d, i]).filter(([d]) => d && typeof d === 'object' && d.enabled !== false && M.HEARTBEAT_TYPES.includes(d.type));
      if (plcs.length && !plcs.some(([d]) => typeof d.heartbeat_tag === 'string' && d.heartbeat_tag))
        out.push({ advice: true, view: 'drivers', index: plcs[0][1], text: 'the screens have buttons that are held down (on_press / on_release) and no PLC driver has a heartbeat: if the HMI freezes '
          + 'or its connection goes while one is held, only the PLC can drop the output - give the driver a "heartbeat_tag" and let the PLC watch it (README: Heartbeat)' });
    }
    for (const r of this.recipeProblems()) out.push(r);
    for (const t of this.textProblems()) out.push(t);
    for (const c of this.connectionFindings()) out.push(c);    // (model_connect.js)
    for (const f of this.fromFindings()) out.push(f);
    return out;
  },

  // "from" of a tag (#718; as --check: src/check_drivers.cpp check_tag_from): the tags it is made from are tags, not
  // itself, not in a ring. A tag of the HMI a script writes in a script that reads tags a device gives, without "from":
  // advice. Lua is only searched for tag.<name> and tag["<name>"].
  fromFindings() {
    const st = this.st, p = st.project || {}, out = [];
    const list = Array.isArray(p.tags) ? p.tags : [];
    const names = new Set(list.map(t => t && t.name).filter(Boolean));
    const from = new Map(), index = new Map();
    list.forEach((t, i) => {
      if (!t || typeof t !== 'object') return;
      index.set(t.name, i);
      if (t.from === undefined) return;
      const at = { view: 'tags', index: i }, pre = 'tag "' + t.name + '": ';
      if (!Array.isArray(t.from)) { out.push(Object.assign({ text: pre + '"from" is a list of tags: ["flow"]' }, at)); return; }
      for (const s of t.from) {
        if (typeof s !== 'string') out.push(Object.assign({ text: pre + '"from": ' + JSON.stringify(s) + ' is not a tag name' }, at));
        else if (s === t.name) out.push(Object.assign({ text: pre + '"from" names the tag itself' }, at));
        else if (!names.has(s)) out.push(Object.assign({ text: pre + '"from": no tag "' + s + '"' }, at));
        else { if (!from.has(t.name)) from.set(t.name, []); from.get(t.name).push(s); }
      }
    });
    const said = new Set();
    for (const name of [...from.keys()].sort()) {
      const path = [name];
      const ring = n => {
        if (!from.has(n) || path.length > 8) return false;
        for (const s of from.get(n)) {
          if (s === name) return true;
          if (path.includes(s)) continue;
          path.push(s);
          if (ring(s)) return true;
          path.pop();
        }
        return false;
      };
      if (!ring(name) || path.some(x => said.has(x))) continue;
      path.forEach(x => said.add(x));
      out.push({ text: 'tag "' + name + '": "from" goes round: ' + path.join(' <- ') + ' <- ' + name, view: 'tags', index: index.get(name) });
    }
    // the tags a device reads (a row of a driver's "map" that is not write-only)
    const device = new Map();
    for (const d of Array.isArray(p.drivers) ? p.drivers : [])
      if (d && Array.isArray(d.map)) for (const r of d.map) if (r && typeof r.tag === 'string' && r.tag && !device.has(r.tag)) device.set(r.tag, String(r.access || '').toLowerCase());
    // "retain" (#794): the HMI keeps the value of its own tags - a device keeps its own (an MQTT subscribe counts too)
    const ofDevice = new Set(device.keys());
    for (const d of Array.isArray(p.drivers) ? p.drivers : [])
      if (d && Array.isArray(d.subscribe)) for (const r of d.subscribe) if (r && typeof r.tag === 'string') ofDevice.add(r.tag);
    list.forEach((t, i) => {
      if (!t || typeof t !== 'object' || t.retain === undefined) return;
      if (typeof t.retain !== 'boolean') out.push({ text: 'tag "' + t.name + '": "retain" is true or false', view: 'tags', index: i });
      else if (t.retain && ofDevice.has(t.name)) out.push({ text: 'tag "' + t.name + '": "retain" on a tag of a device: the device keeps its value, the HMI does not', view: 'tags', index: i });
    });
    if (!device.size) return out;
    const files = st.scriptFiles || {}, madeFrom = new Map(), by = new Map();
    for (const s of Array.isArray(p.scripts) ? p.scripts : []) {
      if (!s || typeof s !== 'object') continue;
      const code = s.code !== undefined ? (typeof s.code === 'string' ? s.code : Array.isArray(s.code) ? s.code.filter(l => typeof l === 'string').map(l => l + '\n').join('') : '')
        : typeof s.file === 'string' && typeof files[s.file] === 'string' ? files[s.file] : '';
      const reads = new Set(), writes = new Set();
      const re = /(^|[^A-Za-z0-9_.])tag(?:\.([A-Za-z0-9_]+)|\[(["'])([^"']*?)\3\])( *)(=?)(=?)/g;
      for (let m; (m = re.exec(code));) {
        const n = m[2] !== undefined ? m[2] : m[4];
        re.lastIndex = m.index + m[1].length + 3;
        if (!n || !names.has(n)) continue;
        if (m[6] === '=' && m[7] !== '=') { if (!device.has(n)) writes.add(n); }
        else if (device.has(n) && device.get(n) !== 'wo') reads.add(n);
      }
      if (!reads.size) continue;
      for (const w of writes) {
        if (!madeFrom.has(w)) madeFrom.set(w, new Set());
        reads.forEach(r => madeFrom.get(w).add(r));
        if (!by.has(w)) by.set(w, s.name || '?');
      }
    }
    for (const w of [...madeFrom.keys()].sort()) {
      const t = list[index.get(w)];
      if (!t || t.from !== undefined) continue;
      const r = [...madeFrom.get(w)].sort();
      out.push({ advice: true, view: 'tags', index: index.get(w), text: 'tag "' + w + '": the script "' + by.get(w) + '" writes it and reads ' + r.join(', ')
        + ' of a device: if its value is made from them, add "from": [' + r.map(x => '"' + x + '"').join(', ') + '] - it is greyed while they are (no connection, no value), and its alarms are not checked then' });
    }
    return out;
  },

  // What is built for a screen and how long a small device takes to open it, as `hml_runtime --check` counts (src/check.cpp;
  // the numbers are SCHEMA.openCost, which the runtime reads too): every entry of every "children" list is a widget,
  // those of the heavy types (any case of the letters) cost more. With `screens` (the data of all screens): the widgets
  // of the screen's "template" - and of the template's template - count too, as the runtime builds them into every
  // screen that uses the template (the chain ends at a template that is not there, is a popup, was already taken, or
  // after 8; they were not counted: review 5, FR12).
  // The cells of every `table` count too (what the runtime shows of it: table_rows x table_columns at most, and the
  // row of titles): a table is one widget, and at its limits 64 000 texts (review 5 PCP5: "no problems").
  // -> { widgets, heavy, ms, template: the name of its template when that added widgets, cells: of its tables, when there are any }
  openCost(screen, screens) {
    const C = SCHEMA.openCost;
    let widgets = 0, heavy = 0, cells = 0;
    const cellsOf = w => {
      if (!Array.isArray(w.rows)) return 0;
      const rows = Math.min(w.rows.length, C.table_rows);
      let cols = Array.isArray(w.columns) ? w.columns.length : 0;
      for (let r = 0; r < rows; r++) if (Array.isArray(w.rows[r])) cols = Math.max(cols, w.rows[r].length);
      return (rows + (w.header === false ? 0 : 1)) * Math.min(cols, C.table_columns);
    };
    const count = root => {
      const todo = [root];
      while (todo.length) {                                      // (no call per level: a screen may nest as deep as it likes)
        const w = todo.pop(), ch = w && w.children;
        if (!Array.isArray(ch)) continue;
        widgets += ch.length;
        for (const c of ch) {
          if (!c || typeof c !== 'object' || Array.isArray(c)) continue;
          if (typeof c.type === 'string' && C.heavy.includes(c.type.toLowerCase())) heavy++;
          if (typeof c.type === 'string' && c.type.toLowerCase() === 'table') cells += cellsOf(c);
          todo.push(c);
        }
      }
    };
    count(screen);
    const own = widgets, seen = [screen && screen.name];
    for (let next = screen && screen.template; typeof next === 'string' && next && Array.isArray(screens) && seen.length <= 8;) {
      const t = screens.find(x => x && x.name === next);
      if (!t || seen.includes(next) || t.popup) break;
      seen.push(next);
      count(t);
      next = t.template;
    }
    const out = { widgets, heavy, ms: (widgets - Math.min(heavy, widgets)) * C.widget_ms + heavy * C.heavy_ms + cells * C.cell_ms };
    if (widgets !== own) out.template = String(screen.template);
    if (cells) out.cells = cells;
    return out;
  },

  // What is wrong in a widget's "animate" (the same checks as the runtime's --check).
  animateProblems(w, tags) {
    const out = [], A = SCHEMA.animate;
    if (w.animate === undefined) return out;
    for (let a of Array.isArray(w.animate) ? w.animate : [w.animate]) {
      if (typeof a === 'string') a = { preset: a };
      if (!a || typeof a !== 'object' || Array.isArray(a)) { out.push('an animation is an object'); continue; }
      for (const k of Object.keys(a)) if (!A.keys.includes(k)) out.push('unknown key "' + k + '"');
      if (a.preset !== undefined && !A.presets.includes(a.preset)) { out.push('unknown preset "' + a.preset + '"'); continue; }
      const prop = a.prop !== undefined ? a.prop : { blink: 'opa', pulse: 'opa', spin: 'rotation' }[a.preset];
      if (prop === undefined) { out.push('no "prop" (or "preset")'); continue; }
      if (!A.props.includes(prop)) { out.push('unknown prop "' + prop + '"'); continue; }
      if (a.preset === undefined && prop !== 'frames' && a.to === undefined) out.push('"' + prop + '" needs "to"');
      if (prop === 'frames') {
        if (w.type !== 'image') out.push('"frames" is for image widgets');
        if (!Array.isArray(a.files) || a.files.length < 2) out.push('"frames" needs "files" with two pictures or more');
      }
      if (a.path !== undefined && !A.paths.includes(a.path)) out.push('unknown path "' + a.path + '"');
      const flash = ['opa', 'bg_color', 'text_color'].includes(prop), time = a.time === undefined ? (a.preset === 'blink' ? 500 : a.preset === 'pulse' ? 700 : 1000) : Number(a.time);
      const playback = a.playback !== undefined ? !!a.playback : (a.preset === 'blink' || a.preset === 'pulse');
      if (flash && time < (playback ? 167 : 334)) out.push(time + ' ms flashes faster than 3 times a second (the runtime slows it down)');
      if (a.when !== undefined) {
        const t = typeof a.when === 'string' ? a.when : (a.when && a.when.tag);
        if (!t) out.push('"when" names no tag');
        else if (!tags.has(t) && !/^sys\./.test(t)) out.push('unknown tag "' + t + '" (when)');
      }
    }
    return out;
  },

  // "pivot_x" / "pivot_y" (the point it turns and grows around; as --check, src/check_screens.cpp check_pivot): a
  // number (px) or a percent ("50%"), within +-10000 px / +-1000 %; on a widget that neither turns nor grows: advice.
  // [{ text, advice }]
  pivotProblems(w) {
    const out = [];
    const keys = ['pivot_x', 'pivot_y'].filter(k => w[k] !== undefined);
    if (!keys.length) return out;
    for (const k of keys) {
      const v = w[k], pct = typeof v === 'string' && /^\s*[-+]?(\d+\.?\d*|\.\d+)([eE][-+]?\d+)?%$/.test(v);
      const n = typeof v === 'number' ? v : pct ? parseFloat(v) : NaN, lim = pct ? 1000 : 10000, unit = pct ? ' %' : ' px';
      if (!Number.isFinite(n)) out.push({ text: k + ': a number (px) or a percent ("50%") - the centre is used' });
      else if (Math.abs(n) > lim) out.push({ advice: true, text: k + ' ' + JSON.stringify(v) + ' is outside -' + lim + ' .. ' + lim + unit + ' - the device uses ' + (n < 0 ? -lim : lim) + unit });
    }
    const anims = w.animate === undefined ? [] : Array.isArray(w.animate) ? w.animate : [w.animate];
    const turns = (w.type === 'image' && (w.rotation !== undefined || w.zoom !== undefined)) || anims.some(a => {
      const preset = typeof a === 'string' ? a : a && typeof a === 'object' ? a.preset : undefined;
      const prop = a && typeof a === 'object' && a.prop !== undefined ? a.prop : preset === 'spin' ? 'rotation' : '';
      return prop === 'rotation' || prop === 'zoom';
    });
    if (!turns) out.push({ advice: true, text: 'pivot_x / pivot_y: the widget neither turns nor grows (no rotation or zoom of an image, no rotation or zoom of "animate"): the pivot does nothing' });
    return out;
  },

  // A panel with "flex" (not wrapping) whose children are longer than its inside along the flex direction: what sticks out
  // is cut off by the panel (round 6 M12: three buttons in a 200 px row, "No problems"). Measured as the canvas draws it
  // (Canvas.container: pad 14, gap 10 unless the style says otherwise); only children of a size in px are counted - a
  // "%", "content", a "flex_grow", a hidden one or a keyboard (not in the flow) are not. A panel that scrolls on purpose
  // ("scrollable": true) is not said. Designer only: --check does not measure flex children. [{ text, advice }]
  flexFitProblems(w) {
    const f = typeof w.flex === 'string' ? w.flex.toLowerCase() : '';
    if (!f || f.includes('wrap') || !Array.isArray(w.children) || w.scrollable === true) return [];
    // (space_between / _around / _evenly: LVGL narrows the gaps until the row fits - lv_flex.c place_content - nothing is cut)
    if (/^space_/.test(String(w.flex_main || ''))) return [];
    const row = f.startsWith('row'), side = row ? 'w' : 'h';
    if (typeof w[side] !== 'number') return [];
    const st = w.style && typeof w.style === 'object' ? w.style : {};
    const num = (v, d) => (typeof v === 'number' && isFinite(v) ? v : d);
    const pad = num(st.pad, 14), border = num(st.border_width, 0);
    const inside = w[side] - 2 * border - (row ? num(st.pad_left, pad) + num(st.pad_right, pad) : num(st.pad_top, pad) + num(st.pad_bottom, pad));
    const gap = row ? num(st.pad_column, num(st.pad_gap, 10)) : num(st.pad_row, num(st.pad_gap, 10));
    const flow = w.children.filter(c => c && typeof c === 'object' && c.hidden !== true && c.type !== 'keyboard');
    const need = flow.reduce((n, c) => n + (!(num(c.flex_grow, 0) > 0) && typeof c[side] === 'number' ? c[side] : 0), 0) + gap * Math.max(0, flow.length - 1);
    const shown = num(w.overflow, 0) ? Math.min(1024, Math.max(1, Math.trunc(Math.abs(w.overflow)))) : 0;
    if (need <= inside + shown) return [];
    // (a panel with "overflow" never scrolls - the runtime turns it off: what sticks out beyond N is cut, as "scrollable": false)
    const wrap = row ? 'row_wrap' : 'column_wrap';
    return [{ advice: true, text: '"flex": "' + w.flex + '": the children need ' + Math.ceil(need) + ' px, the panel has ' + Math.floor(inside) + ' inside - they do not fit in the panel: '
      + (w.scrollable === false || shown ? 'the ones that stick out are cut off and cannot be reached - use "' + wrap + '" or make the panel larger'
        : 'the ones that stick out are cut off, and the panel scrolls, which is easy to miss - use "' + wrap + '", make the panel larger, or "scrollable": true if it is meant to scroll') }];
  },

  // What is wrong in "usability" (#368): of the project (its limits, the rules left out) or of a widget ("danger",
  // "skip") - as --check (check_sections.cpp check_usability, check_screens.cpp). The values' ranges: the table.
  usabilityProblems(w, project) {
    const out = [], u = project ? w : w.usability;
    if (u === undefined) return out;
    if (!u || typeof u !== 'object' || Array.isArray(u)) return [project ? 'an object { "touch_mm": ..., "skip": [...] }' : 'usability: { "danger": true, "skip": ["small"] }'];
    const keys = SCHEMA.projectKeys[project ? 'usability' : 'widget_usability'];
    if (!project) for (const k of Object.keys(u)) if (k[0] !== '_' && !keys.includes(k)) out.push('usability: unknown key "' + k + '" (ignored by the runtime)');
    if (project && u.gloves !== undefined && typeof u.gloves !== 'boolean') out.push('usability: gloves: true or false');
    if (!project && u.danger !== undefined && typeof u.danger !== 'boolean') out.push('usability: "danger" is true or false');
    const rules = ['small', 'close', 'danger', 'colour', 'contrast', 'text'];
    if (u.skip !== undefined) {
      if (!Array.isArray(u.skip)) out.push('usability: "skip" is a list of rules: small, close, danger, colour, contrast, text');
      else for (const r of u.skip) if (!rules.includes(r)) out.push('usability: skip: ' + JSON.stringify(r) + ' is not a rule (small, close, danger, colour, contrast, text)');
    }
    return out;
  },
  // What is wrong in a widget's "held_feedback" (the PLC's "jog active" of a held button; as --check). An unknown tag
  // is said with the other unknown tags (eachTagRef).
  heldFeedbackProblems(w) {
    const out = [], hf = w.held_feedback, p = this.st.project || {};
    if (hf === undefined || hf === false) return out;
    if (hf && typeof hf === 'object' && !Array.isArray(hf)) {
      for (const k of Object.keys(hf)) if (k[0] !== '_' && !SCHEMA.projectKeys.held_feedback.includes(k)) out.push('held_feedback: unknown key "' + k + '" (ignored by the runtime)');
      if (typeof hf.tag !== 'string' || !hf.tag) out.push('held_feedback: no "tag" (the tag that says the PLC\'s jog is active)');
      for (const v of SCHEMA.valueProblems('held_feedback', hf)) out.push('held_feedback: ' + v.text);
      if (hf.enabled !== undefined && typeof hf.enabled !== 'boolean') out.push('held_feedback: "enabled" is true or false');
    }
    else if (typeof hf === 'string') { if (!hf) out.push('held_feedback: no tag'); }
    else out.push('held_feedback: a tag, or { "tag", "after_ms", "enabled" } (false: off)');
    const tag = typeof hf === 'string' ? hf : hf && typeof hf === 'object' ? hf.tag : '';
    if (typeof tag === 'string' && /\$\{/.test(tag)) out.push('held_feedback: not checked: held_feedback with a template parameter ("' + tag + '") - name the tag itself');
    if (w.on_press === undefined || w.on_release === undefined) out.push('held_feedback: the widget is not a held button (it needs on_press and on_release): nothing is checked');
    else if (!p.alarms || typeof p.alarms !== 'object') out.push('held_feedback: the project has no "alarms": the alarm "ON while nobody holds the button" cannot be raised');
    return out;
  },
  // "held_feedback" of a widget as an object (a copy): { tag, after_ms, enabled } - what is not written is not there
  heldFeedback(w) {
    const v = w.held_feedback;
    return typeof v === 'string' ? { tag: v } : v && typeof v === 'object' && !Array.isArray(v) ? Object.assign({}, v) : v === false ? { enabled: false } : {};
  },
  // One field of it changed (undefined / '': back to the default). Written in its shortest form: the tag alone when the
  // rest is the default; nothing when nothing is left.
  setHeldFeedback(w, k, v) {
    const o = this.heldFeedback(w);
    if (v === undefined || v === '' || v === null) delete o[k]; else o[k] = v;
    const keys = Object.keys(o);
    if (!keys.length) delete w.held_feedback;
    else if (keys.length === 1 && keys[0] === 'tag') w.held_feedback = o.tag;
    else w.held_feedback = o;
  },
});
