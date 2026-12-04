// App, continued: the project's files - new / open / save, recent projects, unsaved work kept
// aside, changes made from outside, bundled fonts and icons, what changed against an older
// version. Loaded after app.js.
'use strict';

Object.assign(App, {
  // ---- project files -----------------------------------------------------
  // A question in the designer's own box (the browser's confirm() is titled "this page says" and only has OK / Cancel,
  // which did not answer "Restore them?"). yes / no name what the buttons do; danger: the yes button is red.
  // Resolves true for yes; no, Esc and closing the box resolve false.
  // dismissed: what Esc / closing the box answers (default false; null = "not decided" for a question whose no loses something)
  ask(question, yes, no, danger, dismissed) {
    return new Promise(resolve => {
      let done = false;
      const answer = v => { if (!done) { done = true; resolve(v); } };
      this.modal({ title: 'Please confirm', body: U.el('div', { class: 'ask-text' }, I18N.t(question)), onDismiss: () => answer(dismissed === undefined ? false : dismissed), buttons: [
        { label: no || 'Cancel', onclick: () => answer(false) },
        { label: yes || 'OK', primary: !danger, danger: !!danger, onclick: () => answer(true) }] });
    });
  },
  async confirmDiscard() {
    if (!M.st.dirty) return true;
    if (!(await this.ask('The project has changes that are not saved. Discard them?', 'Discard the changes', 'Keep editing', true))) return false;
    M.st.dirty = false; this.autosave(true);                   // thrown away on purpose: no safety copy
    return true;
  },
  // The close button of the window: the host holds the window and asks here first (hml_closeAck says the page is alive;
  // without it the host closes after a moment, so that a broken page cannot keep the window open).
  async closeRequested() {
    host.closeAck();
    if (!M.st.dirty) { host.quit(); return; }
    const choice = await new Promise(resolve => {
      this.modal({ title: 'Close the designer', body: U.el('div', { class: 'ask-text' }, I18N.t('The project has changes that are not saved.')),
        onDismiss: () => resolve('cancel'), buttons: [
          { label: 'Cancel', onclick: () => resolve('cancel') },
          { label: 'Close without saving', danger: true, onclick: () => resolve('discard') },
          { label: 'Save and close', primary: true, onclick: () => resolve('save') }] });
    });
    if (choice === 'cancel') return;
    if (choice === 'save' && !(await this.save(false))) return;     // (not saved - a name not given: stay)
    if (choice === 'discard') { M.st.dirty = false; this.autosave(true); }
    host.quit();
  },

  async newProjectDialog() {
    if (!(await this.confirmDiscard())) return;
    const title = U.el('input', { type: 'text', value: 'My HMI' });
    const w = U.el('input', { type: 'number', value: 800 }), h = U.el('input', { type: 'number', value: 480 });
    // a preset also brings the touch correction of that display (kept while the size stays as it set it)
    let chosen = null;
    const presets = U.el('div', { class: 'row' }, U.el('label', null, I18N.t('presets')),
      U.el('select', { onchange: e => { chosen = SCHEMA.displayPresets[Number(e.target.value)] || null; if (chosen) { w.value = chosen.width; h.value = chosen.height; } } },
        U.el('option', { value: '' }, I18N.t('(choose to apply)')), ...SCHEMA.displayPresets.map((p, i) => U.el('option', { value: i }, p.name))));
    const body = U.el('div', null, U.el('div', { class: 'row' }, U.el('label', null, I18N.label('title')), title),
      U.el('div', { class: 'row' }, U.el('label', null, I18N.t('width × height')), w, U.el('span', null, '×'), h), presets,
      U.el('div', { class: 'hint' }, 'You will be asked where to save the project: as one file (name.hmlproj, easy to carry around), or as a folder (choose "Project folder" in the dialog: project.json with screens/ and assets/ next to it).'));
    // Japanese (and other non-Latin) text needs a font in the project: offered here, on by default
    // when the designer itself is shown in Japanese
    // The built-in font has the letters of English only: ä, é, ł, the euro sign, Cyrillic or Japanese
    // need a font in the project. Offered here; Japanese by default when the designer is shown in Japanese.
    const has = !!(this.info && this.info.fontsDir);
    const jp = U.el('select', { disabled: !has, dataset: { fk: 'new.font' } },
      U.el('option', { value: '' }, I18N.t('Built-in (English letters only)')),
      U.el('option', { value: 'europe' }, I18N.t('European languages (Noto Sans, 0.2 MB)')),
      U.el('option', { value: 'ja', selected: I18N.lang === 'ja' && has }, I18N.t('Japanese (Noto Sans JP, 1.2 MB)')),
      U.el('option', { value: 'sc' }, I18N.t('Simplified Chinese (Noto Sans SC, 1.7 MB)')));
    body.append(U.el('div', { class: 'row' }, U.el('label', null, 'Font'), jp),
      U.el('div', { class: 'hint' }, I18N.t('Letters that the font of the project does not have are shown as empty boxes. "European languages": Latin with all accents (ä é ñ ł ő ş …), Greek, Cyrillic, the euro sign. It can be added later on the Project tab.')));
    this.modal({ title: 'New project', body, buttons: [{ label: 'Cancel' }, { label: 'Create', primary: true, onclick: async () => {
      M.newProject(title.value.trim() || 'New HMI', Number(w.value) || 800, Number(h.value) || 480);
      if (chosen && chosen.touch && Number(w.value) === chosen.width && Number(h.value) === chosen.height) M.st.project.display.touch = U.clone(chosen.touch);
      this.refresh();
      setTimeout(() => this.zoomFit(), 50);          // (the whole screen in view, as after opening a project)
      if ((await this.save(true)) && jp.value && (await this.addBundledFont(jp.value))) await this.save(false);
    } }] });
  },

  async openDialog() {
    if (!(await this.confirmDiscard())) return;
    const p = await host.openDialog('project', M.st.path ? U.dirname(M.st.path) : '');
    if (p) await this.open(p);
  },
  async open(path) {
    const r = await host.readProject(path);
    if (!r || !r.ok) { this.toast(I18N.t('open failed: ' + (r && r.error))); return; }
    try { M.loadFromHost(r); } catch (e) { this.toast('parse error: ' + e.message, 6000); return; }
    this.rememberTrust();
    await this.loadLocal();
    this.remember(path);
    await this.offerRecovery();
    this.refresh();
    await this.takeStamp();
    setTimeout(() => this.zoomFit(), 50);
  },

  // ---- changes made to the project's files from outside -------------------------------
  stamp: null, checking: null,
  async readStamp() {
    const st = M.st;
    if (!st.path || !st.dir) return null;
    const r = await host.projectStamp(st.dir, st.screens.map(s => s.file));
    return r && r.ok ? r.stamp : null;
  },
  async takeStamp() { this.stamp = await this.readStamp(); },
  // (one check at a time: a second caller gets the one that is running)
  checkOutside() {
    if (!this.checking) this.checking = this.checkOutsideNow().finally(() => { this.checking = null; });
    return this.checking;
  },
  async checkOutsideNow() {
    if (this.stamp === null || !M.st.path || !document.getElementById('modal').hidden) return;
    {
      const now = await this.readStamp();
      if (now === null || now === this.stamp) return;
      this.stamp = now;                                   // asked once per change
      if (!M.st.dirty) { await this.reloadFromDisk(); return; }
      this.modal({ title: 'The project was changed outside the designer',
        body: U.el('div', { class: 'hint' }, 'Its files were changed by another program, and there are changes here that are not saved. Loading the files discards the changes made here; keeping them means the next Save overwrites the files.'),
        buttons: [{ label: 'Keep my changes' }, { label: 'Load the files', primary: true, onclick: () => { this.reloadFromDisk(); } }] });
    }
  },
  // Read the files again, staying on the same screen. A project file (.hmlproj) is read from its
  // working folder and left unsaved: Save puts the outside changes into the file.
  async reloadFromDisk() {
    const st = M.st, cur = st.screens[st.cur] && st.screens[st.cur].data.name, view = Panels.view, wasArchive = st.archive;
    const r = await host.readProject(st.path, true);
    if (!r || !r.ok) { this.toast('reload failed: ' + (r && r.error), 6000); return; }
    try { M.loadFromHost(r); } catch (e) { this.toast('The files were changed, but cannot be read: ' + e.message, 8000); return; }
    this.rememberTrust();                            // (changed from outside: what it can do may be another list now)
    const i = M.st.screens.findIndex(s => s.data.name === cur);
    if (i >= 0) M.st.cur = i;
    if (wasArchive) M.st.dirty = true;
    await this.loadLocal();
    this.refresh();
    if (view && Panels.showView) Panels.showView(view);
    await this.takeStamp();
    this.toast('The project was changed outside the designer: loaded again', 4000);
  },

  // Put the Japanese font that comes with the designer into the project (assets/fonts/) and
  // make it the project's font. The project must have a folder: it is saved first.
  async addBundledFont(which) {
    const st = M.st;
    if (!st.project) return false;
    if (!st.path && !(await this.save(false))) return false;
    const r = await host.addFont(st.dir, which || 'ja');
    if (!r || !r.ok) { this.toast(I18N.t('failed: ' + (r && r.error)), 6000); return false; }
    M.mutate(() => { st.project.font = Object.assign({}, st.project.font, { file: r.rel }); });
    this.toast(I18N.f('font added: {0}', r.rel), 4000);
    return true;
  },

  // Put the preset icons that come with the designer into the project (assets/icons/<size>/<name>.png).
  async addBundledIcons() {
    const st = M.st;
    if (!st.project) return false;
    if (!st.path && !(await this.save(false))) return false;
    const r = await host.addIcons(st.dir);
    if (!r || !r.ok) { this.toast(I18N.t('failed: ' + (r && r.error)), 6000); return false; }
    this.toast(I18N.f('icons added: {0}', r.rel + '/<size>/<name>.png'), 4000);
    return true;
  },

  // ---- recently used projects (kept in the designer's settings on this PC)
  recent: [],
  remember(path) {
    if (!path) return;
    const same = p => p.replace(/\\/g, '/').toLowerCase() === path.replace(/\\/g, '/').toLowerCase();
    this.recent = [path].concat(this.recent.filter(p => !same(p))).slice(0, 10);
    host.settings({ recent: this.recent });
  },
  recentDialog() {
    const body = U.el('div', { class: 'recent' });
    let close = null;
    if (!this.recent.length) body.append(U.el('div', { class: 'hint' }, 'No project was opened yet.'));
    for (const p of this.recent) {
      body.append(U.el('div', { class: 'item', onclick: async () => { if (!(await this.confirmDiscard())) return; close(); await this.open(p); } },
        U.el('div', null, U.basename(/project\.json$/i.test(p) ? U.dirname(p) : p)), U.el('div', { class: 'where' }, p)));
    }
    close = this.modal({ title: 'Recent projects', body, buttons: [{ label: 'Close' }] });
  },
  async save(as) {
    const st = M.st;
    if (!st.project) return false;
    if (!st.path || as) {
      // one file by default (<name>.hmlproj); a project that is a folder stays one unless the
      // other form is picked in the dialog
      const suggested = (st.path && !st.archive) ? 'project.json' : (st.path ? U.basename(st.path) : U.safeName(st.project.title, 'project') + '.hmlproj');
      let p = await host.saveDialog(suggested, st.path ? U.dirname(st.path) : '');
      if (!p) return false;
      const from = st.dir;
      let dir, name;
      if (U.isProjectFile(p)) {
        const a = await host.archiveDir(p, true);                 // its working folder on this PC
        if (!a || !a.ok) { this.toast(I18N.t('save failed: ' + (a && a.error)), 6000); return false; }
        dir = a.dir; name = a.name;
      } else {
        p = await this.ownFolder(p);
        if (!p) return false;
        dir = U.dirname(p); name = U.basename(dir);
      }
      // the project moves: its images and other files come along
      if (from) {
        const c = await host.copyProjectFiles(from, dir);
        if (!c || !c.ok) { this.toast(I18N.t('save failed: ' + (c && c.error)), 6000); return false; }
      }
      st.path = p; st.dir = dir; st.archive = U.isProjectFile(p); st.name = name;
    }
    const r = await host.writeFiles(st.dir, M.filesToWrite());
    if (!r || !r.ok) { this.toast(I18N.t('save failed: ' + (r && r.error)), 6000); return false; }
    if (st.archive) {
      const z = await host.packProject(st.dir, st.path);
      if (!z || !z.ok) { this.toast(I18N.t('save failed: ' + (z && z.error)), 6000); return false; }
    }
    st.dirty = false;
    if (as) await this.loadLocal();
    this.refresh();
    await this.takeStamp();
    this.toast('saved ' + st.path, 1500);
    this.remember(st.path);
    this.autosave(true);
    return true;
  },
  // A project is its folder (project.json, screens/, assets/), and the folder's name is the
  // project's name on the target. Saving into a folder that already holds other things mixes
  // the two up: offer a folder of its own. Returns the path to save to, or null (cancelled).
  async ownFolder(path) {
    const dir = U.dirname(path);
    const info = await host.folderInfo(dir);
    if (!info || !info.ok || !info.others) return path;
    const base = U.safeName(M.st.project && M.st.project.title, 'hmi-project');
    const name = U.el('input', { type: 'text', value: base, spellcheck: false });
    const body = U.el('div', { class: 'deploy' },
      U.el('div', { class: 'warn' }, 'This folder already contains ' + info.others + ' other item(s): ' + info.names.join(', ') + (info.others > info.names.length ? ', …' : '')),
      U.el('div', { class: 'hint' }, 'A project should have a folder of its own: project.json, screens/ and assets/ are created in it, and its name is the name of the project on the target.'),
      U.el('div', { class: 'row' }, U.el('label', null, 'new folder'), name),
      U.el('div', { class: 'hint' }, 'Letters, digits, . _ - only (it is also used as the folder name on the target).'));
    return new Promise(resolve => {
      let done = false;
      const finish = v => { if (!done) { done = true; resolve(v); } };
      this.modal({ title: 'Save the project in its own folder?', body, buttons: [
        { label: 'Cancel', onclick: () => finish(null) },
        { label: 'Save here anyway', onclick: () => finish(path) },
        { label: 'Create the folder', primary: true, onclick: () => {
          const n = name.value.trim();
          if (!/^[A-Za-z0-9_][A-Za-z0-9_.-]*$/.test(n)) { this.toast('folder name: letters, digits, . _ - (not starting with . or -)'); return false; }
          finish(dir.replace(/[\\/]+$/, '') + '/' + n + '/project.json');
        } }] });
    });
  },
  async pickImage() {
    if (!M.st.dir) { this.toast('save the project first (images are copied into its assets/ folder)'); return null; }
    const r = await host.pickImage(M.st.dir);
    return r && r.ok ? r.rel : null;
  },

  // ---- unsaved work is kept aside, in case the designer is closed or crashes ------
  recKey(path) { return 'hml.recover:' + String(path || '').replace(/\\/g, '/').toLowerCase(); },
  autosave(now) {
    clearTimeout(this._autoTimer);
    const run = () => {
      try {
        const st = M.st, key = this.recKey(st.path);
        if (this._recKey && this._recKey !== key) localStorage.removeItem(this._recKey);
        this._recKey = key;
        if (st.dirty && st.project) localStorage.setItem(key, JSON.stringify({ time: Date.now(), project: st.project, screens: st.screens }));
        else localStorage.removeItem(key);
      } catch (_) { /* no storage, or full: there is just no safety copy */ }
    };
    if (now) run(); else this._autoTimer = setTimeout(run, 1500);
  },
  // called after a project was opened (or at start, without one): offer what was not saved
  async offerRecovery() {
    let rec = null;
    const key = this.recKey(M.st.path);
    try { rec = JSON.parse(localStorage.getItem(key) || 'null'); } catch (_) { rec = null; }
    if (!rec || !rec.project || !Array.isArray(rec.screens) || !rec.screens.length) return;
    // (Esc / closing the box decides nothing: the copy stays and is offered again - it threw the unsaved work away)
    const r = await this.ask(I18N.f('Changes that were not saved were found ({0}). Restore them?', new Date(rec.time).toLocaleString()), 'Restore', 'Discard them', false, null);
    if (r === true) {
      const st = M.st;
      st.project = rec.project; st.screens = rec.screens; st.cur = 0; st.sel = []; st.more = []; st.undo = []; st.redo = []; st.dirty = true;
      this.doRefresh();
    } else if (r === false) { try { localStorage.removeItem(key); } catch (_) {} }
  },

  // ---- what changed: this project as saved, against an older version of it ----------------
  // target: the options of the deploy dialog - "what it runs now" is offered first; back: reopens that dialog.
  // The screens that changed are shown before / after (rendered by hml_runtime, the places that differ marked), the rest
  // of the changes as a list; "Save record" writes both into one HTML page (a record of what was sent).
  async compareDialog(target, back) {
    const st = M.st;
    if (!st.path) { this.toast(I18N.t('Save the project first'), 3000); return; }
    if (st.dirty && !(await this.save(false))) return;          // (what is compared is the project as saved)
    const sel = U.el('select', { dataset: { fk: 'cmp.source' } });
    if (target && target.host) {
      sel.append(U.el('option', { value: 'device' }, I18N.f('What {0} runs now (asked from the target)', target.host)));
    }
    sel.append(U.el('option', { value: 'git' }, I18N.t('The last commit (Git)')), U.el('option', { value: 'file' }, I18N.t('Another project file …')));
    sel.value = target && target.host ? 'device' : 'git';
    const out = U.el('div', { class: 'cmp-out' });
    let result = null, label = '', seq = 0;            // seq: the newest comparison (an older one that ends later is dropped)
    const shots = [];                                       // for the record: { name, state, why, before, after } (data URLs, marked)
    const load = src => new Promise(res => { if (!src) { res(null); return; } const im = new Image(); im.onload = () => res(im); im.onerror = () => res(null); im.src = src; });
    const canvasOf = im => { const c = U.el('canvas', { class: 'cmp-img' }); if (im) { c.width = im.width; c.height = im.height; c.getContext('2d').drawImage(im, 0, 0); } return c; };
    const mark = (c, boxes) => {
      const g = c.getContext('2d');
      g.lineWidth = 3; g.strokeStyle = '#ff1744';
      for (const b of boxes) g.strokeRect(b.x - 2, b.y - 2, b.w + 4, b.h + 4);
    };
    const draw = async (r, my) => {
      if (my !== seq) return;
      out.innerHTML = ''; shots.length = 0;
      if (!r || !r.ok) { out.append(U.el('div', { class: 'warn' }, I18N.t('Could not compare:') + ' ' + I18N.t((r && r.error) || 'unknown error'))); return; }
      const screens = CMP.screens(r.old, r.new).filter(s => s.state !== 'same');
      const changes = CMP.changes(r.old.project, r.new.project);
      label = r.label;
      out.append(U.el('div', { class: 'hint' }, I18N.f('Before: {0}. After: this project as saved.', I18N.t(r.label))),
        U.el('div', { class: 'hint' }, I18N.f('{0} screen(s) changed, {1} other change(s).', screens.length, changes.length)));
      if (!screens.length && !changes.length) out.append(U.el('div', { class: 'ok' }, I18N.t('Nothing changed.')));
      for (const s of screens) {
        const [bi, ai] = await Promise.all([load(s.old && s.old.image), load(s.new && s.new.image)]);
        if (my !== seq) return;
        const bc = canvasOf(bi), ac = canvasOf(ai);
        if (bi && ai && bi.width === ai.width && bi.height === ai.height) {
          const w = bi.width, h = bi.height;
          const boxes = CMP.boxes(bc.getContext('2d').getImageData(0, 0, w, h).data, ac.getContext('2d').getImageData(0, 0, w, h).data, w, h);
          mark(bc, boxes); mark(ac, boxes);
        }
        const what = s.state === 'added' ? I18N.t('new screen') : s.state === 'removed' ? I18N.t('removed') : s.why.map(x => I18N.t(x)).join(', ');
        out.append(U.el('div', { class: 'cmp-screen', dataset: { screen: s.name } },
          U.el('h4', null, s.name + '  ', U.el('span', { class: 'dim' }, what)),
          U.el('div', { class: 'cmp-pair' },
            U.el('figure', null, U.el('figcaption', null, I18N.t('Before')), bi ? bc : U.el('div', { class: 'dim cmp-none' }, I18N.t('(not there)'))),
            U.el('figure', null, U.el('figcaption', null, I18N.t('After')), ai ? ac : U.el('div', { class: 'dim cmp-none' }, I18N.t('(not there)'))))));
        shots.push({ name: s.name, what, before: bi ? bc.toDataURL('image/png') : '', after: ai ? ac.toDataURL('image/png') : '' });
      }
      if (changes.length) {
        out.append(U.el('h4', null, I18N.t('Other changes')));
        out.append(U.el('table', { class: 'grid cmp-changes' }, U.el('tr', null, ...['area', 'change', 'name', 'what'].map(h => U.el('th', null, I18N.t(h)))),
          ...changes.map(c => U.el('tr', null, U.el('td', null, I18N.t(c.area)), U.el('td', { class: 'cmp-' + c.kind }, I18N.t(c.kind)), U.el('td', null, c.name), U.el('td', { class: 'dim' }, c.detail)))));
      }
      result = { screens: shots, changes };
    };
    const run = async () => {
      let old = { kind: sel.value };
      if (sel.value === 'device') old = Object.assign({}, target, { kind: 'device', project: M.runPath(), name: st.name });
      if (sel.value === 'file') {
        const p = await host.openDialog('project', U.dirname(st.path || ''));
        if (!p) return;
        old = { kind: 'file', path: p };
      }
      const my = ++seq;
      out.innerHTML = '';
      out.append(U.el('div', { class: 'hint' }, I18N.t('Rendering both versions …')));
      result = null;
      const r = await host.compare({ project: M.runPath(), old });
      await draw(r, my);
    };
    const esc = s => String(s).replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]);
    const record = async () => {
      if (!result) { this.toast(I18N.t('Compare first'), 2500); return; }
      const now = new Date(), two = n => String(n).padStart(2, '0');
      const stamp = now.getFullYear() + two(now.getMonth() + 1) + two(now.getDate()) + '-' + two(now.getHours()) + two(now.getMinutes());   // (local time)
      const title = I18N.f('Deploy record: {0}', st.name || U.basename(U.dirname(st.path)));
      const html = '<!doctype html><html><head><meta charset="utf-8"><title>' + esc(title) + '</title><style>'
        + 'body{font-family:system-ui,sans-serif;margin:24px;color:#222}h1{font-size:20px}h2{font-size:16px;margin-top:28px}'
        + '.pair{display:flex;gap:16px;flex-wrap:wrap}figure{margin:0}figcaption{font-size:12px;color:#666}img{max-width:46vw;border:1px solid #ccc}'
        + 'table{border-collapse:collapse}td,th{border:1px solid #ccc;padding:3px 8px;font-size:13px;text-align:left}.meta td:first-child{color:#666}</style></head><body>'
        + '<h1>' + esc(title) + '</h1><table class="meta">'
        + '<tr><td>' + esc(I18N.t('date')) + '</td><td>' + esc(now.toLocaleString()) + '</td></tr>'
        + '<tr><td>' + esc(I18N.t('project')) + '</td><td>' + esc(st.path) + '</td></tr>'
        + (target && target.host ? '<tr><td>' + esc(I18N.t('target')) + '</td><td>' + esc(target.host) + '</td></tr>' : '')
        + '<tr><td>' + esc(I18N.t('Before')) + '</td><td>' + esc(I18N.t(label)) + '</td></tr>'
        + '<tr><td>' + esc(I18N.t('approved by')) + '</td><td>&nbsp;</td></tr></table>'
        + (result.screens.length ? '' : '<p>' + esc(I18N.t('No screen changed.')) + '</p>')
        + result.screens.map(s => '<h2>' + esc(s.name) + ' <small>' + esc(s.what) + '</small></h2><div class="pair">'
          + '<figure><figcaption>' + esc(I18N.t('Before')) + '</figcaption>' + (s.before ? '<img src="' + s.before + '">' : esc(I18N.t('(not there)'))) + '</figure>'
          + '<figure><figcaption>' + esc(I18N.t('After')) + '</figcaption>' + (s.after ? '<img src="' + s.after + '">' : esc(I18N.t('(not there)'))) + '</figure></div>').join('')
        + (result.changes.length ? '<h2>' + esc(I18N.t('Other changes')) + '</h2><table><tr><th>' + ['area', 'change', 'name', 'what'].map(h => esc(I18N.t(h))).join('</th><th>') + '</th></tr>'
          + result.changes.map(c => '<tr><td>' + esc(I18N.t(c.area)) + '</td><td>' + esc(I18N.t(c.kind)) + '</td><td>' + esc(c.name) + '</td><td>' + esc(c.detail) + '</td></tr>').join('') + '</table>' : '')
        + '</body></html>\n';
      const r = await host.saveRecord('deploy-record-' + stamp + '.html', html);
      if (r && r.ok) this.toast(I18N.f('Saved: {0}', r.path), 4000);
      else if (r && r.error && r.error !== 'cancelled') this.toast(r.error, 4000);
    };
    const body = U.el('div', { class: 'cmp' }, U.el('div', { class: 'row' }, U.el('label', null, I18N.t('before')), sel), out);
    sel.addEventListener('change', () => run());
    this.modal({ title: 'What changed', body, buttons: [
      { label: 'Close', onclick: () => { if (back) setTimeout(back, 0); } },
      { label: 'Save record …', onclick: () => { record(); return false; } },
      { label: 'Compare', primary: true, onclick: () => { run(); return false; } }] });
    run();
  },
});
