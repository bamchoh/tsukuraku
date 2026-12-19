// App, continued: starting the project - Preview and Run (and the question before a project
// from somewhere else is started), the log of the runtime, this PC's own settings for the
// project, Deploy. Loaded after app.js.
'use strict';

Object.assign(App, {
  // ---- preview / run -----------------------------------------------------
  // ---- a project that came from somewhere else -------------------------------------------
  // Run and Preview start the project on this PC: its scripts run, its drivers connect and
  // write. What a project can do (hml_runtime --capabilities) is shown before a project is
  // started here for the first time, and again when that list has changed while the project
  // was not open here. A project made or changed in this designer is the user's own: what they
  // add to it is not asked about.
  async rememberTrust() {
    const st = M.st;
    st.trusted = false;
    if (!st.path) return;
    const c = await host.capabilities(M.runPath());
    const saved = (await host.settings()) || {};
    st.trusted = !!(c && c.ok && saved.approved && saved.approved[st.path] === c.fingerprint);
  },
  // "access" of hml_runtime --capabilities-json ([] from a runtime before it had it)
  accessLines(c) { return c && c.ok && Array.isArray(c.access) ? c.access.filter(x => typeof x === 'string') : []; },
  async mayStart() {
    const st = M.st;
    const c = await host.capabilities(M.runPath());
    if (!c || !c.ok) return true;                    // (an older runtime: it cannot tell)
    const saved = (await host.settings()) || {};
    const approved = (saved.approved && typeof saved.approved === 'object') ? saved.approved : {};
    const agree = () => { approved[st.path] = c.fingerprint; host.settings({ approved }); st.trusted = true; };
    const local = Array.isArray(c.local) ? c.local : [];        // (a project.local.json that came with the folder)
    const nothing = !(c.devices.length || c.sends.length || c.listens.length || c.automatic.length || local.length);
    if (st.trusted || nothing || approved[st.path] === c.fingerprint) { agree(); return true; }
    return new Promise(resolve => {
      const list = (title, items) => items.length ? [U.el('h4', null, title), U.el('ul', null, ...items.map(x => U.el('li', null, I18N.t(x))))] : [];
      const body = U.el('div', { class: 'deploy' },
        U.el('div', { class: 'hint' }, 'This project was not started on this PC before. A project is a program: starting it runs what is listed here, on this PC and on the devices it connects to. Start it only if you know where it comes from.'),
        ...list('Writes to devices', c.devices), ...list('Sends data out', c.sends), ...list('Opens ports for others', c.listens), ...list('Runs by itself', c.automatic), ...list('Settings that came with the folder', local),
        c.unattended_writes ? U.el('div', { class: 'warn' }, 'It writes to devices and runs things by itself: values can reach a device without anybody pressing a button.') : null);
      this.modal({ title: 'Start this project?', body, buttons: [
        { label: 'Cancel', onclick: () => resolve(false) },
        { label: 'Start', primary: true, onclick: () => { agree(); resolve(true); } }] });
    });
  },

  async preview() {
    if (!(await this.save(false))) return;
    const scr = M.screen(); if (!scr) return;
    // (the runtime draws it with the values tried, as the canvas does; nothing runs or connects: no question to start)
    const sets = Canvas.trial ? Object.entries(Canvas.trial).map(([k, v]) => k + '=' + (typeof v === 'boolean' ? (v ? 'true' : 'false') : String(v))) : [];
    const body = U.el('div', null, U.el('div', { class: 'hint' }, 'Rendering with hml_runtime…'));
    const close = this.modal({ title: 'Preview: ' + scr.name, body, buttons: [{ label: 'Close' }] });
    const r = await host.preview(M.runPath(), scr.name, sets);
    body.innerHTML = '';
    if (r && r.ok && r.image) {
      // a click on the picture selects the widget there (on the canvas, at the same point of the screen), and closes it
      const img = U.el('img', { class: 'preview', src: r.image, title: I18N.t('Click a widget to select it'), onclick: e => {
        const q = img.getBoundingClientRect(), d = M.display(), z = M.st.zoom, rr = Canvas.root.getBoundingClientRect();
        const px = (e.clientX - q.left) / q.width * d.w, py = (e.clientY - q.top) / q.height * d.h;
        close();
        const t = document.elementFromPoint(rr.left + px * z, rr.top + py * z), path = t && Canvas.root.contains(t) ? Canvas.widgetAt(t) : null;
        const hid = path ? Canvas.hiddenAt && Canvas.hiddenAt(rr.left + px * z, rr.top + py * z, path) : null;
        if (path && path.length) this.select(hid || path);
      } });
      img.style.cursor = 'pointer';
      img.style.width = Math.round(M.display().w * Math.min(1, (window.innerWidth * 0.85) / M.display().w)) + 'px';
      body.append(img);
      if (r.log && /WARN|ERROR/.test(r.log)) body.append(U.el('pre', null, r.log.split('\n').filter(l => /WARN|ERROR/.test(l)).join('\n')));
    } else {
      body.append(U.el('div', { class: 'warn' }, 'Preview failed: ' + ((r && r.error) || 'unknown error')), U.el('pre', null, (r && r.log) || ''));
    }
  },
  async run() {
    if (!(await this.save(false))) return;
    if (!(await this.mayStart())) return;
    const r = await host.launch(M.runPath());       // (a runtime started before is closed first)
    if (!r || !r.ok) { this.toast('run failed: ' + (r && r.error)); return; }
    this.runLogStart(r.run);
  },

  // ---- log of the runtime that Run started --------------------------------
  // The host keeps what the runtime prints; the page asks for the new lines while it runs.
  runLog: { run: 0, next: 0, running: false, code: 0, timer: 0, busy: false },
  runLogStart(run) {
    const L = this.runLog;
    L.run = run; L.next = 0; L.running = true; L.code = 0;
    document.getElementById('runlog-text').textContent = '';
    this.runLogShow(true);
    this.runLogState();
    clearInterval(L.timer);
    L.timer = setInterval(() => this.runLogPoll(), 300);
  },
  runLogShow(on) {
    document.getElementById('runlog').hidden = !on;
    if (on) { const t = document.getElementById('runlog-text'); t.scrollTop = t.scrollHeight; }
  },
  async runLogPoll() {
    const L = this.runLog;
    if (L.busy) return;
    L.busy = true;
    const r = await host.runLog(L.next);
    L.busy = false;
    if (!r || !r.ok || r.run !== L.run) return;      // (another Run started meanwhile)
    if (r.text) this.runLogAppend(r.text);
    L.next = r.next;
    if (L.running !== r.running || L.code !== r.code) { L.running = r.running; L.code = r.code; this.runLogState(); }
    if (!r.running) { clearInterval(L.timer); L.timer = 0; }
  },
  runLogAppend(text) {
    const box = document.getElementById('runlog-text');
    const atEnd = box.scrollTop + box.clientHeight >= box.scrollHeight - 4;
    const frag = document.createDocumentFragment();
    for (const raw of text.replace(/\r/g, '').replace(/\n$/, '').split('\n')) {
      const line = raw.replace(/\x1b\[[0-9;]*m/g, '');                       // (colours of the OPC UA library)
      const cls = /\bERROR\b|\[Error\]|\berror\//.test(line) ? 'err' : /\bWARN\b|\[Warn\]|\bwarn\//.test(line) ? 'warn' : '';
      const d = document.createElement('div');
      if (cls) d.className = cls;
      d.textContent = line || ' ';
      frag.append(d);
    }
    box.append(frag);
    while (box.childElementCount > 5000) box.firstChild.remove();
    if (atEnd) box.scrollTop = box.scrollHeight;
  },
  runLogState() {
    const L = this.runLog, st = document.getElementById('runlog-state'), sb = document.getElementById('status-run');
    if (!st || !sb) return;
    const text = !L.run ? '' : L.running ? I18N.t('running') : I18N.f('ended (exit code {0})', L.code);
    st.textContent = text;
    sb.hidden = !L.run;
    sb.textContent = (L.running ? '▶ ' : '■ ') + I18N.t('Runtime') + ': ' + text;
    sb.className = L.running ? 'on' : 'dim';
    sb.title = I18N.t('Show or hide the log of the runtime');
    document.getElementById('runlog-stop').disabled = !L.running;
  },
  async runStop() {
    await host.runStop();
    this.runLogPoll();
  },

  // ---- this PC's own settings for the project (project.local.json next to it) -----------
  // Things that differ per machine, like the name of a serial port: used when the project runs
  // here (Run / Preview), never deployed. The target has its own such file.
  local: {},
  async loadLocal() {
    this.local = {};
    if (!M.st.path) return;
    const r = await host.localSettings(M.runPath());
    if (r && r.ok && r.settings) this.local = r.settings;
  },
  localDriverSetting(i, name) {
    const d = this.local && this.local.drivers && this.local.drivers[M.driverKey(i)];
    return d && d[name] !== undefined ? d[name] : '';
  },
  async setLocalDriverSetting(i, name, value) {
    if (!M.st.path) { this.toast('save the project first'); return; }
    const next = M.withLocalDriverSetting(this.local, M.driverKey(i), name, value);
    const r = await host.localSettings(M.runPath(), next);
    if (!r || !r.ok) { this.toast('cannot save the local settings: ' + (r && r.error), 6000); return; }
    this.local = r.settings || {};
    this.refresh();
  },
  // Pick a serial port: those of the target (asked over SSH with the Deploy connection settings)
  // go into the project, those of this PC into this PC's local settings.
  async serialPortDialog(i) {
    const d = M.st.project.drivers[i];
    const saved = (await host.settings()) || {};
    const dep = (saved.deploy && M.st.path && saved.deploy[M.st.path]) || null;
    const body = U.el('div', { class: 'deploy' }, U.el('div', { class: 'hint' }, 'Looking for serial ports …'));
    const close = this.modal({ title: 'Serial ports', body, buttons: [{ label: 'Close' }] });
    const r = await host.serialPorts(dep ? Object.assign({}, dep, { project: M.runPath(), name: M.st.name }) : {});
    body.innerHTML = '';
    const list = (ports, onPick) => {
      if (!ports.length) return U.el('div', { class: 'hint' }, 'No serial port was found.');
      const tbl = U.el('table', { class: 'grid' });
      for (const p of ports) {
        const pick = name => U.el('button', { class: 'mini', onclick: () => { onPick(name); close(); } }, name);
        tbl.append(U.el('tr', null, U.el('td', null, pick(p.device)), U.el('td', null, p.description || ''),
          U.el('td', null, p.stable ? pick(p.stable) : '')));
      }
      return tbl;
    };
    body.append(U.el('h4', null, 'On the target' + (r && r.targetName ? ' (' + r.targetName + ')' : '')),
      U.el('div', { class: 'hint' }, 'Goes into the project ("device"): the name the port has where the project will run.'));
    if (r && Array.isArray(r.target)) {
      body.append(list(r.target, name => M.mutate(() => { d.device = name; })));
      if (r.target.some(p => p.stable)) body.append(U.el('div', { class: 'hint' }, 'The long name on the right stays the same when adapters are plugged in another order; /dev/ttyUSB0 may become /dev/ttyUSB1.'));
    }
    else body.append(U.el('div', { class: r && r.targetError ? 'warn' : 'hint' }, r && r.targetError ? 'Cannot ask the target: ' + r.targetError
      : 'The target is not known yet: enter its address once in the Deploy dialog (and deploy), then its ports are listed here.'));
    body.append(U.el('h4', null, 'On this PC'),
      U.el('div', { class: 'hint' }, 'For running the project here (Run / Preview). Stored on this PC only (project.local.json), not deployed.'),
      list((r && r.local) || [], name => this.setLocalDriverSetting(i, 'device', name)));
  },

  // ---- deploy to a target over SSH ----------------------------------------
  // The connection settings are kept per project in the designer's own settings file (they
  // describe this PC and its network, not the project); '*' holds the last ones used.
  async deployDialog() {
    const st = M.st;
    if (!st.project) return;
    const saved = (await host.settings()) || {};
    const all = (saved.deploy && typeof saved.deploy === 'object' && !Array.isArray(saved.deploy)) ? saved.deploy : {};
    const rts = this.info.targetRuntimes || [];
    const found = rts.find(p => /aarch64|arm/i.test(p)) || rts[0] || '';   // a Raspberry Pi build first
    // Direct is the default (no SSH server, no keys on the PC). The method is remembered per project only: the last one
    // used for another project does not carry over.
    const lastAny = Object.assign({}, all['*'] || {});
    delete lastAny.method;
    const d = Object.assign({ method: 'direct', directPort: 4856, host: '', user: '', port: 22, key: '', remoteDir: 'hml', runtime: '', sendRuntime: false, restart: true, activate: true },
      lastAny, (st.path && all[st.path]) || {});
    const text = (v, ph, cls) => U.el('input', { type: 'text', value: v || '', placeholder: ph || '', class: cls || '', spellcheck: false });
    const check = v => U.el('input', { type: 'checkbox', checked: !!v });
    const f = {
      method: U.el('select', null, U.el('option', { value: 'direct', selected: d.method !== 'ssh' }, I18N.t('Direct (to the runtime, no SSH)')),
        U.el('option', { value: 'ssh', selected: d.method === 'ssh' }, I18N.t('SSH (ssh / scp)'))),
      directPort: U.el('input', { type: 'number', value: d.directPort || 4856, min: 1, max: 65535, class: 'short' }),
      host: text(d.host, '192.168.0.10 or raspberrypi.local'), user: text(d.user, 'pi'),
      port: U.el('input', { type: 'number', value: d.port || 22, min: 1, max: 65535, class: 'short' }),
      key: text(d.key, 'default key (~/.ssh/id_*)'), remoteDir: text(d.remoteDir, 'hml'),
      sendRuntime: check(d.sendRuntime), runtime: text(d.runtime || found, 'hml_runtime built for the target (Linux)'), restart: check(d.restart !== false),
      activate: check(d.activate !== false),
    };
    const row = (label, ...c) => U.el('div', { class: 'row' }, U.el('label', null, label), ...c);
    const browse = (kind, inp) => U.el('button', { class: 'mini', onclick: async () => { const p = await host.openDialog(kind, U.dirname(inp.value || '')); if (p) { inp.value = p; update(); } } }, '…');
    f.clearLocal = check(false);                     // never remembered: it removes settings made on the target
    const dest = U.el('div', { class: 'hint' });
    const only = (method, el) => { el.dataset.method = method; return el; };
    // what "send runtime" needs: which file, and (Direct) the permission on the target - shown while it is ticked
    const rtHelp = U.el('div', { class: 'rt-help' },
      U.el('div', { class: 'hint' }, 'Which file: the hml_runtime of the release package for the target, of the same version as this designer - Raspberry Pi (64 bit): tsukuraku-<version>-linux-aarch64.tar.gz, a PC with Linux: ...-linux-x64.tar.gz. Unpack it and choose hml_runtime in it. The target tries it once before it replaces its own; the one before stays as hml_runtime.prev.'),
      U.el('div', { class: 'warn', dataset: { rt: 'dev' } }, 'This file is a build of the source tree (its version is "dev"), not a release: only for trying a change.'),
      only('direct', U.el('div', { class: 'hint' }, 'The target shows the runtime when it arrives: press Install there. (For a target nobody stands at: allow this designer once on its screen - System > Deploy, tap this designer, Runtime, Allow - and it is put in place without a question.)')),
      only('ssh', U.el('div', { class: 'hint' }, 'Over SSH nothing needs to be allowed on the target. Keep "restart runtime" ticked: the new runtime starts with this deploy.')));
    const out = U.el('div');
    const who = U.el('div');                         // who may operate the target (filled when the runtime has answered)
    const info = U.el('div', { class: 'check' });   // what the target has now (Check)
    let last = null;                                 // the last check result
    const show = v => (typeof v === 'string' ? JSON.stringify(v) : v === null || v === undefined ? '(not set)' : String(v));
    // The settings saved on the target (system settings screens -> project.local.json) win over
    // project.json there: show them next to what the project says, before anything is sent.
    const renderCheck = () => {
      info.innerHTML = '';
      const r = last;
      if (!r) return;
      if (!r.ok) { info.append(U.el('div', { class: 'warn' }, 'Check failed: ' + (r.error || 'unknown error'))); return; }
      const state = !r.exists ? 'This project has not been deployed to ' + r.target + ' yet.'
        : !r.running ? 'hml_runtime is not running on the target.'
        : r.runsThis ? 'The target is running this project.'
        : 'The target is running another project: ' + (r.runningProject || r.running)
          + (f.activate.checked ? '. This deploy switches it to this project.' : '. "run on target" is not ticked: it will keep running that one.');
      info.append(U.el('div', { class: r.exists && r.running && !r.runsThis && !f.activate.checked ? 'warn' : 'hint' }, state));
      if (!r.exists) return;
      const diff = r.local.filter(x => !x.same), same = r.local.length - diff.length;
      info.append(U.el('h4', null, 'Local settings on the target'));
      if (!r.local.length) info.append(U.el('div', { class: 'hint' }, 'None: every driver setting comes from this project.'));
      else {
        if (diff.length) {
          info.append(U.el('div', { class: f.clearLocal.checked ? 'hint' : 'warn' }, f.clearLocal.checked
            ? 'These will be removed by this deploy; the project\'s values take effect.'
            : 'These were changed on the target and stay in effect after a deploy (the project\'s values are not used):'));
          info.append(U.el('table', { class: f.clearLocal.checked ? 'gone' : '' },
            U.el('tr', null, U.el('th', null, 'driver'), U.el('th', null, 'setting'), U.el('th', null, 'on the target'), U.el('th', null, 'in this project')),
            ...diff.map(x => U.el('tr', null, U.el('td', null, x.driver), U.el('td', null, x.key),
              U.el('td', { class: 'val diff' }, show(x.target)), U.el('td', { class: 'val' }, x.unknown ? '(no such driver)' : show(x.project))))));
        }
        if (same) info.append(U.el('div', { class: 'hint' }, (diff.length ? 'Also ' : '') + same + ' setting(s) saved on the target with the same value as this project'
          + (diff.length ? '.' : ': nothing differs, but they would not follow a change made here.')));
      }
      const fl = r.files, n = fl.changed.length + fl.added.length;
      info.append(U.el('h4', null, 'Files'));
      if (!n && !fl.extra.length) info.append(U.el('div', { class: 'hint' }, 'The target has the same files as this project' + (st.dirty ? ' (as last saved).' : '.')));
      else {
        const list = (title, names) => names.length ? [U.el('div', { class: 'hint' }, title), U.el('ul', null, ...names.slice(0, 12).map(x => U.el('li', null, x)),
          names.length > 12 ? U.el('li', null, '… ' + (names.length - 12) + ' more') : null)] : [];
        info.append(...list('Changed (' + fl.changed.length + '):', fl.changed), ...list('New (' + fl.added.length + '):', fl.added),
          ...list('Only on the target, not removed by a deploy (' + fl.extra.length + '):', fl.extra));
      }
      if (r.localUsers) info.append(U.el('div', { class: f.clearLocal.checked ? 'hint' : 'warn' }, f.clearLocal.checked
        ? 'The ' + r.localUsers + ' user(s) edited on the target will be removed by this deploy; the project\'s users take effect.'
        : 'Users were edited on the target (' + r.localUsers + ' user(s)): they stay in effect after a deploy, the project\'s user list is not used there.'));
      if (st.dirty) info.append(U.el('div', { class: 'hint' }, 'Unsaved changes are not part of this comparison (Deploy saves first).'));
    };
    // Direct: who the target says it is (nothing is sent). A target seen for the first time, or
    // another one than before at this address, has to be confirmed by the user.
    const directLook = async () => {
      const v = values();
      info.innerHTML = '';
      if (!v.host) { out.append(U.el('div', { class: 'warn' }, 'Enter the target (host) first.')); return null; }
      info.append(U.el('div', { class: 'hint' }, 'Asking ' + v.host + ':' + v.directPort + ' …'));
      const r = await host.directInfo(v);
      info.innerHTML = '';
      if (!r || !r.ok) { info.append(U.el('div', { class: 'warn' }, 'Check failed: ' + ((r && r.error) || 'unknown error'))); return null; }
      info.append(U.el('h4', null, 'This designer'), U.el('pre', null, this.fpRead(r.mine)),
        U.el('div', { class: 'hint' }, 'A target that sees this designer for the first time asks its operator: on its screen switch on System > Deploy > Add a designer, deploy, and accept it there if it shows this fingerprint.'),
        // (keys lying next to the program are never taken over by themselves - #423)
        ...(r.ignoredKeys ? [U.el('div', { class: 'warn' }, 'designer.crt / designer.key next to the program are not used: who put them there knows that private key. This designer has its own identity. If they are your keys of an earlier version, close the designer and copy the two files into the second folder yourself; else delete them.'),
                             U.el('pre', null, r.ignoredKeys + '\n' + (r.keys || ''))] : []),
        U.el('h4', null, 'The target'), U.el('pre', null, this.fpRead(r.device)),
        U.el('div', { class: r.known ? 'hint' : 'warn' }, r.known ? 'This is the target that was confirmed before.'
          : r.changed ? 'This is NOT the target that was confirmed before at this address (reinstalled, or another device). Deploy only if its screen (System > Deploy) shows this fingerprint.'
          : 'This target is new to this designer. Deploy only if its screen (System > Deploy) shows this fingerprint.'));
      return r;
    };
    const directDeploy = async () => {
      const v = values();
      const look = await directLook();
      if (!look) return;
      let trust = '';
      if (!look.known) {
        const yes = await new Promise(res => {
          const bar = U.el('div', { class: 'row' },
            U.el('button', { class: 'mini', onclick: () => res(true) }, 'The target shows the same fingerprint: deploy'),
            U.el('button', { class: 'mini', onclick: () => res(false) }, 'Cancel'));
          info.append(bar);
        });
        info.lastChild.remove();
        if (!yes) return;
        trust = look.device;
      }
      out.append(U.el('div', { class: 'hint' }, 'Deploying to ' + v.host + ':' + v.directPort + ' … (a target that does not know this designer yet waits for its operator)'));
      const r = await host.directDeploy(Object.assign({}, v, { project: M.runPath(), name: st.name, trust, runtime: v.sendRuntime ? v.runtime : '', clearLocal: f.clearLocal.checked }));
      if (r && r.ok) f.clearLocal.checked = false;
      out.innerHTML = '';
      if (r && r.ok) out.append(U.el('div', { class: r.warning ? 'warn' : 'ok' }, r.warning ? 'Deployed, but: ' + r.warning : 'Deployed.'));
      else out.append(U.el('div', { class: 'warn' }, 'Deploy failed: ' + ((r && r.error) || 'unknown error')));
      if (r && r.log) out.append(U.el('pre', null, r.log));
    };
    const runCheck = async () => {
      const v = values();
      if (direct()) { last = null; if (v.host) await directLook(); else renderCheck(); return; }
      if (!v.host || !v.user || !st.path) { last = null; renderCheck(); return; }
      info.innerHTML = ''; info.append(U.el('div', { class: 'hint' }, 'Checking ' + v.user + '@' + v.host + ' …'));
      last = await host.deployCheck(Object.assign({}, v, { project: M.runPath(), name: st.name }));
      renderCheck();
    };
    const name = () => (st.path ? (st.name || U.basename(U.dirname(st.path))) : I18N.t('(unsaved)'));
    const direct = () => f.method.value === 'direct';
    const update = () => {
      for (const el of body.querySelectorAll('[data-method]')) el.style.display = el.dataset.method === f.method.value ? '' : 'none';   // (rows are flex: "hidden" alone does not hide them)
      f.runtime.disabled = !f.sendRuntime.checked;
      rtHelp.style.display = f.sendRuntime.checked ? '' : 'none';
      // (a build of the source tree - <root>/build-*/bin/ - is what the designer finds by itself: it says "dev")
      rtHelp.querySelector('[data-rt="dev"]').style.display = /[\\/]build[^\\/]*[\\/]bin[\\/]/i.test(f.runtime.value) ? '' : 'none';
      if (direct()) { dest.textContent = I18N.f('Project → {0} (TLS) → replaces the project the target runs', (f.host.value.trim() || 'host') + ':' + (Number(f.directPort.value) || 4856)) + (f.sendRuntime.checked ? ',  ' + I18N.t('runtime → replaces the runtime of the target') : ''); return; }
      const dir = (f.remoteDir.value.trim() || 'hml').replace(/\/+$/, '');
      dest.textContent = 'Project → ' + (f.user.value.trim() || 'user') + '@' + (f.host.value.trim() || 'host') + ':' + dir + '/projects/' + name() + '/'
        + (f.sendRuntime.checked ? ',  runtime → ' + dir + '/hml_runtime' : '');
      f.runtime.disabled = !f.sendRuntime.checked;
    };
    for (const k of Object.keys(f)) f[k].addEventListener('input', () => update());
    // What a beginner needs is on top: the address of the target and, for Direct, the two steps on its screen.
    // The rest is folded away: "Options" (what else to do) and "Connection" (how to reach the target). A
    // section opens by itself when what it holds is in use (a runtime remembered to be sent, SSH).
    const fold = (title, open, ...c) => U.el('details', { class: 'sec deploy-fold', open }, U.el('summary', null, I18N.t(title)), U.el('div', { class: 'sec-body' }, ...c));
    const body = U.el('div', { class: 'deploy' },
      U.el('div', { class: 'row deploy-host' }, U.el('label', null, 'target (host)'), f.host),
      only('direct', U.el('ol', { class: 'deploy-steps' },
        U.el('li', null, I18N.t('On the target\'s screen: System > Deploy > switch on Receive projects.')),
        U.el('li', null, I18N.t('The first time from this PC: press Deploy here, then Accept on the target. (A target that knows other designers already: switch on Add a designer there first.)')))),
      only('ssh', U.el('div', { class: 'hint' }, 'Over SSH: the user and the key are under Connection below.')),
      fold('Options', !!d.sendRuntime,
        row('send runtime', f.sendRuntime, f.runtime, browse('targetRuntime', f.runtime)),
        rtHelp,
        row('local settings', f.clearLocal, U.el('span', { class: 'dim' }, 'remove the settings changed on the target (project.local.json)')),
        only('ssh', row('run on target', f.activate, U.el('span', { class: 'dim' }, 'make this the project the target shows (it keeps doing so after a reboot)'))),
        only('ssh', row('restart runtime', f.restart, U.el('span', { class: 'dim' }, 'restart hml_runtime on the target after installing')))),
      fold('Connection', d.method === 'ssh',
        row('method', f.method),
        only('ssh', row('user', f.user)), only('ssh', row('port', f.port)),
        only('direct', row('port', f.directPort)),
        only('ssh', row('private key', f.key, browse('key', f.key),
          U.el('button', { class: 'mini', title: 'Register this key on the target (the target\'s screen must be in key management mode: System > Keys)', onclick: () => registerKey() }, 'Register…'))),
        only('ssh', row('remote folder', f.remoteDir)),
        dest,
        only('ssh', U.el('div', { class: 'hint' }, 'Uses ssh / scp with key authentication (no password prompt). logs/ on the target are kept.')),
        only('direct', U.el('div', { class: 'hint' }, 'Sends the project to the runtime itself over an encrypted connection: no SSH server is needed on the target. logs/ and the settings made on the target are kept; the runtime restarts.'))),
      who, out, info);
    // Who may operate the target once this project runs there (hml_runtime --capabilities: "access"): the users, the
    // level of the system settings, how the login is guarded. The target asks its operator when that gives somebody
    // more than the project it runs now does - said here, so that the question on its screen is no surprise.
    host.capabilities(M.runPath()).then(c => {
      const lines = App.accessLines(c);
      if (!lines.length) return;
      who.append(fold('Who may operate the target', !!(st.project.users && st.project.users.enabled !== false),
        U.el('ul', { class: 'access' }, ...lines.map(x => U.el('li', null, I18N.t(x)))),
        U.el('div', { class: 'hint' }, 'As this project sets it (as last saved). Users edited on the target stay in effect there. When this gives somebody more than the project the target runs now - a new user, a higher level, another PIN or card, the system settings from a lower level, a login that is easier to get past - the target does not install it by itself: it shows what changes, and a person there presses Install.')));
    });
    // (the SSH check is drawn again with the ticks; Direct shows the two fingerprints there, which stay)
    f.clearLocal.addEventListener('input', () => { if (!direct()) renderCheck(); });
    f.method.addEventListener('input', () => { last = null; info.innerHTML = ''; out.innerHTML = ''; });
    f.activate.addEventListener('input', () => { if (!direct()) renderCheck(); });
    update();
    const values = () => ({
      method: f.method.value, directPort: Number(f.directPort.value) || 4856,
      host: f.host.value.trim(), user: f.user.value.trim(), port: Number(f.port.value) || 22, key: f.key.value.trim(),
      remoteDir: f.remoteDir.value.trim() || 'hml', runtime: f.runtime.value.trim(), sendRuntime: f.sendRuntime.checked, restart: f.restart.checked,
      activate: f.activate.checked,
    });
    let busy = false;
    // Register the key on a target that does not know it yet (a new PC, a lost key): the target
    // accepts keys only while its screen is in key management mode, and its operator confirms.
    const registerKey = async () => {
      if (busy) return;
      const v = values();
      out.innerHTML = '';
      if (!v.host) { out.append(U.el('div', { class: 'warn' }, 'Enter the target (host) first.')); return; }
      busy = true;
      const k = await host.keyInfo({ key: v.key });
      if (!k || !k.ok) { busy = false; out.append(U.el('div', { class: 'warn' }, 'Register key: ' + ((k && k.error) || 'failed'))); return; }
      if (k.key && k.key !== v.key) { f.key.value = k.key; update(); }
      const keyPort = Number(st.project && st.project.key_management && st.project.key_management.port) || 4855;
      if (k.created) out.append(U.el('div', { class: 'hint' }, 'A new key was created: ' + k.key));
      out.append(
        U.el('div', { class: 'hint' }, 'Sending the key to ' + v.host + ' (port ' + keyPort + '). On the target\'s screen open System > Keys, turn Key management on, and accept the key if it shows this fingerprint:'),
        U.el('pre', null, k.fingerprint),
        U.el('div', { class: 'hint' }, 'Waiting for the answer on the target …'));
      const r = await host.keySend({ host: v.host, keyPort, pub: k.pub, fingerprint: k.fingerprint });
      busy = false;
      out.lastChild.remove();
      if (r && r.ok) out.append(U.el('div', { class: 'ok' }, r.result === 'already' ? 'The target already has this key.' : 'The key was accepted on the target.'));
      else out.append(U.el('div', { class: 'warn' }, 'Register key: ' + ((r && r.error) || 'failed')));
      if (r && r.ok) runCheck();
    };
    runCheck();                                      // with remembered settings: look at the target right away
    this.modal({ title: 'Deploy to target', body, canClose: () => !busy, buttons: [{ label: 'Close', onclick: () => !busy },
      { label: 'Check', onclick: async () => { if (!busy) { busy = true; out.innerHTML = ''; await runCheck(); busy = false; } return false; } },
      // what changed against what the target runs now (the screens before / after, the rest as a list)
      { label: 'What changed …', onclick: () => { if (!busy) setTimeout(() => this.compareDialog(values(), () => this.deployDialog()), 0); } },
      // (noEnter: Enter in a field of this box does not start a deploy - it replaces what a machine runs)
      { label: 'Deploy', primary: true, noEnter: true, onclick: async () => {
      if (busy) return false;
      const v = values();
      out.innerHTML = '';
      if (direct() ? !v.host : (!v.host || !v.user)) { out.append(U.el('div', { class: 'warn' }, direct() ? 'Enter the target (host) first.' : 'Enter the target (host) and the user.')); return false; }
      if (!(await this.save(false))) return false;
      update();
      all['*'] = v; all[st.path] = v;
      host.settings({ deploy: all });
      busy = true;
      if (direct()) { await directDeploy(); busy = false; return false; }
      info.innerHTML = '';
      out.append(U.el('div', { class: 'hint' }, 'Deploying to ' + v.user + '@' + v.host + ' …'));
      const r = await host.deploy(Object.assign({}, v, { project: M.runPath(), name: st.name, runtime: v.sendRuntime ? v.runtime : '', clearLocal: f.clearLocal.checked }));
      if (r && r.ok) { f.clearLocal.checked = false; await runCheck(); }   // what the target has now
      busy = false;
      out.innerHTML = '';
      if (r && r.ok) out.append(U.el('div', { class: r.warning ? 'warn' : 'ok' }, r.warning ? 'Deployed, but: ' + r.warning : 'Deployed.'));
      else out.append(U.el('div', { class: 'warn' }, 'Deploy failed: ' + ((r && r.error) || 'unknown error')));
      if (r && r.log) out.append(U.el('pre', null, r.log));
      return false;
    } }] });
  },
  // a fingerprint as the device shows it, to be compared by eye: "SHA256:" and groups of four
  fpRead(fp) {
    const s = String(fp || ''), i = s.indexOf(':');
    return i < 0 ? s : s.slice(0, i + 1) + ' ' + (s.slice(i + 1).match(/.{1,4}/g) || []).join(' ');
  },
});
