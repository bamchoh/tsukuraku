// App, continued: tools over the whole project - tags (rename, where used), the library of
// parts, find and replace, screen size and theme, problems, the "AI" box. Loaded after app.js.
'use strict';

Object.assign(App, {
  // ---- tags: rename with everything that uses the tag, and where it is used ------
  renameTag(i, name) {
    const n = M.renameTag(i, name);
    if (n === -2) { this.toast(I18N.f('Another tag is called "{0}" already: left as it was', String(name).trim()), 3500); this.doRefresh(); return; }
    if (n < 0) { this.toast(I18N.t('A tag name is letters, digits and _ (no dot, no space): left as it was'), 3500); this.doRefresh(); return; }
    if (n) this.toast(I18N.f('{0} place(s) that use the tag were changed with it', n), 2500);
  },
  // (text: name is the id of a text, "@name" in the project)
  usesDialog(name, text) {
    const uses = (text ? M.textUses() : M.tagUses()).get(name) || [];
    const body = U.el('div', { class: 'prob-list' });
    let close = null;
    for (const u of uses) {
      body.append(U.el('div', { class: 'item', onclick: () => { close(); this.gotoProblem(u.loc); } },
        U.el('div', null, this.whereText(u.loc)), U.el('div', { class: 'where' }, I18N.label(u.what))));
    }
    close = this.modal({ title: I18N.f(text ? 'Text "{0}" is used here ({1})' : 'Tag "{0}" is used here ({1})', name, uses.length), body, buttons: [{ label: 'Close' }] });
  },
  // a place in the project, in words: Screen "main" › label "x" / Drivers
  whereText(pr) {
    const scr = pr.screen !== undefined ? M.st.screens[pr.screen] : null;
    if (!scr) return I18N.t({ tags: 'Tags', drivers: 'Drivers', scripts: 'Scripts', logs: 'Logs', users: 'Users', recipes: 'Recipes', texts: 'Texts', project: 'Project' }[pr.view] || '')
      + (pr.view === 'drivers' && pr.index !== undefined ? ' › ' + ((M.st.project.drivers[pr.index] || {}).name || (M.st.project.drivers[pr.index] || {}).type || '')
        : pr.view === 'scripts' && pr.index !== undefined ? ' › ' + ((M.st.project.scripts[pr.index] || {}).name || '')
        : pr.view === 'tags' && pr.index !== undefined ? ' › ' + (((M.st.project.tags || [])[pr.index] || {}).name || '') : '')
      // which alarm, log group, transfer, row of a table ... (M.eachTagRef's loc.item)
      + (typeof pr.item === 'string' && pr.item ? ' › ' + pr.item : '');
    // (a path of the usability check is of the last Save: the widget may be gone since - no name then, no throw)
    let w = scr.data; for (const i of pr.path || []) w = w && (w.children || [])[i];
    if (!pr.path) return I18N.t('Screen') + ' "' + scr.data.name + '"';
    return I18N.t('Screen') + ' "' + scr.data.name + '"' + (pr.path.length && w ? ' › ' + Tree.label(w, false) : '');
  },

  // ---- the library of parts (kept in the settings of the designer) --------------
  library: [],
  async saveLibrary() { await host.settings({ library: this.library }); },
  async addToLibrary() {
    if (!M.selection().length) { this.toast('Select the widgets to keep first.', 2500); return; }
    const first = M.selected() || {};
    const name = await this.prompt('Name of the part', U.safeName(first.id || first.text || first.type || 'part', 'part'));
    if (!name) return;
    const part = M.libraryPartFromSelection(name);
    if (!part) { this.toast('This cannot be kept as a part.', 2500); return; }
    const i = this.library.findIndex(p => p.name === part.name);
    if (i >= 0) { if (!(await this.ask(I18N.f('The library has a part "{0}". Replace it?', part.name), 'Replace the part', 'Keep the old one'))) return; this.library[i] = part; }
    else if (this.library.length >= M.LIBRARY_MAX) { this.toast('The library is full.', 2500); return; }
    else this.library.push(part);
    await this.saveLibrary();
    this.toast(I18N.f('Part "{0}" kept in the library ({1} widget(s))', part.name, part.widgets.length), 2500);
    this.doRefresh();
  },
  useLibraryPart(i) {
    const part = this.library[i];
    if (!part || !M.screen()) return;
    Panels.showView('screen');
    const n = M.pastePart(part);
    if (n) this.toast(I18N.f('{0} widget(s) added from "{1}"', n, part.name), 1500);
  },
  async removeLibraryPart(i) {
    const part = this.library[i];
    if (!part || !(await this.ask(I18N.f('Remove the part "{0}" from the library?', part.name), 'Remove', 'Keep it', true))) return;
    this.library.splice(i, 1);
    await this.saveLibrary();
    this.doRefresh();
  },
  libraryDialog() {
    const ta = U.el('textarea', { id: 'lib-text', rows: 16, spellcheck: false, style: { width: '640px', maxWidth: '80vw' }, value: M.libraryExport(this.library) });
    const out = U.el('div', { id: 'lib-out' });
    const body = U.el('div', null,
      U.el('div', { class: 'hint' }, 'The library as text. Copy it into a file to pass it on; paste the text of a library here and press Import to add its parts (a part with the same name is replaced). It is read as data only.'),
      ta, out);
    this.modal({ title: 'Library: import / export', body, buttons: [
      { label: 'Copy', onclick: () => { ta.select(); try { document.execCommand('copy'); } catch (_) {} return false; } },
      { label: 'Close' },
      { label: 'Import', primary: true, onclick: async () => {
        const r = M.libraryImport(ta.value, this.library);
        out.innerHTML = '';
        if (!r.added && !r.replaced) { out.append(U.el('div', { class: 'warn' }, I18N.t('Nothing was imported:')), U.el('pre', null, (r.errors.length ? r.errors : ['no parts']).join('\n'))); return false; }
        this.library = r.parts;
        await this.saveLibrary();
        this.doRefresh();
        const more = r.errors.concat(r.dropped.map(d => 'left out - ' + d));
        if (more.length) { out.append(U.el('div', { class: 'warn' }, I18N.f('{0} part(s) added, {1} replaced. Not everything was taken:', r.added, r.replaced)), U.el('pre', null, more.slice(0, 50).join('\n'))); return false; }
        this.toast(I18N.f('{0} part(s) added, {1} replaced', r.added, r.replaced), 2500);
      } }] });
  },

  // ---- find and replace: tag names and texts ---------------------------------
  // The list under the fields is what will change; nothing changes before "Replace".
  replaceDialog(preset) {
    if (!M.st.project) return;
    const opt = Object.assign({ what: 'tags', find: '', replace: '', whole: false, matchCase: true, scope: 'screen', createTags: false, definitions: false }, preset);
    const sel = (id, options, v) => { const s = U.el('select', { id }); for (const [val, text] of options) s.append(U.el('option', { value: val, selected: val === v }, I18N.t(text))); return s; };
    const chk = (id, text, v) => { const box = U.el('input', { type: 'checkbox', id, checked: !!v }); const l = U.el('label', { class: 'rep-chk' }, box, ' ' + I18N.t(text)); l.box = box; return l; };
    const what = sel('rep-what', [['tags', 'Tag names'], ['texts', 'Words shown']], opt.what);
    const scope = sel('rep-scope', [['screen', 'This screen'], ['screens', 'All screens'], ['project', 'The whole project']], opt.scope);
    const find = U.el('input', { type: 'text', id: 'rep-find', value: opt.find, placeholder: 'Find' });
    const repl = U.el('input', { type: 'text', id: 'rep-with', value: opt.replace, placeholder: 'Replace with' });
    const whole = chk('rep-whole', 'Only the whole name / text', opt.whole), mcase = chk('rep-case', 'Match case', opt.matchCase);
    const create = chk('rep-create', 'Make the tags the new names need (copies of the old ones)', opt.createTags);
    const defs = chk('rep-defs', 'Rename in the tag list too', opt.definitions);
    const count = U.el('div', { id: 'rep-count', class: 'rep-count' }), list = U.el('div', { id: 'rep-list', class: 'prob-list' });
    const read = () => ({ what: what.value, find: find.value, replace: repl.value, scope: scope.value, whole: whole.box.checked, matchCase: mcase.box.checked,
                          createTags: what.value === 'tags' && create.box.checked, definitions: what.value === 'tags' && scope.value === 'project' && defs.box.checked });
    const show = () => {
      const o = read();
      create.hidden = o.what !== 'tags';
      defs.hidden = o.what !== 'tags' || o.scope !== 'project';
      const plan = M.replacePlan(o);
      count.textContent = !o.find ? I18N.t('Type what to find. The places that will change are listed here first.') : I18N.f('{0} place(s) will change', plan.length);
      list.innerHTML = '';
      // (what the user wrote is shown as text, never as markup)
      for (const c of plan.slice(0, 300))
        list.append(U.el('div', { class: 'item rep-item' }, U.el('div', null, U.el('span', { class: 'rep-old' }, c.before), ' → ', U.el('span', { class: 'rep-new' }, c.after)),
          U.el('div', { class: 'where' }, this.whereText(c.loc) + (c.what ? ' · ' + I18N.label(c.what) : ''))));
      if (plan.length > 300) list.append(U.el('div', { class: 'rep-count' }, I18N.f('... and {0} more', plan.length - 300)));
    };
    for (const e of [what, scope, find, repl]) { e.oninput = show; e.onchange = show; }
    for (const e of [whole, mcase, create, defs]) e.box.onchange = show;
    const body = U.el('div', { class: 'replace-dlg' }, U.el('div', { class: 'rep-line' }, what, scope), U.el('div', { class: 'rep-line' }, find, U.el('span', null, '→'), repl),
      U.el('div', { class: 'rep-line' }, whole, mcase), create, defs, count, list);
    this.modal({ title: 'Find and replace', body, buttons: [{ label: 'Close' }, { label: 'Replace', primary: true, noEnter: true, onclick: () => {
      const o = read();
      if (!M.replacePlan(o).length) { this.toast('Nothing to replace.', 2000); return false; }
      const r = M.replaceApply(o);
      setTimeout(() => this.replaceResult(r), 0);          // (after this dialog is closed)
    } }] });
    show();
  },
  // What a replacement did. New problems are shown at once, with the way back.
  replaceResult(r) {
    const msg = I18N.f('{0} place(s) changed', r.changed) + (r.created ? ' · ' + I18N.f('{0} tag(s) made', r.created) : '') + (r.skipped ? ' · ' + I18N.f('{0} left as they were', r.skipped) : '');
    if (!r.newProblems.length) { this.toast(msg, 4000); return; }
    const body = U.el('div', null, U.el('div', { class: 'rep-count' }, msg), U.el('div', { class: 'prob-list', id: 'rep-problems' },
      ...r.newProblems.slice(0, 200).map(pr => U.el('div', { class: 'item' }, U.el('div', null, I18N.t(pr.text)), U.el('div', { class: 'where' }, this.whereText(pr))))));
    this.modal({ title: I18N.f('Replaced - but there are {0} new problem(s)', r.newProblems.length), body,
                 buttons: [{ label: 'Undo the replacement', onclick: () => { M.undo(); this.toast('Undone.', 2000); } }, { label: 'Keep the replacement', primary: true, cancel: true }] });
  },
  // The whole project for a display of another size.
  resizeDialog() {
    if (!M.st.project) return;
    const d = M.display();
    const w = U.el('input', { type: 'number', id: 'size-w', value: d.w, min: 64, max: 8192 }), h = U.el('input', { type: 'number', id: 'size-h', value: d.h, min: 64, max: 8192 });
    const body = U.el('div', null, U.el('div', { class: 'rep-line' }, w, U.el('span', null, '×'), h),
      U.el('div', { class: 'hint' }, 'Every screen is scaled: positions, sizes, spacings; fonts become the nearest size there is. Sizes in % stay. Look at the screens afterwards - texts may need another font. One step that can be undone.'));
    this.modal({ title: I18N.f('Convert the project to another display size (now {0} × {1})', d.w, d.h), body, buttons: [{ label: 'Cancel' }, { label: 'Convert', primary: true, noEnter: true, onclick: () => {
      if (!M.resizeProject(Number(w.value), Number(h.value))) { this.toast('Give another size (64 to 8192).', 2500); return false; }
      this.toast(I18N.f('{0} screen(s) converted', M.st.screens.length), 3000);
    } }] });
  },

  // The colours written on the screens, for the other theme (dark <-> light).
  themeDialog() {
    if (!M.st.project) return;
    const dark = !(M.st.project.theme && M.st.project.theme.dark === false);
    const body = U.el('div', null, U.el('div', { class: 'hint' }, 'Every colour written on the screens is turned over in lightness and keeps its hue: dark panels become light, white text dark. Colours that stand out (a green lamp, a red button) stay. The theme switches too. Look at the screens afterwards; Undo takes it back.'));
    this.modal({ title: dark ? 'Convert the project to a light theme' : 'Convert the project to a dark theme', body, buttons: [{ label: 'Cancel' }, { label: 'Convert', primary: true, noEnter: true, onclick: () => {
      const n = M.convertTheme(!dark);
      this.toast(I18N.f('{0} colour(s) changed', n || 0), 3000);
    } }] });
  },

  // ---- the usability check (#368): hml_runtime --check --usability on the saved project ------------------------
  // usab.on: the switch (kept per project on this PC); items: the last answer; at: when it was asked; error: why none.
  usab: { on: false, items: [], at: null, error: '', busy: false, seq: 0, project: null },
  usabilityKey() { return 'hml.usability:' + (M.st.dir || ''); },
  usabilityItems() { const u = this.usab; return u.on && u.project === M.st.dir ? u.items : []; },
  usabilityToggle(on) {
    const u = this.usab;
    u.on = on === undefined ? !u.on : !!on;
    try { localStorage.setItem(this.usabilityKey(), u.on ? '1' : ''); } catch (e) { /* (a PC without storage: not kept) */ }
    if (u.on) this.usabilityRun(); else { u.items = []; u.error = ''; this.usabilityShow(); Canvas.render(); }
  },
  // A project was opened: the switch as it was left for it.
  usabilityOpened() {
    let on = false;
    try { on = localStorage.getItem(this.usabilityKey()) === '1'; } catch (e) { on = false; }
    this.usab.items = []; this.usab.project = M.st.dir; this.usab.error = '';
    this.usab.on = on && !!this.info.runtime;
    if (this.usab.on) this.usabilityRun(); else this.usabilityShow();
  },
  async usabilityRun() {
    const u = this.usab;
    if (!u.on) return;
    const p = M.runPath();
    if (!p || !M.st.path) { u.items = []; u.error = 'Save the project first: the check reads the saved files'; this.usabilityShow(); Canvas.render(); return; }
    const seq = ++u.seq;
    u.busy = true;
    this.usabilityShow();
    const r = await host.usability(p);
    if (seq !== u.seq || !u.on) return;                         // (a newer run, or switched off meanwhile)
    u.busy = false;
    if (r && r.stale) return;
    if (!r || !r.ok) {
      u.items = []; u.error = (r && r.error) || 'no answer';
      this.toast(I18N.t('Usability check') + ': ' + I18N.t(u.error), 4000);
      this.usabilityToggle(false);
      return;
    }
    u.items = Array.isArray(r.items) ? r.items : []; u.error = ''; u.at = new Date(); u.project = M.st.dir; u.limits = r.limits || null;
    this.usabilityShow();
    Canvas.render();
  },
  // The switch: on / off, how many found, as of when (and "not up to date" while there are unsaved changes).
  usabilityShow() {
    const b = document.getElementById('b-usability'), u = this.usab;
    if (!b) return;
    b.classList.toggle('on', u.on);
    b.classList.toggle('old', u.on && !!M.st.dirty);
    const n = this.usabilityItems().length;
    b.textContent = u.on ? (u.busy ? I18N.t('Checking…') : I18N.f('Usability: {0}', n)) : I18N.t('Check usability');
    const at = u.at ? u.at.toLocaleTimeString() : '';
    if (!this.info.runtime) return;                               // (the title says why it cannot be pressed: toolbar())
    b.title = !u.on ? I18N.t('Check usability: mark where the screens are hard to press or to read (hml_runtime checks the saved project)')
      : M.st.dirty ? I18N.f('Not up to date: as of the last Save ({0}) - Save to check again. Click: off', at)
      : I18N.f('{0} found, as of {1}. The list: the problems at the bottom. Click: off', n, at)
        // (the marks are on the canvas of their screen: say which, a screen without any shows none)
        + (n ? '\n' + I18N.f('On the screens: {0}', [...new Set(this.usabilityItems().map(i => i.screen))].join(', ')) : '');
  },
  // The items of the check as entries of the problem list: screen (index) and path (array) for gotoProblem.
  usabilityEntries() {
    return this.usabilityItems().map(it => {
      const i = M.st.screens.findIndex(s => s.data.name === it.screen);
      const path = String(it.path || '').split('/children/').filter(x => x !== '').map(Number);
      return { text: it.text, usability: true, rule: it.rule, widget: it.widget, screen: i >= 0 ? i : undefined, path: path.length ? path : null, lang: it.lang };
    });
  },

  // ---- problems: what will not work on the device (App.problems: app.js) ------
  problemsDialog() {
    const problems = this.problems, list = problems.concat(this.advice), usab = this.usabilityEntries();
    if (!list.length && !usab.length) return;
    const body = U.el('div', { class: 'prob-list' });
    let close = null;
    // (the defined tag a misspelled name means: looked for here, once per name, not in problems() - it runs after every edit)
    const closeTags = new Map(), closeTag = n => { if (!closeTags.has(n)) closeTags.set(n, M.closeTag(n)); return closeTags.get(n); };
    for (const pr of list) {
      const where = this.whereText(pr);
      // (a tag that is used but not defined: made here, without going to the Tags tab)
      const add = pr.addTag ? U.el('button', { class: 'mini', onclick: e => { e.stopPropagation(); close(); M.addNamedTag(pr.addTag.name, pr.addTag.type);
        this.toast(I18N.f(pr.addTag.mapped ? 'Tag "{0}" was added ({1}), connected by its row in the Drivers tab' : 'Tag "{0}" was added ({1}). To connect it to a device, map it in the Drivers tab', pr.addTag.name, pr.addTag.type), 4000); } }, I18N.f('Add tag "{0}"', pr.addTag.name)) : null;
      // (a misspelled name: the tag it is close to, first - "Add tag" made a second tag that never changes. round 6, H4)
      const to = pr.useTag ? closeTag(pr.useTag.from) : '';
      const use = to ? U.el('button', { class: 'mini', onclick: e => { e.stopPropagation(); close();
        if (M.useTagAt(Object.assign({ to }, pr.useTag))) this.toast(I18N.f('"{0}" was changed to the tag "{1}" (Undo puts it back)', pr.useTag.from, to), 4000);
        else this.toast(I18N.t('Nothing was changed: the project changed since'), 3000); } }, I18N.f('Use "{0}"', to)) : null;
      // (a Modbus driver without write_ranges: the ranges its map writes, one click - M.writeRangesFromMap)
      const fill = pr.writeRangesFrom !== undefined ? U.el('button', { class: 'mini', onclick: e => { e.stopPropagation(); close();
        const list = M.fillWriteRanges(pr.writeRangesFrom);
        this.toast(I18N.f('write_ranges is now {0}. Add a range in the Drivers tab when the HMI writes more', list.join(', ')), 5000); } }, I18N.t('Make write_ranges from the map')) : null;
      body.append(U.el('div', { class: 'item' + (pr.advice ? ' advice' : ''), onclick: () => { close(); this.gotoProblem(pr); } },
        U.el('div', null, pr.advice ? I18N.t('Advice') + ': ' : null, I18N.t(pr.text)), U.el('div', { class: 'where' }, where, use ? ' ' : null, use, add ? ' ' : null, add, fill ? ' ' : null, fill)));
    }
    // (the usability check, while it is on: by widget, dangerous ones first - the order of the runtime)
    if (usab.length) {
      body.append(U.el('div', { class: 'usab-head' }, I18N.f('Usability ({0})', usab.length)));
      for (const pr of usab)
        body.append(U.el('div', { class: 'item advice usab', onclick: () => { close(); this.gotoProblem(pr); } },
          // (where: the screen and the widget as the tree names it - its JSON path "/children/2" said little. Not while
          // there are changes the check has not seen: its paths are of the last Save, another widget may be there now)
          U.el('div', null, I18N.t(pr.text)), U.el('div', { class: 'where' }, pr.screen !== undefined && pr.path && !M.st.dirty ? this.whereText(pr)
            : (pr.screen !== undefined ? M.st.screens[pr.screen].data.name + ': ' : '') + I18N.t(pr.widget))));
    }
    // (advice: it works on the device, and may not be what was meant - after the problems)
    close = this.modal({ title: problems.length ? I18N.f('Problems ({0})', problems.length) : list.length ? I18N.f('Advice ({0})', list.length) : I18N.f('Usability ({0})', usab.length), body, buttons: [{ label: 'Close' }] });
  },
  gotoProblem(pr) {
    if (pr.screen !== undefined) {
      Panels.showView('screen');
      M.st.cur = pr.screen; M.st.sel = pr.path; M.st.more = [];
    } else if (pr.view === 'project') {
      Panels.showView('project');
    } else {
      if (pr.view === 'drivers' && pr.index !== undefined) Panels.driverSel = pr.index;
      Panels.drvMoreFor = M.foldedField(pr) ? pr.index : -1;
      if (pr.view === 'scripts' && pr.index !== undefined) Panels.scriptSel = pr.index;
      Panels.showView(pr.view);
    }
    this.doRefresh();
    // the row of the problem into view: a tag, a row of a driver's map (review 5, Z12)
    if (pr.view === 'tags' && pr.index !== undefined) Panels.showRow('tags', pr.index);
    if (pr.view === 'drivers' && pr.row !== undefined) Panels.showRow('map', pr.row);
    const folded = pr.screen === undefined ? M.foldedField(pr) : '';
    if (folded) { const f = document.querySelector('[data-fk="drv.' + pr.index + '.' + folded + '"]'); if (f) { f.scrollIntoView({ block: 'center' }); f.focus(); } }
    // the widget of the problem into view (it may be on another screen, or outside this one)
    if (pr.screen !== undefined && pr.path) setTimeout(() => {
      const el = document.querySelector('#canvas [data-path="' + U.pathStr(pr.path) + '"]');
      if (el) el.scrollIntoView({ block: 'nearest', inline: 'nearest' });
    }, 0);
  },

  // ---- "AI": what an AI assistant needs to make screens for this project ---------------
  aiPrompt() {
    const st = M.st, i = this.info || {};
    const ja = I18N.lang === 'ja';
    const skill = i.skillDir ? i.skillDir.replace(/\\/g, '/') + '/SKILL.md' : '(skill folder not found)';
    const lines = ja ? [
      'ツクラク（Tsukuraku）のプロジェクトの画面を作ってください。',
      'まず次の手引きを読み、それに従ってください: ' + skill,
      'プロジェクトのフォルダー: ' + (st.dir || '（プロジェクトを保存してから、もう一度このダイアログを開いてください）'),
      'ランタイム: ' + (i.runtime || '(hml_runtime が見つかりません)'),
      'フォント（プロジェクトにないときに入れるもの。欧州の言語用と日本語用）: ' + (i.fontsDir || '(見つかりません)'),
      'アイコン（プロジェクトにないときに入れるもの）: ' + (i.iconsDir || '(見つかりません)'),
      '',
      '作りたい画面: （ここに書く。例: 上に今のアラーム、下に温度のトレンド、右に今の値を大きく。メイン画面から行けるように）',
    ] : [
      'Please make a screen for a Tsukuraku project.',
      'First read this guide and follow it: ' + skill,
      'Project folder: ' + (st.dir || '(save the project first, then open this dialog again)'),
      'Runtime: ' + (i.runtime || '(hml_runtime not found)'),
      'Fonts (to put into the project when it has none: one for European languages, one for Japanese): ' + (i.fontsDir || '(not found)'),
      'Icons (to put into the project when it has none): ' + (i.iconsDir || '(not found)'),
      '',
      'The screen I want: (write it here, e.g. current alarms on top, a temperature trend below, large values on the right; reachable from the main screen)',
    ];
    return lines.join('\n');
  },
  aiDialog() {
    const i = this.info || {}, st = M.st;
    const text = U.el('textarea', { rows: 8, class: 'mono', style: { width: '100%' }, spellcheck: false, value: this.aiPrompt(), dataset: { fk: 'ai.prompt' } });
    const body = U.el('div', { class: 'deploy' },
      U.el('div', { class: 'hint' }, 'An AI assistant that can read and write files on this PC (Claude Code, the Claude desktop app ...) can make screens for this project. Give it the text below: it names the guide (skill) that comes with the designer, the project folder and the runtime it checks its work with. The runtime check opens no window and contacts no device.'),
      text,
      U.el('div', { class: 'row' },
        U.el('button', { class: 'mini', onclick: async () => { text.select(); try { await navigator.clipboard.writeText(text.value); } catch (e) { document.execCommand('copy'); } this.toast('copied', 1200); } }, 'Copy'),
        U.el('button', { class: 'mini', disabled: !i.skillDir, onclick: () => host.openFolder(i.skillDir) }, 'Open the skill folder'),
        U.el('button', { class: 'mini', disabled: !i.skillDir, onclick: async () => { const r = await host.installSkill(); this.toast(r && r.ok ? I18N.f('installed in {0}', r.path) : 'failed: ' + (r && r.error), 5000); } }, 'Install the skill for Claude Code')),
      U.el('div', { class: 'hint' }, st.dirty ? 'Save first: the assistant reads the files, not what is open here.' : 'While the assistant works, keep the designer open: when it changes the files, the designer loads them again (it asks first if there are unsaved changes here).'),
      st.archive ? U.el('div', { class: 'hint' }, 'This project is one file (.hmlproj): the assistant works in its working folder shown above. Press Save afterwards to put its changes into the file.') : null);
    this.modal({ title: 'Make screens with an AI assistant', body, buttons: [{ label: 'Close' }] });
  },
});
