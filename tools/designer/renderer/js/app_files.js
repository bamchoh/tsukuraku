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
  // A question with the answers named: buttons = [{ label, value, primary, danger }] (shown in this order). Resolves
  // the value of the button; Esc / closing the box resolves `dismissed`.
  choose(title, text, buttons, dismissed) {
    return new Promise(resolve => {
      let done = false;
      const answer = v => { if (!done) { done = true; resolve(v); } };
      this.modal({ title, body: U.el('div', { class: 'ask-text' }, text), onDismiss: () => answer(dismissed),
        buttons: buttons.map(b => ({ label: b.label, primary: !!b.primary, danger: !!b.danger, onclick: () => answer(b.value) })) });
    });
  },
  async confirmDiscard() {
    if (!M.st.dirty) return true;
    if (!(await this.ask('The project has changes that are not saved. Discard them?', 'Discard the changes', 'Keep editing', true))) return false;
    M.st.dirty = false; this.typed.clear(); this.autosave(true);   // thrown away on purpose: no safety copy
    return true;
  },
  // The close button of the window: the host holds the window and asks here first (hml_closeAck says the page is alive;
  // without it the host closes after a moment, so that a broken page cannot keep the window open).
  async closeRequested() {
    host.closeAck();
    if (!M.st.dirty) { this.typed.clear(); this.autosave(true); host.quit(); return; }
    const choice = await new Promise(resolve => {
      this.modal({ title: 'Close the designer', body: U.el('div', { class: 'ask-text' }, I18N.t('The project has changes that are not saved.')),
        onDismiss: () => resolve('cancel'), buttons: [
          { label: 'Cancel', onclick: () => resolve('cancel') },
          { label: 'Close without saving', danger: true, onclick: () => resolve('discard') },
          { label: 'Save and close', primary: true, onclick: () => resolve('save') }] });
    });
    if (choice === 'cancel') return;
    if (choice === 'save' && !(await this.save(false))) return;     // (not saved - a name not given: stay)
    if (choice === 'discard') { M.st.dirty = false; this.typed.clear(); this.autosave(true); }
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
    this.base = M.baseMark();
    // (the copy of unsaved work of this project is not touched before it was offered: the project is "not changed"
    // now, and a copy that is written a moment after a change would take that for "nothing to keep")
    this._recAsking = true;
    try {
      this.rememberTrust();
      await this.loadLocal();
      this.remember(path);
      const lock = await host.projectLock(this.recKey(path));
      this.second = !!(lock && lock.ok && lock.other);
      await this.takeStamp();
      this.doRefresh();                                  // (what the boxes below are about is what is seen behind them)
      await this.openNotices(r, this.second);
      await this.offerRecovery();
    } finally { this._recAsking = false; }
    this.refresh();
    setTimeout(() => this.zoomFit(), 50);
  },
  // What the user has to know about the project that was just opened, before working on it (each was silent:
  // review 5, FR3 / FR13 / FR22): a Save that was stopped in the middle, screen files that could not be read, another
  // designer that has the same project open.
  openNoticeTexts(r, other) {
    const out = [];
    if (r && r.interrupted === 'completed') out.push(I18N.t('The last Save of this project was stopped in the middle (the designer or the PC stopped). Everything had been written already: the Save was completed now.'));
    if (r && r.interrupted === 'discarded') out.push(I18N.t('The last Save of this project was stopped in the middle (the designer or the PC stopped) before everything was written. The files are as they were before that Save.'));
    if (r && r.interrupted === 'failed') out.push(I18N.t('The last Save of this project was stopped in the middle, and it cannot be completed now (a file is in use by another program?). Close the other program and open the project again.'));
    const unread = M.st.screens.filter(s => s.unread);
    if (unread.length) out.push(I18N.t('These screen files could not be read. They are shown as empty screens; Save asks before it writes over them. If you have a copy of the files (a backup, Git), close the project, put them back and open it again.')
      + '\n' + unread.map(s => '  ' + s.file + '  (' + this.unreadWhy(s.unread) + ')').join('\n'));
    const big = [];
    for (const [file, text] of [['project.json', r && r.project]].concat(((r && r.screens) || []).filter(s => s && s.file).map(s => [s.file, s.text])))
      for (const n of U.unsafeNumbers(text)) big.push('  ' + file + ': ' + n + ' -> ' + String(Number(n)));
    if (big.length) out.push(I18N.t('These whole numbers have more digits than the designer keeps exactly (about 15). They are read rounded, and a Save writes the rounded number:') + '\n' + big.slice(0, 10).join('\n'));
    if (other) out.push(I18N.t('This project is open in another designer window as well. The one that saves last writes over the Save of the other: work in one window only.'));
    return out;
  },
  unreadWhy(why) { return /^broken: /.test(why) ? I18N.t('not valid JSON') + ': ' + why.slice(8) : I18N.t(why === 'empty' ? 'the file is empty' : 'the file is missing'); },
  async openNotices(r, other) {
    const texts = this.openNoticeTexts(r, other);
    if (!texts.length) return;
    await this.choose('About this project', texts.join('\n\n'), [{ label: 'OK', value: true, primary: true }], true);
  },

  // ---- changes made to the project's files from outside -------------------------------
  stamp: null, checking: null,
  async readStamp() {
    const st = M.st;
    if (!st.path || !st.dir) return null;
    const r = await host.projectStamp(st.dir, M.screenFiles());
    return r && r.ok ? r.stamp : null;
  },
  // The files that are not what they were: changed or gone since `before`, or there now although the designer has
  // not written them (a screen added here whose file another program made meanwhile). A screen added or removed
  // here is no change of the files.
  stampChanged(before, now) {
    const map = s => new Map(String(s || '').split(';').filter(Boolean).map(e => { const i = e.indexOf(':'); return [e.slice(0, i), e.slice(i + 1)]; }));
    const a = map(before), out = [];
    for (const [rel, sig] of map(now)) if (a.has(rel) ? a.get(rel) !== sig : sig !== '-') out.push(rel);
    return out;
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
      if (now === null || !this.stampChanged(this.stamp, now).length) return;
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
    // (strict: a screen file that is empty or cut - the other program may be in the middle of writing it - is not taken)
    try { M.loadFromHost(r, { strict: true }); } catch (e) { this.toast('The files were changed, but cannot be read: ' + e.message, 8000); return; }
    this.base = M.baseMark();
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
      this.stamp = null;                                  // (another place: nothing was read there)
      const lock = await host.projectLock(this.recKey(p));
      this.second = !!(lock && lock.ok && lock.other);
    }
    // The files are looked at now, not only every few seconds: a file another program changed after the designer
    // read it was written over without a word when the Save came before the next look (review 5, FR13).
    if (this.stamp !== null) {
      const now = await this.readStamp(), changed = now === null ? [] : this.stampChanged(this.stamp, now);
      if (changed.length) {
        const a = await this.choose('The project was changed outside the designer',
          I18N.t('These files were changed by another program after the designer read them. Saving writes the project as it is here over them; loading the files discards the changes made here.') + '\n' + changed.map(f => '  ' + f).join('\n'),
          [{ label: 'Cancel', value: 'cancel' }, { label: 'Load the files', value: 'load' }, { label: 'Save over them', value: 'save', danger: true }], 'cancel');
        if (a === 'load') { this.stamp = now; await this.reloadFromDisk(); }
        if (a !== 'save') return false;
      }
    }
    // Screens whose files could not be read are empty screens here: their files are not written over without asking.
    let skip = null;
    const unread = st.screens.filter(s => s.unread);
    if (unread.length) {
      const a = await this.choose('Screen files that could not be read',
        I18N.t('These screen files could not be read when the project was opened; here they are empty screens (and what was added to them since). Writing them replaces what is in the files now.') + '\n' + unread.map(s => '  ' + s.file + '  (' + this.unreadWhy(s.unread) + ')').join('\n'),
        [{ label: 'Cancel', value: 'cancel' }, { label: 'Save, but leave these files alone', value: 'skip', primary: true }, { label: 'Write them too', value: 'write', danger: true }], 'cancel');
      if (a === 'cancel') return false;
      if (a === 'skip') skip = new Set(unread.map(s => s.file));
      else for (const s of unread) delete s.unread;
    }
    const r = await host.writeFiles(st.dir, M.filesToWrite(skip));
    if (!r || !r.ok) { this.toast(I18N.t('save failed: ' + (r && r.error)), 6000); return false; }
    if (st.archive) {
      const z = await host.packProject(st.dir, st.path);
      if (!z || !z.ok) { this.toast(I18N.t('save failed: ' + (z && z.error)), 6000); return false; }
    }
    st.dirty = false;
    this.base = M.baseMark();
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
  // One copy per project (by its path; a project that has no file yet: one for all). It holds the project and its
  // screens as they are in the designer, what is being typed into a field and is not in the project yet, and which
  // files it was made on. It is written a moment after a change - and while changes go on without a pause, every few
  // seconds all the same (review 5, FR4: every change put the copy off again, so that somebody who worked without a
  // pause had none).
  AUTOSAVE_MS: 1000,            // after the last change
  AUTOSAVE_MAX_MS: 3000,        // after the first change that is not in the copy yet, whatever comes after it
  base: '',                     // M.baseMark() of the project as it is in the files (loaded / saved)
  recKey(path) { return 'hml.recover:' + String(path || '').replace(/\\/g, '/').toLowerCase(); },
  // The copy of this designer. A second designer on the same project (it was told so) has a copy of its own: the
  // one of the first is not its to offer, to write over or to remove.
  second: false,
  recSlot() { return this.recKey(M.st.path) + (this.second && M.st.path ? '#second' : ''); },
  // Where the copies are: files of the host (<settings>/recovery, replaced in one step). The browser's storage of
  // the page - where they were up to 0.9.0 - is read for a copy made by an older version, and used when there is no host.
  recStore: {
    local: false,
    async call(op, key, text) {
      if (!this.local) {
        const r = await host.call('hml_recovery', op, key, text || '');
        if (r && (r.ok || !/host function missing/.test(String(r.error || '')))) {
          try {
            if (op === 'read' && r.ok && r.text == null) r.text = localStorage.getItem(key);          // (an older version's)
            if (op === 'remove' || op === 'later' || op === 'write') localStorage.removeItem(key);
          } catch (_) { /* no storage */ }
          return r;
        }
        this.local = true;
      }
      try {
        const later = key + '#later';
        if (op === 'read') return { ok: true, text: localStorage.getItem(key), later: localStorage.getItem(later) };
        if (op === 'write') localStorage.setItem(key, text);
        if (op === 'remove') localStorage.removeItem(key);
        if (op === 'remove-later') localStorage.removeItem(later);
        if (op === 'later') { const v = localStorage.getItem(key); if (v !== null) { localStorage.setItem(later, v); localStorage.removeItem(key); } }
        return { ok: true };
      } catch (e) { return { ok: false, error: String(e) }; }
    },
  },
  // What is typed into a field and not taken into the project yet (most fields take their text when they are left).
  // It goes into the copy with the name of its field (review 5, FR5: Lua typed for minutes was not in the copy).
  typed: new Map(),             // element -> true: got input since it was last taken ("change")
  watchTyping() {
    document.addEventListener('input', e => {
      const f = e.target;
      if (!f || !/^(INPUT|TEXTAREA)$/.test(f.tagName) || f.type === 'search' || (f.dataset && f.dataset.fk === 'tagfilter')) return;    // (a filter is no work)
      this.autosave();                // (a field that shows its value at once - a number, a colour, the code of a script - has changed the project)
      // (a password is not kept in a copy)
      if (!/^(checkbox|radio|color|range|file|password|button|submit)$/.test(f.type)) this.typed.set(f, true);
    }, true);
    // taken by its field ("change"), or left as it was: nothing is being typed there any more
    document.addEventListener('change', e => { this.typed.delete(e.target); }, true);
    document.addEventListener('focusout', e => { const f = e.target; setTimeout(() => this.typed.delete(f), 0); }, true);
  },
  fieldName(f) {
    const row = f.closest('.row, label, td, .drv-fields > *'), label = row && row.querySelector('label');
    const modal = f.closest('#modal') ? document.getElementById('modal-title').textContent : '';
    const name = (label && label.textContent.trim()) || f.title || f.placeholder || (f.dataset && f.dataset.fk) || f.tagName.toLowerCase();
    return (modal ? modal + ': ' : '') + String(name).replace(/\s+/g, ' ').slice(0, 80);
  },
  typing() {
    const out = [];
    for (const f of [...this.typed.keys()]) {
      if (!f.isConnected) { this.typed.delete(f); continue; }
      out.push({ fk: (f.dataset && f.dataset.fk) || '', where: this.fieldName(f), text: String(f.value) });
    }
    return out;
  },
  autosave(now) {
    clearTimeout(this._autoTimer);
    if (now) { this._autoTimer = 0; this._autoFirst = 0; return this.autosaveRun(); }
    const t = Date.now();
    if (!this._autoFirst) this._autoFirst = t;
    const wait = Math.max(0, Math.min(this.AUTOSAVE_MS, this._autoFirst + this.AUTOSAVE_MAX_MS - t));
    this._autoTimer = setTimeout(() => { this._autoTimer = 0; this._autoFirst = 0; this.autosaveRun(); }, wait);
    return null;
  },
  // -> a Promise (the copy is written or removed), or null when there is nothing to do
  autosaveRun() {
    // (a copy that is being offered is not touched: the project is "not changed" while the question is open, and
    // removing its copy then threw away what the user was just asked about)
    if (this._recAsking) return null;
    const st = M.st, key = this.recSlot();
    let before = null;
    if (this._recKey && this._recKey !== key) { before = this.recStore.call('remove', this._recKey); this._recText = undefined; }
    this._recKey = key;
    const typing = this.typing();
    if (!st.project || !(st.dirty || typing.length)) {
      if (this._recText === null) return before;
      this._recText = null;
      return this.recStore.call('remove', key);
    }
    let text;
    try {
      text = JSON.stringify({ path: st.path || '', title: String(st.project.title || ''), base: this.base || '', project: st.project, screens: st.screens, other: st.other || [],
        view: (typeof Panels !== 'undefined' && Panels.view) || 'screen', cur: st.cur, sel: st.sel || [], typing });
    } catch (_) { return before; }
    if (text === this._recText) return before;                   // (nothing new since the copy was written)
    this._recText = text;
    return this.recStore.call('write', key, '{"time":' + Date.now() + ',' + text.slice(1));
  },
  // Is this a copy the designer can show? '' or what is wrong (a copy that is cut or was changed by hand was put
  // into the designer as it was: an empty window, errors at every click - review 5, FR22).
  recProblem(rec) {
    const obj = v => !!v && typeof v === 'object' && !Array.isArray(v);
    if (!obj(rec)) return 'not a copy of a project';
    if (!obj(rec.project)) return 'no project in it';
    for (const k of ['tags', 'drivers', 'scripts']) if (rec.project[k] !== undefined && !Array.isArray(rec.project[k])) return '"' + k + '" is not a list';
    if (!Array.isArray(rec.screens) || !rec.screens.length) return 'no screens in it';
    for (const s of rec.screens) {
      if (!obj(s) || typeof s.file !== 'string' || !s.file || !obj(s.data) || !Array.isArray(s.data.children) || typeof s.data.name !== 'string' || !s.data.name) return 'a screen in it is not a screen';
      if (!s.inline && U.pathLeavesProject(s.file)) return 'a screen file outside the project: ' + s.file;
      const deep = U.widgetDepthProblem(s.data);
      if (deep) return deep;
    }
    return '';
  },
  // called after a project was opened (or at start, without one): offer what was not saved. The copy of now first,
  // then one that was put aside before (Esc on the question: not decided - it was thrown away, FR13).
  async offerRecovery() {
    const key = this.recSlot();
    this._recAsking = true;
    try {
      const r = await this.recStore.call('read', key);
      for (const which of ['text', 'later']) {
        if (!r || r[which] == null) continue;
        if ((await this.offerCopy(key, which, r[which])) === 'restored') break;       // (the other one: asked the next time)
      }
    } finally { this._recAsking = false; this._recText = undefined; }
  },
  // -> 'restored' | 'dropped' | 'kept'
  async offerCopy(key, which, raw) {
    let rec = null;
    try { rec = JSON.parse(raw); } catch (_) { rec = null; }
    const drop = async () => { await this.recStore.call(which === 'later' ? 'remove-later' : 'remove', key); return 'dropped'; };
    const keep = async () => { if (which !== 'later') await this.recStore.call('later', key); return 'kept'; };
    const when = rec && Number.isFinite(rec.time) ? new Date(rec.time).toLocaleString() : '?';
    const where = M.st.path || I18N.t('a project that was never saved');
    const bad = this.recProblem(rec);
    if (bad) {
      const a = await this.choose('Unsaved work', I18N.f('A copy of work that was not saved was found for\n{0}\n(kept {1}), but it is damaged and cannot be restored: {2}', where, when, I18N.t(bad)),
        [{ label: 'Keep the copy', value: 'keep' }, { label: 'Delete the copy', value: 'drop', danger: true }], 'keep');
      return a === 'drop' ? drop() : keep();
    }
    // the copy is what the files hold (a Save that was stopped and completed since): nothing is unsaved
    if (M.st.path && M.baseMark(rec.project, rec.screens, rec.other) === this.base && !(rec.typing || []).length) return drop();
    const title = String(rec.project.title || '');
    const mine = !M.st.path || !rec.base || rec.base === this.base;
    if (mine) {
      // (Esc / closing the box decides nothing: the copy is put aside and offered again the next time)
      const r = await this.ask(I18N.f('Changes that were not saved were found for\n{0}\n(project "{1}", kept {2}). Restore them?', where, title, when), 'Restore', 'Discard them', false, null);
      if (r === null) return keep();
      if (r === false) return drop();
      this.restoreCopy(rec);
    } else {
      // The files at this path are not the ones the copy was made on: they were saved again after it (another
      // designer, an older copy), or another project lies there now. The copy is never put over them (it was:
      // the next Save wrote an old project over a newer one, or over another project - FR13).
      const a = await this.choose('Unsaved work',
        I18N.f('A copy of work that was not saved was found for\n{0}\n(project "{1}", kept {2}). The files there are not the ones it was made on: they were saved again since, or another project ("{3}") is there now. The copy is not put over them. It can be opened as a new project (Save then asks where to put it; images are not copied).', where, title, when, String(M.st.project.title || '')),
        [{ label: 'Discard the copy', value: 'drop', danger: true }, { label: 'Open the copy as a new project', value: 'new', primary: true }], 'keep');
      if (a === 'keep' || a === undefined) return keep();
      if (a === 'drop') return drop();
      this.restoreCopy(rec);
      const st = M.st;
      st.path = null; st.dir = null; st.archive = false; st.name = ''; st.trusted = true;
      this.stamp = null; this.base = ''; this.second = false;
      host.projectLock('');
    }
    // (the copy of now is written again from the project as restored; one that was put aside has done its work)
    this._recAsking = false; this._recText = undefined;
    const w = this.autosave(true);
    if (w) await w;
    if (which === 'later' || !mine) await drop();
    this._recAsking = true;
    return 'restored';
  },
  // Put a copy into the designer: the project and its screens, where the user was, and what was being typed.
  restoreCopy(rec) {
    const st = M.st;
    st.project = rec.project; st.screens = rec.screens; st.other = Array.isArray(rec.other) ? rec.other : [];
    st.cur = Number.isInteger(rec.cur) && rec.cur >= 0 && rec.cur < st.screens.length ? rec.cur : 0;
    st.sel = Array.isArray(rec.sel) && rec.sel.every(Number.isInteger) ? rec.sel : []; st.more = []; st.undo = []; st.redo = []; st.dirty = true;
    if (!M.get(st.sel)) st.sel = [];
    if (typeof rec.view === 'string' && typeof Panels !== 'undefined' && Panels.showView && document.getElementById('view-' + rec.view)) Panels.showView(rec.view);
    this.doRefresh();
    // what was being typed goes back into its field and is taken as if the field had been left; a field that is
    // not there (it was in a dialog) is shown, so that the text can be copied
    const left = [];
    for (const ty of Array.isArray(rec.typing) ? rec.typing : []) {
      if (!ty || typeof ty.text !== 'string') continue;
      let f = null;
      try { f = ty.fk ? document.querySelector('[data-fk="' + CSS.escape(ty.fk) + '"]') : null; } catch (_) { f = null; }
      if (f && /^(INPUT|TEXTAREA)$/.test(f.tagName) && !f.closest('#modal')) {
        if (f.value !== ty.text) { f.value = ty.text; f.dispatchEvent(new Event('input', { bubbles: true })); f.dispatchEvent(new Event('change', { bubbles: true })); }
      } else left.push(ty);
    }
    this.typed.clear();
    if (left.length) {
      const body = U.el('div', { class: 'typed-back' }, U.el('div', { class: 'hint' }, 'This was being typed when the designer stopped, and its field is not open now. Copy what you need.'));
      for (const ty of left) body.append(U.el('div', { class: 'dim' }, String(ty.where || '')), U.el('textarea', { class: 'mono', rows: Math.min(10, Math.max(2, ty.text.split('\n').length)), readOnly: true, value: ty.text, style: { width: '100%' } }));
      setTimeout(() => this.modal({ title: 'What was being typed', body, buttons: [{ label: 'Close' }] }), 0);
    }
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
