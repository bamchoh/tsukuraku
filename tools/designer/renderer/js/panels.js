// Left side panels (widget palette, screens, project settings) and the center views
// (screen canvas / tag list / drivers). Global `Panels`.
'use strict';

const Panels = {
  // (#794) what "retain" of a tag does - the column's title and its boxes
  RETAIN_HINT: 'keep the value over a restart and a power cut (a tag of the HMI: a device keeps its own)',
  tab: 'widgets', view: 'screen', driverSel: 0, scriptSel: 0, tagFilter: '', textFilter: '', tableWins: {}, tagsShown: [],

  init() {
    document.querySelectorAll('#left-tabs button').forEach(b => b.addEventListener('click', () => this.show(b.dataset.tab)));
    document.querySelectorAll('#center-tabs button').forEach(b => b.addEventListener('click', () => this.showView(b.dataset.view)));
    // (any scrolling box: a scroll event does not bubble, and the driver's page scrolls in .drv-main, not in its .page - review 5 Z12)
    document.addEventListener('scroll', () => this.drawWindows(), { passive: true, capture: true });
    this.show('widgets');
  },
  // center area: 'screen' (canvas), 'tags', 'drivers', 'scripts' or 'logs'
  // The palette and the list of screens are the canvas's tools: on the other pages (tags, drivers, the project
  // settings ...) their place belongs to the page. (The project settings were a third tab here and kept the column
  // on the other pages while the two others disappeared with it - #702: they are a page of their own now.)
  showLeft() {
    const left = document.getElementById('left');
    left.style.display = this.view === 'screen' ? '' : 'none';
  },
  showView(v) {
    if (this.view === v) return;
    // (the page that is left is not kept: it is drawn again when it is opened - see render)
    if (this.VIEWS[this.view]) document.getElementById('view-' + this.view).innerHTML = '';
    this.view = v;
    document.querySelectorAll('#center-tabs button').forEach(b => b.classList.toggle('active', b.dataset.view === v));
    document.getElementById('canvas-wrap').hidden = v !== 'screen';
    document.getElementById('view-tags').hidden = v !== 'tags';
    document.getElementById('view-drivers').hidden = v !== 'drivers';
    document.getElementById('view-scripts').hidden = v !== 'scripts';
    document.getElementById('view-logs').hidden = v !== 'logs';
    document.getElementById('view-users').hidden = v !== 'users';
    document.getElementById('view-recipes').hidden = v !== 'recipes';
    document.getElementById('view-texts').hidden = v !== 'texts';
    document.getElementById('view-project').hidden = v !== 'project';
    document.getElementById('right').hidden = v !== 'screen';   // widget tree / props only matter on the canvas
    this.showLeft();
    this.renderView();                                          // (there at once: what opened it may look for a field of it)
    App.refresh();
  },
  show(tab) {
    if (tab === 'project') { this.showView('project'); return; }     // (the project settings: a page now - #702)
    this.tab = tab;
    if (this.view !== 'screen') this.showView('screen');            // (the palette and the screens are the canvas's)
    this.showLeft();
    document.querySelectorAll('#left-tabs button').forEach(b => b.classList.toggle('active', b.dataset.tab === tab));
    document.querySelectorAll('.tab-body').forEach(d => { d.hidden = d.id !== 'tab-' + tab; if (d.hidden) d.innerHTML = ''; });
    this.render();
  },

  // Only what is shown is drawn. Every page and every tab was drawn again at every refresh - the table of the tags,
  // the rows of the selected driver, the alarms, the pictures of all screens - also while the canvas was what was
  // open: with 2010 tags a refresh took 0.5 s and the document had 93 000 nodes, with 10 030 tags 2.5 s and 448 000
  // (review 5 PCP4). A page that is not open is drawn when it is opened (showView, show).
  VIEWS: { tags: 'renderTags', drivers: 'renderDrivers', scripts: 'renderScripts', logs: 'renderLogs', users: 'renderUsers', recipes: 'renderRecipes', texts: 'renderTexts', project: 'renderProject' },
  LEFT: { widgets: 'renderWidgets', screens: 'renderScreens' },
  // one page or tab, drawn where it was scrolled to (its place is emptied and filled: the browser would go to its top)
  drawn(id, fn) {
    const el = document.getElementById(id), y = el ? el.scrollTop : 0;
    // (the driver's page scrolls in .drv-main, made anew each time: a change in row 500 of a map went back to the top - review 5, Z12)
    const inner = () => el && el.querySelector('.drv-main'), yi = inner() ? inner().scrollTop : 0;
    this[fn]();
    if (el && y) el.scrollTop = y;
    if (yi && inner()) inner().scrollTop = yi;
    this.drawWindows();
  },
  renderView() { const fn = this.VIEWS[this.view]; if (fn) this.drawn('view-' + this.view, fn); },
  renderLeft() {
    if (this.view !== 'screen') return;      // (not shown: showLeft)
    this.drawn('tab-' + this.tab, this.LEFT[this.tab] || 'renderWidgets');
  },
  render() {
    this.renderLeft();
    this.renderView();
    // The suggestions of every tag field: built again only when the tags changed. (Rebuilt on every refresh, with
    // 2000 tags and the inputs that use the list, each edit froze the designer for about 2 s.)
    const choices = M.tagChoices(), key = I18N.lang + choices.map(t => t.name + '' + (t.note || '')).join('');
    if (key !== this.dlKey) {
      this.dlKey = key;
      const dl = document.getElementById('dl-tags'), frag = document.createDocumentFragment();
      // (the notes of the system tags in the language of the designer)
      const note = n => n ? n.replace('(system)', I18N.t('(system)')).replace(/ (values are simulated|s since the screen was touched|the screen shown)$/, (m, d) => ' ' + I18N.t(d)) : n;
      for (const t of choices) frag.append(U.el('option', { value: t.name, label: note(t.note) }));
      dl.replaceChildren(frag);
    }
  },

  renderWidgets() {
    const el = document.getElementById('tab-widgets'); el.innerHTML = '';
    el.append(U.el('div', { class: 'hint' }, I18N.t('Click to add to the selected panel (or the screen), or drag onto the canvas.')));
    const grid = U.el('div', { class: 'palette' });
    for (const [type, t] of Object.entries(SCHEMA.types)) {
      // a line is drawn by clicks on the canvas (#694); dragged in it comes as before
      const click = type === 'line' ? () => Canvas.startDraw('line') : () => App.addWidget(type);
      grid.append(U.el('button', { class: 'pal', draggable: true, title: I18N.t(type === 'line' ? 'Line: click on the canvas to put the points' : t.label), onclick: click, disabled: !M.screen(),
        ondragstart: e => { Canvas.dragType = type; e.dataTransfer.setData('text/plain', type); e.dataTransfer.effectAllowed = 'copy'; },
        dataset: { find: SCHEMA.paletteFind(type, s => I18N.t(s)) },
        ondragend: () => { Canvas.dragType = null; } }, U.el('span', { class: 'tr-icon' }, Tree.icon({ type })), U.el('span', { class: 'pal-name' }, I18N.t(t.label))));
      // a ready-made one of this type that goes beside it (the vertical bar)
      for (const [id, p] of Object.entries(SCHEMA.presets)) if (p.after === type)
        grid.append(U.el('button', { class: 'pal', draggable: true, dataset: { preset: id, find: SCHEMA.paletteFind(id, s => I18N.t(s)) }, title: I18N.t(p.label),
          onclick: () => App.addWidget(id), disabled: !M.screen(),
          ondragstart: e => { Canvas.dragType = id; e.dataTransfer.setData('text/plain', id); e.dataTransfer.effectAllowed = 'copy'; },
          ondragend: () => { Canvas.dragType = null; } }, U.el('span', { class: 'tr-icon' }, p.icon || Tree.icon({ type: p.base })), U.el('span', { class: 'pal-name' }, I18N.t(p.label))));
      if (type === 'shape')
        grid.append(U.el('button', { class: 'pal', dataset: { draw: 'polygon', find: 'polygon shape ' + I18N.t('Polygon').toLowerCase() }, title: I18N.t('Polygon: click on the canvas to put the corners'),
          onclick: () => Canvas.startDraw('polygon'), disabled: !M.screen() }, U.el('span', { class: 'tr-icon' }, '\u2B1F'), U.el('span', { class: 'pal-name' }, I18N.t('Polygon'))));
    }
    // buttons that already do something: what one would otherwise set up by hand every time
    const ready = U.el('div', { class: 'palette' });
    for (const [id, p] of Object.entries(SCHEMA.presets)) {
      if (p.after) continue;                                       // (in the list of widgets, beside its type)
      ready.append(U.el('button', { class: 'pal', draggable: true, dataset: { preset: id }, onclick: () => App.addWidget(id), disabled: !M.screen(),
        title: I18N.t('A button that does this already (change it in "Events / actions")'),
        ondragstart: e => { Canvas.dragType = id; e.dataTransfer.setData('text/plain', id); e.dataTransfer.effectAllowed = 'copy'; },
        ondragend: () => { Canvas.dragType = null; } }, U.el('span', { class: 'tr-icon' }, p.icon || Tree.icon({ type: p.base })), U.el('span', { class: 'pal-name' }, I18N.t(p.label))));
      ready.lastChild.dataset.find = SCHEMA.paletteFind(id, s => I18N.t(s));
    }
    // a filter: thirty widgets are more than one finds at a glance. It only hides, nothing is drawn again.
    const filter = U.el('input', { id: 'pal-filter', type: 'search', value: Panels.palFilter || '', placeholder: I18N.t('Find a widget…'), spellcheck: false });
    const apply = () => {
      const q = (Panels.palFilter = filter.value).trim().toLowerCase();
      for (const b of el.querySelectorAll('button.pal')) b.hidden = !!q && !(b.dataset.find || '').includes(q);
      for (const g of [ready, grid]) g.previousElementSibling.hidden = !![...g.children].every(b => b.hidden);
    };
    filter.oninput = apply;
    el.append(filter, U.el('h4', { class: 'pal-title' }, 'Ready-made buttons'), ready, U.el('h4', { class: 'pal-title' }, 'Widgets'), grid);
    apply();
    // the library: parts the user kept, for any project
    const lib = U.el('div', { class: 'library', id: 'library' }, U.el('h4', null, 'Library'));
    const list = U.el('div', { class: 'lib-list' });
    App.library.forEach((part, i) => {
      // (the name is what somebody typed: shown as text in an element that is never translated)
      list.append(U.el('div', { class: 'lib-item' },
        U.el('div', { class: 'lib-use', role: 'button', tabIndex: 0, dataset: { lib: String(i) }, title: 'Add this part to the selected panel (or the screen)', onclick: () => App.useLibraryPart(i) },
          U.el('span', { class: 'tr-icon' }, Tree.icon(part.widgets[0] || {})), U.el('span', { class: 'lib-name' }, part.name), U.el('span', { class: 'dim lib-n' }, String(part.widgets.length))),
        U.el('button', { class: 'mini danger', title: 'Remove', dataset: { libDel: String(i) }, onclick: () => App.removeLibraryPart(i) }, '×')));
    });
    if (!App.library.length) list.append(U.el('div', { class: 'hint' }, 'No parts yet. Select widgets on the screen and press the button below to keep them for later.'));
    lib.append(list, U.el('div', { class: 'row lib-buttons' },
      U.el('button', { id: 'lib-add', disabled: !M.screen(), title: 'Keep the selected widgets as a part, for this and any other project', onclick: () => App.addToLibrary() }, '+ Keep selection'),
      U.el('button', { id: 'lib-io', title: 'The library as text: to pass it on, or to take the parts of another library', onclick: () => App.libraryDialog() }, 'Import / export')));
    el.append(lib);
  },

  thumbs: (() => { try { return localStorage.getItem('hml.thumbs') !== '0'; } catch (_) { return true; } })(),
  drvMoreFor: -1,                              // the driver whose folded settings a problem opened (not kept)
  drvMore: (() => { try { return localStorage.getItem('hml.drvMore') === '1'; } catch (_) { return false; } })(),
  renderScreens() {
    const el = document.getElementById('tab-screens'); el.innerHTML = '';
    if (!M.st.project) return;
    const list = U.el('div', { class: 'list' });
    M.st.screens.forEach((s, i) => {
      const isStart = M.st.project.start_screen === s.data.name;
      list.append(U.el('div', { class: 'item' + (i === M.st.cur ? ' sel' : ''), onclick: () => { Panels.showView('screen'); M.selectScreen(i); } },
        U.el('input', { type: 'radio', name: 'start', checked: isStart, title: 'start screen', onclick: e => { e.stopPropagation(); M.mutate(() => { M.st.project.start_screen = s.data.name; }); } }),
        Panels.thumbs ? Canvas.thumbnail(i, 64) : null,
        U.el('span', { class: 'grow scr-name' }, U.el('span', null, s.data.name), U.el('span', { class: 'dim', title: s.file }, s.file)),
        U.el('button', { class: 'mini', title: 'duplicate', dataset: { dup: String(i) }, onclick: e => { e.stopPropagation(); Panels.showView('screen'); M.duplicateScreen(i); App.toast('A copy of the screen was made. "Replace" changes its tags.', 3500); } }, '⧉'),
        U.el('button', { class: 'mini', title: 'rename', onclick: async e => { e.stopPropagation(); const n = await App.prompt('Screen name', s.data.name, App.screenNameCheck(i)); if (n && !M.renameScreen(i, n)) App.toast('name already used or invalid'); } }, '✎'),
        U.el('button', { class: 'mini danger', title: 'delete', onclick: async e => { e.stopPropagation(); const n = M.screenRefs(s.data.name);
          // (the places that open it are named: after the delete they point at a screen that is not there)
          const q = n ? I18N.f('Delete screen "{0}"? {1} place(s) open it or build on it (buttons, schedules, templates, scripts): they will point at nothing.', s.data.name, n) : 'Delete screen "' + s.data.name + '"?';
          if (await App.ask(q, 'Delete', 'Keep it', true)) M.removeScreen(i); } }, '×')));
    });
    el.append(list);
    // a new screen, plain or on a template (a screen that others are built on)
    const tpl = U.el('select', { id: 'new-screen-template', title: 'The new screen is built on this one (its header, its navigation)' }, U.el('option', { value: '' }, I18N.t('(no template)')));
    for (const s of M.st.screens) if (!s.data.popup) tpl.append(U.el('option', { value: s.data.name, selected: s.data.name === Panels.newScreenTemplate }, s.data.name));
    tpl.onchange = () => { Panels.newScreenTemplate = tpl.value; };
    el.append(U.el('div', { class: 'row' }, U.el('button', { id: 'add-screen', onclick: () => { Panels.newScreenTemplate = tpl.value; App.newScreen(); } }, '+ Add screen'), tpl));
    const th = U.el('label', { class: 'row', title: I18N.t('A small picture of each screen in the list') }, U.el('input', { type: 'checkbox', id: 'cb-thumbs', checked: Panels.thumbs,
      onchange: e => { Panels.thumbs = e.target.checked; try { localStorage.setItem('hml.thumbs', Panels.thumbs ? '1' : '0'); } catch (_) {} Panels.renderScreens(); } }), I18N.t('Pictures of the screens'));
    el.insertBefore(th, list);
    el.append(U.el('div', { class: 'row' }, U.el('button', { id: 'b-screen-map', title: I18N.t('The screens and the buttons that go from one to another'), onclick: () => App.screenMap() }, I18N.t('Screen map'))));
    el.append(U.el('div', { class: 'hint' }, I18N.t('The radio button marks the start screen. Files are screens/<name>.json; renaming keeps the file name.')));
  },

  renderTags() {
    const el = document.getElementById('view-tags'); el.innerHTML = '';
    if (!M.st.project) return;
    const tags = M.st.project.tags = M.st.project.tags || [];
    const q = this.tagFilter.toLowerCase();
    const filter = U.el('input', { type: 'search', class: 'filter', placeholder: 'filter by name', value: this.tagFilter, dataset: { fk: 'tagfilter' },
      oninput: e => { this.tagFilter = e.target.value; this.renderTags(); document.querySelector('[data-fk="tagfilter"]').focus(); } });
    // a new tag: its name is ready to be typed over (selected), the row in view
    const add = () => {
      this.tagFilter = ''; M.addTag();
      // draw now, and drop the refresh that is still to come: it would draw the row again and lose the selection
      clearTimeout(App.refreshTimer); App.refreshTimer = 0; App.doRefresh();
      if (this.tagsWindow) this.tagsWindow.show(M.st.project.tags.length - 1);       // (a long list: the last rows are drawn when they are in view)
      const n = M.st.project.tags.length, inp = document.querySelector('[data-fk="tag.' + (n - 1) + '.name"]') || [...document.querySelectorAll('#view-tags input[data-fk$=".name"]')].pop();
      if (inp) { inp.scrollIntoView({ block: 'nearest' }); inp.focus(); inp.select(); }
    };
    el.append(U.el('div', { class: 'page-head' }, U.el('h3', { style: { margin: 0 } }, 'Tags'), U.el('span', { class: 'dim' }, tags.length + ' tags'),
      U.el('span', { class: 'grow' }), filter, U.el('button', { onclick: () => App.tagsCsvDialog() }, 'Import / export …'), U.el('button', { onclick: () => App.plcImportDialog() }, 'From a PLC file …'), U.el('button', { class: 'primary', onclick: add }, '+ Add tag')));
    const tbl = U.el('table', { class: 'grid' });
    tbl.append(U.el('tr', null, ...['#', 'name', 'type', 'connected', 'init', 'min', 'max', 'retain', 'used', ''].map(h => U.el('th', h === 'retain' ? { title: I18N.t(this.RETAIN_HINT) } : null, I18N.label(h)))));
    const uses = M.tagUses(), addrs = M.tagAddresses();
    const addrText = a => a.status ? a.status + ': ' + I18N.t('connection status') : a.text;
    const shown = [];                                             // the tags the filter lets through, by their place in the list
    tags.forEach((t, i) => { if (!q || (t.name || '').toLowerCase().includes(q)) shown.push(i); });
    this.tagsShown = shown;
    this.tagsWindow = this.rowsWindow(tbl, shown.length, k => {
      const i = shown[k], t = tags[i];
      const fk = 'tag.' + i;
      return U.el('tr', null,
        U.el('td', { class: 'idx' }, String(i + 1)),
        U.el('td', { style: { width: '34%' } }, U.el('input', { type: 'text', value: t.name || '', dataset: { fk: fk + '.name' }, onchange: e => App.renameTag(i, e.target.value) })),
        U.el('td', { style: { width: '110px' } }, U.el('select', { dataset: { fk: fk + '.type' }, onchange: e => M.setTagType(t, e.target.value) },
          ...SCHEMA.tagTypes.map(ty => U.el('option', { value: ty, selected: (t.type || 'float') === ty }, ty)))),
        // where it is connected (a driver's row): a click opens that driver; none: a value of the HMI only
        // (the whole list in the cell's tooltip: a long one is cut at the cell's right side)
        U.el('td', { class: 'addr', title: (addrs.get(t.name) || []).map(addrText).join(String.fromCharCode(10)) },
          ...((addrs.get(t.name) || []).length ? addrs.get(t.name).map(a => U.el('button', { class: 'mini', title: addrText(a) + ' - ' + I18N.t('Open the driver'),
          onclick: () => { Panels.driverSel = a.driver; Panels.showView('drivers'); } }, addrText(a)))
          : [U.el('span', { class: 'dim', title: I18N.t('Not connected to a device: a value of the HMI only') }, '—')])),
        U.el('td', null, U.el('input', { type: 'text', value: t.init === undefined ? '' : String(t.init), dataset: { fk: fk + '.init' }, onchange: e => {
          // a number tag takes a number only (it was saved as null): what is not one is left as it was
          const s = e.target.value.trim();
          if (s !== '' && t.type !== 'string' && t.type !== 'bool' && !Number.isFinite(Number(s))) {
            e.target.value = t.init === undefined ? '' : String(t.init); App.toast(I18N.t('Not a number: left as it was'), 2500); return;
          }
          M.mutate(() => {
            if (s === '') delete t.init;
            else if (t.type === 'string') t.init = s;
            else if (t.type === 'bool') t.init = /^(true|1|on)$/i.test(s);
            else t.init = Number(s);
          });
        } })),
        U.el('td', null, Props.editor(t, 'min', { t: 'number' }, fk)),
        U.el('td', null, Props.editor(t, 'max', { t: 'number' }, fk)),
        U.el('td', { title: I18N.t(this.RETAIN_HINT) }, Props.editor(t, 'retain', { t: 'bool' }, fk)),
        U.el('td', { class: 'uses' }, (uses.get(t.name) || []).length
          ? U.el('button', { class: 'mini', title: 'Show where this tag is used', onclick: () => App.usesDialog(t.name) }, String(uses.get(t.name).length))
          : U.el('span', { class: 'dim', title: 'This tag is not used anywhere' }, '0')),
        U.el('td', { class: 'act' }, U.el('button', { class: 'mini danger', title: 'delete', onclick: async () => {
          const n = (uses.get(t.name) || []).length;
          if (!n || await App.ask(I18N.f('Tag "{0}" is used in {1} place(s). Delete it anyway?', t.name, n), 'Delete', 'Keep it', true)) M.removeTag(i);
        } }, '×')));
    });
    el.append(tbl);
    if (!tags.length) el.append(U.el('div', { class: 'hint' }, 'No tags yet. Tags are the named values that widgets bind to and drivers read / write.'));
    el.append(U.el('div', { class: 'row' }, U.el('button', { onclick: add }, '+ Add tag')));
    const dup = tags.map(t => t.name).filter((n, i, a) => n && a.indexOf(n) !== i);
    if (dup.length) el.append(U.el('div', { class: 'warn' }, 'duplicate tag names: ' + [...new Set(dup)].join(', ')));
  },

  renderDrivers() {
    const page = document.getElementById('view-drivers'); page.innerHTML = '';
    if (!M.st.project) return;
    const drivers = M.st.project.drivers = M.st.project.drivers || [];
    // left: driver list, right: the selected driver's settings
    const side = U.el('div', { class: 'drv-side' }, U.el('h3', { style: { marginTop: 0 } }, 'Drivers'));
    const el = U.el('div', { class: 'drv-main' });
    page.append(side, el);
    const list = U.el('div', { class: 'list' });
    drivers.forEach((d, i) => {
      list.append(U.el('div', { class: 'item' + (i === this.driverSel ? ' sel' : ''), onclick: () => { this.driverSel = i; this.renderDrivers(); } },
        U.el('input', { type: 'checkbox', checked: d.enabled !== false, title: 'enabled', onclick: e => e.stopPropagation(), onchange: e => M.mutate(() => { if (e.target.checked) delete d.enabled; else d.enabled = false; }) }),
        U.el('span', { class: 'grow' }, d.type || '?', U.el('span', { class: 'dim' }, ' ' + this.driverSummary(d))),
        U.el('button', { class: 'mini danger', title: I18N.t('delete'), onclick: async e => {
          e.stopPropagation();
          // (a driver goes with its whole map: asked, as a screen or a script is)
          const rows = ['map', 'items', 'publish', 'subscribe', 'tags'].reduce((n, k) => n + (Array.isArray(d[k]) ? d[k].length : 0), 0);
          if (!rows || await App.ask(I18N.f('Delete the driver "{0}" with its {1} row(s)?', d.name || d.type, rows), 'Delete', 'Keep it', true)) M.removeDriver(i);
        } }, '×')));
    });
    side.append(list);
    const addSel = U.el('select', { style: { flex: '1' } });
    // (not "sim": simulated values are written under "Simulation" below - #452; a sim driver of a project is still shown)
    for (const [k, v] of Object.entries(SCHEMA.drivers)) if (k !== 'sim') addSel.append(U.el('option', { value: k }, I18N.t(v.label) + ' (' + k + ')'));
    side.append(U.el('div', { class: 'row' }, addSel, U.el('button', { onclick: () => {
      M.addDriver(addSel.value); this.driverSel = drivers.length - 1;
      // its first field (the address of the device) ready to be typed over, as a new tag's name
      clearTimeout(App.refreshTimer); App.refreshTimer = 0; App.doRefresh();
      const f = document.querySelector('#view-drivers .drv-main input[type="text"], #view-drivers .drv-main input:not([type])');
      if (f) { f.focus(); f.select(); }
    } }, '+ Add')));
    // "simulation": values for a demo, kept apart from the devices (not a driver of the list)
    const p = M.st.project;
    side.append(U.el('h3', null, 'Simulation'), U.el('div', { class: 'list' }, U.el('div', { class: 'item' + (this.driverSel === 'simulation' ? ' sel' : ''), onclick: () => { this.driverSel = 'simulation'; this.renderDrivers(); } },
      U.el('input', { type: 'checkbox', checked: !!p.simulation && p.simulation.enabled !== false, title: 'enabled', onclick: e => e.stopPropagation(),
        onchange: e => M.mutate(() => { if (e.target.checked) { p.simulation = p.simulation || { items: [] }; delete p.simulation.enabled; } else if (p.simulation) p.simulation.enabled = false; }) }),
      U.el('span', { class: 'grow' }, 'simulation', U.el('span', { class: 'dim' }, ' ' + (p.simulation ? I18N.f('{0} items', (p.simulation.items || []).length) : I18N.t('(none yet)')))))));
    if (this.driverSel === 'simulation') {
      // (only looking at it must not add "simulation" to the project - the runtime would take it as
      // on: the section is made by the first row added or imported)
      let sim = p.simulation;
      if (!sim) {
        const arr = [], box = {};
        const attach = () => { if (!p.simulation) p.simulation = { items: box.items === proxied ? arr : box.items }; };
        const proxied = new Proxy(arr, { set: (t, k, v) => { t[k] = v; attach(); return true; } });
        box.items = proxied;
        sim = new Proxy(box, { set: (t, k, v) => { t[k] = v; attach(); return true; } });
      }
      el.append(U.el('h3', { style: { marginTop: '0' } }, 'Simulation'),
        U.el('div', { class: 'hint' }, 'Values for a demo or for trying screens without a device, kept apart from the drivers: changing them never touches the connection to the PLC. '
          + '"when" (a tag) makes an item run only while it is true, mode "follow" moves towards "target" (a tag or a number) at "rate" a second and to "idle" while "when" is false, "noise" adds a little randomness. '
          + 'The tag sys.sim.active is 1 while values are simulated: show it on the screens ("SIMULATION").'),
        U.el('div', { class: 'drv-form' }, this.tableEditor(sim, SCHEMA.drivers.sim.table, 'drv.simulation')));
      return;
    }

    const d = drivers[this.driverSel];
    if (!d) { el.append(U.el('div', { class: 'hint' }, drivers.length ? 'Select a driver on the left.' : 'No drivers. Add one on the left (Modbus TCP, OPC UA server ...).')); return; }
    const sch = SCHEMA.drivers[d.type], fk = 'drv.' + this.driverSel;
    const body = U.el('div', { class: 'drv-form' });
    if (sch) {
      // (the seldom changed settings folded: the map came at the bottom of the window, every row a scroll away - round 6 L4)
      const grp = M.driverFields(d.type, d);
      body.append(U.el('div', { class: 'drv-fields' }, ...Props.fields(d, grp.main, fk)));
      // a setting of an earlier designer that no runtime ever used (schema.js driverKeys.unused): shown as what it
      // is, with one click to move it to the key that does it - or to take it out
      for (const [old, now] of Object.entries(SCHEMA.driverKeys.unused)) {
        if (d[old] === undefined || !sch.fields.some(f => f.k === now)) continue;
        // Remove is what to do: it changes nothing. "Use as" swaps every 32-bit value of a project that works - only for
        // one whose values have been wrong all along, and only after a question that says so (review 5, Z8)
        const move = U.el('button', { class: 'mini', dataset: { fk: fk + '.' + old + '.move' }, title: I18N.f('Sets "{0}" and takes "{1}" out: every 32-bit row of the map without its own swap_words is read and written the other way round from then on', now, old),
          onclick: async () => {
            const yes = await App.ask(I18N.f('Only if the 32-bit values of this driver have been wrong all along. After the next deploy every 32-bit row of its map without its own swap_words is read and written with the other word order: a value that reads right now (for example 100000) is then shown, and written to the PLC, as another number. Swap the word order of "{0}"?', d.name || d.type),
              I18N.t('Swap the word order'), I18N.t('Cancel'), true);
            if (yes) M.mutate(() => { d[now] = true; delete d[old]; });
          } }, I18N.f('Use as {0}', now));
        const drop = U.el('button', { class: 'mini primary', dataset: { fk: fk + '.' + old + '.remove' }, title: I18N.t('Takes the setting out: nothing changes on the device'),
          onclick: () => M.mutate(() => { delete d[old]; }) }, I18N.t('Remove'));
        body.append(U.el('div', { class: 'drv-fields' }, U.el('div', { class: 'row', dataset: { fk: fk + '.' + old + '.unused' } }, U.el('label', null, old + ': ' + JSON.stringify(d[old])),
          U.el('span', { class: 'dim grow' }, I18N.t('not used (it never was): the values the project reads are the ones it always read. Remove it - that changes nothing')), drop, ...(d[old] === true ? [move] : []))));
      }
      if (sch.fields.some(f => f.k === 'device')) {
        // a serial port has another name on every machine: the project holds the target's,
        // this PC keeps its own
        const i = this.driverSel;
        const here = U.el('input', { type: 'text', value: App.localDriverSetting(i, 'device'), placeholder: 'e.g. COM4 (empty: the same as device)', dataset: { fk: fk + '.local_device' },
          disabled: !M.st.path, onchange: e => App.setLocalDriverSetting(i, 'device', e.target.value.trim()) });
        body.append(U.el('div', { class: 'drv-fields' },
          Props.row('device on this PC', here, 'the port to use when the project runs on this PC (Run / Preview). Kept on this PC (project.local.json), not deployed'),
          U.el('div', { class: 'row' }, U.el('label'), U.el('button', { class: 'mini', onclick: () => App.serialPortDialog(i) }, 'Find serial ports …'),
            U.el('span', { class: 'dim' }, M.st.path ? 'lists the ports of the target and of this PC' : 'save the project first'))));
      }
      if (grp.more.length) {
        // (open or shut as it was left, on every driver's page; the folded ones that hold a value named on it)
        const more = U.el('details', { class: 'log-more drv-more', open: this.drvMore || this.drvMoreFor === this.driverSel, dataset: { fk: fk + '.more' },
          ontoggle: e => { if (e.target.open && Panels.drvMoreFor === Panels.driverSel) return; Panels.drvMoreFor = -1; Panels.drvMore = e.target.open; try { localStorage.setItem('hml.drvMore', Panels.drvMore ? '1' : '0'); } catch (_) {} } },
          U.el('summary', null, grp.set.length ? I18N.f('More settings ({0})', grp.more.filter(f => grp.set.includes(f.k)).map(f => I18N.label(f.label || f.k)).join(I18N.lang === 'ja' ? '、' : ', ')) : I18N.t('More settings')),
          U.el('div', { class: 'drv-fields' }, ...Props.fields(d, grp.more, fk)));
        body.append(more);
      }
      (sch.tables || (sch.table ? [sch.table] : [])).forEach((t, ti) => body.append(this.tableEditor(d, t, ti ? fk + '.' + t.key : fk)));
    } else body.append(U.el('div', { class: 'hint' }, 'Unknown driver type; edit the JSON below.'));
    const raw = U.el('textarea', { rows: 12, class: 'mono', value: JSON.stringify(d, null, 2), onchange: e => {
      try { const o = U.parseJson(e.target.value); M.mutate(() => { drivers[this.driverSel] = o; }); } catch (err) { App.toast('JSON: ' + err.message); }
    } });
    el.append(U.el('h3', { style: { marginTop: '0' } }, (sch ? sch.label : d.type)), body, U.el('details', { class: 'sec' }, U.el('summary', null, 'raw JSON'), raw));
  },
  driverSummary(d) {
    if (d.type === 'sim') return I18N.f('{0} items', (d.items || []).length);
    if (d.type === 'modbus_tcp') return (d.host || '') + ':' + (d.port || 502) + ', ' + I18N.f('{0} regs', (d.map || []).length);
    if (d.type === 'opcua_server') return I18N.f('port {0}', d.port || 4840);
    if (d.type === 'opcua_client') return (d.endpoint || '') + (d.security === 'none' ? ' ' + I18N.t('(no security)') : '') + ', ' + I18N.f('{0} nodes', (d.map || []).length);
    if (d.type === 'mqtt') return (d.host || '') + (d.tls === false ? ' ' + I18N.t('(no TLS)') : '') + ', ' + I18N.f('{0} out / {1} in', (d.publish || []).length, (d.subscribe || []).length);
    return '';
  },

  // ---- scripts (Lua): list on the left, the selected script's trigger and code on the right
  scriptSummary(s) {
    const t = s.trigger || 'manual';
    if (t === 'interval') return I18N.f('every {0} ms', U.num(s.interval_ms, 1000));
    if (t === 'tag') return I18N.f('on {0}', (Array.isArray(s.tags) ? s.tags : [s.tags || s.tag]).filter(Boolean).join(', ') || I18N.t('(no tag)'));
    if (t === 'screen_show' || t === 'screen_hide') return t + ' ' + (s.screen || '(any)');
    return t;
  },
  renderScripts() {
    const page = document.getElementById('view-scripts'); page.innerHTML = '';
    if (!M.st.project) return;
    const scripts = M.st.project.scripts || [];
    if (this.scriptSel >= scripts.length) this.scriptSel = Math.max(0, scripts.length - 1);
    const side = U.el('div', { class: 'drv-side' }, U.el('h3', { style: { marginTop: 0 } }, 'Scripts'));
    const el = U.el('div', { class: 'drv-main script-main' });
    page.append(side, el);
    const list = U.el('div', { class: 'list' });
    scripts.forEach((s, i) => {
      list.append(U.el('div', { class: 'item' + (i === this.scriptSel ? ' sel' : ''), onclick: () => { this.scriptSel = i; this.renderScripts(); } },
        U.el('input', { type: 'checkbox', checked: s.enabled !== false, title: 'enabled', onclick: e => e.stopPropagation(), onchange: e => M.mutate(() => { if (e.target.checked) delete s.enabled; else s.enabled = false; }) }),
        U.el('span', { class: 'grow' }, s.name || '?', U.el('span', { class: 'dim' }, '  ' + this.scriptSummary(s))),
        U.el('button', { class: 'mini danger', title: 'delete', onclick: async e => { e.stopPropagation(); if (await App.ask('Delete script "' + (s.name || '') + '"?', 'Delete', 'Keep it', true)) M.removeScript(i); } }, '×')));
    });
    side.append(list, U.el('div', { class: 'row' }, U.el('button', { class: 'primary', onclick: () => { this.scriptSel = M.addScript(); } }, '+ Add script')));
    side.append(U.el('div', { class: 'hint' }, 'Lua 5.4. All scripts share one Lua state: a function or variable defined by a startup script can be used by the others.'));

    const s = scripts[this.scriptSel];
    if (!s) { el.append(U.el('div', { class: 'hint' }, I18N.t('No scripts. Add one on the left; it can run at startup, periodically, when a tag changes, when a screen is shown / hidden, or from a widget event (action "script").'))); return; }
    const i = this.scriptSel, fk = 'scr.' + i, trig = s.trigger || 'manual';
    const name = U.el('input', { type: 'text', value: s.name || '', dataset: { fk: fk + '.name' }, onchange: e => { if (!M.renameScript(i, e.target.value)) { App.toast('name is empty or already used'); e.target.value = s.name || ''; } } });
    const trigSel = U.el('select', { dataset: { fk: fk + '.trigger' }, onchange: e => M.setScriptTrigger(i, e.target.value) });
    for (const t of SCHEMA.scriptTriggers) trigSel.append(U.el('option', { value: t, selected: t === trig }, I18N.value(t)));
    if (!SCHEMA.scriptTriggers.includes(trig)) trigSel.append(U.el('option', { value: trig, selected: true }, trig));
    const rows = [Props.row('name', name), Props.row('trigger', trigSel, 'when the script runs')];
    if (trig === 'interval') rows.push(Props.row('interval_ms', Props.editor(s, 'interval_ms', { t: 'number' }, fk), 'period in milliseconds (minimum 10)'));
    if (trig === 'tag') rows.push(Props.row('tags', Props.editor(s, 'tags', { t: 'csv' }, fk), 'comma separated tag names; the script runs when any of them changes'));
    if (trig === 'screen_show' || trig === 'screen_hide') rows.push(Props.row('screen', Props.editor(s, 'screen', { t: 'select', o: [''].concat(M.screenNames()), empty: '(any screen)' }, fk)));
    el.append(U.el('div', { class: 'drv-fields' }, ...rows));
    if (trig === 'tag') {
      const unknown = (Array.isArray(s.tags) ? s.tags : []).filter(t => !M.tagNames().includes(t));
      if (unknown.length) el.append(U.el('div', { class: 'warn' }, 'unknown tags: ' + unknown.join(', ')));
    }

    if (typeof s.file === 'string' && s.code === undefined) {
      el.append(U.el('div', { class: 'drv-fields' }, Props.row('file', Props.editor(s, 'file', { t: 'text' }, fk), 'Lua file, relative to project.json')),
        U.el('div', { class: 'hint' }, 'The code of this script is in an external file; edit it with a text editor (F5 in the runtime reloads it).'));
    } else {
      // typing updates the model directly (no re-render, so the caret stays put); one undo step per focus
      let undoPushed = false;
      const code = U.el('textarea', { class: 'mono script-code', spellcheck: false, dataset: { fk: fk + '.code' }, placeholder: '-- Lua\nif tag.temp > tag.temp_hi then\n  tag.alarm = true\nend',
        value: Array.isArray(s.code) ? s.code.join('\n') : (s.code || ''), onkeydown: U.tabKey,
        oninput: e => { if (!undoPushed) { M.pushUndo(); undoPushed = true; } s.code = e.target.value; if (!M.st.dirty) { M.st.dirty = true; App.toolbar(); } } });
      el.append(code);
    }
    el.append(U.el('details', { class: 'sec' }, U.el('summary', null, 'Lua API'), U.el('pre', { class: 'mono script-help' }, this.SCRIPT_HELP)));
  },
  SCRIPT_HELP: [
    'tag.name / tag["sys.name"]      read or write a tag (bool tags are true / false)',
    'goto_screen("name" [, "anim"])  show a screen (anim: none, fade, slide_left, ...); returns false if unknown',
    'back()                          go back to the previous screen',
    'current_screen()                name of the screen being shown',
    'run("script")                   run another project script',
    'call("fn" [, "arg"])            run a named runtime action (same as the "call" action)',
    'log(...) / print(...)           write to the runtime log (level info)',
    'warn(...)                       write a warning to the runtime log',
    'call("system_log.export" [, "file"])   export the system log as CSV (Logs tab)',
    'call("data_log.sample", "group")        record a data log group now;  call("data_log.export", "group[,file]")',
    'call("alarm_log.export" [, "file"])     call("operation_log.export" [, "file"])',
    'millis()                        milliseconds since start',
    'tag_ok("name")                  true while the tag\'s value is current (connected, read, not old)',
    'os.time()  os.date("%H:%M:%S")  os.clock()',
    'event.trigger                   "startup" | "interval" | "tag" | "screen_show" | "screen_hide" | "action"',
    'event.tag, event.value          the tag that changed (trigger "tag")',
    'event.screen                    the screen shown / hidden',
    'Libraries: string, table, math, utf8, coroutine. No file or process access.',
    'A script is stopped with an error if it runs longer than 500 ms.',
  ].join('\n'),

  // generic array-of-objects editor (driver items / register map / published tags)
  tableEditor(obj, tdef, fk) {
    // (looking must not change the project: a table that is not there stays away until a row is added - for the OPC UA
    // server an empty "tags" publishes nothing, none at all publishes every tag)
    const items = Array.isArray(obj[tdef.key]) ? obj[tdef.key] : [];
    // "tags": ["temp", {"tag": "x", "access": "ro"}] - edit everything in object form (the runtime accepts both)
    items.forEach((it, i) => { if (typeof it === 'string') items[i] = { tag: it }; });
    const tbl = U.el('table', { class: 'grid' });
    tbl.append(U.el('tr', null, ...tdef.columns.map(c => U.el('th', { title: [I18N.named(c.k) ? c.k : '', Props.specLine(c)].filter(Boolean).join(String.fromCharCode(10)) }, I18N.label(c.k))), U.el('th')));
    this.tableWins[tdef.key] = { fk: fk + '.' + tdef.key, win: this.rowsWindow(tbl, items.length, i => {
      const it = items[i];
      // a cell this row does not use (a "period_ms" of a follow item, the value of an alarm that is
      // on when its tag is): dimmed while it is empty, marked when it holds a value that is ignored
      const used = tdef.uses ? tdef.uses(it) : null;
      const cells = tdef.columns.map(c => {
        // a table whose rows are named by others (data log groups): renaming one renames them too
        const target = c.k === 'name' && tdef.onRename ? new Proxy(it, { set: (o, k, v) => { const old = o[k]; o[k] = v; if (k === 'name' && old && v && old !== v) tdef.onRename(old, v); return true; } })
          : c.k === 'tag' && tdef.onTag ? new Proxy(it, { set: (o, k, v) => { o[k] = v; if (k === 'tag') tdef.onTag(o, v); return true; } }) : it;
        // (a tag made by "+" in a row of a driver's map takes the type of the row: round 6 M7)
        const col = c.k === 'tag' && tdef.key === 'map' && typeof obj.type === 'string' ? Object.assign({}, c, { mapRow: { driver: obj.type, row: it } }) : c;
        const td = U.el('td', null, Props.editor(target, c.k, col, fk + '.' + tdef.key + '.' + i));
        if (used && !used.includes(c.k) && !(tdef.always || []).includes(c.k)) {
          const filled = it[c.k] !== undefined && it[c.k] !== '' && !(Array.isArray(it[c.k]) && !it[c.k].length);
          td.className = filled ? 'ignored' : 'unused';
          td.title = I18N.f(filled ? 'Ignored with {0} "{1}"' : 'Not used with {0} "{1}"', I18N.label(tdef.by), I18N.value(it[tdef.by] === undefined ? '' : it[tdef.by], (tdef.columns.find(x => x.k === tdef.by) || {}).vin));
        }
        return td;
      });
      // (an MQTT row can be one JSON message of several tags: its places and tags in a dialog)
      const more = tdef.detail === 'mqtt_message' ? U.el('button', { class: 'mini' + (it.fields ? ' on' : ''), dataset: { fk: fk + '.' + tdef.key + '.' + i + '.message' },
        title: I18N.t('One JSON message of several tags: the places in the message and their tags'),
        onclick: () => this.mqttMessageDialog(it, tdef.key === 'publish') }, it.fields ? I18N.f('{0} tags', Object.keys(it.fields).length) : '{ }')
        // (an alarm can have a procedure: steps of a text and a picture, a contact - shown on the device)
        : tdef.detail === 'alarm_procedure' ? U.el('button', { class: 'mini' + (M.procedureSteps(it) ? ' on' : ''), dataset: { fk: fk + '.' + tdef.key + '.' + i + '.procedure' },
          title: I18N.t('Procedure: what the operator can do about this alarm (steps with a text and a picture, a contact) - shown on the device from the alarm list and the banner'),
          onclick: () => this.alarmProcedureDialog(it) }, M.procedureSteps(it) ? I18N.f('{0} steps', M.procedureSteps(it)) : I18N.t('Procedure')) : null;
      return U.el('tr', null, ...cells, U.el('td', { class: 'act' }, more, U.el('button', { class: 'mini danger', title: I18N.t('Remove this row (Ctrl+Z brings it back)'),
        onclick: () => { M.mutate(() => { items.splice(i, 1); if (!items.length && tdef.emptyMeansAll) delete obj[tdef.key]; }); App.toast(I18N.t('Removed (Ctrl+Z brings it back)'), 2500); } }, '×')));
    }) };
    const add = U.el('button', { class: 'mini', onclick: () => { M.mutate(() => {
      let it = {};
      for (const c of tdef.columns) if (c.opt) continue; else if (c.t === 'tag') it[c.k] = M.tagNames()[0] || ''; else if (c.t === 'select' && c.o && c.o[0]) it[c.k] = c.o[0];
      if (tdef.newItem) it = tdef.newItem(items);
      if (!Array.isArray(obj[tdef.key])) obj[tdef.key] = items;
      items.push(it);
    });
    // the new row in view, its first field to type in (it came below the fold, nothing scrolled)
    // (every table: the cursor stayed in the field it was in before - round 6 L4; a long table has the row drawn first)
    const last = items.length - 1, want = fk + '.' + tdef.key + '.' + last + '.' + (tdef.focusNew || tdef.columns[0].k); let n = 0;
    const look = () => {
      let e = document.querySelector('[data-fk="' + want + '"]');
      const t = this.tableWins[tdef.key];
      if (!e && t && t.win && t.win.tbl.isConnected) { t.win.show(last); e = document.querySelector('[data-fk="' + want + '"]'); }
      if (e) { e.scrollIntoView({ block: 'center' }); e.focus(); if (e.select) e.select(); } else if (n++ < 30) requestAnimationFrame(look);
    };
    requestAnimationFrame(look); } }, '+ row');
    // the whole table to and from a spreadsheet (a register map of a few hundred rows is kept in one)
    const io = U.el('button', { class: 'mini', title: 'The rows as lines of text: copy them into a spreadsheet, or paste lines from one',
      onclick: () => App.rowsCsvDialog(obj, tdef) }, 'Import / export …');
    return U.el('div', { class: tdef.cls || null }, U.el('h4', null, tdef.label), tbl, U.el('div', { class: 'row' }, add, io));
  },

  // ---- the rows of a long table, in a window ------------------------------
  // A table of more than WIN_MIN rows has in the document only the rows that are in view, and some above and below;
  // the others are a gap of their height, and are made when they scroll into view. (Every row of every table was in
  // the document: 2010 tags were 16 000 cells and 6000 fields, the 1000 rows of a driver the same again - review 5
  // PCP4.) A shorter table is drawn whole, as ever.
  // makeRow(i) -> the <tr> of row i. -> the window ({ show(i): bring row i into view }), or null for a short table.
  WIN_MIN: 200, WIN_MORE: 20, winRow: 32,
  wins: [],
  rowsWindow(tbl, n, makeRow) {
    if (n <= this.WIN_MIN) { for (let i = 0; i < n; i++) tbl.append(makeRow(i)); return null; }
    tbl.classList.add('win');
    const cols = tbl.rows[0] ? tbl.rows[0].cells.length : 1;
    const gap = () => U.el('tr', { class: 'win-gap' }, U.el('td', { colSpan: cols }));
    const top = gap(), bottom = gap();
    tbl.append(top, bottom);
    const win = { tbl, n, first: 0, last: 0, row: this.winRow };
    // the box the table scrolls in: the nearest one that scrolls (the driver's page: .drv-main inside its .page - the rows of a
    // long map past the first ones were never drawn there, review 5 Z12)
    const page = () => { for (let e = tbl.parentElement; e; e = e.parentElement) { const o = getComputedStyle(e).overflowY; if (o === 'auto' || o === 'scroll') return e; } return null; };
    win.draw = force => {
      const pg = tbl.isConnected ? page() : null;
      let first = 0, count = 3 * this.WIN_MORE;
      if (pg) {
        const real = top.nextSibling !== bottom ? top.nextSibling.getBoundingClientRect().height : 0;
        if (real > 8) win.row = this.winRow = real;              // (the height of a row as it is drawn; kept for the next time the table is made: its length is right from the start)
        const into = pg.getBoundingClientRect().top - top.getBoundingClientRect().top;       // how far the rows are scrolled past the top of the page (the gap begins where row 0 does)
        first = Math.max(0, Math.min(n - 1, Math.floor(into / win.row) - this.WIN_MORE));
        count = Math.ceil(pg.clientHeight / win.row) + 2 * this.WIN_MORE;
      }
      const last = Math.min(n, first + count);
      if (!force && first === win.first && last === win.last) return;
      // a field of a row that goes: what was typed in it is taken first (leaving a field takes it)
      const ae = document.activeElement, at = ae && tbl.contains(ae) ? ae.closest('tr') : null;
      if (at && at.dataset.win !== undefined && (+at.dataset.win < first || +at.dataset.win >= last) && ae.blur) ae.blur();
      // the rows that stay are left as they are (a field with the cursor in it keeps it); the others go, the new ones come
      const have = new Set();
      for (let r = top.nextSibling; r !== bottom;) { const next = r.nextSibling, i = +r.dataset.win; if (i < first || i >= last) r.remove(); else have.add(i); r = next; }
      let at2 = top.nextSibling;
      for (let i = first; i < last; i++) {
        if (have.has(i)) { at2 = at2.nextSibling; continue; }
        const r = makeRow(i);
        r.dataset.win = String(i);
        tbl.insertBefore(r, at2);
      }
      top.firstChild.style.height = first * win.row + 'px';
      bottom.firstChild.style.height = (n - last) * win.row + 'px';
      win.first = first; win.last = last;
    };
    win.show = i => {
      const pg = page();
      if (!pg || !tbl.isConnected) return;
      const rows = top.getBoundingClientRect().top - pg.getBoundingClientRect().top + pg.scrollTop;       // where row 0 is, in the page
      pg.scrollTop = Math.max(0, rows + i * win.row - pg.clientHeight / 2);
      win.draw();
    };
    win.last = -1;
    win.draw();                                                  // (the first rows now; the right ones when the table is on its page: drawWindows)
    this.wins.push(win);
    return win;
  },
  drawWindows() {
    this.wins = this.wins.filter(w => w.tbl.isConnected);
    for (const w of this.wins) w.draw();
  },
  // A row of a table on the page that is open, into view, its first field with the cursor: the tag i of the Tags page
  // (table 'tags'), or row i of a table of the driver's page ('map'). In a long table the row is not in the document
  // until it is in view - the window brings it (review 5, Z12: a problem of row 1800 opened the page at its top).
  showRow(table, i) {
    let win = null, sel = null;
    if (table === 'tags') {
      if (!this.tagsShown.includes(i)) { this.tagFilter = ''; App.doRefresh(); }        // (the filter hid it)
      win = this.tagsWindow;
      if (win) win.show(this.tagsShown.indexOf(i));
      sel = '[data-fk^="tag.' + i + '."]';
    } else {
      const t = this.tableWins[table];
      if (!t) return null;
      if (t.win && t.win.tbl.isConnected) t.win.show(i);           // (a short table is whole: no window)
      sel = '[data-fk^="' + t.fk + '.' + i + '."]';
    }
    const f = document.querySelector(sel);
    if (f) { f.scrollIntoView({ block: 'center', inline: 'nearest' }); if (f.focus) f.focus(); }
    return f;
  },

  // The procedure of an alarm: its steps (a text, a picture of the project) in order, and a contact. Every change goes
  // into the project at once (one undo step each); steps left without text and picture are dropped on Close.
  alarmProcedureDialog(alarm) {
    const body = U.el('div', { class: 'proc-dlg' });
    const draw = () => {
      body.innerHTML = '';
      const p = alarm.procedure || {}, steps = Array.isArray(p.steps) ? p.steps : [];
      body.append(U.el('div', { class: 'hint' }, I18N.t('What the operator can do before calling maintenance, one step per page on the device: a text (or @id of the texts) and a picture of the project (PNG is fitted to the panel; a JPEG is shown in its own size). The alarm list and the banner mark the alarm; a tap on the mark opens it. Opening it and finishing it are written to the operation log.')));
      steps.forEach((s0, i) => {
        const s = typeof s0 === 'string' ? { text: s0 } : s0;
        body.append(U.el('div', { class: 'proc-step' },
          U.el('div', { class: 'row' }, U.el('b', null, I18N.t('Step') + ' ' + (i + 1)), U.el('span', { class: 'grow' }),
            U.el('button', { class: 'mini', title: 'up', disabled: i === 0, onclick: () => { M.moveProcedureStep(alarm, i, -1); draw(); } }, '↑'),
            U.el('button', { class: 'mini', title: 'down', disabled: i === steps.length - 1, onclick: () => { M.moveProcedureStep(alarm, i, 1); draw(); } }, '↓'),
            U.el('button', { class: 'mini danger', title: 'remove', onclick: () => { M.removeProcedureStep(alarm, i); draw(); } }, '×')),
          U.el('textarea', { rows: 3, value: s.text || '', placeholder: I18N.t('e.g. Check that valve V-3 is open'), dataset: { fk: 'proc.' + i + '.text' },
            onchange: e => M.setProcedureStep(alarm, i, 'text', e.target.value) }),
          U.el('div', { class: 'row' }, U.el('span', null, I18N.t('Picture') + ' '),
            U.el('input', { type: 'text', value: s.image || '', placeholder: I18N.t('(no picture)'), dataset: { fk: 'proc.' + i + '.image' }, style: { flex: 1 },
              onchange: e => M.setProcedureStep(alarm, i, 'image', e.target.value.trim()) }),
            U.el('button', { class: 'mini', title: 'choose an image: PNG, JPEG, BMP or GIF (copied into the project)',
              onclick: async () => { const rel = await App.pickImage(); if (rel) { M.setProcedureStep(alarm, i, 'image', rel); draw(); } } }, '…'))));
      });
      body.append(U.el('div', { class: 'row' }, U.el('button', { dataset: { fk: 'proc.add' }, onclick: () => { M.addProcedureStep(alarm); draw(); } }, I18N.t('+ Step'))));
      body.append(U.el('div', { class: 'row' }, U.el('span', null, I18N.t('Contact') + ' '),
        U.el('input', { type: 'text', value: p.contact || '', placeholder: I18N.t('e.g. Maintenance, ext. 123'), dataset: { fk: 'proc.contact' }, style: { flex: 1 },
          onchange: e => M.setProcedureContact(alarm, e.target.value) })));
    };
    draw();
    // (closed by the button or by Esc: steps left without text and picture go - Esc kept them)
    const tidy = () => {
      const p = alarm.procedure;
      if (p && Array.isArray(p.steps) && p.steps.some(s => s && typeof s === 'object' && !s.text && !s.image))
        M.procedureEdit(alarm, q => { q.steps = q.steps.filter(s => s.text || s.image); });
    };
    App.modal({ title: I18N.f('Procedure of "{0}"', alarm.name || ''), body, onDismiss: tidy, buttons: [{ label: 'Close', onclick: tidy }] });
  },

  // A row of an MQTT driver as one JSON message of several tags: the places in the message (JSON pointers, "/oven/temp")
  // and their tags; for publish also fixed values ("const") and where the time goes ("ts"). Edited on a copy; OK writes
  // it in one undo step. Without places the row is one tag again.
  mqttMessageDialog(it, publish) {
    const pairs = it.fields && typeof it.fields === 'object' ? Object.entries(it.fields).map(([k, v]) => [k, String(v)]) : [];
    const consts = publish && it.const && typeof it.const === 'object' ? Object.entries(it.const).map(([k, v]) => [k, typeof v === 'string' ? v : JSON.stringify(v)]) : [];
    let ts = publish ? String(it.ts || '') : '';
    if (!pairs.length) pairs.push(['/' + (it.tag || 'value'), it.tag || M.tagNames()[0] || '']);
    const table = (title, rows, tagCol, ph) => {
      const box = U.el('div', { class: 'mqtt-msg-part' });
      const draw = () => {
        box.innerHTML = '';
        box.append(U.el('h4', null, I18N.t(title)));
        rows.forEach((r, i) => box.append(U.el('div', { class: 'row mqtt-msg-row' },
          U.el('input', { type: 'text', class: 'mono', value: r[0], placeholder: '/place/in/message', dataset: { fk: 'mqttmsg.' + (tagCol ? 'f' : 'c') + '.' + i + '.key' }, oninput: e => { r[0] = e.target.value.trim(); } }),
          U.el('span', { class: 'dim' }, '→'),
          U.el('input', tagCol ? { type: 'text', list: 'dl-tags', value: r[1], placeholder: 'tag', dataset: { fk: 'mqttmsg.f.' + i + '.tag' }, oninput: e => { r[1] = e.target.value.trim(); } }
                               : { type: 'text', value: r[1], placeholder: ph, dataset: { fk: 'mqttmsg.c.' + i + '.value' }, oninput: e => { r[1] = e.target.value; } }),
          U.el('button', { class: 'mini danger', title: 'remove', onclick: () => { rows.splice(i, 1); draw(); } }, '×'))));
        box.append(U.el('div', { class: 'row' }, U.el('button', { class: 'mini', dataset: { fk: 'mqttmsg.' + (tagCol ? 'f' : 'c') + '.add' },
          onclick: () => { rows.push(['/', tagCol ? (M.tagNames()[0] || '') : '']); draw(); } }, '+')));
      };
      draw();
      return box;
    };
    const tsIn = U.el('input', { type: 'text', class: 'mono', value: ts, placeholder: '/ts', dataset: { fk: 'mqttmsg.ts' }, oninput: e => { ts = e.target.value.trim(); } });
    const body = U.el('div', { class: 'mqtt-msg' },
      U.el('div', { class: 'hint' }, publish
        ? 'The tags are sent together in one JSON message: "/oven/temp" puts the value at {"oven": {"temp": 211.5}}. It goes out again when any of them changes (mode "change") or every interval.'
        : 'The values are taken from one JSON message: "/oven/setpoint" reads {"oven": {"setpoint": 180}}. Only these tags can be written from outside; a place that is missing or null leaves its tag as it is.'),
      table('Places in the message and their tags', pairs, true),
      publish ? table('Fixed values (sent as they are)', consts, false, 'line1 / 12 / true') : null,
      publish ? U.el('div', { class: 'row' }, U.el('label', null, I18N.t('The time (ms) at')), tsIn) : null,
      U.el('div', { class: 'hint' }, 'Remove all the places to make the row one tag again.'));
    const ptr = k => /^\/./.test(k);
    App.modal({ title: publish ? 'Publish: one JSON message' : 'Subscribe: one JSON message', body, buttons: [{ label: 'Cancel' },
      { label: 'OK', primary: true, onclick: () => {
        const f = pairs.filter(r => r[0] || r[1]), c = consts.filter(r => r[0] || r[1]);
        const bad = f.concat(c).find(r => !ptr(r[0])) || (ts && !ptr(ts) ? [ts] : null);
        if (bad) { App.toast(I18N.f('"{0}" is not a place in the message: it starts with / (/oven/temp)', bad[0]), 4000); return false; }
        if (f.some(r => !r[1])) { App.toast(I18N.t('Each place needs a tag'), 3000); return false; }
        const val = s => { const t = s.trim(); if (/^-?\d+(\.\d+)?$/.test(t)) return Number(t); if (t === 'true' || t === 'false') return t === 'true'; return s; };
        M.mutate(() => {
          if (!f.length) { delete it.fields; delete it.const; delete it.ts; if (!it.tag) it.tag = M.tagNames()[0] || ''; return; }
          it.fields = Object.fromEntries(f);
          delete it.tag;
          if (publish && c.length) it.const = Object.fromEntries(c.map(r => [r[0], val(r[1])])); else delete it.const;
          if (publish && ts) it.ts = ts; else delete it.ts;
        });
      } }] });
  },

  // ---- texts: "@id" in widget texts, alarm messages, labels -> the text in the current language
  renderTexts() {
    const page = document.getElementById('view-texts'); page.innerHTML = '';
    const p = M.st.project; if (!p) return;
    const langs = M.languages(), texts = p.texts || {}, fk = 'txt';
    const preview = U.el('select', { onchange: e => { M.st.previewLang = e.target.value; App.doRefresh(); } },
      ...langs.map(l => U.el('option', { value: l, selected: l === M.previewLanguage() }, l)));
    // (as in the Tags view: the id, or the text in any language)
    const filter = U.el('input', { type: 'search', class: 'filter', placeholder: 'filter by id or text', value: this.textFilter, dataset: { fk: 'textfilter' },
      oninput: e => { this.textFilter = e.target.value; this.renderTexts(); document.querySelector('[data-fk="textfilter"]').focus(); } });
    page.append(U.el('div', { class: 'page-head' }, U.el('h3', { style: { margin: 0 } }, 'Texts'), U.el('span', { class: 'dim' }, Object.keys(texts).length + ' texts'),
      U.el('span', { class: 'grow' }), filter, langs.length ? U.el('label', null, 'Preview in', ' ', preview) : null,
      U.el('button', { onclick: () => App.textsCsvDialog() }, 'Import / export …'),
      U.el('button', { class: 'primary', onclick: async () => { const id = await App.prompt('Text id (letters, digits, _ . -)', 'text' + (Object.keys(texts).length + 1)); if (!id) return; this.textFilter = ''; if (!M.addText(id)) { App.toast('name already used or invalid'); this.renderTexts(); } } }, '+ Add text')));
    page.append(U.el('div', { class: 'hint' }, 'Write "@id" as the text of a widget (text, placeholder, options, labels) or as an alarm message: the device shows the text in its language. The language is the tag sys.lang; switch it with the action "language" (or a widget bound to sys.lang). Japanese, Chinese ... need a font that has them: Project tab > Font.'));
    page.append(U.el('div', { class: 'drv-fields' },
      Props.row('languages', Props.editor(p, 'languages', { t: 'csv' }, fk), 'language codes, the first is the default (and what a missing translation falls back to), e.g. ja, en'),
      Props.row('language', Props.editor(p, 'language', { t: 'select', o: [''].concat(langs), empty: langs[0] || '' }, fk), 'the language at start')));
    const tbl = U.el('table', { class: 'grid' });
    tbl.append(U.el('tr', null, U.el('th', null, 'id'), ...langs.map(l => U.el('th', null, l)), U.el('th', null, I18N.label('used')), U.el('th')));
    const uses = M.textUses();
    for (const id of M.filterTexts(this.textFilter)) {
      const t = texts[id];
      const row = U.el('tr', null, U.el('td', null, U.el('input', { type: 'text', value: id, dataset: { fk: fk + '.id.' + id },
        onchange: e => { if (!M.renameText(id, e.target.value)) { App.toast('name already used or invalid'); App.doRefresh(); } } })));
      for (const l of langs) {
        const v = (t || {})[l];
        row.append(U.el('td', { class: v ? '' : 'missing' }, U.el('input', { type: 'text', value: v || '', dataset: { fk: fk + '.' + id + '.' + l },
          onchange: e => M.mutate(() => { p.texts[id] = p.texts[id] || {}; if (e.target.value === '') delete p.texts[id][l]; else p.texts[id][l] = e.target.value; }) })));
      }
      const n = (uses.get(id) || []).length;
      row.append(U.el('td', { class: 'uses' }, n
        ? U.el('button', { class: 'mini', title: 'Show where this text is used', onclick: () => App.usesDialog(id, true) }, String(n))
        : U.el('span', { class: 'dim', title: 'This text is not used anywhere' }, '0')));
      row.append(U.el('td', { class: 'act' }, U.el('button', { class: 'mini danger', title: 'delete', onclick: async () => {
        // (as for a tag: a text in use is not removed without asking)
        if (n && !(await App.ask(I18N.f('The text "{0}" is used in {1} place(s). Delete it?', id, n), 'Delete', 'Keep it', true))) return;
        M.mutate(() => { delete p.texts[id]; });
      } }, '×')));
      tbl.append(row);
    }
    page.append(tbl);
    if (!Object.keys(texts).length) page.append(U.el('div', { class: 'hint' }, 'No texts yet.'));
  },

  // ---- recipes: books of named value sets (project.json "recipes"). The device keeps its own
  // copy once something is saved there (recipes/<book>.json); a deploy does not replace it.
  renderRecipes() {
    const page = document.getElementById('view-recipes'); page.innerHTML = '';
    const p = M.st.project; if (!p) return;
    const r = p.recipes || {}, books = Array.isArray(r.books) ? r.books : [], fk = 'rec';
    page.append(U.el('div', { class: 'page-head' }, U.el('h3', { style: { margin: 0 } }, 'Recipes'), U.el('span', { class: 'grow' }),
      U.el('button', { class: 'primary', onclick: () => { const n = M.addRecipeBook(); if (!n) App.toast('name already used or invalid'); } }, '+ Add recipe book')));
    page.append(U.el('div', { class: 'hint' }, 'A recipe book is a list of tags (items) and named sets of values for them. On the device, the "Recipe table" widget shows a book: pick a recipe, compare it with the current values, write it to the PLC, save the current values as a recipe. Values are checked against the tags\' min / max before anything is written.'));
    if (books.length) {
      page.append(U.el('div', { class: 'drv-fields' },
        ...Props.fields(r, Props.withSpecs('recipes', [{ k: 'level', t: 'number', hint: 'user level needed to write, save or delete recipes on the device (0 / empty = everybody)' },
          { k: 'verify_ms', t: 'number', hint: 'after a write: compare the tags with what was written after this many ms (0 = do not check)' }]), fk)));
    }
    books.forEach((b, bi) => {
      if (!Array.isArray(b.items)) b.items = [];
      const bfk = fk + '.' + bi, items = M.itemTags(b), list = Array.isArray(b.recipes) ? b.recipes : (b.recipes = []);
      const sec = U.el('div', { class: 'log-sec' });
      sec.append(U.el('div', { class: 'page-head' },
        U.el('h4', { style: { margin: 0 } }, U.el('span', null, I18N.t('Recipe book') + ': '), U.el('input', { type: 'text', value: b.name || '', dataset: { fk: bfk + '.name' },
          onchange: e => { if (!M.renameRecipeBook(bi, e.target.value)) { App.toast('name already used or invalid'); App.doRefresh(); } } })),
        U.el('span', { class: 'grow' }),
        U.el('button', { onclick: () => App.recipesCsvDialog(bi) }, 'Import / export …'),
        U.el('button', { class: 'mini danger', title: 'delete', onclick: async () => { if (await App.ask(I18N.f('Delete recipe book "{0}"?', b.name), 'Delete', 'Keep it', true)) M.mutate(() => books.splice(bi, 1)); } }, '×')));
      // (an item may be { "tag", "label", "unit" }: its label and unit stay when the list of tags is edited)
      sec.append(Props.row('items', U.el('input', { type: 'text', value: items.join(', '), placeholder: 'a, b, c', dataset: { fk: bfk + '.items' },
        onchange: e => M.setRecipeItems(b, e.target.value.split(',').map(x => x.trim()).filter(Boolean)) }), 'the tags of this book, comma separated'));
      const tbl = U.el('table', { class: 'grid' });
      tbl.append(U.el('tr', null, U.el('th', null, I18N.label('name')), ...items.map(t => U.el('th', null, t)), U.el('th')));
      list.forEach((rc, ri) => {
        rc.values = rc.values && typeof rc.values === 'object' ? rc.values : {};
        const rfk = bfk + '.r' + ri;
        tbl.append(U.el('tr', null,
          U.el('td', null, U.el('input', { type: 'text', value: rc.name || '', dataset: { fk: rfk + '.name' }, onchange: e => M.mutate(() => { rc.name = e.target.value.trim(); }) })),
          ...items.map(t => U.el('td', null, U.el('input', { type: 'text', value: rc.values[t] === undefined ? '' : String(rc.values[t]), dataset: { fk: rfk + '.' + t },
            onchange: e => M.setRecipeValue(bi, ri, t, e.target.value) }))),
          U.el('td', { class: 'act' }, U.el('button', { class: 'mini danger', title: I18N.t('Remove this row (Ctrl+Z brings it back)'), onclick: () => { M.mutate(() => list.splice(ri, 1)); App.toast(I18N.t('Removed (Ctrl+Z brings it back)'), 2500); } }, '×'))));
      });
      sec.append(tbl, U.el('div', { class: 'row' }, U.el('button', { class: 'mini', onclick: () => M.addRecipe(bi) }, '+ Add recipe')));
      page.append(sec);
    });
    if (!books.length) page.append(U.el('div', { class: 'hint' }, 'No recipe books yet.'));
  },

  // ---- users: who may log in on the device, with which level. Screens and widgets ask for a
  // minimum level ("level" in their properties); the system settings ask for system_level.
  renderUsers() {
    const page = document.getElementById('view-users'); page.innerHTML = '';
    const p = M.st.project; if (!p) return;
    const on = M.usersOn(), fk = 'users';
    const head = U.el('div', { class: 'page-head' }, U.el('h3', { style: { margin: 0 } }, 'Users'),
      U.el('label', { class: 'log-on' }, U.el('input', { type: 'checkbox', checked: on, dataset: { fk: fk + '.on' }, onchange: e => M.setUsers(e.target.checked) }), ' user management'));
    const box = U.el('div', { class: 'log-sec' }, head, U.el('div', { class: 'hint' },
      'Users log in on the device with a PIN (the built-in login screen: action "login", or automatically when something needs a level). '
      + 'Give screens and widgets a minimum level in their properties (Screen > level, Access > level). Level 0 = nobody logged in. '
      + 'Tags for your screens: sys.user.name, sys.user.level, sys.user.level_name, sys.user.logged_in.'));
    page.append(box);
    if (!on) return;
    const u = p.users, levels = M.userLevels();
    box.append(U.el('div', { class: 'drv-fields' }, ...Props.fields(u, [
      { k: 'levels', t: 'csv', hint: 'names of level 1, 2, 3 ... (default: Operator, Maintenance, Admin)' },
      { k: 'system_level', t: 'number', hint: 'level needed to open the system settings on the device (default: the highest level; 0 = no restriction)' },
      { k: 'card_max_level', t: 'number', hint: 'the highest level a card alone logs in (a card reader, "scanner"); above it the PIN is needed (default: one below system_level)' },
      { k: 'auto_logout_s', t: 'number', hint: 'log out after this many seconds without input (default 300, 0 = never)' },
      { k: 'max_failures', t: 'number', hint: 'wrong PINs in a row before the user is locked (default 5)' },
      { k: 'lock_s', t: 'number', hint: 'how long a locked user must wait, in seconds (default 60); each further lock in a row is twice as long, up to one hour' }], fk)));
    if (!Array.isArray(u.list)) u.list = [];
    const tbl = U.el('table', { class: 'grid' });
    tbl.append(U.el('tr', null, ...[I18N.label('name'), I18N.t('Level'), 'PIN', ''].map(h => U.el('th', null, h))));
    u.list.forEach((x, i) => {
      const lf = fk + '.list.' + i;
      const level = U.el('select', { dataset: { fk: lf + '.level' }, onchange: e => M.mutate(() => { x.level = Number(e.target.value); }) },
        ...levels.map((n, li) => U.el('option', { value: li + 1, selected: Number(x.level) === li + 1 }, (li + 1) + '  ' + n)),
        // (a level the list no longer has: as it is - the select showed the first level, and a save kept the other)
        ...(Number(x.level) >= 1 && Number(x.level) <= levels.length ? [] : [U.el('option', { value: x.level, selected: true }, String(x.level) + '  (?)')]));
      const hasPin = !!x.pin_hash || M.validPin(x.pin === undefined ? '' : x.pin);
      const pin = U.el('input', { type: 'password', value: '', placeholder: hasPin ? 'set (type a new one to change)' : 'not set: 4 to 8 digits', autocomplete: 'new-password',
        dataset: { fk: lf + '.pin' }, onchange: e => { const v = e.target.value.trim(); if (v === '') return; if (!M.setUserPin(i, v)) { App.toast('PIN: 4 to 8 digits'); e.target.value = ''; }
          else if (M.weakPin(v)) App.toast('This PIN is one that is tried first (0000, 1234 ...): better type another one', 6000); } });
      tbl.append(U.el('tr', null,
        U.el('td', null, Props.editor(x, 'name', { t: 'text' }, lf)), U.el('td', null, level), U.el('td', null, pin),
        U.el('td', null, U.el('button', { class: 'mini danger', title: I18N.t('delete'), onclick: async () => { if (await App.ask(I18N.f('Delete the user "{0}"?', x.name || ''), 'Delete', 'Keep it', true)) M.removeUser(i); } }, '×'))));
    });
    box.append(U.el('h4', null, 'Users'), tbl, U.el('div', { class: 'row' }, U.el('button', { class: 'mini', onclick: () => M.addUser() }, '+ user')));
    for (const w of M.userProblems()) box.append(U.el('div', { class: 'warn' }, w));
    box.append(U.el('div', { class: 'hint' },
      'PINs are stored as salted hashes, not as text. A PIN is short, so this only keeps it from being read by accident; anyone who has the project file can still try all combinations. '
      + 'Users can also be added, changed and removed on the device (System > Users). Once that was done, the device keeps its own list (project.local.json) and a deploy does not replace it; '
      + 'the Deploy dialog shows this and can remove the device\'s list.'));
  },

  // A new alarm: a name (none was a problem at once), no tag yet, "greater than" (the usual alarm: a level too high;
  // "true" alarmed whenever the tag of the row was not 0)
  newAlarm(items) {
    const names = new Set(items.map(x => x && x.name));
    let n = items.length + 1; while (names.has('alarm' + n)) n++;
    return { name: 'alarm' + n, tag: '', condition: 'gt', severity: SCHEMA.alarmSeverities[0] };
  },
  // a tag chosen for an alarm with no value yet: "true" for an on / off tag, "greater than" for a number
  alarmTagSet(it, name) {
    if (it.value !== undefined && it.value !== '') return;
    const t = ((M.st.project && M.st.project.tags) || []).find(x => x.name === name); if (!t) return;
    if ((t.type || '') === 'bool' && ['gt', 'ge', 'lt', 'le'].includes(it.condition)) it.condition = 'true';
    else if ((t.type || '') !== 'bool' && (t.type || '') !== 'string' && ['true', 'false'].includes(it.condition)) it.condition = 'gt';
  },
  // ---- logs: data log (tag values), alarms, operation log, system log. Each is recorded in its
  // own SQLite database on the device, only while its section exists in project.json.
  // (their defaults - the file, the rows, commit_s: 1 for the alarms and the operation log, 5 for the data log - are the
  // table's: schema.js values; the system log reads neither commit_s nor max_size_mb)
  LOG_DB_FIELDS(log) {
    return Props.withSpecs(log, [{ k: 'path', t: 'text', hint: 'database file, relative to project.json' },
      { k: 'retention_days', t: 'number', hint: 'rows older than this are deleted (0 = keep forever)' },
      { k: 'max_rows', t: 'number', hint: 'oldest rows are deleted above this (0 = unlimited)' },
      { k: 'max_size_mb', t: 'number', hint: 'size of the database in MB; the oldest rows are deleted above this (0 = unlimited)' },
      { k: 'commit_s', t: 'number', hint: 'seconds between writes to the file: fewer writes to an SD card; a power cut loses what was not written yet' }]
      .filter(f => log !== 'system_log' || !['max_size_mb', 'commit_s'].includes(f.k)));      // (the system log reads neither)
  },
  renderLogs() {
    const page = document.getElementById('view-logs'); page.innerHTML = '';
    const p = M.st.project; if (!p) return;
    // the page is long (four logs, each with its settings): a strip at the top that stays, to see
    // which logs record and to jump to one
    const nav = U.el('div', { class: 'page-nav' });
    page.append(nav);
    const section = (key, title, about, body) => {
      const on = M.logOn(key), fk = 'log.' + key;
      nav.append(U.el('button', { class: 'nav-chip' + (on ? ' on' : ''), title: I18N.t(on ? 'Recorded' : 'Not recorded'),
        onclick: () => { const b = document.getElementById('logsec-' + key); if (b) b.scrollIntoView({ block: 'start', behavior: 'smooth' }); } },
        U.el('span', { class: 'nav-dot' }), I18N.t(title)));
      const head = U.el('div', { class: 'page-head' }, U.el('h3', { style: { margin: 0 } }, title),
        U.el('label', { class: 'log-on' }, U.el('input', { type: 'checkbox', checked: on, dataset: { fk: fk + '.on' }, onchange: e => M.setLog(key, e.target.checked) }), ' record'));
      const box = U.el('div', { class: 'log-sec', id: 'logsec-' + key }, head, U.el('div', { class: 'hint' }, about));
      if (on) box.append(...body(p[key], fk));
      page.append(box);
    };
    section('data_log', 'Data log', 'Tag values over time, in groups, for trends and bar charts. A group is recorded at a fixed interval, when one of its tags changes, when a tag turns on, or only when a button asks for it. To take the records out as a CSV file, put the action call data_log.export on a button.',
      (o, fk) => [U.el('div', { class: 'drv-fields' }, ...Props.fields(o, this.LOG_DB_FIELDS('data_log'), fk)),
        this.tableEditor(o, { key: 'groups', label: 'Groups', onRename: (a, b) => M.renameDataLogGroupRefs(a, b), columns: Props.withSpecs('data_log.groups', [{ k: 'name', t: 'text' }, { k: 'trigger', t: 'select', o: SCHEMA.dataLogTriggers, vin: 'data_log.trigger' },
          { k: 'interval_ms', t: 'number', opt: true }, { k: 'tags', t: 'csv', opt: true }, { k: 'trigger_tag', t: 'tag', opt: true }]) }, fk)]);
    section('alarms', 'Alarms', 'A condition on a tag: while it holds, the alarm is raised; every raise and clear is recorded. "true" means the tag is on; the others compare the tag with a value, or with another tag. To take the records out as a CSV file, put the action call alarm_log.export on a button.',
      // (the table first: the settings of acknowledging, shelving, floods and the database came before it, eleven fields)
      (o, fk) => [this.tableEditor(o, { key: 'items', label: 'Alarms', cls: 'alarm-items', focusNew: 'name', newItem: items => this.newAlarm(items), onTag: (it, t) => this.alarmTagSet(it, t), by: 'condition', detail: 'alarm_procedure', always: ['name', 'tag', 'condition', 'severity', 'message', 'equipment', 'ack', 'delay_ms', 'clear_delay_ms', 'shelvable', 'suppress_tag', 'suppress_condition', 'suppress_value', 'first_out'],
          // "true" / "false" compare with nothing; with a tag to compare with, the value is not read; the deadband is for
          // the comparisons of size (gt lt ge le)
          uses: it => ['true', 'false', undefined, ''].includes(it.condition) ? [] : (it.value_tag ? ['value_tag'] : ['value', 'value_tag'])
            .concat(['gt', 'lt', 'ge', 'le'].includes(it.condition) ? ['deadband'] : []), columns: Props.withSpecs('alarms.items', [{ k: 'name', t: 'text' }, { k: 'tag', t: 'tag' }, { k: 'condition', t: 'select', o: SCHEMA.alarmConditions },
          { k: 'value', t: 'text', opt: true }, { k: 'value_tag', t: 'tag', opt: true }, { k: 'severity', t: 'select', o: SCHEMA.alarmSeverities }, { k: 'message', t: 'text', opt: true },
          { k: 'equipment', t: 'text', opt: true }, { k: 'ack', t: 'bool', opt: true },
          { k: 'delay_ms', t: 'number', opt: true }, { k: 'clear_delay_ms', t: 'number', opt: true }, { k: 'deadband', t: 'number', opt: true },
          { k: 'shelvable', t: 'bool', opt: true }, { k: 'suppress_tag', t: 'tag', opt: true }, { k: 'suppress_condition', t: 'select', o: SCHEMA.alarmConditions, opt: true },
          { k: 'suppress_value', t: 'text', opt: true }, { k: 'first_out', t: 'text', opt: true }]) }, fk),
        U.el('details', { class: 'log-more' }, U.el('summary', null, I18N.t('Settings of the alarms: acknowledge, shelve, flood, the database')),
  U.el('div', { class: 'drv-fields' }, ...Props.fields(o, Props.withSpecs('alarms', [{ k: 'ack_level', t: 'number', hint: 'user level needed to acknowledge an alarm on the device (0 / empty = everybody; needs user management)' },
          { k: 'shelve_level', t: 'number', hint: 'user level needed to shelve an alarm (empty = as ack_level)' },
          { k: 'shelve_minutes', t: 'csv', placeholder: '30, 60, 480', hint: 'the times an operator can shelve an alarm for, in minutes (1 to 1440)' },
          { k: 'shelve_reasons', t: 'csv', hint: 'reasons to choose from when shelving (empty = no reason asked)' },
          { k: 'flood_count', t: 'number', hint: 'this many alarms within flood_minutes is an alarm flood (0 = off)' },
          { k: 'flood_minutes', t: 'number', hint: 'the window of flood_count, in minutes' }])
          .concat(this.LOG_DB_FIELDS('alarms')), fk)),
        U.el('div', { class: 'hint' }, 'Alarm flood: when flood_count alarms or more come within flood_minutes, the lists show the most severe and the oldest first under a red line, and mail is sent once for the flood instead of for every alarm (tag sys.alarm.flood). first_out: a group name - of the alarms of a group, the first one raised is marked "1ST" (the cause; the others followed it).'),
        U.el('div', { class: 'hint' }, 'Suppression: while suppress_tag meets suppress_condition (with suppress_value; e.g. the machine is stopped), the alarm is not raised - only recorded as "suppressed". Shelving: an operator holds a row of the alarm list to keep an alarm away for a time; it comes back by itself (shelvable: off forbids it). Tag sys.alarm.shelved; action call "alarm.shelve".'),
        U.el('div', { class: 'hint' }, 'Against a value that wavers around its limit: delay_ms - raised only when the condition has held this long (ms); clear_delay_ms - cleared only when it has been gone this long; deadband - once raised, a comparison (gt lt ge le) clears only this far back over the value (gt 80 with 2: cleared at 78).'),
        U.el('div', { class: 'hint' }, 'ack: the alarm stays in the alarm list until it is acknowledged (default). Show alarms on the screens with the "Alarm list" and "Alarm banner" widgets; tags sys.alarm.active, sys.alarm.unacked, sys.alarm.latest; actions call "alarm.ack" / "alarm.ack_all".'))]);
    section('operation_log', 'Operation log', 'What the operator did on the screens: values written (old and new), screen changes, scripts and functions started from buttons. What is typed into a password field is never stored. To take the records out as a CSV file, put the action call operation_log.export on a button.',
      (o, fk) => [U.el('div', { class: 'drv-fields' }, Props.row('user_tag', Props.editor(o, 'user_tag', { t: 'tag' }, fk), 'string tag holding the current operator; its value is stored with every row'),
        ...Props.fields(o, this.LOG_DB_FIELDS('operation_log'), fk))]);
    section('system_log', 'System log', 'What the runtime says about itself: script errors, devices connected and lost, messages from loading the project, and what scripts write with log() and warn(). To take it out as a CSV file, put the action call system_log.export on a button.',
      (o, fk) => [U.el('div', { class: 'drv-fields' }, ...Props.fields(o, [{ k: 'level', t: 'select', o: ['', 'info', 'warn', 'error'], empty: 'info', hint: 'minimum level that is recorded' }]
        .concat(this.LOG_DB_FIELDS('system_log')), fk))]);
    const names = M.tagNames(), unknown = new Set();
    for (const g of (p.data_log && p.data_log.groups) || []) for (const t of [].concat(g.tags || [], g.trigger_tag || [])) if (!names.includes(t)) unknown.add(t);
    for (const a of (p.alarms && p.alarms.items) || []) for (const t of [].concat(a.tag || [], a.value_tag || [], a.suppress_tag || [])) if (!names.includes(t)) unknown.add(t);
    if (p.operation_log && p.operation_log.user_tag && !names.includes(p.operation_log.user_tag)) unknown.add(p.operation_log.user_tag);
    if (unknown.size) page.append(U.el('div', { class: 'warn' }, 'unknown tags: ' + [...unknown].join(', ')));
  },

  renderProject() {
    const el = document.getElementById('view-project'); el.innerHTML = '';
    const p = M.st.project; if (!p) return;
    const d = p.display = p.display || {}, th = p.theme = p.theme || {};
    // (looking at the project must not add an empty "touch" to it: made by the first value typed)
    const touch = d.touch || new Proxy({}, { set: (o, k, v) => { o[k] = v; if (!d.touch) d.touch = o; return true; } });
    const fk = 'proj';
    el.append(Props.section('Project', true,
      Props.row('title', Props.editor(p, 'title', { t: 'text' }, fk)),
      Props.row('start_screen', Props.editor(p, 'start_screen', { t: 'select', o: M.screenNames() }, fk)),
      ...Props.fields(p, [{ k: 'comm_warning', t: 'bool', hint: 'a red "No connection" badge on every screen while a PLC / device does not answer (default on; values of it are greyed either way)' },
        { k: 'comm_warning_reopen_min', t: 'number', hint: 'the operator can fold the badge to a small symbol with a tap; while the problem lasts it opens again after this many minutes (default 10; 0 = only when something new goes wrong)' }], fk)));
    // a known display: its size and touch correction in one step
    const preset = U.el('select', { dataset: { fk: fk + '.preset' }, onchange: e => { const p0 = SCHEMA.displayPresets[Number(e.target.value)]; if (p0) M.applyDisplayPreset(p0); } },
      U.el('option', { value: '' }, I18N.t('(choose to apply)')), ...SCHEMA.displayPresets.map((p0, i) => U.el('option', { value: i }, p0.name)));
    el.append(Props.section('Display', true,
      Props.row('display preset', preset, I18N.t('Sets the size and the touch correction for a known display.')),
      U.el('div', { class: 'row' }, U.el('button', { dataset: { fk: fk + '.resize' }, title: 'Scale every screen for a display of another size', onclick: () => App.resizeDialog() }, 'Convert to another size…')),
      ...Props.fields(d, Props.withSpecs('display', [{ k: 'width', t: 'number' }, { k: 'height', t: 'number' }, { k: 'zoom', t: 'number', hint: 'SDL window zoom (PC only)' },
        { k: 'rotation', t: 'select', o: ['', '0', '90', '180', '270'] }, { k: 'dpi', t: 'number', hint: 'theme scale' },
        { k: 'max_fps', t: 'number', hint: 'frames per second at most' }, { k: 'draw_share', t: 'number', hint: '% of the time drawing may take at most, so that touch, tags and scripts keep the rest (100 = no limit)' }]), fk + '.display')));
    // touch correction: resistive panels report raw values that have to be mapped to the screen
    const cal = Array.isArray(touch.calibration) && touch.calibration.length === 4 ? touch.calibration : ['', '', '', ''];
    const calib = U.el('div', { class: 'calib' }, ...['left edge', 'top edge', 'right edge', 'bottom edge'].map((name, i) =>
      U.el('label', null, I18N.t(name), U.el('input', { type: 'number', value: cal[i], dataset: { fk: fk + '.calib' + i },
        onchange: e => M.setTouchCalibration(i, e.target.value === '' ? '' : Number(e.target.value)) }))));
    el.append(Props.section('Touch panel', !!(d.touch && Object.keys(d.touch).length),
      Props.row('swap_axes', Props.editor(touch, 'swap_axes', { t: 'bool' }, fk + '.touch'), 'the panel reports X where the screen has Y'),
      // steadying a resistive panel whose readings wander under a finger (src/touch_filter.hpp)
      ...Props.fields(touch, [{ k: 'jitter', t: 'number', hint: 'pixels a finger may wander without anything moving (0 = off; 12 for a resistive panel)' },
        { k: 'smooth', t: 'number', hint: 'readings averaged (1 = as they come; 3)' }, { k: 'settle', t: 'number', hint: 'first readings of a touch left out (0; 1)' }, { k: 'release', t: 'number', hint: 'last readings of a touch left out (0; 1). Every reading is passed on that many samples late' },
        { k: 'lift_ms', t: 'number', hint: 'a lift shorter than this is not a lift (0 = off; 60): a finger dragged over a resistive panel loses contact for a moment, and the drag became a tap' },
        { k: 'scroll_limit', t: 'number', hint: 'pixels before a list scrolls (10; 8 with jitter, which already takes the wander out)' }, { k: 'log', t: 'bool', hint: 'one line per touch in the system log: how far the readings wandered' }], fk + '.touch'),
      Props.row('touch calibration', calib, I18N.t('Raw values the touch panel reports at the edges of the screen (after the axis swap). Take them from a preset, or measure with tools/rpi/touch_raw.py.'))));
    el.append(Props.section('Raspberry Pi (fbdev / drm / evdev)', false,
      ...Props.fields(d, [{ k: 'fbdev', t: 'text', hint: '/dev/fb0' }, { k: 'drm', t: 'text', hint: '/dev/dri/card0' }, { k: 'input', t: 'text', hint: 'empty = auto detect' }], fk + '.display')));
    el.append(Props.section('Boot splash (Raspberry Pi)', false,
      ...Props.fields(d, [{ k: 'splash', t: 'image' }, { k: 'splash_bg', t: 'color' }], fk + '.display'),
      U.el('div', { class: 'hint' }, 'Shown during boot by hml-splash.service (hml_runtime --splash) until the HMI starts. PNG, centred and shrunk to fit; empty = the project title. Background default: black.')));
    // "locale": how dates and decimal numbers are written on the screens (exists only while it says something)
    const locHolder = new Proxy({}, {
      get: (t, k) => (p.locale || {})[k],
      set: (t, k, v) => { p.locale = Object.assign({}, p.locale, { [k]: v }); return true; },
      deleteProperty: (t, k) => { if (p.locale) { delete p.locale[k]; if (!Object.keys(p.locale).length) delete p.locale; } return true; },
      has: (t, k) => !!p.locale && k in p.locale,
    });
    el.append(Props.section('Dates and numbers', !!p.locale,
      ...Props.fields(locHolder, [
        { k: 'date', t: 'select', o: ['', 'ymd', 'dmy', 'mdy'], empty: 'ymd', hint: 'how a date is written on the screens: ymd 2026-11-28, dmy 28.11.2026, mdy 11/28/2026' },
        { k: 'decimal', t: 'select', o: ['', '.', ','], empty: '.', hint: 'the decimal sign of numbers on the screens and of the number pad: 12.5 or 12,5' }], fk + '.locale'),
      U.el('div', { class: 'hint' }, 'Only what an operator reads and types. Logs, CSV exports and the values of tags keep one form.')));
    // "scanner": a barcode or card reader that types like a keyboard (src/scanner.hpp)
    const scHolder = new Proxy({}, {
      get: (t, k) => (p.scanner || {})[k],
      set: (t, k, v) => { p.scanner = Object.assign({}, p.scanner, { [k]: v }); return true; },
      deleteProperty: (t, k) => { if (p.scanner) delete p.scanner[k]; return true; },
      has: (t, k) => !!p.scanner && k in p.scanner,
    });
    const scOn = !!p.scanner;
    const scToggle = U.el('input', { type: 'checkbox', checked: scOn, dataset: { fk: fk + '.scanner.on' },
      onchange: e => M.mutate(() => { if (e.target.checked) p.scanner = p.scanner || {}; else delete p.scanner; }) });
    el.append(Props.section('Barcode / card reader', scOn,
      Props.row('Use a reader', scToggle, 'a barcode or card reader that types like a keyboard (USB): what it reads goes to sys.scan.code, wherever the focus is'),
      ...(scOn ? Props.fields(scHolder, [
        { k: 'pcsc', t: 'bool', label: 'scanner_pcsc', hint: 'also IC card readers through PC/SC (PaSoRi, ACR122U ...): the number of a card put on the reader (Linux: pcscd and libpcsclite1 on the device)' },
        { k: 'tag', t: 'tag', label: 'scanner_tag', hint: 'also written into this tag (a string tag; optional)' },
        { k: 'on_scan', t: 'actions', label: 'on_scan', hint: 'what happens at each scan (optional)' },
        { k: 'end', t: 'select', o: ['', 'timeout'], empty: 'enter', hint: 'enter: the reader ends a code with Enter (most do). timeout: a pause ends it' },
        { k: 'gap_ms', t: 'number', hint: 'ms between the characters of a reader at most: a person types slower' },
        { k: 'min_length', t: 'number', hint: 'the shortest code' }].map(f => Object.assign({}, SCHEMA.spec('scanner', f.k), f)), fk + '.scanner') : []),
      U.el('div', { class: 'hint' }, 'sys.scan.code holds the last code, sys.scan.count counts the scans (the same code twice is seen). The reader must type a US keyboard layout.')));
    // the system settings screens: their language, and the corner that opens them (src/system_access.hpp)
    const saHolder = new Proxy({}, {
      get: (t, k) => (k === 'system_language' ? p.system_language : (p.system_access || {})[k]),
      set: (t, k, v) => { if (k === 'system_language') p.system_language = v; else p.system_access = Object.assign({}, p.system_access, { [k]: v }); return true; },
      deleteProperty: (t, k) => {
        if (k === 'system_language') delete p.system_language;
        else if (p.system_access) { delete p.system_access[k]; if (!Object.keys(p.system_access).length) delete p.system_access; }
        return true;
      },
      has: (t, k) => (k === 'system_language' ? 'system_language' in p : !!p.system_access && k in p.system_access),
    });
    el.append(Props.section('System settings screens', false,
      ...Props.fields(saHolder, [
        { k: 'system_language', t: 'select', o: ['', 'en', 'de', 'ja', 'zh'], empty: '(as the project)', hint: 'the language of the system screens. Empty: the language the project is shown in (Japanese needs a font file of the project)' },
        { k: 'hold', t: 'select', o: ['', 'top_right', 'bottom_left', 'bottom_right', 'none'], empty: 'top_left', hint: 'the corner that opens the system settings when a finger is held on it; none: holding opens nothing' },
        { k: 'hold_s', t: 'number', hint: 'how long to hold it: 2 to 10 seconds (default 3)' }], fk + '.sys'),
      U.el('div', { class: 'hint' }, 'Holding the corner is the same door as a button with { "action": "system" }: with users, the login for the system level comes first. Without users anybody at the device can open the settings this way - add users, or choose none, where that matters (then keep a button that opens them).')));
    // "screen_saver" exists only while it says something
    const ssHolder = new Proxy({}, {
      get: (t, k) => (p.screen_saver || {})[k],
      set: (t, k, v) => { p.screen_saver = Object.assign({}, p.screen_saver, { [k]: v }); return true; },
      deleteProperty: (t, k) => { if (p.screen_saver) { delete p.screen_saver[k]; if (!Object.keys(p.screen_saver).length) delete p.screen_saver; } return true; },
      has: (t, k) => !!p.screen_saver && k in p.screen_saver,
    });
    el.append(Props.section('Screen saver', false,
      ...Props.fields(ssHolder, Props.withSpecs('screen_saver', [
        { k: 'after_s', t: 'number', hint: 'the screen goes dark after this many seconds without a touch (0 / empty = never). The touch that wakes it presses nothing. Can be changed on the device: System > Display' },
        { k: 'wake_on_alarm', t: 'bool', hint: 'a new alarm wakes the screen' },
        { k: 'logout', t: 'bool', hint: 'log the user out when the screen goes dark' }]), fk + '.ss'),
      U.el('div', { class: 'hint' }, 'Raspberry Pi: the backlight is switched off where the display allows it (/sys/class/backlight), else the screen is only made black. Tag sys.screen.off: 1 while dark; write 1 to make it dark now.')));
    // "remote": the VNC server of the device (README: remote display). "on" here = "enabled": true; off takes the
    // section away. Who may connect is the device's (System > Remote: the password), never the project's.
    const rmHolder = new Proxy({}, {
      get: (t, k) => (k === 'on' ? !!(p.remote && p.remote.enabled) : (p.remote || {})[k]),
      set: (t, k, v) => {
        if (k === 'on') { if (v) p.remote = Object.assign({}, p.remote, { enabled: true }); else delete p.remote; return true; }
        p.remote = Object.assign({ enabled: true }, p.remote, { [k]: v });
        return true;
      },
      deleteProperty: (t, k) => { if (k === 'on') delete p.remote; else if (p.remote) delete p.remote[k]; return true; },
      has: (t, k) => (k === 'on' ? !!p.remote : !!p.remote && k in p.remote),
    });
    const rmOn = !!(p.remote && p.remote.enabled);
    el.append(Props.section('Remote display (VNC)', rmOn,
      ...Props.fields(rmHolder, [{ k: 'on', t: 'bool', label: 'remote display', hint: 'the device can be seen and used from a PC or a phone with a VNC viewer' }].concat(!rmOn ? [] : [
        { k: 'port', t: 'number', hint: 'in the viewer: <address of the device>:5900' },
        { k: 'view_only', t: 'bool', hint: 'the viewer only sees the screen: its clicks do nothing' }].map(f => Object.assign({}, SCHEMA.spec('remote', f.k), f))), fk + '.remote'),
      U.el('div', { class: 'hint' }, 'Until a password is set on the device (System > Remote, 6 characters or more), only the device itself can connect: '
        + 'use an SSH tunnel - ssh -L 5900:127.0.0.1:5900 <user>@<device>, then the viewer to localhost:5900. From other machines a viewer must encrypt (VeNCrypt: TigerVNC Viewer); compare the certificate it shows with System > Remote on the device. '
        + 'A password is never written into the project.')));
    // "sound": there at all = sounds are on (src/sound.hpp). "touch" / "alarm": a name, or false ("off" here)
    const sndOff = k => k === 'touch' || k === 'alarm';
    const sndHolder = new Proxy({}, {
      get: (t, k) => (k === 'on' ? !!p.sound : p.sound && sndOff(k) && p.sound[k] === false ? 'off' : (p.sound || {})[k]),
      set: (t, k, v) => {
        if (k === 'on') { if (v) p.sound = p.sound || {}; else delete p.sound; return true; }
        p.sound = Object.assign({}, p.sound, { [k]: sndOff(k) && String(v).trim().toLowerCase() === 'off' ? false : v });
        return true;
      },
      deleteProperty: (t, k) => { if (k === 'on') delete p.sound; else if (p.sound) delete p.sound[k]; return true; },
      has: (t, k) => (k === 'on' ? !!p.sound : !!p.sound && k in p.sound),
    });
    el.append(Props.section('Sound', !!p.sound,
      ...Props.fields(sndHolder, [{ k: 'on', t: 'bool', label: 'sound', hint: 'a sound for a touch and for a new alarm' }].concat(!p.sound ? [] : [
        { k: 'output', t: 'select', o: ['', 'audio', 'gpio', 'none'], empty: '(auto)', hint: 'audio: the sound device (Windows, ALSA). gpio: a buzzer on a GPIO line (Raspberry Pi). auto: gpio when a line is given, else audio' },
        { k: 'volume', t: 'number', ...SCHEMA.spec('sound', 'volume'), hint: 'a buzzer has no volume. Can be changed on the device: System > Sound' },
        { k: 'touch', t: 'text', placeholder: 'click', hint: 'the sound of a touch: click, beep, alarm, a WAV file of the project (assets/tap.wav), or off' },
        { k: 'alarm', t: 'text', label: 'alarm_sound', placeholder: 'alarm', hint: 'the sound of a new alarm: click, beep, alarm, a WAV file of the project, or off' },
        { k: 'alarm_every_s', t: 'number', ...SCHEMA.spec('sound', 'alarm_every_s'), hint: 'the alarm sound starts again every N seconds until the alarms are acknowledged (0 = once)' },
        { k: 'gpio', t: 'number', ...SCHEMA.spec('sound', 'gpio'), hint: 'the GPIO line of the buzzer (Raspberry Pi: the GPIO number, e.g. 18)' },
        { k: 'gpio_active_low', t: 'bool', hint: 'the buzzer sounds while the line is low' },
        { k: 'device', t: 'text', placeholder: 'default', hint: 'Linux: the ALSA device (default, plughw:1,0 ...)' }]), fk + '.snd'),
      U.el('div', { class: 'hint' }, 'A sound file is a WAV (PCM, 8 or 16 bit) inside the project folder. Tags: sys.sound.mute, sys.sound.volume, sys.sound.alarm (1 while the alarm sound is on; a button that writes 0 silences it until the next alarm). A button can play a sound: { "action": "call", "fn": "sound.play", "arg": "beep" }. A device without a sound output stays silent and works as before.')));
    // "mail": there at all = alarms can be mailed (src/mail.hpp)
    const mailHolder = new Proxy({}, {
      get: (t, k) => (k === 'on' ? !!p.mail : (p.mail || {})[k]),
      set: (t, k, v) => { if (k === 'on') { if (v) p.mail = p.mail || { host: '', from: '', to: [] }; else delete p.mail; } else p.mail = Object.assign({}, p.mail, { [k]: v }); return true; },
      deleteProperty: (t, k) => { if (k === 'on') delete p.mail; else if (p.mail) delete p.mail[k]; return true; },
      has: (t, k) => (k === 'on' ? !!p.mail : !!p.mail && k in p.mail),
    });
    // "mail.alarms": an object, or false (no alarm is mailed); exists only while it says something
    const mailAlarms = () => (p.mail && p.mail.alarms && typeof p.mail.alarms === 'object' ? p.mail.alarms : null);
    const mailAlarmHolder = new Proxy({}, {
      get: (t, k) => (k === 'send_alarms' ? (p.mail && p.mail.alarms === false ? false : undefined) : (mailAlarms() || {})[k]),
      set: (t, k, v) => {
        if (k === 'send_alarms') { if (v === false) p.mail.alarms = false; else delete p.mail.alarms; return true; }
        p.mail.alarms = Object.assign({}, mailAlarms(), { [k]: v });
        return true;
      },
      deleteProperty: (t, k) => {
        if (k === 'send_alarms') { if (p.mail) delete p.mail.alarms; return true; }
        const a = mailAlarms(); if (a) { delete a[k]; if (!Object.keys(a).length) delete p.mail.alarms; }
        return true;
      },
      has: (t, k) => (k === 'send_alarms' ? !!p.mail && p.mail.alarms === false : !!mailAlarms() && k in mailAlarms()),
    });
    el.append(Props.section('Mail', !!p.mail,
      ...Props.fields(mailHolder, [{ k: 'on', t: 'bool', label: 'mail', hint: 'alarms are sent by e-mail' }].concat(!p.mail ? [] : [
        { k: 'host', t: 'text', label: 'mail_host', placeholder: 'smtp.example.com', hint: 'the mail server (SMTP)' },
        { k: 'security', t: 'select', o: ['', 'tls', 'none'], empty: 'starttls', hint: 'starttls: secured before anything is sent (port 587). tls: TLS from the first byte (port 465). none: nothing is secured - a relay of your own only' },
        { k: 'port', t: 'number', hint: 'empty: 587 (starttls), 465 (tls), 25 (none)' },
        { k: 'from', t: 'text', label: 'mail_from', placeholder: 'hmi@example.com', hint: 'the address of the sender' },
        { k: 'to', t: 'csv', label: 'mail_to', hint: 'the recipients, separated by commas. Can be changed on the device: System > Mail' },
        { k: 'username', t: 'text', hint: 'the user name for the mail server (empty: no login). The password is not kept in the project: set it on the device, System > Mail' },
        { k: 'verify', t: 'bool', hint: 'check the certificate of the server (leave this on)' },
        { k: 'ca_file', t: 'text', hint: 'a file with the certificate of the CA of the server (empty: the certificates the system trusts)' },
        { k: 'timeout_ms', t: 'number', hint: 'how long to wait for an answer of the server' },
        { k: 'retry_s', t: 'number', hint: 'a mail that was not delivered is sent again after this many seconds, then after 2 times that, 3 times that ...' },
        { k: 'retries', t: 'number', hint: 'how many times it is sent again before it is given up' },
        { k: 'queue', t: 'number', hint: 'how many mails may wait to be sent; beyond it the oldest are dropped' }].map(f => Object.assign({}, SCHEMA.spec('mail', f.k), f))), fk + '.mail'),
      ...(!p.mail ? [] : [U.el('h4', null, I18N.t('Which alarms are mailed')), ...Props.fields(mailAlarmHolder, [
        { k: 'send_alarms', t: 'bool', hint: 'off: no alarm is mailed (a button or a script can still send a mail)' }].concat(p.mail.alarms === false ? [] : [
        { k: 'events', t: 'csv', placeholder: 'raised', hint: 'when: raised (default), cleared, acked - separated by commas' },
        { k: 'severities', t: 'csv', placeholder: '(all)', hint: 'which severities: critical, warning, info ... (empty: all)' },
        { k: 'min_interval_s', t: 'number', ...SCHEMA.spec('mail.alarms', 'min_interval_s'), hint: 'the same alarm is not mailed again sooner than this (seconds)' },
        { k: 'subject', t: 'text', placeholder: '[{project}] {alarm.severity}: {alarm.message}', hint: 'the subject. {tag name} is the value of a tag; {project} {time} {alarm.name} {alarm.message} {alarm.severity} {alarm.value} {alarm.event} {alarm.time} {alarm.user}' },
        { k: 'body', t: 'longtext', placeholder: '{alarm.time}\n{alarm.message}', hint: 'the text of the mail, with the same {names} as the subject' }]), fk + '.mail.alarms')]),
      U.el('div', { class: 'hint' }, 'A new alarm is sent as a mail to the recipients. A mail that cannot be delivered waits and is tried again; the screen never waits for the mail server. The password belongs on the device (System > Mail), not into the project file. A button can send a mail: { "action": "call", "fn": "mail.send", "arg": "Subject\\nText with {tag}" }.')));
    // uploads: the logs as CSV files, handed to a server (src/upload.hpp)
    el.append(Props.section('Uploads', Array.isArray(p.uploads) && p.uploads.length > 0,
      Props.listEditor(p, { k: 'uploads', t: 'list', max: 10, form: true, hint: 'the logs as CSV files, sent to a server',
        fields: Props.withSpecs('uploads', [{ k: 'name', t: 'text' }, { k: 'url', t: 'text', label: 'upload_url', placeholder: 'https://files.example.com/hml/', hint: 'https://server/dir/ (PUT of each file), or a URL to POST to; http:// and ftp://server/dir/ are not secured' },
                 { k: 'method', t: 'select', o: ['', 'post'], empty: 'put', hint: 'put: each file is stored under the URL + its name. post: the file is sent to the URL as it is' },
                 { k: 'logs', t: 'csv', label: 'upload_logs', hint: 'what is sent: data:<group>, alarms, operation, system' },
                 { k: 'username', t: 'text', hint: 'the user name for the server (empty: no login). The password is set on the device: System > Upload' },
                 { k: 'verify', t: 'bool', hint: 'check the certificate of the server (leave this on)' },
                 { k: 'ca_file', t: 'text', hint: 'a file with the certificate of the CA of the server (empty: the certificates the system trusts)' },
                 { k: 'timeout_ms', t: 'number', hint: 'how long to wait for an answer of the server' },
                 { k: 'retry_s', t: 'number', hint: 'a file that was not delivered is sent again after this many seconds, then after 2 times that ...' },
                 { k: 'retries', t: 'number', hint: 'how many times it is sent again; the file is kept after that and goes with the next run' },
                 { k: 'keep', t: 'number', hint: 'how many files may wait to be sent; beyond it the oldest are deleted' },
                 { k: 'enabled', t: 'bool', hint: 'off: kept, not sent' }]),
        item: () => ({ name: 'upload' + ((p.uploads || []).length + 1), url: 'https://', logs: ['alarms'] }) }, fk + '.upl'),
      // (one upload.run without a name runs every upload: a renamed upload is not cut off; pressed again, nothing is added)
      (() => {
        const has = (p.schedules || []).some(sc => sc && [].concat(sc.do || []).some(a => a && a.action === 'call' && a.fn === 'upload.run'));
        return U.el('div', { class: 'row' }, U.el('label'), U.el('button', { class: 'mini', dataset: { fk: fk + '.upl.schedule' }, disabled: has || !(Array.isArray(p.uploads) && p.uploads.length),
          title: has ? 'a schedule sends the uploads already (Schedules)' : 'a schedule that runs every upload of this list at 02:00 every day (change the time under Schedules)',
          onclick: () => {
            M.mutate(() => { if (!Array.isArray(p.schedules)) p.schedules = [];
              p.schedules.push({ name: 'upload_nightly', at: '02:00', catch_up: true, do: [{ action: 'call', fn: 'upload.run' }] }); });
            App.toast(I18N.t('The schedule "upload_nightly" was added (02:00 every day): see Schedules'), 4000);
          } }, has ? 'Sent by a schedule (see Schedules)' : 'Send every night (add a schedule)'));
      })(),
      U.el('div', { class: 'hint' }, 'Nothing is sent by itself: a schedule (every night) or a button sends it - the button above adds the schedule. Each log is written to a CSV file and sent; a file that could not be sent is kept and tried again, also after a restart. The password belongs on the device (System > Upload), not into the project file.')));
    // transfers: values of one device copied to another (src/data_transfer.hpp)
    el.append(Props.section('Transfers', Array.isArray(p.transfers) && p.transfers.length > 0,
      Props.listEditor(p, { k: 'transfers', t: 'list', max: 500, form: true, hint: 'values copied from one tag to another',
        fields: [{ k: 'name', t: 'text' }, { k: 'from', t: 'tag', label: 'transfer_from', hint: 'the tag the value is taken from' }, { k: 'to', t: 'tag', label: 'transfer_to', hint: 'the tag the value is written to' },
                 { k: 'trigger', t: 'select', o: ['', 'cyclic'], empty: '(on change)', hint: 'on change: when the source changes. cyclic: also every period (sets the destination right again when it was changed elsewhere)' },
                 { k: 'every_ms', t: 'number', ...SCHEMA.spec('transfers', 'every_ms'), hint: 'cyclic: the period in ms' },
                 { k: 'scale', t: 'number', ...SCHEMA.spec('transfers', 'scale'), hint: 'the value is multiplied by this' }, { k: 'offset', t: 'number', ...SCHEMA.spec('transfers', 'offset'), hint: '... and this is added' },
                 { k: 'out_of_range', t: 'select', o: ['', 'clamp'], empty: '(not written)', hint: 'a value outside the limits of the destination tag: not written, or the nearest limit is written (clamp)' },
                 { k: 'enabled', t: 'bool', hint: 'off: kept, not run' },
                 { k: 'when', t: 'cond', label: 'transfer_when', hint: 'only while this holds (optional): a tag that is true, or a tag compared with a value' }],
        item: () => ({ name: 'transfer' + ((p.transfers || []).length + 1), from: M.tagNames()[0] || '', to: M.tagNames()[1] || '' }) }, fk + '.xfer'),
      U.el('div', { class: 'hint' }, 'A transfer copies the value of one tag to another: from one PLC to another, or to a higher system. Nothing is written while the driver of either tag has no connection; after the connection is back the transfer waits until the values were read again and goes on with the newest value. A value that is not a number or outside the limits of the destination tag is not written. Transfers that form a ring are not run. On the device: System > Transfers shows what runs and what waits, and why.')));
    // schedules: actions that run by the clock (src/schedule.hpp)
    el.append(Props.section('Schedules', Array.isArray(p.schedules) && p.schedules.length > 0,
      Props.listEditor(p, { k: 'schedules', t: 'list', max: 200, form: true, hint: 'actions that run by the clock',
        fields: [{ k: 'name', t: 'text' }, { k: 'at', t: 'text', placeholder: '08:00', hint: 'HH:MM, or YYYY-MM-DD HH:MM for once' },
                 { k: 'days', t: 'csv', label: 'weekdays', placeholder: 'empty = every day', hint: 'mon, tue, wed, thu, fri, sat, sun (empty = every day)' }, { k: 'enabled', t: 'bool', hint: 'off: kept, not run' },
                 { k: 'catch_up', t: 'bool', hint: 'a time that passed while the device was off runs once when it starts again (within 1 day)' },
                 { k: 'do', t: 'actions', hint: 'what it does: the actions a button can run' }],
        item: () => ({ name: 'schedule' + ((p.schedules || []).length + 1), at: '08:00', do: [M.firstSetAction(true)] }) }, fk + '.sched'),
      U.el('div', { class: 'hint' }, 'A schedule runs the actions a button can run, at a time of day on the days named (or once, at a date). On the device the time, the days and on / off can be changed under System > Schedule; what it does cannot.')));
    // "font" exists only while it names a file
    const fontHolder = new Proxy({}, {
      get: (t, k) => (k === 'file' ? (p.font && p.font.file) : undefined),
      set: (t, k, v) => { if (k === 'file') { if (v) p.font = Object.assign({}, p.font, { file: v }); else delete p.font; } return true; },
      deleteProperty: (t, k) => { if (k === 'file') delete p.font; return true; },
      has: (t, k) => k === 'file' && !!(p.font && p.font.file),
    });
    el.append(Props.section('Font', false,
      Props.row('file', Props.editor(fontHolder, 'file', { t: 'text', placeholder: 'assets/fonts/NotoSansJP-subset.otf' }, fk + '.font'),
        'a TTF / OTF file in the project for every text (any size); empty = the built-in font (English letters only: no ä, é, €). tools/subset_font.py makes a small copy with the characters the project needs'),
      U.el('div', { class: 'row' }, U.el('label'), U.el('button', { class: 'mini', dataset: { fk: fk + '.font.add' }, disabled: !(App.info && App.info.fontsDir), onclick: () => App.addBundledFont('ja') }, 'Add the Japanese font (Noto Sans JP)'),
        U.el('button', { class: 'mini', dataset: { fk: fk + '.font.add_europe' }, disabled: !(App.info && App.info.fontsDir), onclick: () => App.addBundledFont('europe') }, 'Add the font for European languages (Noto Sans)'),
        U.el('button', { class: 'mini', dataset: { fk: fk + '.font.add_sc' }, disabled: !(App.info && App.info.fontsDir), onclick: () => App.addBundledFont('sc') }, 'Add the Simplified Chinese font (Noto Sans SC)'),
        U.el('span', { class: 'dim' }, 'copies it into assets/fonts/ of the project, with its license, and sets it here')),
      U.el('div', { class: 'hint' }, 'European languages: Latin with all accents (ä é ñ ł ő ş …), Greek, Cyrillic, the euro sign (0.2 MB). Japanese: kana and kanji, and the letters of Western Europe (1.2 MB). Simplified Chinese: the hanzi of GB 2312 (1.7 MB). Keep the license of the font next to it (SIL Open Font License: OFL.txt / OFL-NotoSans.txt / OFL-NotoSansSC.txt).')));
    el.append(Props.section('Icons', false,
      U.el('div', { class: 'row' }, U.el('label'), U.el('button', { class: 'mini', dataset: { fk: fk + '.icons.add' }, disabled: !(App.info && App.info.iconsDir), onclick: () => App.addBundledIcons() }, 'Add the preset icons'),
        U.el('span', { class: 'dim' }, 'copies them into assets/icons/ of the project')),
      U.el('div', { class: 'hint' }, 'White pictograms (equipment: motor, pump, fan, oven, conveyor ... and for menus: home, trend, alarm, settings ...) in 24, 32, 48 and 64 px: assets/icons/48/motor.png. '
        + 'Give them a color with the style "image_recolor" (green running, red fault). The list is assets/icons/icons.txt, a picture of all of them assets/icons/preview.png.')));
    el.append(Props.section('Theme', true,
      U.el('div', { class: 'row' }, U.el('button', { dataset: { fk: fk + '.convert_theme' }, title: 'Turn the colours written on the screens over for the other theme', onclick: () => App.themeDialog() }, (th.dark === false) ? 'Convert to a dark theme…' : 'Convert to a light theme…')),
      ...Props.fields(th, [{ k: 'dark', t: 'bool' }, { k: 'primary', t: 'color' }, { k: 'secondary', t: 'color' }, { k: 'font', t: 'font' }], fk + '.theme')));
    const raw = U.el('textarea', { rows: 10, class: 'mono', dataset: { fk: 'project.raw' }, value: JSON.stringify(Object.assign({}, p, { screens: M.screensList() }), null, 2), onchange: e => {
      try { const o = U.parseJson(e.target.value); M.mutate(() => { M.st.project = o; }); } catch (err) { App.toast('JSON: ' + err.message); }
    } });
    el.append(U.el('details', { class: 'sec' }, U.el('summary', null, 'project.json (raw)'), raw));
    // the rotation select stores strings; the runtime wants a number
    if (typeof d.rotation === 'string') { d.rotation = Number(d.rotation) || 0; if (!d.rotation) delete d.rotation; }
  },
};
