// Project model (part of `M`, loaded after model.js): the pages of the project - alarm
// procedures, drivers and their local settings, display, users, the logs, Lua scripts.
'use strict';

Object.assign(M, {
  // ---- the procedure of an alarm ("procedure": { steps: [{ text, image }], contact }) ------------
  // Each change is one undo step; a procedure without steps and contact is removed from the alarm.
  procedureEdit(alarm, fn) {
    this.mutate(() => {
      const p = alarm.procedure = alarm.procedure && typeof alarm.procedure === 'object' ? alarm.procedure : {};
      p.steps = Array.isArray(p.steps) ? p.steps.map(s => (typeof s === 'string' ? { text: s } : s)) : [];
      fn(p);
      for (const s of p.steps) for (const k of ['text', 'image']) if (s[k] === '' || s[k] === undefined) delete s[k];
      if (!p.contact) delete p.contact;
      if (!p.steps.length) delete p.steps;
      if (!p.steps && !p.contact) delete alarm.procedure;
    });
  },
  addProcedureStep(alarm) { this.procedureEdit(alarm, p => p.steps.push({ text: '' })); },
  removeProcedureStep(alarm, i) { this.procedureEdit(alarm, p => p.steps.splice(i, 1)); },
  moveProcedureStep(alarm, i, d) {
    this.procedureEdit(alarm, p => { const j = i + d; if (j < 0 || j >= p.steps.length) return; const [s] = p.steps.splice(i, 1); p.steps.splice(j, 0, s); });
  },
  setProcedureStep(alarm, i, k, v) { this.procedureEdit(alarm, p => { if (p.steps[i]) p.steps[i][k] = typeof v === 'string' ? v.split(String.fromCharCode(13)).join('') : v; }); },
  setProcedureContact(alarm, v) { this.procedureEdit(alarm, p => { p.contact = String(v || '').trim(); }); },
  procedureSteps(alarm) { const p = alarm && alarm.procedure; return p && Array.isArray(p.steps) ? p.steps.length : 0; },

  // A new driver gets its name at once (a driver's name is its ID, #483): its type, a second one of the type <type>2 ...
  addDriver(type) {
    this.mutate(() => {
      const d = this.st.project.drivers = this.st.project.drivers || [];
      d.push(this.newDriver(d, type));
    });
  },
  newDriver(drivers, type) { return Object.assign({ type, name: M.newDriverName(drivers, type) }, U.clone(SCHEMA.driverDefaults[type]) || {}); },
  // At a Save, every driver without "name", and every driver whose name an earlier one has, is given the name 0.11.0 ran
  // it under (runDriverNames): its type, a later one of the name <name>#2, <name>#3 ... So an old project (two drivers of
  // one type, no names) comes out valid, and what the device and the project tie to those names - the settings made on
  // the device (project.local.json "modbus_tcp#2"), sys.comm.lost.modbus_tcp#2, the "No connection" alarm - stays with
  // the same driver, the same PLC (review of #486, Q5B-2: <type>2 gave the second one's settings to the other). A new
  // driver is named as before (newDriverName: <type>2). -> how many were named
  nameDrivers(project) {
    const p = project || this.st.project;
    if (!p || !Array.isArray(p.drivers)) return 0;
    const isObj = d => d && typeof d === 'object' && !Array.isArray(d);
    const names = M.driverNames(p.drivers), run = M.runDriverNames(p.drivers);
    let n = 0;
    p.drivers.forEach((d, i) => {
      if (!isObj(d)) return;
      if (d.name === undefined ? typeof d.type !== 'string' : run[i] === names[i]) return;
      if (d.name !== undefined) { d.name = run[i]; n++; return; }
      const keep = Object.entries(d);                        // (the name after the type: where newDriver puts it)
      for (const k of Object.keys(d)) delete d[k];
      for (const [k, v] of keep) { d[k] = v; if (k === 'type') d.name = run[i]; }
      n++;
    });
    return n;
  },
  removeDriver(i) { this.mutate(() => this.st.project.drivers.splice(i, 1)); },

  // ---- one way to simulate values: "simulation" (#452). A driver of type "sim" runs the same items and the runtime
  // reads it for ever; the designer offers to move its items into "simulation" (App.offerSimMove).
  // Today both run side by side: the section is one more sim driver (src/project.cpp), each item writes its tag.
  // A driver goes only when that changes nothing the device does: it is on or off as the section is (a project
  // without the section gets one, on or off as its first sim driver), and one that is on without items (it alone
  // makes sys.sim.active 1) only when the section moves values afterwards.
  // -> null (nothing to move), or { drivers: [indices], items: how many, make: the section is made, off: it is off }
  simMove(project) {
    const p = project || this.st.project;
    if (!p || !Array.isArray(p.drivers)) return null;
    const sec = p.simulation;
    // (a section the runtime does not read as one is left alone: what it would become cannot be said)
    if (sec !== undefined && (!sec || typeof sec !== 'object' || Array.isArray(sec) || (sec.items !== undefined && !Array.isArray(sec.items)))) return null;
    const on = o => o.enabled !== false;
    const sims = p.drivers.map((d, i) => [d, i]).filter(([d]) => d && typeof d === 'object' && !Array.isArray(d) && d.type === 'sim');
    if (!sims.length) return null;
    const target = sec ? on(sec) : on(sims[0][0]);
    const same = sims.filter(([d]) => on(d) === target);
    const count = d => (Array.isArray(d.items) ? d.items.length : 0);
    const items = same.reduce((n, [d]) => n + count(d), sec && Array.isArray(sec.items) ? sec.items.length : 0);
    const go = same.filter(([d]) => count(d) || !target || items);
    if (!go.length) return null;
    return { drivers: go.map(([, i]) => i), items: go.reduce((n, [d]) => n + count(d), 0), make: !sec, off: !target };
  },
  // Move them (one undo step; the files change at the next Save, as for any change)
  moveSimDrivers() {
    const plan = this.simMove();
    if (!plan) return null;
    this.mutate(() => {
      const p = this.st.project;
      if (!p.simulation) p.simulation = plan.off ? { enabled: false, items: [] } : { items: [] };
      if (!Array.isArray(p.simulation.items)) p.simulation.items = [];
      for (const i of plan.drivers) { const d = p.drivers[i]; if (Array.isArray(d.items)) p.simulation.items.push(...d.items); }
      p.drivers = p.drivers.filter((d, i) => !plan.drivers.includes(i));
    });
    return plan;
  },

  // ---- the official spelling of a value written with another name (#452: the runtime takes both for ever, --check
  // names the official one, a Save writes it). The names are the table's (schema.js: `alias` and `nocase` of a key,
  // typeAlias, driverKeys.alias); a value written officially, and everything else, stays as it is (the form too: a
  // list of days stays a text or an array). -> how many values were changed
  officialSpellings(project, screens) {
    let n = 0;
    const isObj = o => o && typeof o === 'object' && !Array.isArray(o);
    const fix = (place, o) => {
      if (!isObj(o)) return;
      const S = SCHEMA.specs(place);
      for (const [k, s] of Object.entries(S)) {
        if (!s.o || !(s.alias || s.nocase) || o[k] === undefined) continue;
        const one = w => { const to = SCHEMA.official(s, w).to; if (to) n++; return to || w; };
        const v = o[k];
        if (s.list && typeof v === 'string') o[k] = v.replace(/[^ ,]+/g, one);
        else if (s.list && Array.isArray(v)) v.forEach((w, i) => { v[i] = one(w); });
        else o[k] = one(v);
      }
    };
    // the places of project.json that hold such values: "a.b" is the key b of the section a, or of each of its entries
    const at = (o, keys, fn) => {
      if (Array.isArray(o)) { o.forEach(x => at(x, keys, fn)); return; }
      if (!isObj(o)) return;
      if (!keys.length) { fn(o); return; }
      at(o[keys[0]], keys.slice(1), fn);
    };
    const p = project || this.st.project;
    for (const place of Object.keys(SCHEMA.values)) if (!/^drv:/.test(place) && SCHEMA.projectKeys[place]) at(p, place.split('.'), o => fix(place, o));
    if (Array.isArray(p.drivers)) for (const d of p.drivers) {
      if (!isObj(d)) continue;
      // (a driver without a name is named by its type: the alarm "No connection: <name>", its sys.comm tags, its page of
      // System > Driver and the settings the device keeps for it go by that. It keeps it as its "name": nothing of that
      // changes. One with a name that is no text is left as it is.)
      if (typeof d.type === 'string' && Object.prototype.hasOwnProperty.call(SCHEMA.driverKeys.alias, d.type) && (d.name === undefined || typeof d.name === 'string')) {
        const old = d.type, keep = Object.entries(d);
        for (const k of Object.keys(d)) delete d[k];
        for (const [k, v] of keep) {
          d[k] = k === 'type' ? SCHEMA.driverKeys.alias[old] : v;
          if (k === 'type' && keep.every(([o]) => o !== 'name')) d.name = old;
        }
        n++;
      }
      const sch = SCHEMA.drivers[d.type];
      if (!sch) continue;
      fix('drv:' + d.type, d);
      for (const t of sch.tables || (sch.table ? [sch.table] : [])) if (Array.isArray(d[t.key])) d[t.key].forEach(r => fix('drv:' + d.type + '.' + t.key, r));
    }
    const widget = w => {
      if (!isObj(w)) return;
      if (typeof w.type === 'string' && Object.prototype.hasOwnProperty.call(SCHEMA.typeAlias, w.type)) { w.type = SCHEMA.typeAlias[w.type]; n++; }
      if (typeof w.type === 'string') fix('widget:' + w.type, w);
      fix('widget', w);
      fix('held_feedback', w.held_feedback);
      if (Array.isArray(w.children)) w.children.forEach(widget);
    };
    for (const s of screens || this.st.screens || []) if (s && isObj(s.data) && Array.isArray(s.data.children)) s.data.children.forEach(widget);
    return n;
  },
  // How project.local.json names a driver: its name (M.driverName - as the runtime's driver_name)
  driverKey(i) {
    const d = (this.st.project && this.st.project.drivers) || [];
    return i >= 0 && i < d.length ? M.driverName(d[i]) : '';
  },
  // The fields of a driver type for its page: main (in view), more (folded: SCHEMA.driverFold), and set - the folded
  // ones that hold a value in the driver d (named on the fold, so they are seen without opening it)
  driverFields(type, d) {
    const sch = SCHEMA.drivers[type], defs = (sch && sch.fields) || [], fold = f => SCHEMA.driverFold.includes(f.k);
    const more = defs.filter(fold);
    return { main: defs.filter(f => !fold(f)), more, set: more.filter(f => d && d[f.k] !== undefined && d[f.k] !== '').map(f => f.k) };
  },
  // The folded setting of a driver that a problem is about (its key is in the text, after the name of the driver), '' when
  // there is none: the list of problems opens the fold and goes to it.
  foldedField(pr) {
    const d = pr && pr.view === 'drivers' && pr.row === undefined ? ((this.st.project && this.st.project.drivers) || [])[pr.index] : null;
    if (!d) return '';
    const own = (d.name || d.type) + ':', text = String(pr.text || ''), said = (text.startsWith(own) ? text.slice(own.length) : text).split(/[^A-Za-z0-9_]+/);
    const f = this.driverFields(d.type, d).more.find(x => said.includes(x.k));
    return f ? f.k : '';
  },
  // A copy of local settings (project.local.json) with one driver setting set, or removed when
  // value is empty; objects that become empty are dropped.
  withLocalDriverSetting(local, driverKey, name, value) {
    const out = U.clone(local && typeof local === 'object' ? local : {}) || {};
    const drivers = (out.drivers && typeof out.drivers === 'object') ? out.drivers : (out.drivers = {});
    const d = (drivers[driverKey] && typeof drivers[driverKey] === 'object') ? drivers[driverKey] : (drivers[driverKey] = {});
    if (value === undefined || value === null || value === '') delete d[name]; else d[name] = value;
    if (!Object.keys(d).length) delete drivers[driverKey];
    if (!Object.keys(drivers).length) delete out.drivers;
    return out;
  },

  // Apply one of SCHEMA.displayPresets: the size, and the touch correction that goes with it.
  applyDisplayPreset(preset) {
    this.mutate(() => {
      const d = this.st.project.display = this.st.project.display || {};
      d.width = preset.width; d.height = preset.height;
      if (preset.touch) d.touch = U.clone(preset.touch); else delete d.touch;
    });
  },
  // One of the four touch calibration values (min_x, min_y, max_x, max_y); the entry goes
  // away when all four are empty.
  setTouchCalibration(index, value) {
    this.mutate(() => {
      const d = this.st.project.display = this.st.project.display || {};
      const t = d.touch = (d.touch && typeof d.touch === 'object') ? d.touch : {};
      const c = Array.isArray(t.calibration) && t.calibration.length === 4 ? t.calibration.slice() : [0, 0, 4095, 4095];
      c[index] = value;
      if (c.some(v => v === undefined || v === null || v === '' || isNaN(Number(v)))) delete t.calibration;
      else t.calibration = c.map(Number);
      if (!Object.keys(t).length) delete d.touch;
    });
  },

  // ---- users ("users" in project.json): levels, users with a PIN, login behaviour -------
  usersOn() { return this.logOn('users'); },
  setUsers(on) {
    this.mutate(() => {
      const p = this.st.project;
      if (on) {
        if (!p.users || typeof p.users !== 'object') p.users = { levels: ['Operator', 'Maintenance', 'Admin'], list: [] };
        delete p.users.enabled;
      }
      else if (p.users && ((p.users.list || []).length || Object.keys(p.users).some(k => !['enabled', 'levels', 'list'].includes(k)))) p.users.enabled = false;
      else delete p.users;
    });
  },
  userLevels() { const u = this.st.project && this.st.project.users; return (u && Array.isArray(u.levels) && u.levels.length) ? u.levels : ['Operator', 'Maintenance', 'Admin']; },
  validPin(pin) { return /^[0-9]{4,8}$/.test(String(pin)); },
  // What the runtime reads as "pin_hash": "pbkdf2-sha256$<rounds>$<salt>$<hash>" - PBKDF2-HMAC-SHA256, slow on
  // purpose (src/users.hpp: UserSecret; the rounds are the runtime's kRounds). Up to 0.8 it was "<salt>$<one SHA-256
  // of salt:pin>": the runtime still reads that, userProblems() asks for the PIN to be typed again.
  PIN_ROUNDS: 20000,
  hashPin(pin, salt) {
    if (!salt) {
      const b = new Uint8Array(8);
      if (typeof crypto !== 'undefined' && crypto.getRandomValues) crypto.getRandomValues(b);
      else for (let i = 0; i < b.length; i++) b[i] = Math.floor(Math.random() * 256);
      salt = Array.from(b, x => x.toString(16).padStart(2, '0')).join('');
    }
    return 'pbkdf2-sha256$' + this.PIN_ROUNDS + '$' + salt + '$' + U.pbkdf2Sha256Hex(pin, salt, this.PIN_ROUNDS);
  },
  addUser() {
    this.mutate(() => {
      const u = this.st.project.users;
      if (!Array.isArray(u.list)) u.list = [];
      const names = u.list.map(x => x.name);
      let n = 1; while (names.includes('user' + n)) n++;
      u.list.push({ name: 'user' + n, level: 1 });
    });
  },
  setUserPin(i, pin) {
    if (!this.validPin(pin)) return false;
    this.mutate(() => { const x = this.st.project.users.list[i]; x.pin_hash = this.hashPin(pin); delete x.pin; delete x.pin_temporary; });
    return true;
  },
  // A PIN that is tried first by whoever guesses: why ('' = not one of those) - as Users::weak_pin of the runtime
  // (src/users.cpp): fewer than 4 digits, the same digit throughout, digits in a row up or down ("1234", "9876", "7890").
  weakPin(pin) {
    const p = String(pin === undefined || pin === null ? '' : pin);
    if (p.length < 4) return 'fewer than 4 digits';
    if ([...p].every(c => c === p[0])) return 'the same digit throughout';
    if (!/^\d+$/.test(p)) return '';
    let up = true, down = true;
    for (let i = 1; i < p.length; i++) {
      const step = (Number(p[i]) - Number(p[i - 1]) + 10) % 10;
      up = up && step === 1; down = down && step === 9;
    }
    return up || down ? 'digits in a row' : '';
  },
  removeUser(i) { this.mutate(() => this.st.project.users.list.splice(i, 1)); },
  // problems worth a warning on the Users tab
  userProblems() {
    const u = this.st.project && this.st.project.users;
    if (!u || u.enabled === false) return [];
    const out = [], list = Array.isArray(u.list) ? u.list : [], max = this.userLevels().length;
    const sys = u.system_level === undefined || u.system_level === '' ? max : Number(u.system_level);
    const seen = new Set();
    for (const x of list) {
      const name = String(x.name || '');
      if (!/^[A-Za-z0-9_.-][A-Za-z0-9_. -]{0,15}$/.test(name) || name.endsWith(' ')) out.push('"' + name + '": a name is 1 to 16 letters, digits, _ - . or spaces');
      if (seen.has(name.toLowerCase())) out.push('"' + name + '" is defined twice');
      seen.add(name.toLowerCase());
      if (!x.pin_hash && !this.validPin(x.pin === undefined ? '' : x.pin)) out.push('"' + name + '" has no PIN (4 to 8 digits)');
      // (the form up to 0.8: one SHA-256 - all PINs are tried in a moment by whoever has the file)
      // (written by hand or by a tool: the file, and every .hmlproj made of it, gives the PIN to whoever reads it)
      else if (!x.pin_hash) {
        // (a PIN that is guessed first - as `hml_runtime --check`; "pin_temporary": true says it is a first one, to be changed on the device)
        const weak = this.weakPin(x.pin);
        if (weak && x.pin_temporary !== true) out.push('"' + name + '": the PIN is one that is tried first (' + weak + '): type another one here');
        out.push('"' + name + '": the PIN is written in the clear in project.json ("pin"). Type it again here: only its hash is kept then');
      }
      else if (x.pin_hash && !/^pbkdf2-sha256\$/.test(String(x.pin_hash))) out.push('"' + name + '": the PIN is kept in the older, quick form. Type it again to keep it in the slow form (it still works as it is)');
      if (x.card && !x.card_hash) out.push('"' + name + '": the number of the card is written in the clear in project.json ("card"). Register the card on the device (System > Users > Register card): only its hash is kept then');
      if (!(Number(x.level) >= 1 && Number(x.level) <= max)) out.push('"' + name + '": the level must be 1 to ' + max);
    }
    if (!list.length) out.push('no user is defined: nobody can log in');
    else if (sys > 0 && !list.some(x => Number(x.level) >= sys)) out.push('no user has level ' + sys + ': nobody can open the system settings on the device');
    return out;
  },

  // ---- scripts (Lua) -----------------------------------------------------
  // ---- system log ("system_log" in project.json): recorded only while the section exists and is enabled
  systemLogOn() { return this.logOn('system_log'); },
  setSystemLog(on) { this.setLog('system_log', on); },
  // The other logs work the same way; key = 'system_log' | 'data_log' | 'alarms' | 'operation_log'.
  logOn(key) { const lg = this.st.project && this.st.project[key]; return !!lg && typeof lg === 'object' && lg.enabled !== false; },
  setLog(key, on) {
    this.mutate(() => {
      const p = this.st.project;
      const empty = o => !Object.keys(o).some(k => k !== 'enabled' && !(Array.isArray(o[k]) && !o[k].length));
      if (on) { p[key] = (p[key] && typeof p[key] === 'object') ? p[key] : {}; delete p[key].enabled; }
      else if (p[key] && !empty(p[key])) p[key].enabled = false;   // keep the settings
      else delete p[key];
    });
  },

  addScript() {
    return this.mutate(() => {
      const list = this.st.project.scripts = this.st.project.scripts || [];
      let n = list.length + 1, name;
      do { name = 'script' + n++; } while (list.some(s => s && s.name === name));
      list.push({ name, trigger: 'manual', code: '' });
      return list.length - 1;
    });
  },
  removeScript(i) {
    this.mutate(() => {
      const list = this.st.project.scripts;
      list.splice(i, 1);
      if (!list.length) delete this.st.project.scripts;
    });
  },
  // false if the name is empty or already used; script actions that call it follow the rename
  renameScript(i, name) {
    name = String(name || '').trim();
    const list = (this.st.project && this.st.project.scripts) || [], s = list[i];
    if (!s || !name || list.some((o, j) => j !== i && o && o.name === name)) return false;
    if (s.name === name) return true;
    this.mutate(() => {
      const old = s.name;
      s.name = name;
      if (old) this.eachAction(a => { if (a.action === 'script' && a.name === old) a.name = name; });
    });
    return true;
  },
  // the keys each trigger uses; the others are dropped when the trigger changes
  setScriptTrigger(i, trigger) {
    const s = this.st.project.scripts[i];
    this.mutate(() => {
      if (!trigger || trigger === 'manual') delete s.trigger; else s.trigger = trigger;
      if (trigger !== 'interval') delete s.interval_ms; else if (s.interval_ms === undefined) s.interval_ms = 1000;
      if (trigger !== 'tag') { delete s.tags; delete s.tag; } else if (!Array.isArray(s.tags)) s.tags = s.tag ? [s.tag] : [];
      if (trigger === 'tag') delete s.tag;
      if (trigger !== 'screen_show' && trigger !== 'screen_hide') delete s.screen;
    });
  },
});
