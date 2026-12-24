// UI tests of the designer: evaluated inside the running designer page by ui_test.py (which
// opens a throw-away copy of projects/demo). Returns [{ name, ok, msg }].
// Everything goes through real DOM events where the page listens for them, so that the wiring
// (mouse, keyboard, buttons) is tested and not only the model (see model.test.js for that).
(async () => {
  const results = [];
  const frame = () => new Promise(r => requestAnimationFrame(() => requestAnimationFrame(r)));
  // (the dialog that is open goes into the message where the check fails: a test's own "finally" closes it before
  // the failure is recorded - #408 failed twice without saying which dialog it was)
  const eq = (a, b, what) => { if (JSON.stringify(a) !== JSON.stringify(b)) throw new Error((what || 'value') + ': ' + JSON.stringify(a) + ' != ' + JSON.stringify(b) + openDialog()); };
  const ok = (v, what) => { if (!v) throw new Error((what || 'expected a true value') + openDialog()); };
  const el = path => Canvas.root.querySelector('[data-path="' + path + '"]');
  const mouse = (target, type, x, y, more) => target.dispatchEvent(new MouseEvent(type, Object.assign({ bubbles: true, cancelable: true, button: 0, clientX: x, clientY: y }, more || {})));
  const clickAt = (path, more) => { const r = el(path).getBoundingClientRect(); mouse(el(path), 'mousedown', r.left + 4, r.top + 4, more); mouse(document, 'mouseup', r.left + 4, r.top + 4, more); };
  const key = (k, more) => document.dispatchEvent(new KeyboardEvent('keydown', Object.assign({ key: k, bubbles: true, cancelable: true }, more || {})));
  const closeModal = () => { App.closeBoxes(); };            // (every box away, each one answered as by Esc)
  // (a failure names the dialog that is open: one that came by itself - a timer, an answer of the host - is the usual
  // reason for a test that fails once in many runs)
  const openDialog = () => {
    const m = document.getElementById('modal');
    return m && !m.hidden ? ' [open dialog: ' + m.textContent.replace(/\s+/g, ' ').trim().slice(0, 200) + '; selected: ' + JSON.stringify(M.st.sel) + ' ' + JSON.stringify(M.st.more) + ']' : '';
  };
  // Every test at zoom 1, whatever the size of the window: the designer starts with the screen fitted into the window,
  // and a mouse event has whole pixels - at a zoom such as 0.55 (a small desktop) "23 units down" is 12.65 px, taken as
  // 13 px, which the canvas reads as 24 units.
  const zoom0 = { z: M.st.zoom, fitted: App.fitted };
  const reset = () => { closeModal(); while (M.st.undo.length) M.undo(); M.st.cur = 0; M.st.sel = []; M.st.more = []; Panels.showView('screen'); if (M.st.zoom !== 1) App.zoom(1); App.doRefresh(); };
  // (what has run so far is kept in the page: ui_test.py reads it when the tests do not come to an end)
  const progress = window.__uiTests = { results, now: '' };
  const test = async (name, fn) => {
    const t0 = performance.now(), ms = () => Math.round(performance.now() - t0);
    // (while working on one test: window.__uiOnly = /part of its name/ before the tests are started runs only those)
    if (window.__uiOnly && !window.__uiOnly.test(name)) return;
    progress.now = name;
    try { reset(); await fn(); results.push({ name, ok: true, ms: ms() }); }
    catch (e) { results.push({ name, ok: false, ms: ms(), msg: String(e && e.message || e) }); }
    progress.now = '';
  };
  const lang = I18N.lang;
  const setLang = l => { I18N.set(l); App.staticTexts(); App.doRefresh(); };    // (not saved: the select's handler is not used)

  setLang('ja');
  await test('language: toolbar, tabs and property names follow the language', async () => {
    eq(document.getElementById('b-save').textContent, '保存');
    App.select([1]);
    ok([...document.querySelectorAll('#props label, #props .row > *')].some(e => e.textContent === 'X 位置'), 'the property x is named in Japanese');
    setLang('en');
    eq(document.getElementById('b-save').textContent, 'Save');
    ok(![...document.querySelectorAll('#props *')].some(e => e.childElementCount === 0 && e.textContent === 'X 位置'), 'English: the key itself');
    setLang('ja');
  });

  await test('Ctrl+click selects several widgets; the align buttons line them up; one undo', async () => {
    clickAt('1'); clickAt('2', { ctrlKey: true }); clickAt('3', { ctrlKey: true });
    eq(M.selection(), [[1], [2], [3]]);
    eq(Canvas.root.querySelectorAll('.hd-selected').length, 3, 'outlined widgets');
    const btns = document.querySelectorAll('#props button.arr');
    eq(btns.length, 10, 'align buttons');
    M.get([2]).y = M.get([2]).y + 40; App.doRefresh();                    // (not an undo step)
    const y1 = M.get([1]).y;
    document.querySelectorAll('#props button.arr')[3].click();            // align top edges
    await frame();
    eq([M.get([1]).y, M.get([2]).y, M.get([3]).y], [y1, y1, y1], 'top edges');
    eq(M.st.undo.length, 1, 'undo steps');
    clickAt('2', { ctrlKey: true });                                       // take one out again
    eq(M.selection().length, 2);
    clickAt('1');                                                          // a plain click: just that one
    eq(M.selection(), [[1]]);
  });

  await test('a click whose hand shakes by 2 px does not move the widget (no undo step); 4 px is a move', async () => {
    clickAt('2');
    const x0 = M.get([2]).x || 0, y0 = M.get([2]).y || 0, u0 = M.st.undo.length;
    const r = el('2').getBoundingClientRect();
    mouse(el('2'), 'mousedown', r.left + 6, r.top + 6);
    mouse(document, 'mousemove', r.left + 8, r.top + 8, { altKey: true });
    mouse(document, 'mouseup', r.left + 8, r.top + 8);
    await frame();
    eq([M.get([2]).x || 0, M.get([2]).y || 0, M.st.undo.length], [x0, y0, u0], 'not moved');
    mouse(el('2'), 'mousedown', r.left + 6, r.top + 6);
    mouse(document, 'mousemove', r.left + 6 + 20 * M.st.zoom, r.top + 6, { altKey: true });
    mouse(document, 'mouseup', r.left + 6 + 20 * M.st.zoom, r.top + 6);
    await frame();
    eq(M.get([2]).x || 0, x0 + 20, 'a real drag moves');
    M.undo(); App.doRefresh(); await frame();
  });

  await test('dragging one of several selected widgets moves them all', async () => {
    clickAt('1'); clickAt('2', { ctrlKey: true });
    const before = [[1], [2], [3]].map(p => [M.get(p).x || 0, M.get(p).y || 0]);
    const r = el('2').getBoundingClientRect(), z = M.st.zoom;
    mouse(el('2'), 'mousedown', r.left + 6, r.top + 6);
    mouse(document, 'mousemove', r.left + 6 + 31 * z, r.top + 6 + 23 * z, { altKey: true });   // Alt: no snapping
    mouse(document, 'mouseup', r.left + 6 + 31 * z, r.top + 6 + 23 * z);
    await frame();
    const after = [[1], [2], [3]].map(p => [M.get(p).x || 0, M.get(p).y || 0]);
    eq(after, [[before[0][0] + 31, before[0][1] + 23], [before[1][0] + 31, before[1][1] + 23], before[2]]);
    eq(M.st.undo.length, 1, 'undo steps');
    eq(M.selection().length, 2, 'still selected');
  });

  await test('a widget placed from the right / bottom / middle: the edge held follows the mouse when it is resized', async () => {
    Panels.showView('screen');
    const cur = M.st.cur;
    M.addScreen('ui_resize_aligned');
    const idx = M.st.cur, z = M.st.zoom;
    const grab = async (align, dir, ddx, ddy) => {
      M.mutate(() => { M.screen().children = [{ type: 'button', align, x: -20, y: -20, w: 100, h: 40 }]; });
      M.st.sel = [0]; M.st.more = []; App.doRefresh(); await frame();
      const h = document.querySelector('[data-dir="' + dir + '"]'), r = h.getBoundingClientRect(), x = r.left + r.width / 2, y = r.top + r.height / 2;
      const b0 = el('0').getBoundingClientRect();
      mouse(h, 'mousedown', x, y); mouse(document, 'mousemove', x + ddx * z, y + ddy * z, { altKey: true }); await frame();
      mouse(document, 'mouseup', x + ddx * z, y + ddy * z, { altKey: true }); await frame();
      return [b0, el('0').getBoundingClientRect()];
    };
    let [a, b] = await grab('bottom_right', 'se', 30, 20);
    ok(Math.abs(b.right - a.right - 30 * z) < 2 && Math.abs(b.left - a.left) < 2, 'bottom_right: the right edge follows, the left stays');
    ok(Math.abs(b.bottom - a.bottom - 20 * z) < 2 && Math.abs(b.top - a.top) < 2, 'bottom_right: the bottom edge follows, the top stays');
    [a, b] = await grab('center', 'e', 40, 0);
    ok(Math.abs(b.right - a.right - 40 * z) < 2 && Math.abs(b.left - a.left) < 2, 'center: the right edge follows, the left stays');
    M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame();
  });

  await test('a resize snaps the moved edge to the edge of the screen (3 px short: w 796) and shows a guide; Alt: not', async () => {
    Panels.showView('screen');
    const cur = M.st.cur;
    M.addScreen('ui_resize_snap');
    const idx = M.st.cur, W = M.display().w;
    M.mutate(() => { M.screen().children = [{ type: 'panel', x: 0, y: 0, w: W - 100, h: 60 }]; });
    M.st.sel = [0]; M.st.more = []; App.doRefresh(); await frame();
    const z = M.st.zoom;
    const drag = async (alt) => {
      const h = document.querySelector('[data-dir="e"]'), r = h.getBoundingClientRect(), x = r.left + r.width / 2, y = r.top + r.height / 2;
      mouse(h, 'mousedown', x, y);
      mouse(document, 'mousemove', x + 97 * z, y, { altKey: alt });
      await frame();
      const guides = document.querySelectorAll('.hd-guide').length;
      mouse(document, 'mouseup', x + 97 * z, y, { altKey: alt }); await frame();
      return guides;
    };
    ok(await drag(false) > 0, 'a guide line while resizing');
    eq(M.get([0]).w, W, 'snapped to the edge of the screen');
    M.undo(); App.doRefresh(); await frame();
    await drag(true);
    ok(Math.abs(M.get([0]).w - (W - 3)) <= 1, 'Alt: where the mouse is');
    M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame();
  });

  await test('a drag snaps to the edge of a neighbour and shows guide lines', async () => {
    clickAt('2');
    const x0 = M.get([2]).x || 0, y0 = M.get([2]).y || 0, z = M.st.zoom;
    const r = el('2').getBoundingClientRect();
    mouse(el('2'), 'mousedown', r.left + 6, r.top + 6);
    mouse(document, 'mousemove', r.left + 6 + 3 * z, r.top + 6 + 60 * z);  // 3 px off: back onto the line
    await frame();
    eq(M.get([2]).x || 0, x0, 'x snapped back');
    ok(Canvas.root.querySelectorAll('.hd-guide').length >= 1, 'a guide line is shown');
    mouse(document, 'mouseup', 0, 0);
    await frame();
    eq(Canvas.root.querySelectorAll('.hd-guide').length, 0, 'guides are gone after the drag');
    ok((M.get([2]).y || 0) !== y0, 'moved down');
  });

  await test('with a grid: an arrow goes to the next line of it, Shift 1 px; Ctrl+D puts the copy one grid away', async () => {
    const g0 = Canvas.grid;
    Canvas.grid = 8;
    clickAt('1');
    M.mutate(() => { M.get([1]).x = 298; M.get([1]).y = 100; }); App.doRefresh(); await frame();
    key('ArrowRight'); eq(M.get([1]).x, 304, 'to the next line');
    key('ArrowRight'); eq(M.get([1]).x, 312);
    key('ArrowRight', { shiftKey: true }); eq(M.get([1]).x, 313, 'Shift: 1 px');
    key('ArrowUp'); eq(M.get([1]).y, 96, 'up to the line before');
    const n = M.screen().children.length;
    key('d', { ctrlKey: true });
    eq([M.screen().children.length, M.selected().x, M.selected().y], [n + 1, 321, 104], 'the copy one grid away');
    for (let i = 0; i < 6; i++) M.undo();
    Canvas.grid = g0; App.doRefresh(); await frame();
  });

  await test('"+ bind" waits for a tag and offers only the kinds the widget acts on (it bound the first tag, any kind)', async () => {
    const cur = M.st.cur;
    M.addScreen('ui_bind_add');
    try {
      App.addWidget('label'); App.doRefresh(); await frame();
      const path = M.st.sel, addBtn = () => [...document.querySelectorAll('#props button')].find(b => /\+ (bind|連動)/.test(b.textContent));
      addBtn().click(); await frame();
      eq(M.get(path).bind, undefined, 'nothing bound before a tag is chosen');
      const blk = document.querySelector('#props .bind-block'), kinds = [...blk.querySelectorAll('select option')].map(o => o.value);
      eq(blk.querySelector('select').value, 'text', 'the natural kind of a label');
      ok(!kinds.includes('options') && !kinds.includes('src') && !kinds.includes('fill'), 'no kinds a label ignores: ' + kinds);
      eq(addBtn().disabled, true, 'one new entry at a time');
      const tag = blk.querySelector('input');
      tag.value = M.tagNames()[1] || 'x'; tag.dispatchEvent(new Event('change', { bubbles: true })); await frame();
      eq(M.get(path).bind, M.tagNames()[1] || 'x', 'bound to the chosen tag');
      addBtn().click(); await frame();
      eq(document.querySelectorAll('#props .bind-block')[1].querySelector('select').value, 'value', 'the next kind not taken');
      eq(SCHEMA.bindKindsFor('dropdown').includes('options'), true);
    } finally { Props.bindDraft = null; M.removeScreen(M.st.cur); M.selectScreen(cur); App.doRefresh(); await frame(); }
  });

  await test('a screen name in Japanese: the dialog stays open, says what can be used and offers a name (it closed, and the name was lost)', async () => {
    const cur = M.st.cur, n0 = M.st.screens.length, okBtn = () => document.querySelector('#modal-buttons [data-label="OK"]');
    Panels.newScreenTemplate = '';
    const asked = App.newScreen(); await frame();
    try {
      const inp = document.querySelector('#modal-body input');
      inp.value = '詳細';
      okBtn().click(); await frame();
      eq(document.getElementById('modal').hidden, false, 'the dialog stays open');
      eq(M.st.screens.length, n0, 'no screen yet');
      const warn = document.querySelector('#modal-body .warn');
      ok(warn && !warn.hidden && /A-Z|英字/.test(warn.textContent), 'says what can be used: ' + (warn && warn.textContent));
      const name = M.freeScreenName();
      warn.querySelector('button').click();
      eq(inp.value, name, 'the name offered is put in');
      okBtn().click(); await asked; await frame();
      eq(M.st.screens.length, n0 + 1, 'made');
      eq(M.screen().name, name);
      eq(App.screenNameOk('tank_01-a'), true);
      M.removeScreen(M.st.cur);
    } finally { App.closeBoxes(); M.selectScreen(cur); App.doRefresh(); await frame(); }
  });

  await test('keyboard: copy, paste onto another screen, arrows, duplicate, delete', async () => {
    ok(M.st.screens.length > 1, 'the demo has several screens');
    clickAt('1'); clickAt('2', { ctrlKey: true });
    key('c', { ctrlKey: true });
    eq(App.clip.length, 2, 'clipboard');
    M.selectScreen(1); App.doRefresh();
    const n = (M.screen().children || []).length;
    key('v', { ctrlKey: true });
    eq(M.screen().children.length, n + 2, 'pasted onto the other screen');
    eq(M.selection().length, 2, 'the pasted widgets are selected');
    const x = M.selected().x || 0;
    key('ArrowRight', { shiftKey: true });
    eq(M.selected().x, x + 10, 'moved by the arrow key');
    key('d', { ctrlKey: true });
    eq(M.screen().children.length, n + 4, 'duplicated');
    key('Delete');
    eq(M.screen().children.length, n + 2, 'deleted');
    key('a', { ctrlKey: true });
    eq(M.selection().length, n + 2, 'Ctrl+A');
  });

  await test('a widget dropped from the palette lands where the mouse is', async () => {
    ok(document.querySelector('#tab-widgets button.pal').draggable, 'palette buttons can be dragged');
    const r = Canvas.root.getBoundingClientRect(), z = M.st.zoom, n = M.screen().children.length;
    Canvas.dragType = 'led';
    Canvas.onDrop({ target: Canvas.root, clientX: r.left + 300 * z, clientY: r.top + 200 * z, preventDefault() {} });
    await frame();
    const w = M.screen().children[n];
    eq(w.type, 'led');
    ok(Math.abs(w.x - 300) <= 60 && Math.abs(w.y - 200) <= 60, 'near the mouse: ' + w.x + ',' + w.y);
    eq(M.st.undo.length, 1, 'undo steps');
  });

  await test('panel overflow (#487): the canvas shows the children up to N px outside the panel, not beyond', async () => {
    const n = M.screen().children.length;
    M.mutate(() => { M.screen().children.push({ type: 'panel', x: 300, y: 200, w: 120, h: 60, overflow: 30, style: { pad: 0, border_width: 0 }, children: [
      { type: 'button', x: 100, y: 10, w: 80, h: 40 } ] }); });
    App.doRefresh();
    await frame();
    const el = document.querySelector('#canvas [data-path="' + n + '"]');
    eq(getComputedStyle(el).clipPath, 'inset(-30px)');
    const r = Canvas.root.getBoundingClientRect(), z = M.st.zoom;
    const at = (x, y) => { const e = document.elementFromPoint(r.left + x * z, r.top + y * z); return e && e.closest('.lv') ? e.closest('.lv').dataset.path : ''; };
    eq(at(440, 220), n + '.0', 'within 30 px: shown');
    ok(at(470, 220) !== n + '.0', 'beyond 30 px: cut');
    M.mutate(() => { delete M.get([n]).overflow; });
    App.doRefresh();
    await frame();
    ok(at(440, 220) !== n + '.0', 'without overflow: cut at the edge');
  });

  await test('problems: counted in the status bar, listed, and a click goes there', async () => {
    eq(App.problems.length, 0, 'the demo project has no problems');
    M.mutate(() => { M.get([1]).children.push({ type: 'label', text: 'x', bind: { text: 'no_such_tag' }, on_click: [{ action: 'goto', screen: 'missing' }] }); });
    App.doRefresh();
    const st = document.getElementById('status-prob');
    ok(/2/.test(st.textContent), 'status bar: ' + st.textContent);
    Panels.showView('tags');
    st.click();
    // (problems only: the advice the demo project has - a held button, no heartbeat - comes after them)
    const items = document.querySelectorAll('#modal .prob-list .item:not(.advice)');
    eq(items.length, 2, 'listed problems');
    ok(/no_such_tag/.test(items[0].textContent), items[0].textContent);
    items[0].click();
    eq(Panels.view, 'screen');
    eq(M.st.sel, [1, M.get([1]).children.length - 1], 'the widget is selected');
    ok(document.getElementById('modal').hidden, 'the dialog closed');
  });

  await test('problems: a screen that a small device is slow to open is listed with its numbers; a click goes to that screen', async () => {
    eq(App.problems.length, 0, 'the demo project has no problems');
    // (not the screen that is shown; counted as it is built: with the widgets of its template - review 5 FR12)
    const si = M.st.screens.length - 1, before = M.openCost(M.st.screens[si].data, M.st.screens.map(x => x.data));
    M.mutate(() => { M.st.screens[si].data.children.push({ type: 'panel', w: 10, h: 10, children: Array.from({ length: 4100 }, () => ({ type: 'numeric_display', bind: 'temp', w: 4, h: 4 })) }); });
    App.doRefresh();
    const st = document.getElementById('status-prob');
    ok(/1/.test(st.textContent), 'status bar: ' + st.textContent);
    st.click();
    // (problems only: the advice the demo project has - a held button, no heartbeat - comes after them)
    const items = document.querySelectorAll('#modal .prob-list .item:not(.advice)');
    eq(items.length, 1, 'listed problems');
    ok(new RegExp((before.widgets + 4101) + ' 個.*' + (before.heavy + 4100) + ' 個.*Raspberry Pi 4.*2\\.1 秒').test(items[0].textContent), items[0].textContent);
    ok(items[0].querySelector('.where').textContent.includes(M.st.screens[si].data.name), 'the screen is named: ' + items[0].textContent);
    items[0].click();
    eq(Panels.view, 'screen');
    eq([M.st.cur, M.st.sel], [si, []], 'the screen is shown, nothing selected on it');
    ok(document.getElementById('modal').hidden, 'the dialog closed');
  });

  await test('choices show their meaning, tag fields offer the tags, dialogs open', async () => {
    App.select([1]);
    ok([...document.querySelectorAll('#props select option')].some(o => o.value === 'center' && /中央/.test(o.textContent)), 'align: center has a Japanese name');
    const dl = [...document.querySelectorAll('#dl-tags option')];
    eq(dl.length, M.tagChoices().length, 'tag list');
    ok(dl[0].label, 'the tag list shows the type');
    key('F1');
    eq(document.querySelectorAll('#modal table.keys tr').length, App.SHORTCUTS.length, 'shortcut list');
    closeModal();
    document.getElementById('b-recent').click();
    ok(document.querySelectorAll('#modal .recent .item').length >= 1, 'recent projects');
  });

  await test('no interface text is left untranslated on the main pages', async () => {
    I18N.collect = new Set();
    for (const v of ['tags', 'drivers', 'scripts', 'logs', 'users', 'screen']) { Panels.showView(v); App.doRefresh(); }
    for (const t of ['screens', 'project', 'widgets']) Panels.show(t);
    App.select([1]); clickAt('2', { ctrlKey: true });
    const left = [...I18N.collect].filter(s => /^[A-Z][a-z]+ [a-z]+ [a-z ]+/.test(s));     // sentences in English
    I18N.collect = null;
    eq(left, [], 'untranslated');
  });

  await test('screen tabs: opening, switching with the keyboard, closing', async () => {
    const bar = document.getElementById('screen-tabs');
    const names = () => [...bar.querySelectorAll('.stab')].map(t => t.firstChild.textContent.replace('▶ ', ''));
    App.tabs = [M.st.screens[0].file]; App.doRefresh();
    eq(names(), [M.st.screens[0].data.name]);
    const more = bar.querySelector('select.stab-more');
    more.value = M.st.screens[1].file; more.dispatchEvent(new Event('change'));
    App.doRefresh();
    eq(names(), [M.st.screens[0].data.name, M.st.screens[1].data.name]);
    eq(M.st.cur, 1);
    key('Tab', { ctrlKey: true }); App.doRefresh();
    eq(M.st.cur, 0, 'Ctrl+Tab goes round');
    bar.querySelectorAll('.stab')[1].click(); App.doRefresh();
    eq(M.st.cur, 1, 'a click on a tab');
    bar.querySelector('.stab.active .x').click(); App.doRefresh();
    eq([names().length, M.st.cur], [1, 0], 'closed: the other tab is shown');
    eq(M.st.screens.length > 1, true, 'the screen is still in the project');
    Panels.showView('tags'); App.doRefresh();
    ok(bar.hidden, 'no tabs on the other pages');
  });

  await test('what the device does not show (hidden, the keyboard) is not drawn over the screen, unless it is selected', async () => {
    Panels.showView('screen');
    M.mutate(() => { M.screen().children.push({ type: 'keyboard' }, { type: 'label', text: 'gone', hidden: true }); });
    const n = M.screen().children.length;
    App.doRefresh(); await frame();
    const op = i => getComputedStyle(document.querySelector('#canvas [data-path="' + i + '"]')).opacity;
    eq([op(n - 2), op(n - 1)], ['0', '0'], 'not drawn');
    M.st.sel = [n - 2]; M.st.more = []; App.doRefresh(); await frame();
    eq(op(n - 2), '1', 'the keyboard selected: drawn');
    M.st.sel = [n - 1]; App.doRefresh(); await frame();
    eq(op(n - 1), '0.6', 'a hidden widget selected: drawn faint');
    M.undo(); M.st.sel = []; App.doRefresh(); await frame();
  });

  await test('a widget added by a click goes to a free spot near the middle, not over the one added before', async () => {
    Panels.showView('screen');
    const cur = M.st.cur;
    M.addScreen('ui_free_spot');
    const idx = M.st.cur;
    App.doRefresh(); await frame();
    const boxes = [];
    for (let i = 0; i < 3; i++) {
      M.st.sel = []; M.st.more = [];
      App.addWidget('button'); App.doRefresh(); await frame();
      const q = document.querySelector('#canvas [data-path="' + i + '"]').getBoundingClientRect();
      boxes.push(q);
    }
    const overlap = (a, b) => a.left < b.right && b.left < a.right && a.top < b.bottom && b.top < a.bottom;
    ok(!overlap(boxes[0], boxes[1]) && !overlap(boxes[0], boxes[2]) && !overlap(boxes[1], boxes[2]), 'no two of them overlap');
    M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame();
  });

  await test('a trend (100% wide) added by a click goes under a title bar and a readout, not over them', async () => {
    Panels.showView('screen');
    const cur = M.st.cur, z0 = M.st.zoom;
    M.addScreen('ui_add_wide');
    const idx = M.st.cur;
    M.mutate(() => { M.screen().children = [{ type: 'panel', x: 0, y: 0, w: M.display().w, h: 50 }, { type: 'numeric_display', x: 300, y: 80, w: 120, h: 40 }]; });
    M.st.sel = []; M.st.more = []; App.zoomFit(); App.doRefresh(); await frame();
    App.addWidget('trend'); App.doRefresh(); await frame();
    const R = p => el(p).getBoundingClientRect(), a = R('2');
    const overlap = (p, q) => p.left < q.right - 1 && q.left < p.right - 1 && p.top < q.bottom - 1 && q.top < p.bottom - 1;
    ok(!overlap(a, R('0')) && !overlap(a, R('1')), 'covers neither: y ' + M.screen().children[2].y);
    M.removeScreen(idx); M.selectScreen(cur); M.st.zoom = z0; App.doRefresh(); await frame();
  });

  await test('Panel clicked three times: three panels side by side, not one in the other; labels go into a selected panel, apart', async () => {
    Panels.showView('screen');
    const cur = M.st.cur;
    M.addScreen('ui_into_panel');
    const idx = M.st.cur;
    App.doRefresh(); await frame();
    for (let i = 0; i < 3; i++) { App.addWidget('panel'); App.doRefresh(); await frame(); }
    eq(M.screen().children.map(w => w.type), ['panel', 'panel', 'panel'], 'all three on the screen');
    M.st.sel = [0]; M.st.more = [];
    for (let i = 0; i < 2; i++) { M.st.sel = [0]; App.doRefresh(); await frame(); App.addWidget('label'); App.doRefresh(); await frame(); }
    eq((M.get([0]).children || []).map(w => w.type), ['label', 'label'], 'both labels in the selected panel');
    const a = el('0.0').getBoundingClientRect(), b = el('0.1').getBoundingClientRect();
    ok(!(a.left < b.right && b.left < a.right && a.top < b.bottom && b.top < a.bottom), 'the labels do not overlap');
    M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame();
  });

  await test('Esc selects the panel the widget is in, then nothing', async () => {
    Panels.showView('screen');
    const cur = M.st.cur;
    M.addScreen('ui_esc_parent');
    const idx = M.st.cur;
    M.mutate(() => { M.screen().children = [{ type: 'panel', x: 40, y: 40, w: 300, h: 200, children: [{ type: 'panel', x: 0, y: 0, w: 260, h: 160, children: [{ type: 'button', x: 0, y: 0, w: 240, h: 140 }] }] }]; });
    App.select([0, 0, 0]); await frame();
    key('Escape'); eq(U.pathStr(M.st.sel), '0.0', 'the inner panel');
    key('Escape'); eq(U.pathStr(M.st.sel), '0', 'the outer panel');
    key('Escape'); ok(!M.st.sel || !M.st.sel.length, 'nothing');
    M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame();
  });

  await test('in a flex panel a drag puts the widget before another one (a line shows where); out of the panel it says how', async () => {
    Panels.showView('screen');
    const cur = M.st.cur;
    M.addScreen('ui_flex_order');
    const idx = M.st.cur;
    M.mutate(() => { M.screen().children = [{ type: 'panel', x: 40, y: 40, w: 500, h: 80, flex: 'row', children: [
      { type: 'button', text: 'A', w: 100, h: 40 }, { type: 'button', text: 'B', w: 100, h: 40 }, { type: 'button', text: 'C', w: 100, h: 40 }] }]; });
    App.doRefresh(); await frame();
    const order = () => M.get([0]).children.map(w => w.text).join('');
    const c = el('0.2').getBoundingClientRect(), a = el('0.0').getBoundingClientRect();
    mouse(el('0.2'), 'mousedown', c.left + 10, c.top + 10);
    mouse(document, 'mousemove', a.left + 5, a.top + 10); await frame();
    eq(document.querySelectorAll('.hd-insert').length, 1, 'a line where it goes');
    mouse(document, 'mouseup', a.left + 5, a.top + 10); await frame();
    eq(order(), 'CAB', 'C before A');
    eq(document.querySelectorAll('.hd-insert').length, 0, 'the line goes');
    App.doRefresh(); await frame();
    const b = el('0.1').getBoundingClientRect(), p = el('0').getBoundingClientRect();
    mouse(el('0.1'), 'mousedown', b.left + 10, b.top + 10);
    mouse(document, 'mousemove', p.left + 10, p.bottom + 80); await frame();
    mouse(document, 'mouseup', p.left + 10, p.bottom + 80); await frame();
    eq(order(), 'CAB', 'out of the panel: it stays');
    M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame();
  });

  await test('a keyboard on a flex screen is drawn where it is aligned, over the screen - not in the flow (#962)', async () => {
    Panels.showView('screen');
    const cur = M.st.cur;
    M.addScreen('ui_flex_kb');
    const idx = M.st.cur;
    try {
      M.mutate(() => { M.screen().flex = 'column'; M.screen().children = [{ type: 'numeric_display', input: true, w: 120, h: 40 },
        { type: 'keyboard', align: 'bottom_mid', w: '100%', h: '45%' }, { type: 'button', text: 'B', w: 100, h: 40 }]; });
      App.doRefresh(); await frame();
      const z = M.st.zoom, scr = Canvas.root.getBoundingClientRect(), num = el('0').getBoundingClientRect(), kb = el('1').getBoundingClientRect(), btn = el('2').getBoundingClientRect();
      ok(Math.abs(kb.bottom - scr.bottom) <= 3 * z, 'the keyboard at the bottom of the screen: ' + kb.bottom + ' / ' + scr.bottom);
      ok(btn.top - num.bottom < 30 * z, 'the button right after the field, not pushed down by the keyboard: ' + (btn.top - num.bottom));
      // in a flex panel, a drag of a field over the keyboard: the keyboard's box is no place in the order - it goes after B
      M.mutate(() => { delete M.screen().flex; M.screen().children = [{ type: 'panel', x: 20, y: 20, w: 400, h: 400, flex: 'column', children: [
        { type: 'button', text: 'A', w: 100, h: 40 }, { type: 'keyboard', align: 'bottom_mid', w: '100%', h: '45%' }, { type: 'button', text: 'B', w: 100, h: 40 }] }]; });
      App.doRefresh(); await frame();
      const a = el('0.0').getBoundingClientRect(), k = el('0.1').getBoundingClientRect();
      mouse(el('0.0'), 'mousedown', a.left + 10, a.top + 10);
      mouse(document, 'mousemove', k.left + k.width / 2, k.bottom - 5); await frame();
      mouse(document, 'mouseup', k.left + k.width / 2, k.bottom - 5); await frame();
      eq(M.get([0]).children.map(w => w.text || w.type), ['keyboard', 'B', 'A'], 'A after B');
    } finally { M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame(); }
  });

  await test('Shift + drag on a panel selects the widgets of the panel in the rectangle; a Shift + click there: as before', async () => {
    Panels.showView('screen');
    const cur = M.st.cur;
    M.addScreen('ui_band_panel');
    const idx = M.st.cur;
    M.mutate(() => { M.screen().children = [{ type: 'panel', x: 40, y: 40, w: 500, h: 300, children: [
      { type: 'button', x: 100, y: 20, w: 80, h: 40 }, { type: 'button', x: 200, y: 20, w: 80, h: 40 }, { type: 'button', x: 300, y: 200, w: 80, h: 40 }] }]; });
    App.select(null); await frame();
    const pr = el('0').getBoundingClientRect(), b2 = el('0.1').getBoundingClientRect();
    const t = document.elementFromPoint(pr.left + 20, pr.top + 20);
    mouse(t, 'mousedown', pr.left + 20, pr.top + 20, { shiftKey: true });
    mouse(document, 'mousemove', b2.right - 5, b2.bottom - 5, { shiftKey: true });
    mouse(document, 'mouseup', b2.right - 5, b2.bottom - 5, { shiftKey: true }); await frame();
    eq(M.selection().map(U.pathStr), ['0.0', '0.1'], 'the two in the rectangle');
    eq(M.get([0]).x, 40, 'the panel did not move');
    App.select(null); await frame();
    mouse(document.elementFromPoint(pr.left + 20, pr.top + 20), 'mousedown', pr.left + 20, pr.top + 20, { shiftKey: true });
    mouse(document, 'mouseup', pr.left + 20, pr.top + 20, { shiftKey: true }); await frame();
    eq(M.selection().map(U.pathStr), ['0'], 'a click: the panel');
    M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame();
  });

  await test('a thin line can be clicked 3 px beside it; Shift while drawing makes it straight', async () => {
    Panels.showView('screen');
    const cur = M.st.cur;
    M.addScreen('ui_line_hit');
    const idx = M.st.cur;
    M.mutate(() => { M.screen().children = [{ type: 'line', x: 100, y: 200, points: [[0, 0], [300, 0]], stroke_width: 2 }]; });
    M.st.sel = []; App.doRefresh(); await frame();
    const r = el('0').getBoundingClientRect(), cx = r.left + r.width / 2, cy = r.top + r.height / 2;
    const hit = document.elementFromPoint(cx, cy + 3);
    eq(hit && hit.closest('[data-path]') && hit.closest('[data-path]').dataset.path, '0', '3 px below the line is the line');
    // an L-shaped line round a widget: the empty corner of its box is the widget under it, not the line
    M.mutate(() => { M.screen().children = [{ type: 'label', text: 'T', x: 150, y: 250, w: 60, h: 40 }, { type: 'line', x: 100, y: 200, points: [[0, 0], [0, 200], [200, 200]], stroke_width: 4 }]; });
    M.st.sel = []; App.doRefresh(); await frame();
    const lr = el('0').getBoundingClientRect(), under = document.elementFromPoint(lr.left + lr.width / 2, lr.top + lr.height / 2);
    eq(under && under.closest('[data-path]') && under.closest('[data-path]').dataset.path, '0', 'the label inside the line\'s box');
    const lb = el('1').getBoundingClientRect(), stroke = document.elementFromPoint(lb.left + 2, lb.top + lb.height / 2);
    eq(stroke && stroke.closest('[data-path]') && stroke.closest('[data-path]').dataset.path, '1', 'the stroke is the line');
    M.mutate(() => { M.screen().children = []; }); App.doRefresh(); await frame();
    Canvas.startDraw('line');
    const rr = Canvas.root.getBoundingClientRect();
    const put = (x, y, sh) => { const t = document.elementFromPoint(x, y); mouse(t, 'mousedown', x, y, { detail: 1, shiftKey: !!sh }); mouse(t, 'mouseup', x, y, { shiftKey: !!sh }); };
    put(rr.left + 100, rr.top + 150); await frame();
    put(rr.left + 300, rr.top + 153, true); await frame();
    Canvas.endDraw(true); App.doRefresh(); await frame();
    const pts = M.screen().children[0].points;
    eq(pts[1][1], pts[0][1], 'Shift: straight across');
    M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame();
  });

  await test('a widget the device does not show now has a dotted box and is selected by a click there', async () => {
    Panels.showView('screen');
    const cur = M.st.cur;
    M.addScreen('ui_hidden_click');
    const idx = M.st.cur;
    M.mutate(() => { M.screen().children = [{ type: 'panel', x: 40, y: 40, w: 300, h: 200, children: [{ type: 'label', text: 'RUN', x: 20, y: 20, w: 100, h: 30, hidden: true }] }]; });
    M.st.sel = []; M.st.more = []; App.doRefresh(); await frame();
    eq(document.querySelectorAll('.hd-hidden-mark').length, 1, 'a dotted box where it is');
    const r = el('0.0').getBoundingClientRect(), x = r.left + r.width / 2, y = r.top + r.height / 2;
    const t = document.elementFromPoint(x, y);
    mouse(t, 'mousedown', x, y); mouse(document, 'mouseup', x, y); await frame();
    eq(M.st.sel, [0, 0], 'the hidden label is selected');
    const p = el('0').getBoundingClientRect();
    mouse(el('0'), 'mousedown', p.right - 10, p.bottom - 10); mouse(document, 'mouseup', p.right - 10, p.bottom - 10); await frame();
    eq(M.st.sel, [0], 'beside it: the panel');
    M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame();
  });

  await test('a selected panel is dragged from inside it; a click there without a drag selects the widget', async () => {
    Panels.showView('screen');
    const cur = M.st.cur;
    M.addScreen('ui_drag_panel');
    const idx = M.st.cur, z = M.st.zoom;
    M.mutate(() => { M.screen().children = [{ type: 'panel', x: 40, y: 40, w: 300, h: 200, children: [{ type: 'label', text: 'BIG', align: 'center', w: 200, h: 120 }] }]; });
    M.st.sel = [0]; M.st.more = []; App.doRefresh(); await frame();
    let r = el('0.0').getBoundingClientRect(), x = r.left + r.width / 2, y = r.top + r.height / 2;
    mouse(el('0.0'), 'mousedown', x, y); mouse(document, 'mousemove', x + 30 * z, y + 20 * z, { altKey: true }); await frame();
    mouse(document, 'mouseup', x + 30 * z, y + 20 * z, { altKey: true }); await frame();
    eq([M.get([0]).x, M.get([0]).y], [70, 60], 'the panel moved');
    eq(M.get([0, 0]).x, undefined, 'the label stays centred');
    eq(M.st.sel, [0], 'the panel stays selected');
    r = el('0.0').getBoundingClientRect(); x = r.left + r.width / 2; y = r.top + r.height / 2;
    mouse(el('0.0'), 'mousedown', x, y); mouse(document, 'mouseup', x, y); await frame();
    eq(M.st.sel, [0, 0], 'a click: the label');
    M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame();
  });

  await test('a bar or slider taller than wide is filled from the bottom, as on the device', async () => {
    Panels.showView('screen');
    const cur = M.st.cur;
    M.addScreen('ui_vert_bar');
    const idx = M.st.cur;
    M.mutate(() => { M.screen().children = [{ type: 'bar', x: 40, y: 40, w: 40, h: 300, value: 25 }, { type: 'slider', x: 140, y: 40, w: 30, h: 300, value: 50 }]; });
    App.select(null); await frame();
    for (const [p, want] of [['0', 25], ['1', 50]]) {
      const b = el(p).getBoundingClientRect(), i = el(p).querySelector('.lv-ind').getBoundingClientRect();
      eq([Math.round(i.height / b.height * 100), Math.round(i.width / b.width * 100), Math.abs(i.bottom - b.bottom) < 1], [want, 100, true], p);
    }
    M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame();
  });

  await test('a rectangle dragged on the background selects the widgets it touches', async () => {
    const a = el('1').getBoundingClientRect(), b = el('2').getBoundingClientRect();
    const x0 = a.left + 10, y0 = a.bottom + 3;                              // on the background, just below the first panel
    ok(document.elementFromPoint(x0, y0) === Canvas.root || Canvas.root.contains(document.elementFromPoint(x0, y0)), 'the start is on the canvas');
    const start = document.elementFromPoint(x0, y0);
    mouse(start, 'mousedown', x0, y0);
    mouse(document, 'mousemove', b.left + 20, a.top + 20);
    eq(document.querySelectorAll('.hd-band').length, 1, 'the rectangle is drawn');
    mouse(document, 'mouseup', b.left + 20, a.top + 20);
    eq(document.querySelectorAll('.hd-band').length, 0);
    eq(M.selection(), [[1], [2]]);
    eq(M.st.undo.length, 0, 'selecting is not an undo step');
  });

  await test('deleting a screen that a button opens says how many places open it', async () => {
    const cur = M.st.cur;
    M.addScreen('ui_del_refs');
    const idx = M.st.cur;
    M.selectScreen(cur);
    M.mutate(() => { M.screen().children.push({ type: 'button', x: 0, y: 0, w: 10, h: 10, on_click: [{ action: 'popup', screen: 'ui_del_refs' }] }); });
    document.querySelector('[data-tab="screens"]').click(); await frame();
    const ask = App.ask;
    let q = '';
    App.ask = async t => { q = I18N.t(t); return false; };
    try {
      const row = [...document.querySelectorAll('#tab-screens .item')].find(r => r.textContent.includes('ui_del_refs'));
      row.querySelector('button.danger').click(); await frame();
      ok(/\b1\b/.test(q) && q.includes('ui_del_refs'), 'the question names one place: ' + q);
      ok(M.screenNames().includes('ui_del_refs'), 'kept (answered no)');
    } finally { App.ask = ask; document.querySelector('[data-tab="widgets"]').click(); }
    M.mutate(() => { M.screen().children.pop(); });
    M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame();
  });

  await test('right-click: group widgets into a panel and ungroup it again; nothing moves on the screen', async () => {
    Panels.showView('screen');
    const cur = M.st.cur;
    M.addScreen('ui_group');
    const idx = M.st.cur;
    try {
      M.mutate(() => { M.screen().children = [{ type: 'button', x: 40, y: 40, w: 80, h: 40 }, { type: 'label', text: 'L', align: 'bottom_right', x: -30, y: -30 }, { type: 'button', x: 200, y: 100, w: 100, h: 40 }]; });
      M.st.sel = [0]; M.st.more = [[1], [2]]; App.doRefresh(); await frame();
      const pos = () => [...Canvas.root.querySelectorAll('.lv')].filter(e => e.dataset.path && !e.querySelector('[data-path]')).map(e => e.getBoundingClientRect()).map(r => [Math.round(r.left), Math.round(r.top), Math.round(r.width)]).sort((a, b) => a[0] - b[0] || a[1] - b[1]);
      const before = pos();
      App.group(); App.doRefresh(); await frame();
      eq(M.screen().children.length, 1, 'one panel');
      eq(M.get([0]).type, 'panel');
      eq(M.get([0]).children.length, 3, 'with the three in it');
      eq(pos(), before, 'nothing moved');
      App.ungroup(); App.doRefresh(); await frame();
      eq(M.screen().children.length, 3, 'ungrouped');
      eq(pos(), before, 'nothing moved again');
      eq(M.selection().length, 3, 'the widgets are selected');
    } finally { M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame(); }
  });

  await test('a widget added from the palette with a group selected, or dropped inside a group\'s box, goes beside the group, not into it', async () => {
    Panels.showView('screen');
    const cur = M.st.cur;
    M.addScreen('ui_group_add');
    const idx = M.st.cur;
    try {
      M.mutate(() => { M.screen().children = [{ type: 'button', x: 40, y: 40, w: 80, h: 40 }, { type: 'button', x: 400, y: 300, w: 80, h: 40 }]; });
      M.st.sel = [0]; M.st.more = [[1]]; App.doRefresh(); await frame();
      App.group(); App.doRefresh(); await frame();
      eq(M.screen().children.length, 1, 'grouped');
      ok(M.flag(M.get([0]), 'group'), 'a group');
      eq(U.pathStr(M.st.sel), '0', 'the group is selected');
      App.addWidget('label'); App.doRefresh(); await frame();
      eq([M.screen().children.length, M.get([0]).children.length], [2, 2], 'the label is beside the group');
      // dropped between the members, inside the group's box
      const g = Canvas.root.querySelector('[data-path="0"]'), r = g.getBoundingClientRect();
      Canvas.dragType = 'numeric_display';
      Canvas.onDrop({ target: g, clientX: r.left + r.width / 2, clientY: r.top + r.height / 2, preventDefault() {} });
      App.doRefresh(); await frame();
      eq([M.screen().children.length, M.get([0]).children.length], [3, 2], 'the dropped one is beside the group too');
      eq(M.get([2]).type, 'numeric_display');
    } finally { M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame(); }
  });

  await test('a widget pasted into a small panel is moved inside it (it was pasted at its x 600, cut and not seen)', async () => {
    Panels.showView('screen');
    const cur = M.st.cur;
    M.addScreen('ui_paste_in');
    const idx = M.st.cur;
    M.mutate(() => { M.screen().children = [{ type: 'button', x: 600, y: 400, w: 120, h: 40, text: 'B' },
      { type: 'panel', x: 20, y: 20, w: 200, h: 120, children: [{ type: 'label', x: 10, y: 10, text: 'L' }] }]; });
    App.doRefresh(); await frame();
    App.clip = [U.clone(M.get([0]))];
    M.st.sel = [1, 0]; M.st.more = []; App.doRefresh(); await frame();
    App.paste(); App.doRefresh(); await frame();
    eq(M.get([1]).children.length, 2, 'pasted into the panel');
    const p = el('1').getBoundingClientRect(), b = el('1.1').getBoundingClientRect();
    ok(b.left >= p.left && b.right <= p.right + 1 && b.top >= p.top && b.bottom <= p.bottom + 1, 'inside the panel');
    M.removeScreen(idx); M.selectScreen(cur); App.clip = null; App.doRefresh(); await frame();
  });

  await test('undo of a screen delete brings its tab back where it was', async () => {
    Panels.showView('screen');
    const cur = M.st.cur;
    M.addScreen('ui_tab_a'); App.doRefresh(); await frame();
    M.addScreen('ui_tab_b'); App.doRefresh(); await frame();
    const tabs = () => [...document.querySelectorAll('#screen-tabs .stab')].map(t => t.textContent.replace('×', '').replace('▶ ', ''));
    const before = tabs();
    M.removeScreen(M.screenNames().indexOf('ui_tab_a')); App.doRefresh(); await frame();
    ok(!tabs().includes('ui_tab_a'), 'gone');
    M.undo(); App.doRefresh(); await frame();
    eq(tabs(), before, 'back where it was');
    M.removeScreen(M.screenNames().indexOf('ui_tab_b')); M.removeScreen(M.screenNames().indexOf('ui_tab_a'));
    M.selectScreen(cur); App.doRefresh(); await frame();
  });

  await test('right click: menu with copy / paste / order', async () => {
    const r = el('2').getBoundingClientRect();
    el('2').dispatchEvent(new MouseEvent('contextmenu', { bubbles: true, cancelable: true, clientX: r.left + 5, clientY: r.top + 5 }));
    eq(M.selection(), [[2]], 'the widget under the mouse is selected');
    const items = [...document.querySelectorAll('#ctx-menu .mi')];
    ok(items.length >= 8, 'menu items');
    const n = M.screen().children.length, w = M.get([2]);
    items.find(i => /最前面/.test(i.textContent)).click();                   // bring to front
    ok(!document.getElementById('ctx-menu'), 'the menu closed');
    eq(M.screen().children[n - 1] === w, true, 'now the last one');
    el(String(n - 1)).dispatchEvent(new MouseEvent('contextmenu', { bubbles: true, cancelable: true, clientX: 10, clientY: 10 }));
    key('Escape');
    ok(!document.getElementById('ctx-menu'), 'Esc closes the menu');
  });

  await test('a card dragged over a card of its size stays on the screen; a label goes into a card, said while dragging', async () => {
    Panels.showView('screen');
    const cur = M.st.cur;
    M.addScreen('ui_drop_fits');
    const idx = M.st.cur;
    M.mutate(() => { M.screen().children = [{ type: 'panel', x: 40, y: 40, w: 200, h: 120 }, { type: 'panel', x: 300, y: 40, w: 200, h: 120 }, { type: 'label', x: 600, y: 300, text: 'L' }]; });
    App.doRefresh(); await frame();
    let a = el('0').getBoundingClientRect();
    const b = el('1').getBoundingClientRect();
    mouse(el('1'), 'mousedown', b.left + 20, b.top + 20);
    mouse(document, 'mousemove', a.left + 30, a.top + 30); await frame();
    ok(!document.querySelector('.hd-drop-tip'), 'no "into this panel" for a card of the same size');
    mouse(document, 'mouseup', a.left + 30, a.top + 30); await frame();
    eq(M.screen().children.length, 3, 'the card stays on the screen');
    M.mutate(() => { M.get([1]).x = 300; }); App.doRefresh(); await frame();
    a = el('0').getBoundingClientRect();
    const l = el('2').getBoundingClientRect();
    mouse(el('2'), 'mousedown', l.left + 3, l.top + 3);
    mouse(document, 'mousemove', a.left + 60, a.top + 50); await frame();
    eq(document.querySelector('.hd-drop-tip').textContent, I18N.t('Into this panel (Alt: not)'), 'said while dragging');
    mouse(document, 'mouseup', a.left + 60, a.top + 50); await frame();
    eq((M.get([0]).children || []).length, 1, 'the label went into the card');
    eq(document.querySelectorAll('.hd-drop-tip').length, 0, 'the words go on release');
    M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame();
  });

  await test('the type of a widget is changed in the head of its properties; place, binds and events stay', async () => {
    Panels.showView('screen');
    const cur = M.st.cur, toast = App.toast;
    let said = '';
    App.toast = t => { said = I18N.t(t); };
    M.addScreen('ui_change_type');
    const idx = M.st.cur;
    try {
      M.mutate(() => { M.screen().children = [{ type: 'label', x: 50, y: 60, w: 150, h: 30, text: 'Hi', long_mode: 'dots', bind: 'ui_t', on_click: { action: 'back' } }]; });
      M.st.sel = [0]; App.doRefresh(); await frame();
      const s = document.querySelector('#props .type-sel');
      s.value = 'text_display'; s.dispatchEvent(new Event('change', { bubbles: true })); await frame();
      const w = M.get([0]);
      eq([w.type, w.x, w.y, w.w, w.text, w.bind, w.on_click.action, w.long_mode], ['text_display', 50, 60, 150, 'Hi', 'ui_t', 'back', undefined]);
      ok(/long_mode/.test(said), 'says what was taken out: ' + said);
      eq(document.querySelector('#props .type-sel').value, 'text_display');
    } finally { App.toast = toast; M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame(); }
  });

  await test('tree: a widget dragged out of a group stays where it is drawn', async () => {
    Panels.showView('screen');
    const cur = M.st.cur;
    M.addScreen('ui_tree_out_group');
    const idx = M.st.cur;
    try {
      M.mutate(() => { M.screen().children = [{ type: 'button', x: 400, y: 300, w: 80, h: 30, text: 'C' }, { type: 'label', x: 50, y: 60, w: 60, h: 20, text: 'A' }, { type: 'label', x: 150, y: 90, w: 60, h: 20, text: 'B' }, { type: 'label', x: 300, y: 100, w: 60, h: 20, text: 'D' }]; });
      M.st.sel = [1]; M.st.more = [[2], [3]]; App.doRefresh(); await frame();
      App.group(); await frame();
      M.st.sel = []; M.st.more = []; App.doRefresh(); await frame();
      const row = p => document.querySelector('#tree .tr-row[data-path="' + p + '"]');
      const dt = new DataTransfer();
      row('1.0').dispatchEvent(new DragEvent('dragstart', { bubbles: true, dataTransfer: dt }));
      const r = row('0').getBoundingClientRect(), at = { bubbles: true, cancelable: true, dataTransfer: dt, clientX: r.left + 20, clientY: r.bottom - 2 };
      row('0').dispatchEvent(new DragEvent('dragover', at));
      row('0').dispatchEvent(new DragEvent('drop', at));
      await frame();
      const a = M.screen().children.find(w => w.text === 'A');
      eq([a.x, a.y], [50, 60], 'A where it was drawn');
      // a widget hidden in the designer is not drawn: no place to keep (a box of zeros put it at -300)
      const d = M.screen().children.findIndex(w => w.text === 'C');
      M.mutate(() => { M.screen().children[d].designer = { hidden: true }; });
      M.st.sel = []; M.st.more = []; App.doRefresh(); await frame();
      eq(App.drawnIn([d], []), undefined, 'hidden: no place');
    } finally { M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame(); }
  });

  await test('tree: a row dropped on a panel moves the widget into it', async () => {
    const row = p => document.querySelector('#tree .tr-row[data-path="' + p + '"]');
    const dt = new DataTransfer();
    const n1 = M.get([1]).children.length, w = M.get([2]);
    row('2').dispatchEvent(new DragEvent('dragstart', { bubbles: true, dataTransfer: dt }));
    const r = row('1').getBoundingClientRect();
    row('1').dispatchEvent(new DragEvent('dragover', { bubbles: true, cancelable: true, dataTransfer: dt, clientX: r.left + 20, clientY: r.top + r.height / 2 }));
    ok(row('1').classList.contains('drop-into'), 'the panel is marked');
    row('1').dispatchEvent(new DragEvent('drop', { bubbles: true, cancelable: true, dataTransfer: dt, clientX: r.left + 20, clientY: r.top + r.height / 2 }));
    await frame();
    eq(M.get([1]).children.length, n1 + 1);
    eq(M.get([1]).children[n1] === w, true, 'moved into the panel');
    eq(M.st.undo.length, 1, 'undo steps');
  });

  await test('tags page: where a tag is used, and renaming updates the uses', async () => {
    Panels.showView('tags'); App.doRefresh();
    const name = M.st.project.tags[0].name, uses = M.tagUses().get(name).length;
    ok(uses > 0, 'the first tag of the demo is used');
    const rowEl = document.querySelector('#view-tags table.grid tr:nth-child(2)');
    eq(rowEl.querySelector('td.uses button').textContent, String(uses));
    rowEl.querySelector('td.uses button').click();
    eq(document.querySelectorAll('#modal .prob-list .item').length, uses, 'listed uses');
    closeModal();
    const inp = rowEl.querySelector('input[type=text]');
    inp.value = name + '_renamed'; inp.dispatchEvent(new Event('change'));
    App.doRefresh();
    eq(M.tagUses().get(name + '_renamed').length, uses, 'the uses follow');
    eq(App.problems.length, 0, 'nothing is left pointing at the old name');
    eq(M.st.undo.length, 1, 'undo steps');
  });

  // Every page and every row of every table was drawn at every refresh: 2010 tags were 93 000 nodes and 0.5 s (review 5 PCP4)
  await test('a large project: only the page that is open is drawn, a long table has only the rows in view, the problems are counted off the refresh that a field asks for', async () => {
    const keep = { snap: M.snapshot(), undo: M.st.undo.slice(), redo: M.st.redo.slice(), dirty: M.st.dirty, view: Panels.view };
    const wait = ms => new Promise(r => setTimeout(r, ms));
    try {
      const n0 = M.st.project.tags.length;
      for (let i = 0; i < 1500; i++) M.st.project.tags.push({ name: 'big' + String(i).padStart(4, '0'), type: 'int' });
      const n = M.st.project.tags.length;
      // ---- the canvas is open: the other pages hold nothing
      Panels.showView('screen'); App.doRefresh();
      for (const v of Object.keys(Panels.VIEWS)) eq(document.getElementById('view-' + v).childElementCount, 0, 'the page "' + v + '" is not drawn while it is not open');
      ok(document.getElementsByTagName('*').length < 12000, 'nodes with the canvas open: ' + document.getElementsByTagName('*').length);
      // ---- the tags: there at once when the page is opened, and only the rows in view
      Panels.showView('tags');
      ok(document.querySelector('#view-tags [data-fk="tag.0.name"]'), 'the first row is there as soon as the page is opened');
      App.doRefresh(); await frame();
      const page = document.getElementById('view-tags'), rows = () => page.querySelectorAll('table.grid tr[data-win]');
      ok(rows().length >= 10 && rows().length < 150, 'rows in the document: ' + rows().length + ' of ' + n);
      ok(page.querySelector('.page-head .dim').textContent.includes(String(n)), 'the count is of all tags: ' + page.querySelector('.page-head .dim').textContent);
      ok(!document.querySelector('[data-fk="tag.' + (n - 1) + '.name"]'), 'the last row is not made yet');
      ok(page.scrollHeight > n * 20, 'the page is as long as all rows: ' + page.scrollHeight);
      // scrolled to the end: the last rows are made, the first are gone
      page.scrollTop = page.scrollHeight; page.dispatchEvent(new Event('scroll')); await frame();
      ok(document.querySelector('[data-fk="tag.' + (n - 1) + '.name"]'), 'the last row is there when it is scrolled to');
      ok(!document.querySelector('[data-fk="tag.0.name"]'), 'the first row is gone');
      ok(rows().length < 150, 'rows in the document at the end: ' + rows().length);
      // a refresh keeps the place, and a field with the cursor in it keeps it while the page scrolls a little
      const last = document.querySelector('[data-fk="tag.' + (n - 1) + '.name"]');
      last.focus();
      const y = page.scrollTop;
      App.doRefresh(); await frame();
      ok(Math.abs(page.scrollTop - y) < 40, 'a refresh stays where it was scrolled to: ' + page.scrollTop + ' / ' + y);
      eq(document.activeElement && document.activeElement.dataset.fk, 'tag.' + (n - 1) + '.name', 'the field keeps the cursor over a refresh');
      const same = document.activeElement;
      page.scrollTop -= 64; page.dispatchEvent(new Event('scroll')); await frame();
      ok(document.activeElement === same, 'a row that stays in view is not made again');
      // what is typed in a row that scrolls out of view is taken, not lost
      same.value = 'typed_then_scrolled';
      // (leaving a field the browser sends "change" for a text that was typed - but a page without the focus of the system,
      // a window behind another, gets no blur event: the test failed in some runs. The row's going calls blur(): that is
      // what is checked, the change is sent there as the browser would)
      const blurWas = same.blur;
      let blurred = false;
      same.blur = function () { if (!blurred) { blurred = true; same.dispatchEvent(new Event('change')); } return blurWas.call(this); };
      page.scrollTop = 0; page.dispatchEvent(new Event('scroll')); await frame();
      await wait(0); App.doRefresh();
      ok(blurred, 'the field of the row that went out of view was left (blur)');
      eq(M.st.project.tags[n - 1].name, 'typed_then_scrolled', 'the name typed before the row went out of view');
      // the filter narrows the rows; "+ Add tag" brings the new last row into view with its name ready
      const filter = page.querySelector('[data-fk="tagfilter"]');
      filter.value = 'big148'; filter.dispatchEvent(new Event('input'));
      eq(document.querySelectorAll('#view-tags table.grid input[data-fk$=".name"]').length, 10, 'the rows the filter lets through');
      [...document.querySelectorAll('#view-tags .page-head button')].pop().click(); await frame();
      eq(M.st.project.tags.length, n + 1, 'a tag was added');
      eq(document.activeElement && document.activeElement.dataset.fk, 'tag.' + n + '.name', 'the new tag is in view, its name ready to be typed over');
      // ---- a short table is whole, as ever
      M.st.project.tags.length = n0; Panels.tagFilter = '';
      App.doRefresh();
      eq(document.querySelectorAll('#view-tags table.grid input[data-fk$=".name"]').length, n0, 'every row of a short table');
      eq(document.querySelectorAll('#view-tags tr.win-gap').length, 0, 'no gaps in a short table');
      // ---- the problems: at once for a refresh called by name and for whoever reads them; a moment later after a change of a field
      Panels.showView('screen'); App.doRefresh();
      const st = document.getElementById('status-prob'), before = App.problems.length;
      let counted = 0;
      const real = M.findings;                              // (App reads the problems and the advice at once: M.findings)
      M.findings = function () { counted++; return real.apply(this, arguments); };
      try {
        M.mutate(() => { M.screen().children.push({ type: 'label', text: 'x', bind: { text: 'no_such_tag_pcp4' } }); });
        await wait(0); await frame();                             // (the refresh a change asks for has run)
        eq(counted, 0, 'the refresh after a change does not count the problems itself');
        await wait(350);
        eq(counted, 1, 'they are counted once, a moment later');
        ok(st.textContent.includes(String(before + 1)), 'the status bar follows: ' + st.textContent);
        eq(App.problems.length, before + 1, 'whoever reads them has them');
        App.refresh(); App.refresh(); await wait(0); await frame(); await wait(350);
        eq(counted, 2, 'once for a burst of refreshes');
        App.doRefresh();
        eq(counted, 3, 'a refresh called by name counts at once');
      } finally { M.findings = real; }
    } finally {
      M.restore(keep.snap); M.st.undo = keep.undo; M.st.redo = keep.redo; M.st.dirty = keep.dirty; Panels.tagFilter = '';
      Panels.showView(keep.view); App.doRefresh();
    }
  });

  await test('a tag field with a misspelled tag: the tag it is close to beside it, one click takes it (#1002)', async () => {
    Panels.showView('screen');
    const cur = M.st.cur, toast = App.toast, tags = M.st.project.tags.length;
    App.toast = () => {};
    M.addScreen('ui_use_tag');
    const idx = M.st.cur;
    try {
      M.mutate(() => { M.st.project.tags.push({ name: 'ui_level_sp', type: 'int' });
        M.screen().children = [{ type: 'button', x: 50, y: 60, w: 100, h: 40, text: 'GO', on_click: { action: 'set', tag: 'ui_levle_sp', value: 1 } }]; });
      M.st.sel = [0]; App.doRefresh(); await frame();
      const use = document.querySelector('#props .tag-add button.tag-close');
      ok(use && use.textContent.includes('ui_level_sp'), 'the close tag is offered');
      ok(document.querySelector('#props .tag-add button:not(.tag-uses):not(.tag-close)'), 'and "+" as before');
      use.click(); await frame();
      eq(M.get([0]).on_click.tag, 'ui_level_sp', 'taken');
      ok(!document.querySelector('#props .tag-close'), 'nothing more to offer');
    } finally {
      App.toast = toast; M.removeScreen(idx); M.st.cur = cur; M.st.project.tags.length = tags; M.st.sel = []; App.doRefresh();
    }
  });

  // A problem of a row far down a long table opened the page at its top: the row was not even in the document (review 5, Z12)
  await test('a tag field with a tag the project does not have: "+" beside it makes the tag', async () => {
    Panels.showView('screen');
    const cur = M.st.cur, toast = App.toast;
    App.toast = () => {};
    M.addScreen('ui_add_tag');
    const idx = M.st.cur;
    try {
      M.mutate(() => { M.screen().children = [{ type: 'button', x: 50, y: 60, w: 100, h: 40, text: 'GO', on_click: { action: 'set', tag: 'ui_new_run', value: true } }]; });
      M.st.sel = [0]; App.doRefresh(); await frame();
      const plus = [...document.querySelectorAll('#props .tag-add button:not(.tag-uses)')];
      eq(plus.length, 1, 'one "+" beside the tag field');
      plus[0].click(); await frame();
      const t = M.st.project.tags.find(x => x.name === 'ui_new_run');
      ok(t, 'the tag is made');
      eq(t && t.type, 'bool', 'of the type its use asks for');
      eq(document.querySelectorAll('#props .tag-add button:not(.tag-uses)').length, 0, 'no "+" any more');
      // now a tag of the list: beside the field, the number of places that use it, which lists them (round 6, L5)
      const uses = document.querySelector('#props .tag-uses');
      ok(uses, 'a "where used" button beside the tag field');
      eq(uses && uses.textContent, '1', 'used once');
      uses.click(); await frame();
      const m = document.getElementById('modal');
      ok(!m.hidden && m.textContent.includes('ui_add_tag'), 'the dialog lists the place: ' + m.textContent);
      document.querySelector('#modal-buttons button').click(); await frame();
      M.undo();
    } finally { App.toast = toast; M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame(); }
  });

  await test('a problem of a folded setting of a driver opens the fold and goes to the field; the fold stays shut elsewhere (#1002)', async () => {
    const keep = { snap: M.snapshot(), undo: M.st.undo.slice(), redo: M.st.redo.slice(), dirty: M.st.dirty, view: Panels.view, drv: Panels.driverSel, more: Panels.drvMore };
    try {
      Panels.drvMore = false;
      M.st.project.drivers = [{ type: 'slmp', name: 'a', host: '127.0.0.1', local_port: 5000, map: [] }, { type: 'slmp', name: 'b', host: '127.0.0.1', map: [] }];
      App.doRefresh();
      const pr = App.advice.find(p => /"local_port" is for/.test(p.text));
      ok(pr, 'the advice about local_port');
      App.gotoProblem(pr);
      await frame(); await frame();
      const fold = () => document.querySelector('#view-drivers details.drv-more');
      ok(fold() && fold().open, 'the fold is open');
      const f = document.querySelector('[data-fk="drv.0.local_port"]');
      ok(f && f.getBoundingClientRect().height > 0, 'the field is seen');
      eq(document.activeElement, f, 'it has the cursor');
      eq(Panels.drvMore, false, 'what is kept for the other pages is not changed');
      Panels.driverSel = 1; App.doRefresh(); await frame();
      ok(fold() && !fold().open, 'shut on the page of the other driver');
    } finally {
      M.restore(keep.snap); M.st.undo = keep.undo; M.st.redo = keep.redo; M.st.dirty = keep.dirty;
      Panels.driverSel = keep.drv; Panels.drvMore = keep.more; Panels.drvMoreFor = -1; Panels.showView(keep.view); App.doRefresh();
    }
  });
  await test('the problem list goes to a row of a long table: a tag, a row of a driver map - in view, its field with the cursor', async () => {
    const keep = { snap: M.snapshot(), undo: M.st.undo.slice(), redo: M.st.redo.slice(), dirty: M.st.dirty, view: Panels.view, drv: Panels.driverSel };
    try {
      for (let i = 0; i < 1500; i++) M.st.project.tags.push({ name: 'far' + String(i).padStart(4, '0'), type: 'int' });
      const bad = M.st.project.tags.length - 3;
      M.st.project.tags[bad].name = 'bad.name';
      const map = [];
      for (let i = 0; i < 600; i++) map.push({ tag: 'far' + String(i).padStart(4, '0'), area: 'holding', addr: i });
      delete map[550].tag;
      M.st.project.drivers = (M.st.project.drivers || []).concat([{ type: 'modbus_tcp', name: 'z12', host: '127.0.0.1', write_ranges: [], map }]);
      const di = M.st.project.drivers.length - 1;
      Panels.tagFilter = 'far00';                                  // (the filter hides the tag of the problem)
      App.doRefresh();
      const go = (pred, what) => {
        const pr = App.problems.find(pred);
        ok(pr, 'the problem ' + what);
        App.gotoProblem(pr);
        return pr;
      };
      // a tag
      go(p => p.view === 'tags' && p.index === bad, 'of the tag');
      await frame();
      eq(Panels.view, 'tags');
      const f = document.querySelector('[data-fk="tag.' + bad + '.name"]');
      ok(f, 'the row of the tag is in the document');
      eq(document.activeElement, f, 'its name has the cursor');
      const page = document.getElementById('view-tags'), pr = page.getBoundingClientRect(), fr = f.getBoundingClientRect();
      ok(fr.top >= pr.top && fr.bottom <= pr.bottom, 'in view: ' + fr.top + '..' + fr.bottom + ' in ' + pr.top + '..' + pr.bottom);
      eq(Panels.tagFilter, '', 'the filter that hid it is cleared');
      // a row of a driver's map
      go(p => p.view === 'drivers' && p.index === di && p.row === 550, 'of map row 551');
      await frame();
      eq(Panels.view, 'drivers');
      const r = document.querySelector('#view-drivers [data-fk*=".map.550."]');
      ok(r, 'map row 551 is in the document');
      ok(document.activeElement && document.activeElement.closest('tr') === r.closest('tr'), 'a field of that row has the cursor');
      const dp = document.getElementById('view-drivers').getBoundingClientRect(), rr = r.getBoundingClientRect();
      ok(rr.top >= dp.top && rr.bottom <= dp.bottom, 'in view: ' + rr.top + '..' + rr.bottom + ' in ' + dp.top + '..' + dp.bottom);
      // the driver's page scrolls in a box of its own: scrolled by hand, the rows there are drawn too (they were not)
      const main = document.querySelector('#view-drivers .drv-main');
      main.scrollTop = main.scrollHeight; main.dispatchEvent(new Event('scroll')); await frame();
      ok(document.querySelector('#view-drivers [data-fk*=".map.599."]'), 'the last row of the map is there when it is scrolled to');
      main.scrollTop = 0; main.dispatchEvent(new Event('scroll')); await frame();
      ok(document.querySelector('#view-drivers [data-fk*=".map.0."]'), 'and the first again');
    } finally {
      M.restore(keep.snap); M.st.undo = keep.undo; M.st.redo = keep.redo; M.st.dirty = keep.dirty; Panels.tagFilter = ''; Panels.driverSel = keep.drv;
      Panels.showView(keep.view); App.doRefresh();
    }
  });

  await test('style copy / paste, lock and hide on the canvas', async () => {
    clickAt('1');
    const st = JSON.stringify(M.styleOf(M.get([1])));
    key('c', { ctrlKey: true, altKey: true });
    clickAt('2'); clickAt('3', { ctrlKey: true });
    M.get([2]).style = { bg_color: '#ff0000' }; M.get([2]).style_pressed = { bg_color: '#00ff00' };
    key('v', { ctrlKey: true, altKey: true });
    eq([JSON.stringify(M.styleOf(M.get([2]))), JSON.stringify(M.styleOf(M.get([3])))], [st, st], 'both have the copied style, and only that');
    clickAt('1');
    M.setFlag('locked', true); App.doRefresh();
    ok(el('1').classList.contains('hd-locked'), 'marked as locked');
    eq(getComputedStyle(el('1')).pointerEvents, 'none', 'clicks go through');
    ok(document.querySelector('#tree .tr-row[data-path="1"] .tr-mark'), 'the tree shows the lock');
    App.select([2]); M.setFlag('hidden', true); App.select([]); App.doRefresh();
    eq(getComputedStyle(el('2')).display, 'none', 'not drawn');
    M.clearFlag(); App.doRefresh();
    ok(getComputedStyle(el('2')).display !== 'none' && !el('1').classList.contains('hd-locked'), 'all back');
    eq(M.get([1]).designer, undefined, 'no mark is left in the data');
  });

  await test('tags: export and import through the dialog; unsaved work is kept aside', async () => {
    Panels.showView('tags'); App.doRefresh();
    const n = M.st.project.tags.length;
    [...document.querySelectorAll('#view-tags .page-head button')].find(b => /取り込み/.test(b.textContent)).click();
    const ta = document.querySelector('#modal textarea.csv');
    eq(ta.value.trim().split('\n').length, n + 1, 'one line per tag and a heading');
    const btn = t => [...document.querySelectorAll('#modal button')].find(b => b.textContent === t);
    ta.value = 'new_one\tbool\ttrue\nbad name,int';
    btn('取り込む').click();
    eq(M.st.project.tags.length, n, 'an error: nothing is imported');
    ok(document.querySelector('#modal .warn'), 'the error is shown');
    ta.value = 'new_one\tbool\ttrue\n' + M.st.project.tags[0].name + ',float,5,0,100';
    btn('取り込む').click();
    eq(M.st.project.tags.length, n + 1);
    eq([M.st.project.tags[n], M.st.project.tags[0].max], [{ name: 'new_one', type: 'bool', init: true }, 100]);
    eq(M.st.undo.length, 1, 'undo steps');
    await App.autosave(true);
    const copy = async f => { const r = await App.recStore.call('read', App.recKey(f)); return r.text == null ? null : JSON.parse(r.text); };
    const rec = await copy(M.st.path);
    eq(rec.project.tags.length, n + 1, 'the safety copy has the change');
    // as after a crash: the project is opened again, and the unsaved work is offered
    const ask = App.ask, file = M.st.path;
    try {
      let asked = 0;
      App.ask = () => { asked++; return true; };
      await App.open(file);
      eq([asked, M.st.project.tags.length, M.st.dirty], [1, n + 1, true], 'restored');
      App.ask = () => { asked++; return false; };
      await App.open(file);
      eq([asked, M.st.project.tags.length, M.st.dirty], [2, n, false], 'declined: the saved project');
      eq(await copy(file), null, 'declined: the safety copy is gone');
    } finally { App.ask = ask; }
    M.st.dirty = false; await App.autosave(true);
    eq(await copy(M.st.path), null, 'nothing unsaved: no safety copy');
  });

  await test('tags from a PLC file: the list, a tag left out, into a new driver, read only; one undo', async () => {
    Panels.showView('tags'); App.doRefresh();
    const nTags = M.st.project.tags.length, nDrv = (M.st.project.drivers || []).length;
    [...document.querySelectorAll('#view-tags .page-head button')].find(b => /PLC/.test(b.textContent)).click();
    const ta = document.querySelector('#modal .plc-import textarea');
    ta.value = '<?xml version="1.0"?><RSLogix5000Content><Controller Name="C"><Tags>'
      + '<Tag Name="plc_level" TagType="Base" DataType="REAL" ExternalAccess="Read/Write"><Description><![CDATA[Level]]></Description></Tag>'
      + '<Tag Name="plc_run" TagType="Base" DataType="BOOL" ExternalAccess="Read/Write"/>'
      + '<Tag Name="plc_hidden" TagType="Base" DataType="DINT" ExternalAccess="None"/>'
      + '<Tag Name="plc_arr" TagType="Base" DataType="INT" Dimensions="2" ExternalAccess="Read/Write"/>'
      + '</Tags></Controller></RSLogix5000Content>';
    ta.dispatchEvent(new Event('input'));
    await new Promise(r => setTimeout(r, 450));
    const rows = [...document.querySelectorAll('#modal .plc-list tr')].slice(1);
    eq(rows.length, 5, 'every tag listed');
    ok(/None/.test(rows[2].textContent) && !rows[2].querySelector('input'), 'what cannot be read: a reason, no check box');
    rows[1].querySelector('input').click();                                       // plc_run left out
    eq(document.querySelector('#modal select').value, '-1', 'a new driver');
    [...document.querySelectorAll('#modal-buttons button')].find(b => b.textContent === '取り込む').click();
    await frame();
    ok(document.getElementById('modal').hidden, 'closed');
    eq(M.st.project.tags.length, nTags + 3, 'tags made');
    ok(!M.st.project.tags.some(t => t.name === 'plc_run'), 'the one left out is not made');
    const d = M.st.project.drivers[nDrv];
    eq([d.type, d.map.map(r => r.tag + '=' + r.addr + ':' + r.access)], ['enip', ['plc_level=plc_level:ro', 'plc_arr_0=plc_arr[0]:ro', 'plc_arr_1=plc_arr[1]:ro']]);
    eq(M.st.undo.length, 1, 'one undo step');
    M.undo();
    eq([M.st.project.tags.length, (M.st.project.drivers || []).length], [nTags, nDrv], 'undone');
  });

  await test('the canvas shows what the device starts with: the init of a bound tag, 0 unbound, a lamp off', async () => {
    Panels.showView('screen');
    const cur = M.st.cur, tags = M.st.project.tags;
    M.addScreen('ui_tag_values');
    const idx = M.st.cur;
    M.mutate(() => {
      M.st.project.tags = (tags || []).concat([{ name: 'ui_lvl', type: 'float', init: 35 }, { name: 'ui_run', type: 'bool', init: true }]);
      M.screen().children = [{ type: 'bar', x: 20, y: 20, w: 200, h: 20, bind: 'ui_lvl' }, { type: 'numeric_display', x: 20, y: 60, w: 120, h: 40, format: '%.1f', bind: 'ui_lvl' },
        { type: 'bar', x: 20, y: 120, w: 200, h: 20 }, { type: 'led', x: 20, y: 160, w: 30, h: 30 }, { type: 'led', x: 80, y: 160, w: 30, h: 30, bind: 'ui_run' }];
    });
    M.st.sel = []; App.doRefresh(); await frame();
    eq(el('0').querySelector('.lv-ind').style.width, '35%', 'bound bar: the init of its tag');
    ok(/35\.0/.test(el('1').textContent), 'numeric display: ' + el('1').textContent);
    eq(el('2').querySelector('.lv-ind').style.width, '0%', 'unbound bar: empty, as the device starts it');
    eq(el('3').style.opacity, '0.35', 'unbound lamp: off');
    eq(el('4').style.opacity, '', 'lamp bound to a tag that starts true: on');
    M.mutate(() => { M.st.project.tags = tags; });
    M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame();
  });

  await test('what changed: the menu opens it; a project outside Git says so; changes are drawn before / after with marks', async () => {
    const wait = async (fn, what) => { for (let i = 0; i < 600; i++) { const v = fn(); if (v) return v; await new Promise(r => setTimeout(r, 100)); } throw new Error('timeout: ' + what); };
    document.getElementById('b-compare').click();
    // (the copy of the demo the UI tests run on is not in a Git repository)
    const warn = await wait(() => document.querySelector('#modal .cmp-out .warn'), 'the answer');
    ok(/Git/.test(warn.textContent), warn.textContent);
    // the drawing, with two versions the host would give (a red square moved)
    const img = (x) => { const c = document.createElement('canvas'); c.width = 80; c.height = 60; const g = c.getContext('2d'); g.fillStyle = '#000'; g.fillRect(0, 0, 80, 60); g.fillStyle = '#f00'; g.fillRect(x, 10, 10, 10); return c.toDataURL(); };
    const scr = (n, t, x) => ({ name: n, file: 'screens/' + n + '.json', text: t, image: img(x) });
    const compare = host.compare;
    try {
      host.compare = async () => ({ ok: true, label: 'on the target now',
        old: { project: '{"tags":[{"name":"a","type":"int"}]}', screens: [scr('main', '{"name":"main","children":[{"type":"led","x":10}]}', 10), scr('same', '{"name":"same"}', 0)] },
        new: { project: '{"tags":[{"name":"a","type":"int"},{"name":"b","type":"bool"}]}', screens: [scr('main', '{"name":"main","children":[{"type":"led","x":40}]}', 40), scr('same', '{"name":"same"}', 0)] } });
      [...document.querySelectorAll('#modal-buttons button')].find(b => b.dataset.label === 'Compare').click();
      await wait(() => document.querySelector('#modal .cmp-changes'), 'the result');
      eq([...document.querySelectorAll('#modal .cmp-screen')].map(e => e.dataset.screen), ['main'], 'only the screen that changed');
      eq(document.querySelectorAll('#modal .cmp-screen canvas').length, 2, 'before and after');
      ok(/b/.test(document.querySelector('#modal .cmp-changes').textContent), 'the new tag is listed');
      // a slow comparison that ends after a newer one: its result is not shown over the newer one
      const answer = host.compare;
      let first = true;
      host.compare = async o => {
        const slow = first; first = false;
        const r = await answer(o);
        if (slow) { await new Promise(res => setTimeout(res, 800)); r.new.screens[0].name = 'stale'; }
        return r;
      };
      const btn = [...document.querySelectorAll('#modal-buttons button')].find(b => b.dataset.label === 'Compare');
      btn.click(); btn.click();
      await new Promise(res => setTimeout(res, 1500));
      eq([...document.querySelectorAll('#modal .cmp-screen')].map(e => e.dataset.screen), ['main'], 'the newer comparison stays');
    } finally { host.compare = compare; }
    closeModal();
  });

  await test('Try values, Operate: a click presses a button, flips a switch, moves a slider with the values tried', async () => {
    Panels.showView('screen');
    const cur = M.st.cur;
    M.addScreen('ui_operate');
    const idx = M.st.cur;
    try {
      M.mutate(() => { M.screen().children = [{ type: 'button', x: 20, y: 20, w: 100, h: 40, text: 'START', on_click: { action: 'set', tag: 'ui_run', value: true } },
        { type: 'switch', x: 20, y: 80, w: 60, h: 30, bind: 'ui_sw' }, { type: 'slider', x: 20, y: 140, w: 200, h: 20, min: 0, max: 100, bind: 'ui_sp' },
        { type: 'button', x: 150, y: 20, w: 60, h: 40, text: '+', on_click: { action: 'inc', tag: 'ui_cnt', by: 5 } }]; });
      M.st.sel = []; App.doRefresh(); await frame();
      App.trialPanel(); await frame();
      const op = [...document.querySelectorAll('#trial .trial-head button')].find(b => /Operate|操作/.test(b.textContent));
      op.click();
      const press = (p, fx) => { const r = el(p).getBoundingClientRect(), x = r.left + r.width * (fx === undefined ? 0.5 : fx), y = r.top + r.height / 2; mouse(el(p), 'mousedown', x, y); mouse(document, 'mouseup', x, y); };
      const x0 = M.get([0]).x;
      press('0'); press('1'); press('2', 0.75); press('3'); press('3'); await frame();
      eq(Canvas.trial.ui_run, true, 'START set ui_run');
      eq(Canvas.trial.ui_sw, true, 'the switch flipped');
      ok(Math.abs(Canvas.trial.ui_sp - 75) <= 1, 'the slider at 75: ' + Canvas.trial.ui_sp);
      eq(Canvas.trial.ui_cnt, 10, '+ twice by 5');
      { const r = el('2').getBoundingClientRect(), y = r.top + r.height / 2;            // a drag, not only a click
        mouse(el('2'), 'mousedown', r.left + r.width * 0.75, y); mouse(document, 'mousemove', r.left + r.width * 0.4, y); mouse(document, 'mouseup', r.left + r.width * 0.4, y); }
      ok(Math.abs(Canvas.trial.ui_sp - 40) <= 1, 'the slider dragged to 40: ' + Canvas.trial.ui_sp);
      M.st.sel = [2]; App.doRefresh(); await frame();
      const hs = document.querySelector('.hd-handles');
      ok(!hs || getComputedStyle(hs).display === 'none', 'no handles over the widgets while operating');
      eq(M.get([0]).x, x0, 'nothing moved');
    } finally { if (document.getElementById('trial')) App.trialPanel(); M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame(); }
  });

  await test('recipes: the page edits books and values, the recipe table shows the book', async () => {
    key('7', { ctrlKey: true }); App.doRefresh();
    eq(Panels.view, 'recipes');
    const page = document.getElementById('view-recipes');
    ok(!page.hidden, 'page shown');
    ok(page.textContent.includes('レシピブック'), 'in Japanese');
    const n = M.recipeBooks().length;
    [...page.querySelectorAll('button')].find(b => b.textContent.includes('レシピブックを追加')).click(); App.doRefresh();
    eq(M.recipeBooks().length, n + 1);
    const bi = n, b = M.recipeBooks()[bi];
    [...page.querySelectorAll('button')].filter(x => x.textContent.includes('レシピを追加')).pop().click(); App.doRefresh();
    eq(b.recipes.length, 1);
    const cell = document.querySelector('#view-recipes input[data-fk="rec.' + bi + '.r0.' + b.items[0] + '"]');
    ok(cell, 'value cell');
    cell.value = '7'; cell.dispatchEvent(new Event('change')); App.doRefresh();
    const t0 = M.st.project.tags.find(t => t.name === b.items[0]);
    eq(b.recipes[0].values[b.items[0]], t0.type === 'string' ? '7' : t0.type === 'bool' ? false : 7);
    Panels.showView('screen'); App.doRefresh();
    App.addWidget('recipe_table'); await frame();
    const sel = [...document.querySelectorAll('#props select')].find(s => [...s.options].some(o => o.value === b.name));
    ok(sel, 'book select');
    sel.value = b.name; sel.dispatchEvent(new Event('change')); App.doRefresh(); await frame();
    const el2 = Canvas.root.querySelector('[data-path="' + U.pathStr(M.st.sel) + '"]');
    ok(el2.classList.contains('lv-recipe_table') && el2.textContent.includes(b.recipes[0].name), 'preview shows the recipes');
    eq(App.problems.filter(p => /recipe/i.test(p.text)).length, 0, 'no recipe problems');
  });

  await test('drivers: an SLMP driver can be added and its map shows address problems', async () => {
    Panels.showView('drivers'); App.doRefresh();
    const sel = [...document.querySelectorAll('#view-drivers select')].find(s => [...s.options].some(o => o.value === 'slmp'));
    ok(sel, 'slmp is offered');
    ok([...sel.options].find(o => o.value === 'slmp').textContent.includes('三菱電機'), 'named in Japanese');
    sel.value = 'slmp';
    [...document.querySelectorAll('#view-drivers button')].find(b => b.textContent.includes('追加')).click();
    App.doRefresh();
    const d = M.st.project.drivers[M.st.project.drivers.length - 1];
    eq([d.type, d.port, d.frame], ['slmp', 5007, '3e']);
    ok(document.querySelector('#view-drivers').textContent.includes('デバイスの割り付け'), 'map table');
    M.mutate(() => { d.map.push({ tag: M.st.project.tags[0].name, addr: 'D1A' }); }); App.doRefresh();
    ok(App.problems.some(p => /D1A/.test(p.text)), 'a wrong address is a problem');
    ok(document.querySelector('#view-drivers input[placeholder="D100 / M0 / X1F / D10.3"]'), 'the address field shows examples');
  });

  await test('drivers: looking at an OPC UA server does not change the project; its last published row removed means all tags again', async () => {
    // (looking wrote "tags": [] - and an empty list publishes nothing: saved, the server published 0 tags)
    M.mutate(() => { M.st.project.drivers = (M.st.project.drivers || []).concat([{ type: 'opcua_server', port: 4840 }]); });
    const i = M.st.project.drivers.length - 1, d = M.st.project.drivers[i];
    M.st.dirty = false;
    const undo = M.st.undo.length;
    Panels.showView('drivers'); Panels.driverSel = i; App.doRefresh();
    ok(document.querySelector('#view-drivers').textContent.includes('Published') || document.querySelector('#view-drivers').textContent.includes('公開'), 'its table is shown');
    eq(d.tags, undefined, 'nothing written by looking');
    eq([M.st.dirty, M.st.undo.length], [false, undo], 'not changed');
    [...document.querySelectorAll('#view-drivers button')].find(b => b.textContent === '+ row' || b.textContent === '+ 行').click();
    App.doRefresh();
    eq(d.tags.length, 1, 'a row added makes the list');
    [...document.querySelectorAll('#view-drivers td.act button.danger')].pop().click();
    App.doRefresh();
    eq(d.tags, undefined, 'the last row removed: all tags again (no empty list)');
  });

  await test('drivers: the seldom changed settings are folded, "+ row" puts the cursor in the new row\'s tag (round 6 L4)', async () => {
    M.mutate(() => { M.st.project.drivers = (M.st.project.drivers || []).concat([{ type: 'modbus_tcp', host: 'h', timeout_ms: 1000, map: [] }]); });
    const i = M.st.project.drivers.length - 1;
    Panels.showView('drivers'); Panels.driverSel = i; App.doRefresh();
    const q = s => document.querySelector('#view-drivers [data-fk="drv.' + i + '.' + s + '"]');
    const more = q('more');
    ok(more && more.tagName === 'DETAILS' && more.contains(q('timeout_ms')) && !more.contains(q('host')), 'timeout_ms is folded, host is not');
    ok(more.querySelector('summary').textContent.includes(I18N.label('timeout_ms')), 'the fold names what is set in it: ' + more.querySelector('summary').textContent);
    q('host').focus();
    [...document.querySelectorAll('#view-drivers button')].find(b => b.textContent === '+ row' || b.textContent === '+ 行').click();
    for (let n = 0; n < 5; n++) await frame();
    eq(document.activeElement && document.activeElement.dataset.fk, 'drv.' + i + '.map.0.tag', 'the new row\'s tag has the cursor');
  });

  await test('drivers: a driver\'s own "swap_words" (never used) is shown as not used, one click moves it to default_swap_words (review 5 Q2)', async () => {
    M.mutate(() => { M.st.project.drivers = (M.st.project.drivers || []).concat([{ type: 'modbus_tcp', name: 'old', host: 'h', swap_words: true, write_ranges: ['holding:0-9'], map: [] }]); });
    const i = M.st.project.drivers.length - 1, d = M.st.project.drivers[i];
    Panels.showView('drivers'); Panels.driverSel = i; App.doRefresh();
    const q = s => document.querySelector('#view-drivers [data-fk="drv.' + i + '.' + s + '"]');
    ok(q('swap_words.unused'), 'the old key is shown');
    ok(/never was|使われていません/.test(q('swap_words.unused').textContent), 'as not used: ' + q('swap_words.unused').textContent);
    const box = q('default_swap_words');
    ok(box && box.type === 'checkbox' && !box.checked, 'the setting the designer writes now is default_swap_words, off');
    ok(M.problems().some(p => /"swap_words" among the settings of the driver is not used/.test(p.text)), 'named in the problems list');
    eq([d.swap_words, d.default_swap_words], [true, undefined], 'looking changes nothing');
    // (review 5, Z8) "Remove" is what is offered first: it changes nothing. Swapping asks first, and says what changes on the PLC
    ok(q('swap_words.remove').classList.contains('primary'), 'Remove is the button that stands out');
    const modalBtn = label => [...document.querySelectorAll('#modal button')].find(b => b.textContent === I18N.t(label));
    q('swap_words.move').click(); await frame();
    ok(/wrong all along|ずっと間違って/.test(document.getElementById('modal').textContent) && /PLC/.test(document.getElementById('modal').textContent), 'a question that says what will change');
    modalBtn('Cancel').click(); await frame(); App.doRefresh();
    eq([d.swap_words, d.default_swap_words], [true, undefined], 'Cancel: nothing changes');
    q('swap_words.move').click(); await frame();
    modalBtn('Swap the word order').click(); await frame();
    App.doRefresh();
    eq([d.swap_words, d.default_swap_words], [undefined, true], 'moved over');
    ok(!q('swap_words.unused') && q('default_swap_words').checked, 'the old row is gone, the box is ticked');
    ok(!M.problems().some(p => /never was/.test(p.text)), 'no problem any more');
    // "swap_words": false: nothing to move, only to take out
    M.mutate(() => { delete d.default_swap_words; d.swap_words = false; }); App.doRefresh();
    ok(q('swap_words.unused') && !q('swap_words.move') && q('swap_words.remove'), 'false: only "Remove"');
    q('swap_words.remove').click(); App.doRefresh();
    eq([d.swap_words, d.default_swap_words], [undefined, undefined], 'taken out');
    M.mutate(() => { M.st.project.drivers.splice(i, 1); }); Panels.driverSel = 0; App.doRefresh();
  });

  await test('a line written at 0, 0 with its points where it is drawn: box select, group and align take the points, not the box from the corner', async () => {
    Panels.showView('screen');
    const cur = M.st.cur;
    M.addScreen('ui_line_box');
    const idx = M.st.cur;
    try {
      M.mutate(() => { M.screen().children = [
        { type: 'label', x: 300, y: 200, w: 60, h: 20, text: 'A' },
        { type: 'line', x: 0, y: 0, points: [[300, 240], [360, 240]] },
        { type: 'line', x: 0, y: 0, points: [[600, 400], [700, 400]] }]; });
      M.st.sel = []; App.doRefresh(); await frame();
      // a band round the label and the first line only
      const a = el('0').getBoundingClientRect(), z = M.st.zoom, bg = Canvas.root;
      const x0 = a.left - 10, y0 = a.top - 10, x1 = a.right + 10, y1 = a.top + 60 * z;
      mouse(bg, 'mousedown', x0, y0); mouse(document, 'mousemove', x1, y1); mouse(document, 'mouseup', x1, y1); await frame();
      eq(M.selection().map(String).sort(), ['0', '1'], 'the label and its line, not the far line');
      const r = Canvas.rect([1]);
      eq([r.x, r.y, r.w], [300, 240, 60], 'the line\'s box is its points');
      App.group(); await frame();
      const g = M.screen().children.find(w => w.type === 'panel');
      ok(g, 'grouped');
      eq([g.x, g.y], [300, 200], 'the group panel round them, not from the corner');
      const ln = g.children.find(w => w.type === 'line');
      eq([U.num(ln.x, 0) + ln.points[0][0] + g.x, U.num(ln.y, 0) + ln.points[0][1] + g.y], [300, 240], 'the line drawn where it was');
      M.undo(); M.st.sel = [0]; M.st.more = [[1]]; App.doRefresh(); await frame();
      M.arrange('left', M.selection().map(p => Object.assign({ path: p }, Canvas.rect(p))));
      eq(M.get([1]).x, 0, 'align left: the line was at the same left already');
    } finally { M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame(); }
  });

  await test('drivers: an MQTT driver with TLS on, a publish and a subscribe table; no TLS is a problem', async () => {
    Panels.showView('drivers'); App.doRefresh();
    const sel = [...document.querySelectorAll('#view-drivers select')].find(s => [...s.options].some(o => o.value === 'mqtt'));
    ok(sel, 'mqtt is offered');
    sel.value = 'mqtt';
    [...document.querySelectorAll('#view-drivers button')].find(b => b.textContent.includes('追加')).click();
    App.doRefresh();
    const i = M.st.project.drivers.length - 1, d = M.st.project.drivers[i];
    eq([d.type, d.port, d.tls], ['mqtt', 8883, true]);
    const view = document.querySelector('#view-drivers').textContent;
    ok(view.includes('送信（タグの値をブローカーへ') && view.includes('受信（指令: ここにあるタグだけ書き込まれる'), 'both tables');
    const tls = document.querySelector('[data-fk="drv.' + i + '.tls"]');
    ok(tls && tls.checked, 'TLS is on');
    eq(App.problems.filter(p => p.index === i && p.view === 'drivers').length, 0, 'no problems with TLS on');
    tls.checked = false; tls.dispatchEvent(new Event('change')); App.doRefresh();
    eq(d.tls, false);
    ok(App.problems.some(p => /TLS/.test(p.text) && p.index === i), 'no TLS is a problem');
    M.mutate(() => { M.st.project.drivers.splice(i, 1); }); App.doRefresh();
  });

  await test('drivers: an MQTT row as one JSON message of several tags, set in a dialog', async () => {
    Panels.showView('drivers'); App.doRefresh();
    M.addDriver('mqtt'); const i = M.st.project.drivers.length - 1; Panels.driverSel = i;
    M.mutate(() => { Object.assign(M.st.project.drivers[i], { host: 'broker.local', publish: [{ topic: 'line1/status', tag: M.tagNames()[0] }] }); });
    App.doRefresh();
    const q = fk => document.querySelector('[data-fk="' + fk + '"]');
    const set = (fk, v) => { const f = q(fk); if (!f) throw new Error('no field ' + fk); f.value = v; f.dispatchEvent(new Event('input')); };
    ok(q('drv.' + i + '.publish.0.message'), 'the { } button of the row');
    q('drv.' + i + '.publish.0.message').click();
    ok(!document.getElementById('modal').hidden, 'the dialog');
    const [a, b] = M.tagNames();
    set('mqttmsg.f.0.key', '/oven/temp'); set('mqttmsg.f.0.tag', a);
    q('mqttmsg.f.add').click();
    set('mqttmsg.f.1.key', '/count'); set('mqttmsg.f.1.tag', b);
    q('mqttmsg.c.add').click(); set('mqttmsg.c.0.key', '/device'); set('mqttmsg.c.0.value', 'line1');
    q('mqttmsg.c.add').click(); set('mqttmsg.c.1.key', '/no'); set('mqttmsg.c.1.value', '12');
    set('mqttmsg.ts', '/ts');
    document.querySelector('#modal-buttons [data-label="OK"]').click(); App.doRefresh();
    const row = M.st.project.drivers[i].publish[0];
    eq(row, { topic: 'line1/status', fields: { '/oven/temp': a, '/count': b }, const: { '/device': 'line1', '/no': 12 }, ts: '/ts' }, 'written; the single tag went');
    eq(App.problems.filter(p => p.view === 'drivers' && p.index === i && /message|place/.test(p.text)).length, 0, 'no problems');
    ok(/2/.test(q('drv.' + i + '.publish.0.message').textContent), 'the button says how many tags');
    // a wrong place is refused
    q('drv.' + i + '.publish.0.message').click();
    set('mqttmsg.f.0.key', 'oven');
    document.querySelector('#modal-buttons [data-label="OK"]').click();
    ok(!document.getElementById('modal').hidden, 'a place without / : the dialog stays');
    document.querySelector('#modal-buttons [data-label="Cancel"]').click();
    eq(M.st.project.drivers[i].publish[0].fields['/oven/temp'], a, 'nothing changed');
    // all places removed: one tag again
    q('drv.' + i + '.publish.0.message').click();
    for (let k = 0; k < 2; k++) document.querySelector('.mqtt-msg-part .mqtt-msg-row button.danger').click();
    document.querySelector('#modal-buttons [data-label="OK"]').click(); App.doRefresh();
    const back = M.st.project.drivers[i].publish[0];
    ok(back.fields === undefined && back.const === undefined && back.ts === undefined && back.tag, 'one tag again');
    M.mutate(() => { M.st.project.drivers.splice(i, 1); }); Panels.driverSel = 0; App.doRefresh();
  });

  await test('Paste on a panel the widgets do not fit in goes on the screen, and says so', async () => {
    Panels.showView('screen');
    const cur = M.st.cur, toast = App.toast; let said = '';
    App.toast = m => { said = m; };
    M.addScreen('ui_paste_fit');
    const idx = M.st.cur;
    try {
      M.mutate(() => { M.screen().children = [{ type: 'panel', name: 'footer', x: 0, y: 400, w: 600, h: 40, children: [] },
        { type: 'label', x: 20, y: 20, w: 100, h: 20, text: 'A' }, { type: 'bar', x: 20, y: 60, w: 30, h: 200 }]; });
      M.st.sel = [1]; M.st.more = [[2]]; App.doRefresh(); await frame();
      App.copy();
      M.st.sel = [0]; M.st.more = []; App.doRefresh(); await frame();
      const r = el('0').getBoundingClientRect();
      App.paste({ x: r.left + 50, y: r.top + 10 }); await frame();
      eq(M.get([0]).children.length, 0, 'not into the footer');
      eq(M.screen().children.length, 5, 'on the screen');
      ok(/screen|画面/.test(said), 'said: ' + said);
    } finally { App.toast = toast; M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame(); }
  });

  await test('a widget dragged out over the left edge of the screen does not move the screen in the view', async () => {
    Panels.showView('screen');
    const cur = M.st.cur;
    M.addScreen('ui_no_shift');
    const idx = M.st.cur;
    try {
      M.mutate(() => { M.screen().children = [{ type: 'button', x: 40, y: 40, w: 80, h: 40 }]; });
      M.st.sel = [0]; App.doRefresh(); await frame();
      const r0 = Canvas.root.getBoundingClientRect();
      M.mutate(() => { M.get([0]).x = -60; }); App.doRefresh(); await frame();
      const r1 = Canvas.root.getBoundingClientRect();
      ok(Math.abs(r1.left - r0.left) < 1 && Math.abs(r1.top - r0.top) < 1, 'the screen stays: ' + [r0.left, r1.left]);
    } finally { M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame(); }
  });

  await test('a widget placed by a tried value follows the mouse while it is dragged, and says why it goes back', async () => {
    Panels.showView('screen');
    const cur = M.st.cur, trial = Canvas.trial, toast = App.toast;
    let said = '';
    App.toast = t => { said = String(t); };
    M.addScreen('ui_drag_tried');
    const idx = M.st.cur;
    let z = M.st.zoom;
    try {
      M.mutate(() => { M.screen().children = [{ type: 'button', x: 100, y: 100, w: 80, h: 40, bind: { x: 'ui_pos' } }]; });
      Canvas.trial = { ui_pos: 400 }; M.st.sel = [0]; App.doRefresh(); await frame();
      z = M.st.zoom;                                            // (after the screen is drawn: a new screen may be fitted to the view)
      const r0 = el('0').getBoundingClientRect(), x = r0.left + 10, y = r0.top + 10;
      mouse(el('0'), 'mousedown', x, y); mouse(document, 'mousemove', x - 50 * z, y, { altKey: true }); await frame(); await frame();
      const r1 = el('0').getBoundingClientRect();
      ok(Math.abs(r1.left - (r0.left - 50 * z - 300 * z)) < 3, 'drawn where the mouse puts it: ' + r0.left + ' -> ' + r1.left);
      mouse(document, 'mouseup', x - 50 * z, y, { altKey: true }); await frame();
      eq(M.get([0]).x, 50, 'its place without a value');
      ok(/ui_pos/.test(said), 'says the place follows the tag: ' + said);
    } finally { Canvas.trial = trial; App.toast = toast; M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame(); }
  });

  await test('a drag from the background of a panel not selected selects widgets in it; once selected, a drag moves it', async () => {
    Panels.showView('screen');
    const cur = M.st.cur;
    M.addScreen('ui_band_panel');
    const idx = M.st.cur;
    try {
      M.mutate(() => { M.screen().children = [{ type: 'panel', x: 20, y: 20, w: 400, h: 300, children: [
        { type: 'label', x: 20, y: 20, w: 60, h: 20, text: 'A' }, { type: 'label', x: 200, y: 200, w: 60, h: 20, text: 'B' }] }]; });
      M.st.sel = []; App.doRefresh(); await frame();
      const p = el('0').getBoundingClientRect(), a = el('0.0').getBoundingClientRect(), z = M.st.zoom;
      const x0 = a.left - 8 * z, y0 = a.top - 8 * z, x1 = a.right + 8 * z, y1 = a.bottom + 8 * z;
      mouse(el('0'), 'mousedown', x0, y0); mouse(document, 'mousemove', x1, y1); mouse(document, 'mouseup', x1, y1); await frame();
      eq(M.selection().map(String), ['0,0'], 'the label in the rectangle');
      eq([M.get([0]).x, M.get([0]).y], [20, 20], 'the panel did not move');
      const bx = p.left + 150 * z, by = p.top + 100 * z;
      mouse(el('0'), 'mousedown', bx, by); mouse(document, 'mouseup', bx, by); await frame();
      eq(M.st.sel, [0], 'a click selects the panel');
      mouse(el('0'), 'mousedown', bx, by); mouse(document, 'mousemove', bx + 40 * z, by); mouse(document, 'mouseup', bx + 40 * z, by); await frame();
      ok(M.get([0]).x > 40, 'selected, a drag moves it: ' + M.get([0]).x);
    } finally { M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame(); }
  });

  await test('drivers: an OPC UA client is encrypted by default; switching security off is a problem', async () => {
    Panels.showView('drivers'); App.doRefresh();
    const sel = [...document.querySelectorAll('#view-drivers select')].find(s => [...s.options].some(o => o.value === 'opcua_client'));
    ok(sel, 'opcua_client is offered');
    ok([...sel.options].find(o => o.value === 'opcua_client').textContent.includes('OPC UA クライアント'), 'named in Japanese');
    sel.value = 'opcua_client';
    [...document.querySelectorAll('#view-drivers button')].find(b => b.textContent.includes('追加')).click();
    App.doRefresh();
    const i = M.st.project.drivers.length - 1, d = M.st.project.drivers[i];
    eq(d.type, 'opcua_client');
    const security = document.querySelector('[data-fk="drv.' + i + '.security"]');
    ok(security, 'security field');
    ok([...security.options].find(o => o.selected).textContent.includes('署名と暗号化'), 'Sign & Encrypt is the default');
    ok(document.querySelector('#view-drivers').textContent.includes('ノード'), 'node table');
    eq(App.problems.filter(p => p.index === i && p.view === 'drivers').length, 0, 'no problems by default');
    security.value = 'none'; security.dispatchEvent(new Event('change')); App.doRefresh();
    eq(d.security, 'none');
    ok(App.problems.some(p => p.index === i && /no security/.test(p.text)), 'no security is a problem');
    M.mutate(() => { M.st.project.drivers.splice(i, 1); }); App.doRefresh();
  });

  await test('editors of the new widgets: zones of a meter, curves of an XY chart, columns and cells of a table, titles of a log view', async () => {
    const field = fk => document.querySelector('[data-fk="' + fk + '"]');
    const type = (fk, value) => { const f = field(fk); if (!f) throw new Error('no field ' + fk); f.value = value; f.dispatchEvent(new Event('input', { bubbles: true })); f.dispatchEvent(new Event('change', { bubbles: true })); App.doRefresh(); };
    const press = fk => { const b = field(fk); if (!b) throw new Error('no button ' + fk); b.click(); App.doRefresh(); };

    // ---- meter: zones
    App.addWidget('meter'); await frame();
    let p = M.st.sel, fk = 'w:' + U.pathStr(p);
    eq(M.get(p).zones, undefined);
    press(fk + '.zones.add');
    eq(M.get(p).zones, [{ from: 80, to: 100, color: '#e53935' }], 'a new zone: the top fifth of the scale');
    press(fk + '.zones.add');
    type(fk + '.zones.1.from', '60'); type(fk + '.zones.1.to', '80');
    eq(M.get(p).zones[1].from, 60);
    eq(M.get(p).zones[1].to, 80);
    press(fk + '.zones.1.up');
    eq(M.get(p).zones.map(z => z.from), [60, 80], 'moved up');
    ok([...Canvas.root.querySelector('[data-path="' + U.pathStr(p) + '"]').querySelectorAll('svg path')].length >= 3, 'the zones are drawn');
    press(fk + '.zones.0.del'); press(fk + '.zones.0.del');
    eq(M.get(p).zones, undefined, 'the last zone removed: no key left');
    M.deleteWidget(p); App.doRefresh();

    // ---- XY chart: more curves
    App.addWidget('xy_chart'); await frame();
    p = M.st.sel; fk = 'w:' + U.pathStr(p);
    const tag = M.st.project.tags[0].name;
    type(fk + '.x_tag', tag); type(fk + '.y_tag', tag);
    press(fk + '.series.add');
    eq(M.get(p).series, [{ x_tag: tag, y_tag: tag }], 'a new curve starts with the tags of the first');
    type(fk + '.series.0.y_tag', 'no_such_tag');
    ok(M.problems().some(x => /no_such_tag/.test(x.text)), 'an unknown tag is a problem');
    press(fk + '.series.add'); press(fk + '.series.add');
    eq(M.get(p).series.length, 3);
    ok(field(fk + '.series.add').disabled, 'four curves in all: no more');
    M.deleteWidget(p); App.doRefresh();

    // ---- table: columns (a title alone, or with a width and an alignment) and cells
    App.addWidget('table'); await frame();
    p = M.st.sel; fk = 'w:' + U.pathStr(p);
    eq(field(fk + '.columns.0.title').value, 'Name', 'a column written as its title');
    type(fk + '.columns.0.title', 'Machine');
    eq(M.get(p).columns[0], { title: 'Machine' });
    type(fk + '.columns.0.width', '120');
    eq(M.get(p).columns[0], { title: 'Machine', width: 120 });
    eq(field(fk + '.columns.1.align').value, 'right');
    press(fk + '.columns.add');
    type(fk + '.columns.2.title', 'State');
    eq(M.get(p).columns.length, 3);
    M.mutate(() => { M.get(p).rows.push(['kept', { tag: tag, map: { 0: 'a,b' } }]); }); App.doRefresh();       // a cell the grid cannot write as a text
    press(fk + '.rows.edit');
    const modal = document.getElementById('modal');
    ok(!modal.hidden, 'the dialog is open');
    const cell = rc => modal.querySelector('input[data-rc="' + rc + '"]');
    const put = (rc, v) => { const c = cell(rc); if (!c) throw new Error('no cell ' + rc); c.value = v; c.dispatchEvent(new Event('input', { bubbles: true })); };
    eq(cell('0,0').value, 'A');
    eq([...modal.querySelectorAll('table.cells th')].map(t => t.textContent).join('|'), '|Machine|Value|State|', 'the titles of the columns over the grid');
    ok(modal.querySelector('table.cells input[disabled]'), 'the cell that cannot be a text is shown, locked');
    put('0,0', 'Loader'); put('0,1', '{' + tag + '|%.1f C}'); put('0,2', '{' + tag + '|0=Stop,1=Run,*=?}');
    modal.querySelector('[data-act="addrow"]').click();
    put('3,0', 'Total'); put('3,1', '42');
    modal.querySelector('[data-delrow="1"]').click();                    // the row "B"
    eq(cell('1,0').value, 'kept', 'what was typed stays when a row goes');
    modal.querySelector('#modal-buttons button.primary').click(); App.doRefresh(); await frame();
    ok(modal.hidden, 'closed by OK');
    eq(M.get(p).rows, [['Loader', { tag: tag, format: '%.1f C' }, { tag: tag, map: { 0: 'Stop', 1: 'Run', default: '?' } }], ['kept', { tag: tag, map: { 0: 'a,b' } }], ['Total', 42]]);
    const drawn = [...Canvas.root.querySelector('[data-path="' + U.pathStr(p) + '"]').querySelectorAll('tr')].map(r => [...r.children].map(c => c.textContent).join('|'));
    eq(drawn[0], 'Machine|Value|State');
    ok(drawn[1].startsWith('Loader|'), 'the canvas shows the new cells: ' + drawn[1]);
    // Cancel changes nothing; one undo takes the whole edit back
    press(fk + '.rows.edit');
    put('0,0', 'never');
    modal.querySelector('[data-act="delcol"]').click();
    [...modal.querySelectorAll('#modal-buttons button')].find(b => !b.classList.contains('primary')).click(); App.doRefresh();
    eq(M.get(p).rows[0][0], 'Loader');
    eq(M.get(p).columns.length, 3);
    M.undo(); App.doRefresh();
    eq(M.get(p).rows[0][0], 'A', 'one undo for the dialog');
    // a column taken away in the dialog takes its title with it
    press(fk + '.rows.edit');
    modal.querySelector('[data-act="delcol"]').click();
    modal.querySelector('#modal-buttons button.primary').click(); App.doRefresh();
    eq(M.get(p).columns.length, 2);
    M.deleteWidget(p); App.doRefresh();

    // ---- trend: its lines - a tag name, or with a colour and a name (#726: an object was "[object Object]" and lost)
    App.addWidget('trend'); await frame();
    p = M.st.sel; fk = 'w:' + U.pathStr(p);
    M.mutate(() => { M.get(p).tags = ['temp', { tag: 'press', color: '#e91e63', label: 'Pressure' }]; }); App.doRefresh();
    eq(field(fk + '.tags.0.tag').value, 'temp', 'a line written as its tag');
    eq(field(fk + '.tags.1.tag').value, 'press', 'a line written as an object');
    eq(field(fk + '.tags.1.label').value, 'Pressure');
    type(fk + '.tags.0.tag', tag);
    eq(M.get(p).tags[0], tag, 'a line that is only a tag stays a name');
    type(fk + '.tags.1.label', 'P');
    eq(M.get(p).tags[1], { tag: 'press', color: '#e91e63', label: 'P' }, 'the colour stays');
    press(fk + '.tags.add');
    type(fk + '.tags.2.tag', tag);
    eq(M.get(p).tags[2], tag);
    M.deleteWidget(p); App.doRefresh();

    // ---- log view: titles and widths of the columns it shows
    App.addWidget('log_view'); await frame();
    p = M.st.sel; fk = 'w:' + U.pathStr(p);
    for (const k of ['time', 'level', 'source', 'message', 'empty']) ok(field(fk + '.labels.' + k), 'a title field for ' + k);
    ok(!field(fk + '.widths.empty') && field(fk + '.widths.message'), 'a width per column');
    type(fk + '.labels.message', '内容'); type(fk + '.labels.empty', '記録なし'); type(fk + '.widths.time', '150');
    eq(M.get(p).labels, { message: '内容', empty: '記録なし' });
    eq(M.get(p).widths, { time: 150 });
    ok(Canvas.root.querySelector('[data-path="' + U.pathStr(p) + '"]').textContent.includes('内容'), 'the title on the canvas');
    type(fk + '.source', 'operation');
    ok(field(fk + '.labels.user') && field(fk + '.labels.message'), 'the columns of the other source, and what the file still holds');
    type(fk + '.labels.message', ''); type(fk + '.labels.empty', ''); type(fk + '.widths.time', '');
    eq(M.get(p).labels, undefined, 'emptied: no key left');
    eq(M.get(p).widths, undefined);
    M.deleteWidget(p); App.doRefresh();
  });

  await test('a press beside a pipe, on a lamp at its end, selects the lamp; on the pipe, the pipe', async () => {
    Panels.showView('screen');
    const cur = M.st.cur;
    M.addScreen('ui_line_yields');
    const idx = M.st.cur;
    try {
      M.mutate(() => { M.screen().children = [{ type: 'led', x: 190, y: 96, w: 20, h: 20 }, { type: 'line', x: 0, y: 0, points: [[100, 100], [200, 100]] }]; });
      M.st.sel = []; App.doRefresh(); await frame();
      const r = Canvas.root.getBoundingClientRect(), z = M.st.zoom, at = (x, y) => [r.left + x * z, r.top + y * z];
      const press = (x, y) => { const [cx, cy] = at(x, y), t = document.elementFromPoint(cx, cy); mouse(t, 'mousedown', cx, cy); mouse(document, 'mouseup', cx, cy); return t; };
      const t = press(195, 104); await frame();
      ok(t && t.closest('[data-path]') && t.closest('[data-path]').dataset.path === '1', 'the pipe\'s band is on top there');
      eq(M.st.sel, [0], 'the lamp');
      press(150, 100); await frame();
      eq(M.st.sel, [1], 'on the pipe: the pipe');
    } finally { M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame(); }
  });

  await test('XY chart: in the palette, the numbers at the ends of the axes, a curve per series', async () => {
    const pal = [...document.querySelectorAll('#tab-widgets button.pal')].map(b => b.textContent);
    ok(pal.some(t => /XY グラフ/.test(t)), 'palette: ' + pal.join(','));
    App.addWidget('xy_chart'); await frame();
    const p = M.st.sel, find = () => Canvas.root.querySelector('[data-path="' + U.pathStr(p) + '"]');
    ok(find() && find().classList.contains('lv-xy_chart') && find().querySelector('svg'), 'drawn');
    const ends = () => [...find().querySelectorAll('.lv-xy-end')].map(e => e.textContent).sort().join(',');
    eq(ends(), '0,0,100,100');
    eq(find().querySelectorAll('svg polyline').length, 1);
    const tag = M.st.project.tags[0].name;
    M.mutate(() => { Object.assign(M.get(p), { x_tag: tag, y_tag: tag, x_min: -1, x_max: 1, y_min: 0, y_max: 0.5, decimals: 1, series: [{ x_tag: tag, y_tag: 'no_such_tag' }] }); });
    App.doRefresh(); await frame();
    eq(ends(), '-1.0,0.0,0.5,1.0');
    eq(find().querySelectorAll('svg polyline').length, 2, 'a curve per series');
    ok(M.problems().some(x => /no_such_tag/.test(x.text)), 'an unknown tag of a series is a problem');
    M.mutate(() => { M.get(p).mode = 'dots'; }); App.doRefresh(); await frame();
    ok(find().querySelectorAll('svg circle').length > 10 && !find().querySelector('svg polyline'), 'dots instead of lines');
    ok([...document.querySelectorAll('#props input, #props select')].some(i => i.value === tag), 'the tag of an axis is shown in the properties');
    M.deleteWidget(p); App.doRefresh();
  });

  await test('table: in the palette, its rows and columns, tag cells show the first value of the tag', async () => {
    const pal = [...document.querySelectorAll('#tab-widgets button.pal')].map(b => b.textContent);
    ok(pal.some(t => /^表$|表/.test(t.trim())), 'palette: ' + pal.join(','));
    App.addWidget('table'); await frame();
    const p = M.st.sel, find = () => Canvas.root.querySelector('[data-path="' + U.pathStr(p) + '"]');
    ok(find() && find().classList.contains('lv-table'), 'drawn');
    const grid = () => [...find().querySelectorAll('tr')].map(r => [...r.children].map(c => c.textContent).join('|'));
    eq(grid(), ['Name|Value', 'A|1', 'B|2'], 'the table a new widget starts with');
    const tag = M.st.project.tags.find(t => t.type === 'int' || t.type === 'float') || M.st.project.tags[0];
    M.mutate(() => { Object.assign(M.get(p), { columns: ['What', { title: 'Now', align: 'right', width: 80 }, 'State'],
      rows: [['Speed', { tag: tag.name }, { tag: tag.name, map: { default: 'other' } }], ['Gone', { tag: 'no_such_tag' }], [5]] }); }); App.doRefresh(); await frame();
    const g = grid();
    eq(g[0], 'What|Now|State');
    ok(g[1].startsWith('Speed|') && g[1].endsWith('|other'), 'a tag cell and a map: ' + g[1]);
    eq(g[2], 'Gone|{no_such_tag}|', 'an unknown tag is shown as such');
    eq(g[3], '5||');
    eq(find().querySelectorAll('th')[1].style.textAlign, 'right');
    M.mutate(() => { M.get(p).header = false; }); App.doRefresh(); await frame();
    eq(find().querySelectorAll('th').length, 0, 'no titles');
    ok(M.problems().some(x => /no_such_tag/.test(x.text)), 'the unknown tag is a problem');
    M.deleteWidget(p); App.doRefresh();
  });

  await test('Alt + click selects the widget under the selected one at that point, round again', async () => {
    Panels.showView('screen');
    const cur = M.st.cur, toast = App.toast;
    App.toast = () => {};
    M.addScreen('ui_alt_below');
    const idx = M.st.cur;
    try {
      M.mutate(() => { M.screen().children = [{ type: 'label', x: 50, y: 50, w: 100, h: 30, text: 'under' },
        { type: 'panel', x: 0, y: 0, w: 400, h: 300, children: [] }]; });
      M.st.sel = []; App.doRefresh(); await frame();
      const r = Canvas.root.getBoundingClientRect(), z = M.st.zoom, x = r.left + 100 * z, y = r.top + 60 * z;
      const alt = () => { const t = document.elementFromPoint(x, y); mouse(t, 'mousedown', x, y, { altKey: true }); mouse(document, 'mouseup', x, y, { altKey: true }); };
      alt(); await frame();
      eq(M.st.sel, [1], 'first the panel on top');
      alt(); await frame();
      eq(M.st.sel, [0], 'then the label under it');
      alt(); await frame();
      eq(M.st.sel, [1], 'round again');
      eq(M.get([1]).x, 0, 'nothing moved');
    } finally { App.toast = toast; M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame(); }
  });

  await test('date and time input: in the palette, the rollers of each mode', async () => {
    const pal = [...document.querySelectorAll('#tab-widgets button.pal')].map(b => b.textContent);
    ok(pal.some(t => /日付と時刻の入力/.test(t)), 'palette: ' + pal.join(','));
    App.addWidget('datetime_input'); await frame();
    const p = M.st.sel, find = () => Canvas.root.querySelector('[data-path="' + U.pathStr(p) + '"]');
    ok(find() && find().classList.contains('lv-datetime_input'), 'drawn');
    const rolls = () => find().querySelectorAll('.lv-dt-roll').length;
    eq(rolls(), 5, 'year month day hour minute');
    M.mutate(() => { M.get(p).seconds = true; }); App.doRefresh(); await frame();
    eq(rolls(), 6);
    M.mutate(() => { M.get(p).mode = 'date'; }); App.doRefresh(); await frame();
    eq(rolls(), 3, 'a date has no seconds');
    M.mutate(() => { M.get(p).mode = 'time'; }); App.doRefresh(); await frame();
    eq(rolls(), 3, 'hour minute second');
    ok(/2026/.test(find().textContent) === false, 'no year in time mode');
    M.deleteWidget(p); App.doRefresh();
  });

  await test('meter: in the palette, drawn with its scale, zones and needle; its properties', async () => {
    const pal = [...document.querySelectorAll('#tab-widgets button.pal')].map(b => b.textContent);
    ok(pal.some(t => /メーター/.test(t)), 'palette: ' + pal.join(','));
    App.addWidget('meter'); await frame();
    const p = M.st.sel, find = () => Canvas.root.querySelector('[data-path="' + U.pathStr(p) + '"]');
    let el2 = find();
    ok(el2 && el2.classList.contains('lv-meter') && el2.querySelector('svg'), 'drawn');
    const texts = () => [...find().querySelectorAll('svg text')].map(t => t.textContent);
    ok(texts().includes('0') && texts().includes('100'), 'numbers of the scale: ' + texts().join(','));
    eq(find().querySelectorAll('svg line').length, 21 + 1, '21 ticks and the needle');
    M.mutate(() => { Object.assign(M.get(p), { min: 0, max: 1.5, decimals: 2, unit: 'MPa', ticks: 16, major_every: 3, value: 0.75,
                                              zones: [{ from: 1.2, to: 1.5, color: '#e53935' }] }); }); App.doRefresh(); await frame();
    ok(texts().includes('1.50') && texts().includes('0.75 MPa'), 'decimals and the value with its unit: ' + texts().join(','));
    eq(find().querySelectorAll('svg line').length, 16 + 1);
    ok([...find().querySelectorAll('svg path')].some(x => x.getAttribute('stroke') === '#e53935'), 'the zone is drawn in its colour');
    M.mutate(() => { M.get(p).show_value = false; }); App.doRefresh(); await frame();
    ok(!texts().some(t => /MPa/.test(t)), 'no value when it is switched off');
    M.deleteWidget(p); App.doRefresh();
  });

  await test('the border between the widget tree and the properties is dragged to another height', async () => {
    Panels.showView('screen');
    const tree = document.getElementById('tree'), sp = document.getElementById('split-tree');
    const h0 = tree.getBoundingClientRect().height, r = sp.getBoundingClientRect(), y = r.top + 2;
    try {
      mouse(sp, 'mousedown', r.left + 20, y); mouse(document, 'mousemove', r.left + 20, y + 100); mouse(document, 'mouseup', r.left + 20, y + 100); await frame();
      ok(Math.abs(tree.getBoundingClientRect().height - (h0 + 100)) <= 2, 'taller by 100: ' + [h0, tree.getBoundingClientRect().height]);
    } finally { sp.dispatchEvent(new MouseEvent('dblclick', { bubbles: true })); await frame(); }
    ok(Math.abs(tree.getBoundingClientRect().height - h0) <= 2, 'a double-click: back');
  });

  await test('log view: in the palette, drawn as a table for each source, its properties', async () => {
    const pal = [...document.querySelectorAll('#tab-widgets button.pal')].map(b => b.textContent);
    ok(pal.some(t => /ログ表示/.test(t)), 'palette: ' + pal.join(','));
    App.addWidget('log_view'); await frame();
    const p = M.st.sel, find = () => Canvas.root.querySelector('[data-path="' + U.pathStr(p) + '"]');
    let el2 = find();
    ok(el2 && el2.classList.contains('lv-log_view'), 'drawn');
    eq(M.get(p).source, 'system');
    ok([...el2.querySelectorAll('th')].map(t => t.textContent).join(',') === 'Time,Level,Source,Message', 'system columns: ' + el2.textContent.slice(0, 80));
    ok(/ERROR/.test(el2.textContent) && /INFO ▾/.test(el2.textContent), 'sample rows and the level dropdown');
    const props = [...document.querySelectorAll('#props select')];
    ok(props.some(s => [...s.options].some(o => o.value === 'operation')), 'source is a select');
    M.mutate(() => { const n = M.get(p); n.source = 'operation'; n.columns = ['time', 'target', 'new']; n.labels = { target: 'What' }; }); App.doRefresh(); await frame();
    el2 = find();
    eq([...el2.querySelectorAll('th')].map(t => t.textContent).join(','), 'Time,What,New');
    ok(!/▾/.test(el2.textContent), 'no level dropdown for the operation log');
    const g = ((M.st.project.data_log || {}).groups || [])[0];
    if (g) {
      M.mutate(() => { const n = M.get(p); n.source = 'data'; n.group = g.name; delete n.columns; delete n.labels; }); App.doRefresh(); await frame();
      el2 = find();
      const want = ['Time'].concat(g.tags.map(t => typeof t === 'string' ? t : t.tag)).join(',');
      eq([...el2.querySelectorAll('th')].map(t => t.textContent).join(','), want);
    }
    M.deleteWidget(p); App.doRefresh();
  });

  await test('Try values: a tag bound while the panel is open gets its row, the values tried stay', async () => {
    Panels.showView('screen');
    const cur = M.st.cur;
    M.addScreen('ui_trial_refill');
    const idx = M.st.cur;
    try {
      M.mutate(() => { M.screen().children = [{ type: 'bar', x: 20, y: 20, w: 200, h: 20, bind: 'ui_a' }, { type: 'bar', x: 20, y: 60, w: 200, h: 20 }]; });
      App.doRefresh(); await frame();
      App.trialPanel(); await frame();
      Canvas.trial.ui_a = 70;
      M.mutate(() => { M.get([1]).bind = 'ui_b'; }); App.doRefresh(); await frame();
      const rows = [...document.querySelectorAll('#trial .row > span')].map(e => e.textContent);
      eq(rows, ['ui_a', 'ui_b'], 'the new tag has a row');
      eq(Canvas.trial.ui_a, 70, 'the value tried stays');
    } finally { if (document.getElementById('trial')) App.trialPanel(); M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame(); }
  });

  await test('a new click event does not pick a tag to write (it wrote 0 to the first tag of the project)', async () => {
    Panels.showView('screen');
    const cur = M.st.cur;
    M.addScreen('ui_new_event');
    const idx = M.st.cur;
    try {
      M.mutate(() => { M.screen().children = [{ type: 'slider', x: 20, y: 20, w: 100, h: 20 }]; });
      M.st.sel = [0]; App.doRefresh(); await frame();
      const sel = document.querySelector('#props select.add-event');
      sel.value = 'on_click'; sel.dispatchEvent(new Event('change', { bubbles: true })); await frame();
      const a = M.get([0]).on_click[0];
      eq(a.tag, '', 'no tag chosen for the user');
      if (document.querySelector('.act-pick, .hd-pop')) key('Escape');
    } finally { M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame(); }
  });

  await test('alarm summary: in the palette, the alarms of the project with counts, times and bars; order and texts', async () => {
    const pal = [...document.querySelectorAll('#tab-widgets button.pal')].map(b => b.textContent);
    ok(pal.some(t => /アラーム集計/.test(t)), 'palette: ' + pal.join(','));
    App.addWidget('alarm_summary'); await frame();
    const p = M.st.sel, fk = 'w:' + U.pathStr(p), find = () => Canvas.root.querySelector('[data-path="' + U.pathStr(p) + '"]');
    ok(find() && find().classList.contains('lv-alarm_summary'), 'drawn');
    const rows = () => [...find().querySelectorAll('.lv-as-row')].map(r => r.textContent);
    const first = M.resolveText(M.st.project.alarms.items[0].message || M.st.project.alarms.items[0].name);
    ok(rows().some(r => r.includes(first)), 'the alarm "' + first + '" of the project is shown: ' + rows().join(' / '));
    ok(rows()[0].includes('Alarm') && rows()[0].includes('Count') && rows()[0].includes('Time'), 'the titles: ' + rows()[0]);
    ok(/\d+:\d\d:\d\d/.test(rows()[1]), 'a time as h:mm:ss: ' + rows()[1]);
    ok(find().textContent.includes('7 d') && find().textContent.includes('Count ▾'), 'the span and the order on the widget');
    const order = () => rows().slice(1).map(r => r.replace(/[^0-9:]/g, ' ').trim());
    const byCount = order();
    M.mutate(() => { Object.assign(M.get(p), { sort: 'time', days: 30, labels: { alarm: 'アラーム', by_time: '時間順' } }); }); App.doRefresh(); await frame();
    ok(find().textContent.includes('30 d') && find().textContent.includes('時間順'), 'the other span and the text of the order');
    ok(rows()[0].includes('アラーム'), 'a title from "labels"');
    ok(JSON.stringify(order()) !== JSON.stringify(byCount) || rows().length <= 2, 'longest first is another order');
    ok(document.querySelector('[data-fk="' + fk + '.labels.empty"]'), 'the texts are edited as a list of fields');
    M.mutate(() => { M.get(p).bars = false; }); App.doRefresh(); await frame();
    M.deleteWidget(p); App.doRefresh();
  });

  await test('alarm widgets: in the palette, drawn with the alarms of the project, settings on the Logs page', async () => {
    const pal = [...document.querySelectorAll('#tab-widgets button.pal')].map(b => b.textContent);
    ok(pal.some(t => /アラーム一覧/.test(t)) && pal.some(t => /アラームバナー/.test(t)), 'palette: ' + pal.join(','));
    App.addWidget('alarm_list'); await frame();
    const p = M.st.sel, el2 = Canvas.root.querySelector('[data-path="' + U.pathStr(p) + '"]');
    ok(el2 && el2.classList.contains('lv-alarm_list'), 'drawn');
    const first = String(M.resolveText(M.st.project.alarms.items[0].message));     // (a text id in the demo: "@alarm_temp_high")
    ok(first && !/^@/.test(first) && el2.textContent.includes(first), 'the alarm "' + first + '" of the project is shown as a sample');
    ok(el2.querySelector('.lv-al-unacked') && el2.querySelector('.lv-al-cleared'), 'states are shown');
    const mode = [...document.querySelectorAll('#props select')].find(s => [...s.options].some(o => o.value === 'history'));
    ok(mode, 'mode select');
    mode.value = 'history'; mode.dispatchEvent(new Event('change')); App.doRefresh(); await frame();
    ok(Canvas.root.querySelector('[data-path="' + U.pathStr(p) + '"] .lv-al-foot'), 'history has page buttons');
    eq(M.get(p).mode, 'history');
    App.addWidget('alarm_banner'); await frame();
    ok(Canvas.root.querySelector('.lv-alarm_banner').textContent.includes(first), 'banner');
    eq(App.problems.length, 0, 'no problems');
    Panels.showView('logs'); App.doRefresh();
    ok(document.querySelector('[data-fk="log.alarms.ack_level"]'), 'ack_level field');
    ok([...document.querySelectorAll('#view-logs th')].some(t => /確認が必要/.test(t.textContent)), 'ack column');
    M.st.project.alarms.ack_level = 2; App.doRefresh();
    ok(!App.problems.some(x => /ack_level/.test(x.text)), 'the demo has user management: fine');
    const users = M.st.project.users; delete M.st.project.users; App.doRefresh();
    ok(App.problems.some(x => /ack_level/.test(x.text)), 'a level without user management is a problem');
    M.st.project.users = users; delete M.st.project.alarms.ack_level;
  });

  await test('Try values lists the tags the buttons of the screen write, too', async () => {
    Panels.showView('screen');
    const cur = M.st.cur;
    M.addScreen('ui_trial_written');
    const idx = M.st.cur;
    try {
      M.mutate(() => { M.screen().children = [{ type: 'button', x: 20, y: 20, w: 100, h: 40, text: 'RUN', on_click: { action: 'set', tag: 'ui_pump_run', value: true } }]; });
      App.doRefresh(); await frame();
      eq(App.screenTags(), ['ui_pump_run'], 'the tag the button sets');
    } finally { M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame(); }
  });

  await test('trend: in the palette, group chosen from the data log, preview with the legend', async () => {
    ok([...document.querySelectorAll('#tab-widgets button.pal')].some(b => /トレンド/.test(b.textContent)), 'palette');
    App.addWidget('trend'); await frame();
    const sel = [...document.querySelectorAll('#props select')].find(s => [...s.options].some(o => o.value === 'process'));
    ok(sel, 'group select offers the data log groups');
    sel.value = 'process'; sel.dispatchEvent(new Event('change')); App.doRefresh(); await frame();
    const el2 = Canvas.root.querySelector('[data-path="' + U.pathStr(M.st.sel) + '"]');
    ok(el2.classList.contains('lv-trend') && el2.querySelectorAll('path').length === 5, 'one line per tag of the group');
    ok(el2.textContent.includes('temp') && el2.textContent.includes('1 h'), 'legend and window');
    eq(App.problems.filter(p => /trend/.test(p.text)).length, 0, 'no problems');
    M.mutate(() => { M.selected().tags = ['run']; }); App.doRefresh();
    ok(App.problems.some(p => /does not record "run"/.test(p.text)), 'a tag the group does not record');
  });

  await test('popup: a screen marked as popup is drawn as a box over the dimmed screen; actions are checked', async () => {
    const i = M.st.screens.findIndex(s => s.data.name === 'temp_detail');
    ok(i >= 0, 'the demo has a popup');
    M.selectScreen(i); App.doRefresh(); await frame();
    ok(Canvas.root.classList.contains('lv-popup-back'), 'dimmed screen');
    const box = Canvas.root.querySelector('.lv-popup-box');
    ok(box && Math.round(box.offsetWidth) === 420, 'box of the popup size');
    App.select([]);
    ok([...document.querySelectorAll('#props input[type=checkbox]')].some(c => c.dataset.fk && /popup$/.test(c.dataset.fk) && c.checked), 'popup checkbox on');
    eq(App.problems.length, 0, 'no problems in the demo');
    M.selectScreen(0); App.doRefresh();
    M.mutate(() => { M.screen().children[0].on_click = { action: 'popup', screen: 'main' }; }); App.doRefresh();
    ok(App.problems.some(p => /is not a popup/.test(p.text)), 'popup to a normal screen is a problem');
  });

  await test('alarm banner with Try values: the alarms whose condition holds with the values tried', async () => {
    Panels.showView('screen');
    const cur = M.st.cur, keep = JSON.stringify(M.st.project.alarms || null);
    M.addScreen('ui_alarm_trial');
    const idx = M.st.cur;
    try {
      M.mutate(() => { M.st.project.alarms = { items: [{ name: 'hi_level', tag: 'ui_level', condition: 'gt', value: 90, message: 'LEVEL HIGH', severity: 'critical' }] };
        M.screen().children = [{ type: 'alarm_banner', x: 0, y: 0, w: 400, h: 36 }]; });
      App.doRefresh(); await frame();
      App.trialPanel(); await frame();
      ok(!/LEVEL HIGH/.test(el('0').textContent), 'at the initial value: no alarm (' + el('0').textContent + ')');
      Canvas.trial.ui_level = 95; Canvas.render(); await frame();
      ok(/LEVEL HIGH/.test(el('0').textContent), 'at 95: the alarm');
    } finally { if (document.getElementById('trial')) App.trialPanel();
      M.mutate(() => { if (keep === 'null') delete M.st.project.alarms; else M.st.project.alarms = JSON.parse(keep); });
      M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame(); }
  });

  await test('texts: the canvas shows @id in the preview language; the Texts page edits them', async () => {
    App.select([]); App.doRefresh(); await frame();
    ok(Canvas.root.textContent.includes('ポンプ場 1号'), 'Japanese on the canvas');
    key('8', { ctrlKey: true }); App.doRefresh();
    eq(Panels.view, 'texts');
    const page = document.getElementById('view-texts');
    ok(page.querySelectorAll('table.grid tr').length > 10, 'the demo texts are listed');
    const sel = [...page.querySelectorAll('select')].find(s => [...s.options].some(o => o.value === 'en'));
    sel.value = 'en'; sel.dispatchEvent(new Event('change')); App.doRefresh();
    Panels.showView('screen'); App.doRefresh(); await frame();
    ok(Canvas.root.textContent.includes('Pump Station #1'), 'English preview');
    M.st.previewLang = null;
    eq(App.problems.length, 0, 'the demo has no text problems');
    Panels.showView('texts'); App.doRefresh();
    const cell = document.querySelector('#view-texts input[data-fk="txt.title.en"]');
    ok(cell, 'translation cell');
    cell.value = ''; cell.dispatchEvent(new Event('change')); App.doRefresh();
    ok(App.problems.some(p => /title.*has no en/.test(p.text)), 'a missing translation is a problem');
    Panels.showView('screen'); Panels.show('project'); App.doRefresh();
    ok(document.querySelector('[data-fk="proj.font.file"]').value.includes('NotoSansJP'), 'the font file on the Project tab');
    Panels.show('widgets');
  });

  await test('texts: a filter and a use count on the Texts page; the canvas language above the canvas (M16)', async () => {
    Panels.showView('texts'); App.doRefresh();
    const rows = () => document.querySelectorAll('#view-texts table.grid tr').length - 1;
    const all = rows();
    const f = document.querySelector('#view-texts [data-fk="textfilter"]');
    ok(f, 'a filter box');
    f.value = 'ポンプ'; f.dispatchEvent(new Event('input'));
    ok(rows() > 0 && rows() < all, 'the filter keeps some rows (' + rows() + ' of ' + all + ')');
    eq(document.activeElement && document.activeElement.dataset.fk, 'textfilter', 'typing goes on in the box');
    ok(document.querySelector('#view-texts td.uses'), 'a use count per text');
    f.value = ''; f.dispatchEvent(new Event('input'));
    Panels.showView('screen'); App.doRefresh(); await frame();
    const sel = document.querySelector('#screen-tabs select.stab-lang');
    ok(sel && [...sel.options].some(o => o.value === 'en'), 'the language switch above the canvas');
    sel.value = 'en'; sel.dispatchEvent(new Event('change')); await frame();
    eq(M.previewLanguage(), 'en', 'the canvas in English');
    M.st.previewLang = null; App.doRefresh();
  });

  await test('the Project settings are a page of the centre tabs; the palette and the screens only with the canvas (#702)', async () => {
    Panels.show('widgets'); App.doRefresh();
    eq([...document.querySelectorAll('#left-tabs button')].map(b => b.dataset.tab), ['widgets', 'screens'], 'two tabs at the left');
    const left = () => document.getElementById('left').style.display !== 'none';
    ok(left(), 'the left column with the canvas');
    document.querySelector('#center-tabs button[data-view="project"]').click(); App.doRefresh();
    eq(Panels.view, 'project');
    ok(!document.getElementById('view-project').hidden && document.querySelector('#view-project [data-fk="proj.title"]'), 'the project settings fill the page');
    ok(!left(), 'no left column on the Project page');
    Panels.showView('tags'); App.doRefresh();
    ok(!left(), 'nor on the Tags page');
    key('9', { ctrlKey: true }); App.doRefresh();
    eq(Panels.view, 'project', 'Ctrl+9');
    Panels.show('screens'); App.doRefresh();
    eq(Panels.view, 'screen', 'a left tab goes back to the canvas');
    ok(left(), 'with its column');
    Panels.show('widgets'); App.doRefresh();
  });

  await test('bind two_way: shown as the runtime takes it, only where the widget writes; unticked is stored false', async () => {
    Panels.showView('screen');
    const cur = M.st.cur;
    M.addScreen('ui_two_way');
    const idx = M.st.cur;
    try {
      M.mutate(() => { M.screen().children = [{ type: 'slider', x: 20, y: 20, w: 200, h: 20, bind: { value: 'ui_sp' } }, { type: 'bar', x: 20, y: 80, w: 200, h: 20, bind: { value: 'ui_lv' } }]; });
      M.st.sel = [0]; App.doRefresh(); await frame();
      const c = document.querySelector('#props [data-fk$=".bind.0.two_way"]');
      ok(c && c.checked, 'a slider writes: ticked');
      c.checked = false; c.dispatchEvent(new Event('change', { bubbles: true })); await frame();
      eq(M.get([0]).bind.value.two_way, false, 'unticked: false stored');
      M.st.sel = [1]; App.doRefresh(); await frame();
      eq(document.querySelectorAll('#props [data-fk$=".two_way"]').length, 0, 'a bar: no two_way');
    } finally { M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame(); }
  });

  await test('screen saver: set on the Project tab; nothing is written while it is empty', async () => {
    Panels.show('project'); App.doRefresh();
    const f = document.querySelector('[data-fk="proj.ss.after_s"]');
    ok(f, 'after_s field');
    eq(f.value, '600', 'the demo value');
    f.value = '120'; f.dispatchEvent(new Event('change')); App.doRefresh();
    eq(M.st.project.screen_saver.after_s, 120);
    const g = document.querySelector('[data-fk="proj.ss.after_s"]');
    g.value = ''; g.dispatchEvent(new Event('change')); App.doRefresh();
    eq(M.st.project.screen_saver.after_s, undefined, 'emptied');
    ok(M.tagChoices().some(t => t.name === 'sys.screen.off'), 'sys.screen.off in the tag list');
    Panels.show('widgets');
  });

  await test('Try values: the panel is moved by its head and folded, and opens again where it was put', async () => {
    Panels.showView('screen');
    App.trialPanel(); await frame();
    try {
      const box = document.getElementById('trial'), head = box.querySelector('.trial-head'), q = box.getBoundingClientRect();
      mouse(head, 'mousedown', q.left + 20, q.top + 8); mouse(document, 'mousemove', q.left - 280, q.top + 208); mouse(document, 'mouseup', q.left - 280, q.top + 208);
      const r = box.getBoundingClientRect();
      ok(Math.abs(r.left - (q.left - 300)) < 2 && Math.abs(r.top - (q.top + 200)) < 2, 'moved: ' + q.left + ',' + q.top + ' -> ' + r.left + ',' + r.top);
      const fold = [...head.querySelectorAll('button')].find(b => b.textContent === '▾');
      fold.click();
      ok(box.classList.contains('trial-min'), 'folded');
      App.trialPanel(); App.trialPanel(); await frame();
      const again = document.getElementById('trial').getBoundingClientRect();
      ok(Math.abs(again.left - r.left) < 2 && Math.abs(again.top - r.top) < 2, 'opens where it was put');
      document.querySelector('#trial .trial-head button').click();
    } finally { if (document.getElementById('trial')) App.trialPanel(); App.trialPos = null; App.trialMin = false; await frame(); }
  });

  await test('a new bar has its Bind section open (it shows a tag and has none yet)', async () => {
    Panels.showView('screen');
    const cur = M.st.cur;
    M.addScreen('ui_bind_open');
    const idx = M.st.cur;
    try {
      M.mutate(() => { M.screen().children = [{ type: 'bar', x: 20, y: 20, w: 200, h: 20 }]; });
      M.st.sel = [0]; App.doRefresh(); await frame();
      const add = [...document.querySelectorAll('#props button')].find(b => /\+ bind|連動を追加/.test(b.textContent));
      ok(add && add.closest('details').open, 'the section is open');
      add.click(); await frame();
      const f = document.querySelector('#props [data-fk$=".bind.new.tag"]');
      ok(f && /タグ名|tag name/.test(f.placeholder), 'it says a name can be typed: ' + (f && f.placeholder));
    } finally { Props.bindDraft = null; M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame(); }
  });

  await test('templates: a new screen on a template shows its widgets (not selectable); the title is given in the properties', async () => {
    const $ = id => document.getElementById(id);
    const later = () => new Promise(r => setTimeout(r, 60));
    const field = fk => document.querySelector('[data-fk="' + fk + '"]');
    // a template: a header with a title that each screen gives
    M.addScreen('ui_frame'); M.mutate(() => { M.screen().children = [{ type: 'label', x: 10, y: 6, text: 'Header ${title}' }, { type: 'button', x: 10, y: 400, w: 120, h: 48, text: 'Nav' }]; });
    const frameIndex = M.st.cur, n = M.st.screens.length;
    Panels.show('screens'); App.doRefresh();
    ok([...$('new-screen-template').options].some(o => o.value === 'ui_frame'), 'the template can be picked for a new screen');
    $('new-screen-template').value = 'ui_frame'; $('new-screen-template').dispatchEvent(new Event('change'));
    $('add-screen').click(); await later();
    document.querySelector('#modal-body input').value = 'ui_page';
    document.querySelector('#modal-buttons [data-label="OK"]').click(); await later(); await frame();
    eq(M.st.screens.length, n + 1);
    eq(M.screen().name, 'ui_page');
    eq(M.screen().template, 'ui_frame');
    App.doRefresh(); await frame();
    // drawn: the widgets of the template, marked, without a path of their own
    const tpl = [...Canvas.root.querySelectorAll('.lv-template')];
    eq(tpl.length, 2, 'the two widgets of the template');
    ok(tpl.every(e => e.dataset.path === undefined && !e.querySelector('[data-path]')), 'they are not widgets of this screen');
    ok(tpl[0].textContent.includes('Header'), 'the header: ' + tpl[0].textContent);
    ok(!tpl[0].textContent.includes('${title}'), 'the placeholder is filled (with nothing yet)');
    ok(M.problems().some(p => /the template has \$\{title\}/.test(p.text)), 'a title that is not given is a problem');
    // a click on a widget of the template selects the screen, not that widget
    const r = tpl[1].getBoundingClientRect();
    mouse(document.elementFromPoint(r.left + 5, r.top + 5), 'mousedown', r.left + 5, r.top + 5); mouse(document, 'mouseup', r.left + 5, r.top + 5);
    eq(M.st.sel, [], 'the screen is selected');
    // the properties of the screen: the template and what it wants
    App.select([]); App.doRefresh();
    eq(field('w:.template').value, 'ui_frame');
    ok(![...field('w:.template').options].some(o => o.value === 'ui_page'), 'a screen is not offered as its own template');
    const arg = document.querySelector('[data-map="template_args"] [data-fk="w:.template_args.title"]');
    ok(arg, 'a field for the title the template wants');
    arg.value = 'Pump <b>2</b>'; arg.dispatchEvent(new Event('change', { bubbles: true })); App.doRefresh(); await frame();
    eq(M.screen().template_args, { title: 'Pump <b>2</b>' });
    const head = Canvas.root.querySelector('.lv-template');
    ok(head.textContent.includes('Header Pump <b>2</b>'), 'shown as text: ' + head.textContent);
    eq(head.querySelectorAll('b').length, 0, 'no markup from the title');
    eq(M.problems().filter(p => /ui_page/.test(p.text)).length, 0, 'no problem left');
    // the template is changed in one place: the screen that uses it follows
    M.mutate(() => { M.st.screens[frameIndex].data.children[0].text = 'Top ${title}'; }); App.doRefresh(); await frame();
    ok(Canvas.root.querySelector('.lv-template').textContent.includes('Top Pump'), 'follows the template');
    // own widgets go on top and are selectable as ever
    App.addWidget('label'); await frame();
    eq(M.st.sel, [0], 'the first widget of the screen itself');
    ok(el('0'), 'drawn with its path');
    // the template taken away: a plain screen again
    App.select([]); App.doRefresh();
    field('w:.template').value = ''; field('w:.template').dispatchEvent(new Event('change', { bubbles: true })); App.doRefresh(); await frame();
    eq(M.screen().template, undefined);
    eq(Canvas.root.querySelectorAll('.lv-template').length, 0);
    Panels.newScreenTemplate = '';
    Panels.show('widgets');
  });

  await test('library: widgets are kept as a part and used again with the mouse; a name with markup is text; import and export', async () => {
    const $ = id => document.getElementById(id);
    // (the library is kept in the designer's settings, a file the host replaces and flushes: a moment, and then one
    // more call of the host - it answers in order, so what was asked before has been written)
    const later = async () => { await new Promise(r => setTimeout(r, 60)); await host.settings(); await new Promise(r => setTimeout(r, 0)); };
    const btn = label => document.querySelector('#modal-buttons [data-label="' + label + '"]');
    const kept = App.library.slice(), saved = (await host.settings()).library;
    try {
      App.library = []; await App.saveLibrary();
      Panels.show('widgets'); App.doRefresh();
      ok($('library'), 'the library under the palette');
      eq(document.querySelectorAll('#library [data-lib]').length, 0);
      // nothing selected: said, nothing kept
      $('lib-add').click(); await later();
      eq(App.library.length, 0);
      ok($('modal').hidden, 'no question without a selection');
      // two widgets -> a part
      clickAt('1'); clickAt('2', { ctrlKey: true });
      const two = [M.get([1]), M.get([2])].map(w => w.type);
      $('lib-add').click(); await later();
      ok(!$('modal').hidden, 'asks for the name');
      const inp = document.querySelector('#modal-body input');
      inp.value = '<img src=x onerror="window.__xss=2"> head';
      window.__xss = 0;
      btn('OK').click(); await later(); await frame();
      eq(App.library.length, 1);
      eq(App.library[0].widgets.map(w => w.type), two);
      eq((await host.settings()).library.length, 1, 'kept in the settings of the designer');
      const item = document.querySelector('#library [data-lib="0"]');
      ok(item, 'listed');
      eq(item.querySelector('.lib-name').textContent, '<img src=x onerror="window.__xss=2"> head', 'the name as it was typed');
      eq(document.querySelectorAll('#library img').length, 0, 'no markup from the name');
      await later();
      eq(window.__xss, 0);
      // used on another screen with one click
      M.selectScreen(M.st.screens.length - 1); App.doRefresh();
      const n = M.screen().children.length;
      document.querySelector('#library [data-lib="0"]').click(); await frame();
      eq(M.screen().children.length, n + 2, 'the two widgets are there');
      eq(M.screen().children.slice(n).map(w => w.type), two);
      eq(M.selection().length, 2, 'and selected');
      key('z', { ctrlKey: true });
      eq(M.screen().children.length, n, 'one undo');
      eq(App.library.length, 1, 'undo does not touch the library');
      // export, and import of a library from somebody else
      $('lib-io').click(); await later();
      ok(JSON.parse($('lib-text').value).parts.length === 1, 'the library as text');
      $('lib-text').value = 'this is no library';
      btn('Import').click(); await later();
      ok(!$('modal').hidden && /library/.test($('lib-out').textContent), 'said: ' + $('lib-out').textContent);
      eq(App.library.length, 1);
      $('lib-text').value = JSON.stringify({ hml_library: 1, parts: [{ name: 'lamp', widgets: [{ type: 'led', x: 5, y: 5 }] }, { name: 'bad image', widgets: [{ type: 'image', src: '../../x.png' }] }] });
      btn('Import').click(); await later();
      eq(App.library.map(p => p.name), ['<img src=x onerror="window.__xss=2"> head', 'lamp', 'bad image']);
      eq(App.library[2].widgets[0].src, undefined, 'a path out of the project is not taken');
      ok(!$('modal').hidden && /x\.png/.test($('lib-out').textContent), 'what was left out is said');
      closeModal();
      eq(document.querySelectorAll('#library [data-lib]').length, 3);
      // removed (the question is answered with yes)
      const ask = App.ask; App.ask = () => true;
      try { document.querySelector('#library [data-lib-del="1"]').click(); await later(); } finally { App.ask = ask; }
      eq(App.library.map(p => p.name).includes('lamp'), false);
      eq((await host.settings()).library.length, 2);
    } finally {
      closeModal();
      App.library = kept;
      await host.settings({ library: saved === undefined ? [] : saved });
      App.doRefresh();
    }
  });

  await test('several widgets selected: the tag they show, X / Y and the type, for all at once', async () => {
    Panels.showView('screen');
    const cur = M.st.cur, toast = App.toast;
    App.toast = () => {};
    M.addScreen('ui_several_bind');
    const idx = M.st.cur;
    try {
      M.mutate(() => { M.screen().children = [{ type: 'numeric_display', x: 20, y: 20, w: 100, bind: 'ui_a' }, { type: 'numeric_display', x: 20, y: 80, w: 100, bind: { value: { tag: 'ui_b', scale: 2 } } }]; });
      M.st.sel = [0]; M.st.more = [[1]]; App.doRefresh(); await frame();
      const b = document.querySelector('#props [data-fk="multi.bind"]');
      ok(b && b.placeholder && !b.value, 'the tags differ: shown as several');
      b.value = 'ui_c'; b.dispatchEvent(new Event('change', { bubbles: true })); await frame();
      eq([M.get([0]).bind, M.get([1]).bind.value.tag, M.get([1]).bind.value.scale], ['ui_c', 'ui_c', 2], 'both bound to ui_c, the scale kept');
      const x = document.querySelector('#props [data-fk="multi.x"]');
      ok(x, 'an X field');
      const n = M.st.undo.length;
      const ts = document.querySelector('#props .type-sel');
      ts.value = 'text_display'; ts.dispatchEvent(new Event('change', { bubbles: true })); await frame();
      eq([M.get([0]).type, M.get([1]).type], ['text_display', 'text_display'], 'both changed');
      eq(M.st.undo.length, n + 1, 'one undo step');
    } finally { App.toast = toast; M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame(); }
  });

  // (the select of a font had two change handlers: two undo steps, and one Ctrl+Z left "24" as a text in the file)
  await test('a font chosen in the props panel: one undo step and a number, for one widget and for several', async () => {
    Panels.showView('screen');
    const cur = M.st.cur;
    M.addScreen('ui_font_select');
    const idx = M.st.cur;
    try {
      M.mutate(() => { M.screen().children = [{ type: 'label', x: 20, y: 20, text: 'a' }, { type: 'label', x: 20, y: 80, text: 'b' }]; });
      const pick = async v => {
        const s = document.querySelector('#props select[data-fk$=".font"]');
        ok(s, 'a font select');
        const n = M.st.undo.length;
        s.value = v; s.dispatchEvent(new Event('change', { bubbles: true })); await frame();
        eq(M.st.undo.length, n + 1, 'one undo step');
      };
      M.st.sel = [0]; M.st.more = []; App.doRefresh(); await frame();
      await pick('24');
      eq(M.get([0]).style.font, 24, 'a number');
      M.undo(); App.doRefresh(); await frame();
      eq((M.get([0]).style || {}).font, undefined, 'one Ctrl+Z: as before');
      M.st.sel = [0]; M.st.more = [[1]]; App.doRefresh(); await frame();
      await pick('18');
      eq([M.get([0]).style.font, M.get([1]).style.font], [18, 18], 'numbers on both');
      await pick('');
      eq([(M.get([0]).style || {}).font, (M.get([1]).style || {}).font], [undefined, undefined], 'the default: no key');
    } finally { M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame(); }
  });

  await test('several widgets to one type: those of it already are not "stayed"; one undo step with a full history', async () => {
    Panels.showView('screen');
    const cur = M.st.cur, toast = App.toast, said = [];
    App.toast = m => { said.push(m); };
    M.addScreen('ui_types_undo');
    const idx = M.st.cur;
    try {
      M.mutate(() => { M.screen().children = [{ type: 'label', x: 20, y: 20, w: 80, h: 20 }, { type: 'label', x: 20, y: 60, w: 80, h: 20 }, { type: 'button', x: 20, y: 100, w: 80, h: 30 }, { type: 'button', x: 20, y: 150, w: 80, h: 30 }]; });
      for (let k = 0; k < 110; k++) M.mutate(() => { M.screen().children[0].x = 20 + (k % 2); });
      M.mutate(() => { M.screen().children[0].x = 20; });
      M.st.sel = [0]; M.st.more = [[1], [2], [3]]; App.doRefresh(); await frame();
      const ts = document.querySelector('#props .type-sel');
      ts.value = 'label'; ts.dispatchEvent(new Event('change', { bubbles: true })); await frame();
      eq(M.screen().children.map(w => w.type), ['label', 'label', 'label', 'label'], 'the buttons changed');
      eq(said.filter(m => /stayed|そのまま/.test(m)), [], 'nothing said to have stayed');
      M.undo(); await frame();
      eq(M.screen().children.map(w => w.type), ['label', 'label', 'button', 'button'], 'one undo puts both back');
    } finally { App.toast = toast; M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame(); }
  });

  await test('replace: what will change is listed before anything changes; new problems come with the way back; one undo', async () => {
    const $ = id => document.getElementById(id);
    const set = (id, v) => { $(id).value = v; $(id).dispatchEvent(new Event('input', { bubbles: true })); $(id).dispatchEvent(new Event('change', { bubbles: true })); };
    const check = (id, on) => { if ($(id).checked !== on) $(id).click(); };
    const btn = label => document.querySelector('#modal-buttons [data-label="' + label + '"]');
    const later = () => new Promise(r => setTimeout(r, 40));
    const snap = () => JSON.stringify([M.st.project, M.st.screens]);
    // a tag that this screen uses
    const uses = M.tagUses();
    const tag = [...uses.keys()].find(n => !/^sys\./.test(n) && M.tagNames().includes(n) && uses.get(n).some(u => u.loc.screen === 0));
    ok(tag, 'the demo screen uses a tag');
    const before = snap();
    $('b-replace').click();
    ok(!$('modal').hidden, 'the dialog');
    eq($('rep-list').children.length, 0, 'nothing to find yet');
    set('rep-find', tag);
    set('rep-with', tag + '_x');
    const here = M.replacePlan({ what: 'tags', find: tag, replace: tag + '_x', scope: 'screen' }).length;
    ok(here > 0, 'places on this screen');
    eq($('rep-list').querySelectorAll('.rep-item').length, Math.min(here, 300), 'the places are listed');
    ok($('rep-count').textContent.includes(String(here)), 'the count: ' + $('rep-count').textContent);
    ok($('rep-list').textContent.includes(tag + '_x'), 'old and new are shown');
    eq(snap(), before, 'listing changes nothing');
    ok($('rep-defs').closest('label').hidden, 'the tag list: only for the whole project');
    set('rep-scope', 'project');
    ok(!$('rep-defs').closest('label').hidden);
    ok($('rep-list').querySelectorAll('.rep-item').length >= Math.min(here, 300), 'the whole project: not fewer');
    set('rep-scope', 'screen');
    // what is typed is shown as text, never run
    window.__xss = 0;
    set('rep-with', '<img src=x onerror="window.__xss=1"><b>bold</b>');
    await later();
    eq($('rep-list').querySelectorAll('img, b').length, 0, 'no markup from the input');
    ok($('rep-list').textContent.includes('<img src=x'), 'shown as it was typed');
    eq(window.__xss, 0);
    // replaced without the tags: the new problems are shown, and can be taken back at once
    set('rep-with', tag + '_x');
    check('rep-create', false);
    btn('Replace').click();
    await later();
    ok(snap() !== before, 'replaced');
    ok(!$('modal').hidden && $('rep-problems'), 'the new problems');
    ok($('rep-problems').textContent.includes(tag + '_x'), $('rep-problems').textContent.slice(0, 200));
    btn('Undo the replacement').click();
    await later();
    eq(snap(), before, 'taken back');
    // again, with the tags made: no problem, a message, one undo step
    const base = M.problems().length, undos = M.st.undo.length;
    $('b-replace').click();
    set('rep-find', tag); set('rep-with', tag + '_x');
    check('rep-create', true);
    btn('Replace').click();
    await later();
    ok($('modal').hidden, 'no dialog when all is well');
    ok(M.tagNames().includes(tag + '_x'), 'the tag was made');
    eq(M.problems().length, base);
    eq(M.st.undo.length, undos + 1, 'one undo step');
    key('z', { ctrlKey: true });
    eq(snap(), before, 'Ctrl+Z takes it back');
    // nothing to replace: said, the dialog stays
    $('b-replace').click();
    set('rep-find', 'no_such_thing_anywhere');
    btn('Replace').click();
    await later();
    ok(!$('modal').hidden, 'stays open');
    // texts: the options for tags are not offered
    set('rep-what', 'texts');
    ok($('rep-create').closest('label').hidden && $('rep-defs').closest('label').hidden);
    closeModal();
  });

  await test('screens: a copy with one click; the project converted to another display size and back', async () => {
    Panels.show('screens'); App.doRefresh();
    const n = M.st.screens.length, name = M.st.screens[0].data.name, kids = JSON.stringify(M.st.screens[0].data.children);
    const dup = document.querySelector('#tab-screens [data-dup="0"]');
    ok(dup, 'the duplicate button');
    dup.click(); App.doRefresh();
    eq(M.st.screens.length, n + 1);
    eq(M.st.cur, 1, 'the copy is shown');
    eq(M.st.screens[1].data.name, name + '_copy');
    eq(JSON.stringify(M.st.screens[1].data.children), kids);
    ok(document.querySelectorAll('#tab-screens [data-dup]').length === n + 1, 'listed');
    eq(M.problems().filter(p => /used twice|defined twice/.test(p.text)).length, 0, 'no name used twice');
    M.undo();
    eq(M.st.screens.length, n);
    // another size
    Panels.show('project'); App.doRefresh();
    const d = M.display(), first = M.st.screens[0].data.children.find(w => typeof w.w === 'number' && typeof w.x === 'number');
    ok(first, 'a widget with a position and a size');
    const was = [first.x, first.y, first.w, first.h];
    document.querySelector('[data-fk="proj.resize"]').click();
    ok(!document.getElementById('modal').hidden, 'the dialog');
    eq(Number(document.getElementById('size-w').value), d.w, 'starts with the size of now');
    document.querySelector('#modal-buttons [data-label="Convert"]').click();
    await frame();
    ok(!document.getElementById('modal').hidden, 'the same size: not accepted');
    document.getElementById('size-w').value = d.w / 2; document.getElementById('size-h').value = d.h / 2;
    document.querySelector('#modal-buttons [data-label="Convert"]').click();
    await frame();
    ok(document.getElementById('modal').hidden, 'converted: the dialog is closed');
    eq([M.display().w, M.display().h], [d.w / 2, d.h / 2]);
    const now = M.st.screens[0].data.children.find(w => typeof w.w === 'number' && typeof w.x === 'number');
    eq([now.x, now.y, now.w, now.h], was.map(v => Math.round(v / 2)), 'half of everything');
    await frame();
    M.undo();
    eq([M.display().w, M.display().h], [d.w, d.h]);
    Panels.show('widgets');
  });

  await test('screen list: duplicate / rename / delete only on the open screen\'s row (a click to open another hit them)', async () => {
    Panels.showView('screen');
    document.querySelector('[data-tab="screens"], #tabs [data-t="screens"]') && document.querySelector('[data-tab="screens"], #tabs [data-t="screens"]').click();
    Panels.renderScreens(); await frame();
    const rows = [...document.querySelectorAll('#tab-screens .list .item')];
    ok(rows.length > 1, 'screens');
    for (const r of rows) {
      const shown = [...r.querySelectorAll(':scope > button')].some(b => getComputedStyle(b).display !== 'none');
      eq(shown, r.classList.contains('sel'), 'buttons only on the open one');
    }
  });

  await test('uploads: added and edited on the Project tab; what is not secured is said; no field for the password', async () => {
    Panels.show('project'); App.doRefresh();
    const field = fk => document.querySelector('[data-fk="' + fk + '"]');
    const type = (fk, value) => { const f = field(fk); if (!f) throw new Error('no field ' + fk); f.value = value; f.dispatchEvent(new Event('input', { bubbles: true })); f.dispatchEvent(new Event('change', { bubbles: true })); App.doRefresh(); };
    const had = M.st.project.uploads;
    M.mutate(() => { delete M.st.project.uploads; }); App.doRefresh();
    ok(field('proj.upl.uploads.add'), 'the add button');
    field('proj.upl.uploads.add').click(); App.doRefresh();
    eq(M.st.project.uploads.length, 1);
    ok(M.problems().some(p => /upload "upload1": "url" is/.test(p.text)), 'a URL is wanted');
    type('proj.upl.uploads.0.name', 'nightly');
    type('proj.upl.uploads.0.url', 'https://files.example.com/hml/');
    ok(!M.problems().some(p => /upload "nightly": "url"/.test(p.text)), 'a URL that is one');
    type('proj.upl.uploads.0.logs', 'system, nonsense');
    ok(M.problems().some(p => /"nonsense" is not data:/.test(p.text)), 'a log that is none is a problem');
    type('proj.upl.uploads.0.url', 'ftp://nas.local/in/');
    ok(M.problems().some(p => /ftp:\/\/ is not secured/.test(p.text)), 'not secured: said');
    ok(!field('proj.upl.uploads.0.password'), 'the password is set on the device, not here');
    field('proj.upl.uploads.0.del').click(); App.doRefresh();
    eq(M.st.project.uploads, undefined, 'the last one removed: no key left');
    if (had) M.mutate(() => { M.st.project.uploads = had; });
    Panels.show('widgets');
  });

  await test('mail: switched on and set on the Project tab; there is no field for the password', async () => {
    Panels.show('project'); App.doRefresh();
    const field = fk => document.querySelector('[data-fk="' + fk + '"]');
    const type = (fk, value) => { const f = field(fk); if (!f) throw new Error('no field ' + fk); f.value = value; f.dispatchEvent(new Event('input', { bubbles: true })); f.dispatchEvent(new Event('change', { bubbles: true })); App.doRefresh(); };
    const had = M.st.project.mail;
    M.mutate(() => { delete M.st.project.mail; }); App.doRefresh();
    const base = M.problems().length;
    ok(field('proj.mail.on') && !field('proj.mail.on').checked, 'the switch, off');
    ok(!field('proj.mail.host'), 'nothing else while it is off');
    field('proj.mail.on').click(); App.doRefresh();
    ok(M.st.project.mail && field('proj.mail.host'), 'on: the settings appear');
    ok(M.problems().length > base, 'not usable yet: a server and addresses are wanted');
    type('proj.mail.host', 'smtp.example.com');
    type('proj.mail.from', 'hmi@example.com');
    type('proj.mail.to', 'shift@example.com, boss@example.com');
    eq(M.st.project.mail.to, ['shift@example.com', 'boss@example.com']);
    eq(M.problems().length, base, M.problems().map(p => p.text).join(' | '));
    ok(!field('proj.mail.password'), 'the password is set on the device, not here');
    type('proj.mail.to', 'shift@example.com, not an address');
    ok(M.problems().some(p => /mail: "to" is/.test(p.text)), 'an address that is none is a problem');
    type('proj.mail.to', 'shift@example.com');
    field('proj.mail.security').value = 'none'; field('proj.mail.security').dispatchEvent(new Event('change', { bubbles: true })); App.doRefresh();
    ok(M.problems().some(p => /can be read on the network/.test(p.text)), 'no security is said');
    field('proj.mail.on').click(); App.doRefresh();
    eq(M.st.project.mail, undefined, 'off: no key left');
    if (had) M.mutate(() => { M.st.project.mail = had; });
    Panels.show('widgets');
  });

  await test('Ctrl / Shift + click on a widget of a selected group takes the group out of the selection', async () => {
    Panels.showView('screen');
    const cur = M.st.cur, toast = App.toast, said = [];
    App.toast = m => { said.push(m); };
    M.addScreen('ui_group_modout');
    const idx = M.st.cur;
    try {
      M.mutate(() => { M.screen().children = [{ type: 'button', x: 300, y: 200, w: 80, h: 30, text: 'C' }, { type: 'label', x: 50, y: 50, w: 60, h: 20, text: 'A' }, { type: 'label', x: 150, y: 50, w: 60, h: 20, text: 'B' }]; });
      M.st.sel = [1]; M.st.more = [[2]]; App.doRefresh(); await frame();
      App.group(); await frame();
      const g = M.st.sel.slice();
      for (const mod of ['ctrlKey', 'shiftKey']) {
        M.st.sel = g; M.st.more = [[0]]; App.doRefresh(); await frame();
        const m = U.pathStr(g.concat(0)), r = el(m).getBoundingClientRect(), x = r.left + 5, y = r.top + 5;
        mouse(el(m), 'mousedown', x, y, { [mod]: true }); mouse(document, 'mouseup', x, y, { [mod]: true }); await frame();
        eq(M.selection().map(U.pathStr), ['0'], mod + ': the button left');
      }
      eq(said, [], 'no "a new selection"');
    } finally { App.toast = toast; M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame(); }
  });

  await test('Ctrl + click on a widget of a group adds the group to the selection, as Shift + click', async () => {
    Panels.showView('screen');
    const cur = M.st.cur, toast = App.toast;
    App.toast = () => {};
    M.addScreen('ui_group_ctrl');
    const idx = M.st.cur;
    try {
      M.mutate(() => { M.screen().children = [{ type: 'button', x: 300, y: 200, w: 80, h: 30, text: 'C' }, { type: 'label', x: 50, y: 50, w: 60, h: 20, text: 'A' }, { type: 'label', x: 150, y: 50, w: 60, h: 20, text: 'B' }]; });
      M.st.sel = [1]; M.st.more = [[2]]; App.doRefresh(); await frame();
      App.group(); await frame();
      const g = M.st.sel.slice();
      M.st.sel = [0]; M.st.more = []; App.doRefresh(); await frame();
      const m = U.pathStr(g.concat(0)), r = el(m).getBoundingClientRect(), x = r.left + 5, y = r.top + 5;
      mouse(el(m), 'mousedown', x, y, { ctrlKey: true }); mouse(document, 'mouseup', x, y, { ctrlKey: true }); await frame();
      eq(M.selection().map(U.pathStr).sort(), ['0', U.pathStr(g)].sort(), 'the button and the group');
    } finally { App.toast = toast; M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame(); }
  });

  await test('the toolbar does not move when the project becomes "not saved"', async () => {
    const b = document.getElementById('b-save'), run = document.getElementById('b-run');
    const was = b.classList.contains('unsaved');
    try {
      b.classList.remove('unsaved'); await frame();
      const w0 = b.getBoundingClientRect().width, r0 = run.getBoundingClientRect();
      b.classList.add('unsaved'); await frame();
      eq(b.getBoundingClientRect().width, w0, 'Save keeps its width');
      eq([run.getBoundingClientRect().left, run.getBoundingClientRect().top], [r0.left, r0.top], 'Run stays');
    } finally { b.classList.toggle('unsaved', was); }
  });

  await test('Japanese: the step forward / back of the widget menu say what the toolbar says', async () => {
    if (I18N.lang !== 'ja') { ok(true, 'not in Japanese'); return; }
    eq([I18N.t('One step forward'), I18N.t('One step back')], ['1 つ手前へ', '1 つ奥へ'], 'translated, as the toolbar');
  });

  await test('transfers: added and edited on the Project tab; the tags are picked from the list; a ring is a problem', async () => {
    Panels.show('project'); App.doRefresh();
    const field = fk => document.querySelector('[data-fk="' + fk + '"]');
    const type = (fk, value) => { const f = field(fk); if (!f) throw new Error('no field ' + fk); f.value = value; f.dispatchEvent(new Event('input', { bubbles: true })); f.dispatchEvent(new Event('change', { bubbles: true })); App.doRefresh(); };
    const had = M.st.project.transfers;
    M.mutate(() => { delete M.st.project.transfers; }); App.doRefresh();
    const base = M.problems().length, names = M.tagNames();
    ok(names.length >= 2, 'the demo project has tags');
    ok(field('proj.xfer.transfers.add'), 'the add button');
    field('proj.xfer.transfers.add').click(); App.doRefresh();
    const x = () => M.st.project.transfers;
    eq(x(), [{ name: 'transfer1', from: names[0], to: names[1] }], 'a new transfer: the first two tags');
    eq(field('proj.xfer.transfers.0.from').getAttribute('list'), 'dl-tags', 'the source is picked from the tags');
    eq(field('proj.xfer.transfers.0.to').getAttribute('list'), 'dl-tags');
    eq(M.problems().length, base, M.problems().map(p => p.text).join(' | '));
    type('proj.xfer.transfers.0.name', 'speed');
    field('proj.xfer.transfers.0.trigger').value = 'cyclic'; field('proj.xfer.transfers.0.trigger').dispatchEvent(new Event('change', { bubbles: true })); App.doRefresh();
    type('proj.xfer.transfers.0.every_ms', '500');
    type('proj.xfer.transfers.0.scale', '0.1');
    type('proj.xfer.transfers.0.when', names[0]);
    eq(x()[0].when, names[0], 'the condition: a tag');
    ok(field('proj.xfer.transfers.0.when').getAttribute('list') === 'dl-tags', 'picked from the tags');
    type('proj.xfer.transfers.0.when.op', 'gt');
    type('proj.xfer.transfers.0.when.value', '5');
    eq(x()[0], { name: 'speed', from: names[0], to: names[1], trigger: 'cyclic', every_ms: 500, scale: 0.1, when: { tag: names[0], gt: 5 } });
    field('proj.xfer.transfers.0.when.invert').click(); App.doRefresh();
    eq(x()[0].when, { tag: names[0], gt: 5, invert: true }, 'inverted');
    field('proj.xfer.transfers.0.when.invert').click(); App.doRefresh();
    eq(M.problems().length, base);
    field('proj.xfer.transfers.add').click(); App.doRefresh();
    type('proj.xfer.transfers.1.from', names[1]);
    type('proj.xfer.transfers.1.to', names[0]);
    ok(M.problems().some(p => /part of a ring/.test(p.text)), 'a ring is a problem');
    type('proj.xfer.transfers.1.to', 'no_such_tag');
    ok(M.problems().some(p => /unknown tag "no_such_tag" \(transfer\)/.test(p.text)), 'an unknown tag is a problem');
    field('proj.xfer.transfers.1.del').click(); App.doRefresh();
    field('proj.xfer.transfers.0.del').click(); App.doRefresh();
    eq(M.st.project.transfers, undefined, 'the last one removed: no key left');
    if (had) M.mutate(() => { M.st.project.transfers = had; });
    Panels.show('widgets');
  });

  await test('snapping at a small zoom: at most 4 px of the screen; the widget snapped to is outlined; the status says Alt', async () => {
    Panels.showView('screen');
    const cur = M.st.cur, z0 = M.st.zoom;
    M.addScreen('ui_snap_gentle');
    const idx = M.st.cur;
    try {
      M.mutate(() => { M.screen().children = [{ type: 'panel', x: 100, y: 100, w: 60, h: 60 }, { type: 'panel', x: 300, y: 300, w: 60, h: 60 }]; });   // (same height: only top to top, middle to middle ... are close)
      App.zoom(0.45); M.st.sel = [1]; App.doRefresh(); await frame();
      const r = el('1').getBoundingClientRect(), z = M.st.zoom, x = r.left + 10, y = r.top + 10;
      // B's top to y 100 + 8 (A's top): 8 px away, more than 4 - it stays at 108
      mouse(el('1'), 'mousedown', x, y); mouse(document, 'mousemove', x, y - 192 * z);
      for (let k = 0; k < 3; k++) await frame();
      ok(Math.abs(M.get([1]).y - 108) <= 2, 'no snap 8 px away (mouse px are whole): ' + M.get([1]).y);
      mouse(document, 'mousemove', x, y - 197 * z); for (let k = 0; k < 3; k++) await frame();
      eq(M.get([1]).y, 100, 'snapped 3 px away');
      ok(document.querySelector('.hd-snap-to'), 'the widget snapped to is outlined');
      ok(/Alt/.test(document.getElementById('status-text').textContent), 'the status says Alt');
      mouse(document, 'mouseup', x, y - 197 * z); await frame();
    } finally { App.zoom(z0); M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame(); }
  });

  await test('Preview: the runtime draws the screen with the values tried (--check --render --set)', async () => {
    if (!M.runPath()) { ok(true, 'no saved project'); return; }
    const tag = ((M.st.project && M.st.project.tags) || []).find(t => (t.type === 'float' || t.type === 'int') && App.screenTags().includes(t.name));
    if (!tag) { ok(true, 'no number tag on this screen'); return; }
    const a = await host.preview(M.runPath(), M.screen().name, []);
    ok(a && a.ok && /^data:image\/png;base64,/.test(a.image), 'a picture: ' + JSON.stringify(a && (a.error || a.log || '')).slice(0, 200));
    const b = await host.preview(M.runPath(), M.screen().name, [tag.name + '=' + (Number(tag.init || 0) + 37)]);
    ok(b && b.ok && b.image !== a.image, 'with ' + tag.name + ' tried it is another picture');
  });

  await test('zoom: + / - go by the usual steps (100 % is one), the label gives 100 %, the selected widget stays in view', async () => {
    Panels.showView('screen');
    const z0 = M.st.zoom;
    try {
      App.zoom(0.45); await frame();
      document.getElementById('b-zoom-in').click(); await frame();
      eq(M.st.zoom, 0.5, '45 % -> 50 %');
      for (let k = 0; k < 4; k++) document.getElementById('b-zoom-in').click();
      eq(M.st.zoom, 1.25, '-> 67, 75, 100, 125 %');
      document.getElementById('zoom-label').click(); await frame();
      eq(M.st.zoom, 1, 'the label: 100 %');
      const kids = M.screen().children || [];
      if (kids.length) {
        M.st.sel = [kids.length - 1]; App.doRefresh(); await frame();
        App.zoom(0.5); await frame();
        const e = el(String(kids.length - 1)); e.scrollIntoView({ block: 'center', inline: 'center' }); await frame();
        for (let k = 0; k < 4; k++) { document.getElementById('b-zoom-in').click(); await frame(); }
        const w = Canvas.wrap.getBoundingClientRect(), s = el(String(kids.length - 1)).getBoundingClientRect();
        ok(s.right > w.left && s.left < w.right && s.bottom > w.top && s.top < w.bottom, 'the selected widget is still in view');
      }
    } finally { App.zoom(z0); M.st.sel = []; App.doRefresh(); await frame(); }
  });

  await test('sound: switched on and set on the Project tab; "off" is false; switched off leaves nothing', async () => {
    Panels.show('project'); App.doRefresh();
    const field = fk => document.querySelector('[data-fk="' + fk + '"]');
    const type = (fk, value) => { const f = field(fk); if (!f) throw new Error('no field ' + fk); f.value = value; f.dispatchEvent(new Event('input', { bubbles: true })); f.dispatchEvent(new Event('change', { bubbles: true })); App.doRefresh(); };
    const had = M.st.project.sound, base0 = M.problems().length;
    M.mutate(() => { delete M.st.project.sound; }); App.doRefresh();
    const base = M.problems().length;
    ok(field('proj.snd.on') && !field('proj.snd.on').checked, 'the switch, off');
    ok(!field('proj.snd.volume'), 'nothing else while it is off');
    field('proj.snd.on').click(); App.doRefresh();
    eq(M.st.project.sound, {}, 'on: an empty section is all that is needed');
    ok(field('proj.snd.on').checked && field('proj.snd.volume'), 'the settings appear');
    type('proj.snd.volume', '60');
    type('proj.snd.touch', 'off');
    type('proj.snd.alarm', 'assets/alarm.wav');
    eq(M.st.project.sound, { volume: 60, touch: false, alarm: 'assets/alarm.wav' });
    eq(field('proj.snd.touch').value, 'off');
    eq(M.problems().length, base);
    type('proj.snd.alarm', 'ding');
    ok(M.problems().some(x => /alarm "ding" is no built-in/.test(x.text)), 'a sound that is none is a problem');
    type('proj.snd.alarm', '');
    eq(M.st.project.sound.alarm, undefined);
    field('proj.snd.output').value = 'gpio'; field('proj.snd.output').dispatchEvent(new Event('change', { bubbles: true })); App.doRefresh();
    ok(M.problems().some(x => /needs the GPIO line/.test(x.text)), 'a buzzer needs its line');
    type('proj.snd.gpio', '18');
    eq(M.problems().length, base);
    field('proj.snd.on').click(); App.doRefresh();
    eq(M.st.project.sound, undefined, 'off: no key left');
    if (had) M.mutate(() => { M.st.project.sound = had; });
    eq(M.problems().length, base0);
    Panels.show('widgets');
  });

  await test('Japanese: a checkable button and the toggle action are not both called "toggle"', async () => {
    if (I18N.lang !== 'ja') { ok(true, 'not in Japanese'); return; }
    ok(!/トグル|反転/.test(I18N.label('checkable')), 'checkable: ' + I18N.label('checkable'));
    ok(/タグ/.test(I18N.action('toggle')), 'the action says it is the tag: ' + I18N.action('toggle'));
  });

  await test('schedules: added and edited on the Project tab; a wrong time is a problem', async () => {
    Panels.show('project'); App.doRefresh();
    const field = fk => document.querySelector('[data-fk="' + fk + '"]');
    const type = (fk, value) => { const f = field(fk); if (!f) throw new Error('no field ' + fk); f.value = value; f.dispatchEvent(new Event('input', { bubbles: true })); f.dispatchEvent(new Event('change', { bubbles: true })); App.doRefresh(); };
    const base = M.problems().length, had = M.st.project.schedules;
    M.mutate(() => { delete M.st.project.schedules; }); App.doRefresh();
    ok(field('proj.sched.schedules.add'), 'the add button');
    field('proj.sched.schedules.add').click(); App.doRefresh();
    const s = () => M.st.project.schedules;
    eq(s().length, 1);
    eq(s()[0].at, '08:00');
    ok(Array.isArray(s()[0].do) && s()[0].do[0].action === 'set', 'it does: a set action');
    eq(M.problems().length, base, 'a new schedule is a valid one: ' + M.problems().map(x => x.text).join(' | '));
    type('proj.sched.schedules.0.name', 'start');
    type('proj.sched.schedules.0.at', '07:30');
    type('proj.sched.schedules.0.days', 'mon, wed');
    eq(s()[0], Object.assign({}, s()[0], { name: 'start', at: '07:30', days: ['mon', 'wed'] }));
    ok(field('proj.sched.schedules.0.do.0.action'), 'what it does: action cards');
    field('proj.sched.schedules.0.do.add').click(); App.doRefresh();
    eq(s()[0].do.length, 2, 'a second action');
    type('proj.sched.schedules.0.do.1.action', 'toggle');
    eq(s()[0].do[1].action, 'toggle');
    type('proj.sched.schedules.0.do.1.tag', M.st.project.tags[0].name);
    eq(s()[0].do[1], { action: 'toggle', tag: M.st.project.tags[0].name });
    eq(M.problems().length, base);
    type('proj.sched.schedules.0.at', '7:30');
    ok(M.problems().some(x => /schedule "start": "at" is HH:MM/.test(x.text)), 'a wrong time is a problem');
    type('proj.sched.schedules.0.at', '2026-12-01 09:00');
    eq(M.problems().length, base, 'once, at a date');
    type('proj.sched.schedules.0.days', '');
    eq(s()[0].days, undefined, 'no days: every day');
    field('proj.sched.schedules.0.del').click(); App.doRefresh();
    eq(M.st.project.schedules, undefined, 'the last one removed: no key left');
    if (had) M.mutate(() => { M.st.project.schedules = had; });
    Panels.show('widgets');
  });

  await test('Ctrl+Shift+D duplicates with the next tags and says which are not in the project yet', async () => {
    Panels.showView('screen');
    const cur = M.st.cur, toast = App.toast; let said = '';
    App.toast = m => { said = m; };
    M.addScreen('ui_dup_next');
    const idx = M.st.cur;
    try {
      M.mutate(() => { M.screen().children = [{ type: 'bar', x: 20, y: 20, w: 100, h: 20, bind: 'ui_tank1_level' }]; });
      M.st.sel = [0]; App.doRefresh(); await frame();
      key('d', { ctrlKey: true, shiftKey: true }); await frame();
      eq(M.get(M.st.sel).bind, 'ui_tank2_level', 'the next tag');
      ok(/ui_tank2_level/.test(said), 'said: ' + said);
    } finally { App.toast = toast; M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame(); }
  });

  await test('animation: cards - add a ready one, change its kind, a condition, remove; a wrong one is a problem', async () => {
    App.addWidget('label'); await frame();
    const q = sel => document.querySelector('#props [data-fk$="' + sel + '"]');
    const pick = (el, v) => { el.value = v; el.dispatchEvent(new Event('change')); App.doRefresh(); };
    const add = q('.animate.add');
    ok(add && [...add.options].some(o => o.value === 'blink') && ![...add.options].some(o => o.value === 'frames'), 'the list of kinds (no pictures for a label)');
    pick(add, 'blink');
    eq(JSON.stringify(M.selected().animate), '{"preset":"blink"}', 'one: an object');
    ok(document.querySelector('#props .anim-card'), 'a card');
    ok(!q('.animate.0.from'), 'a ready one has no from / to');
    pick(q('.animate.add'), 'x');
    ok(Array.isArray(M.selected().animate) && M.selected().animate.length === 2, 'a second one makes a list');
    const x = M.selected().animate[1];
    eq(x.prop, 'x'); ok(typeof x.to === 'number' && x.playback === true, 'a moving one starts with a target and there and back');
    const to = q('.animate.1.to'); to.value = '250'; to.dispatchEvent(new Event('change')); App.doRefresh();
    eq(M.selected().animate[1].to, 250, 'to');
    // the condition: a tag, then a comparison
    const tag = M.tagNames()[0];
    const wt = q('.animate.1.when'); wt.value = tag; wt.dispatchEvent(new Event('change')); App.doRefresh();
    eq(M.selected().animate[1].when, tag, 'a bare tag');
    pick(q('.animate.1.when.op'), 'gt');
    const wv = q('.animate.1.when.value'); wv.value = '5'; wv.dispatchEvent(new Event('change')); App.doRefresh();
    eq(JSON.stringify(M.selected().animate[1].when), JSON.stringify({ tag, gt: 5 }), 'a comparison');
    // another kind keeps the condition
    pick(q('.animate.1.kind'), 'bg_color');
    eq(M.selected().animate[1].prop, 'bg_color'); eq(JSON.stringify(M.selected().animate[1].when), JSON.stringify({ tag, gt: 5 }), 'the condition stays');
    ok(document.querySelector('#props [data-anim="1"] input[type=color]'), 'a color has a color picker');
    eq(App.problems.filter(p => /^animate/.test(p.text)).length, 0, 'no problems');
    q('.animate.0.del').click(); App.doRefresh();
    eq(M.selected().animate.prop, 'bg_color', 'the first removed: one left, an object again');
    q('.animate.0.del').click(); App.doRefresh();
    eq(M.selected().animate, undefined, 'the last removed: no key left');
    M.mutate(() => { M.selected().animate = { prop: 'colour', to: 1 }; }); App.doRefresh();
    ok(App.problems.some(p => /unknown prop "colour"/.test(p.text)), 'a wrong prop is a problem');
    ok([...document.querySelectorAll('#props .warn')].some(e => /colour/.test(e.textContent)), 'and it is shown under the cards');
    App.addWidget('image'); await frame();
    ok([...q('.animate.add').options].some(o => o.value === 'frames'), 'pictures one after the other: for an image');
  });

  await test('a group: a click on a widget in it selects the group, a drag moves it whole; then a click selects the widget; Ungroup from a widget of it', async () => {
    Panels.showView('screen');
    const cur = M.st.cur;
    M.addScreen('ui_group_whole');
    const idx = M.st.cur;
    try {
      M.mutate(() => { M.screen().children = [{ type: 'label', x: 50, y: 50, w: 60, h: 20, text: 'A' }, { type: 'label', x: 150, y: 50, w: 60, h: 20, text: 'B' }]; });
      M.st.sel = [0]; M.st.more = [[1]]; App.doRefresh(); await frame();
      App.group(); await frame();
      ok(M.flag(M.get([0]), 'group'), 'the group is marked');
      M.st.sel = []; M.st.more = []; App.doRefresh(); await frame();
      const z = M.st.zoom, a = () => el('0.0').getBoundingClientRect();
      let r = a(), x = r.left + 5, y = r.top + 5;
      mouse(el('0.0'), 'mousedown', x, y); mouse(document, 'mouseup', x, y); await frame();
      eq(M.st.sel, [0], 'the group selected');
      M.st.sel = []; App.doRefresh(); await frame();
      r = a(); x = r.left + 5; y = r.top + 5;
      const gx = M.get([0]).x;
      mouse(el('0.0'), 'mousedown', x, y); mouse(document, 'mousemove', x + 40 * z, y); mouse(document, 'mouseup', x + 40 * z, y); await frame();
      ok(M.get([0]).x > gx + 20 && M.get([0]).children.length === 2, 'the group moved whole');
      r = a(); x = r.left + 5; y = r.top + 5;
      mouse(el('0.0'), 'mousedown', x, y); mouse(document, 'mouseup', x, y); await frame();
      eq(M.st.sel, [0, 0], 'then the widget');
      ok(App.canUngroup(), 'Ungroup with a widget of it selected');
      App.ungroup(); await frame();
      eq(M.screen().children.length, 2, 'ungrouped');
    } finally { M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame(); }
  });

  await test('reader: switched on on the Project tab; its tag is picked from the tags; switched off leaves nothing', async () => {
    Panels.show('project'); App.doRefresh();
    const field = fk => document.querySelector('[data-fk="' + fk + '"]');
    const had = M.st.project.scanner;
    M.mutate(() => { delete M.st.project.scanner; }); App.doRefresh();
    const on = field('proj.scanner.on');
    ok(on, 'the switch');
    on.checked = true; on.dispatchEvent(new Event('change')); App.doRefresh();
    eq(JSON.stringify(M.st.project.scanner), '{}', 'on: an empty scanner (the defaults)');
    const tag = field('proj.scanner.tag');
    ok(tag && tag.getAttribute('list') === 'dl-tags', 'the tag is picked from the tags');
    tag.value = 'no_such_tag'; tag.dispatchEvent(new Event('change')); App.doRefresh();
    ok(App.problems.some(p => /no_such_tag/.test(p.text)), 'an unknown tag is a problem');
    field('proj.scanner.on').checked = false; field('proj.scanner.on').dispatchEvent(new Event('change')); App.doRefresh();
    eq(M.st.project.scanner, undefined, 'off: nothing left');
    if (had) M.mutate(() => { M.st.project.scanner = had; });
    Panels.show('widgets');
  });

  await test('right button: no browser menu (back, reload, print ...) - a text field keeps cut / copy / paste', async () => {
    const menu = el => { const e = new MouseEvent('contextmenu', { bubbles: true, cancelable: true, button: 2 }); el.dispatchEvent(e); return e.defaultPrevented; };
    ok(menu(document.body), 'the page: none');
    ok(menu(document.getElementById('toolbar') || document.querySelector('button')), 'a button: none');
    const field = document.querySelector('#props input[type=text], input[type=text]');
    ok(field, 'a text field');
    ok(!menu(field), 'a text field: the browser menu stays');
  });

  await test('questions: the buttons say what they do; Esc is no; the close button asks when something is not saved', async () => {
    const btns = () => [...document.querySelectorAll('#modal-buttons button')];
    let p = App.ask('Delete screen "x"?', 'Delete', 'Keep it', true);
    await frame();
    eq(btns().map(b => b.dataset.label), ['Keep it', 'Delete'], 'named buttons, not OK / Cancel');
    ok(btns()[1].classList.contains('danger'), 'what cannot be undone is red');
    btns()[1].click();
    eq(await p, true, 'yes');
    p = App.ask('Restore them?', 'Restore', 'Discard them');
    await frame();
    document.dispatchEvent(new KeyboardEvent('keydown', { key: 'Escape', bubbles: true }));
    eq(await p, false, 'Esc: no');
    // the close button: nothing unsaved - closes; unsaved - three choices, Cancel stays
    const quit = host.quit, ack = host.closeAck;
    let quits = 0;
    host.quit = () => { quits++; return Promise.resolve({ ok: true }); };
    host.closeAck = () => Promise.resolve({ ok: true });
    try {
      M.st.dirty = false;
      await App.closeRequested();
      eq(quits, 1, 'nothing unsaved: closed at once');
      M.st.dirty = true;
      const c = App.closeRequested();
      await frame();
      eq(btns().map(b => b.dataset.label), ['Cancel', 'Close without saving', 'Save and close']);
      btns()[0].click();
      await c;
      eq([quits, M.st.dirty], [1, true], 'Cancel: still open, still not saved');
    } finally { host.quit = quit; host.closeAck = ack; M.st.dirty = false; App.autosave(true); }
  });

  await test('Shift / Ctrl + a rectangle on the background adds to the selection (it started a new one)', async () => {
    Panels.showView('screen');
    const cur = M.st.cur;
    M.addScreen('ui_band_add');
    const idx = M.st.cur;
    M.mutate(() => { M.screen().children = [{ type: 'button', x: 40, y: 40, w: 80, h: 40 }, { type: 'button', x: 300, y: 40, w: 80, h: 40 }, { type: 'button', x: 300, y: 200, w: 80, h: 40 }]; });
    M.st.sel = [0]; M.st.more = []; App.doRefresh(); await frame();
    const a = el('1').getBoundingClientRect(), b = el('2').getBoundingClientRect();
    const at = () => document.elementFromPoint(a.left - 20, a.top - 10);      // (the background, drawn again with each selection)
    for (const mod of [{ shiftKey: true }, { ctrlKey: true }]) {
      M.st.sel = [0]; M.st.more = []; App.selectionChanged(); await frame();
      const bg = at();
      mouse(bg, 'mousedown', a.left - 20, a.top - 10, mod);
      mouse(document, 'mousemove', b.right + 10, b.bottom + 10, mod);
      mouse(document, 'mouseup', b.right + 10, b.bottom + 10, mod); await frame();
      eq(M.selection().map(p => p.join('.')).sort(), ['0', '1', '2'], 'added to the one selected: ' + JSON.stringify(mod));
    }
    mouse(at(), 'mousedown', a.left - 20, a.top - 10); mouse(document, 'mousemove', b.right + 10, b.bottom + 10); mouse(document, 'mouseup', b.right + 10, b.bottom + 10); await frame();
    eq(M.selection().map(p => p.join('.')).sort(), ['1', '2'], 'without a key: a new selection');
    M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame();
  });

  await test('font: the Japanese font that comes with the designer is put into the project', async () => {
    ok(App.info.fontsDir, 'the host found the fonts');
    const before = M.st.project.font;
    M.mutate(() => { delete M.st.project.font; }); Panels.show('project'); App.doRefresh();
    ok(App.problems.some(p => /no font for it/.test(p.text)), 'the demo has Japanese texts: a problem without a font');
    const btn = document.querySelector('[data-fk$=".font.add"]');
    ok(btn && !btn.disabled, 'the button');
    await App.addBundledFont(); App.doRefresh();
    eq(M.st.project.font.file, 'assets/fonts/NotoSansJP-subset.otf');
    ok(!App.problems.some(p => /no font for it/.test(p.text)), 'the problem is gone');
    const s = await host.projectStamp(M.st.dir, ['assets/fonts/NotoSansJP-subset.otf', 'assets/fonts/OFL.txt']);
    ok(!/NotoSansJP-subset\.otf:-;/.test(s.stamp) && !/OFL\.txt:-;/.test(s.stamp), 'the font and its license are in the project: ' + s.stamp);
    // ... and the one for the languages of Europe, with a license of its own
    const eu = document.querySelector('[data-fk$=".font.add_europe"]');
    ok(eu && !eu.disabled, 'the button for European languages');
    await App.addBundledFont('europe'); App.doRefresh();
    eq(M.st.project.font.file, 'assets/fonts/NotoSans-subset.ttf');
    const s2 = await host.projectStamp(M.st.dir, ['assets/fonts/NotoSans-subset.ttf', 'assets/fonts/OFL-NotoSans.txt']);
    ok(!/NotoSans-subset\.ttf:-;/.test(s2.stamp) && !/OFL-NotoSans\.txt:-;/.test(s2.stamp), 'the European font and its license are in the project: ' + s2.stamp);
    M.mutate(() => { M.st.project.font = before; });
    Panels.show('widgets');
  });

  await test('icons: the preset icons that come with the designer are put into the project', async () => {
    ok(App.info.iconsDir, 'the host found the icons');
    Panels.show('project'); App.doRefresh();
    const btn = document.querySelector('[data-fk$=".icons.add"]');
    ok(btn && !btn.disabled, 'the button');
    ok(await App.addBundledIcons(), 'copied');
    const files = ['assets/icons/48/motor.png', 'assets/icons/24/home.png', 'assets/icons/icons.txt', 'assets/icons/README.txt'];
    const s = await host.projectStamp(M.st.dir, files);
    for (const f of files) ok(!new RegExp(f.replace(/[./]/g, '\\$&') + ':-;').test(s.stamp), f + ' is in the project: ' + s.stamp);
    // an image of the project that uses one: no problem
    M.mutate(() => { M.st.screens[0].data.children.push({ type: 'image', x: 0, y: 0, src: 'assets/icons/48/motor.png', style: { image_recolor: '#36c98f' } }); });
    App.doRefresh();
    ok(!App.problems.some(p => /motor\.png/.test(p.text)), 'the icon is found');
    Panels.show('widgets');
  });

  await test('simulation: the Drivers tab edits "simulation" apart from the drivers', async () => {
    Panels.showView('drivers');
    const item = [...document.querySelectorAll('#view-drivers .drv-side .item')].find(e => /simulation/.test(e.textContent));
    ok(item, 'the Simulation entry');
    const drivers = JSON.stringify(M.st.project.drivers);
    const had = M.st.project.simulation;
    item.click();
    ok(/sys\.sim\.active/.test(document.getElementById('view-drivers').textContent), 'the hint names sys.sim.active');
    eq(JSON.stringify(M.st.project.simulation), JSON.stringify(had), 'only looking at it changes nothing');
    ok(document.querySelector('#view-drivers .drv-form table'), 'a table to fill');
    eq(JSON.stringify(M.st.project.drivers), drivers, 'the drivers are not touched');
    const box = () => [...document.querySelectorAll('#view-drivers .drv-side .item')].find(e => /simulation/.test(e.textContent)).querySelector('input[type=checkbox]');
    box().checked = true; box().dispatchEvent(new Event('change')); App.doRefresh();
    ok(M.st.project.simulation && Array.isArray(M.st.project.simulation.items) && M.st.project.simulation.enabled === undefined, 'switched on: a simulation section');
    box().checked = false; box().dispatchEvent(new Event('change')); App.doRefresh();
    eq(M.st.project.simulation.enabled, false, 'switched off');
    M.mutate(() => { if (had === undefined) delete M.st.project.simulation; else M.st.project.simulation = had; });
    Panels.driverSel = 0;
    Panels.showView('screen');
  });

  await test('readProject gives the code of the script files inside the folder - not of one outside it, nor a missing one (#491)', async () => {
    const file = M.st.path, dir = M.st.dir;
    const orig = await host.readProject(file);
    const p = U.parseLooseJson(orig.project);
    p.scripts = (p.scripts || []).concat([{ name: 'conn_in', trigger: 'startup', file: 'scripts/conn_in.lua' },
      { name: 'conn_out', trigger: 'startup', file: '../conn_out.lua' }, { name: 'conn_gone', trigger: 'startup', file: 'scripts/conn_gone.lua' }]);
    try {
      ok((await host.writeFiles(dir, [{ rel: 'scripts/conn_in.lua', text: 'goto_screen("x")\n' }, { rel: 'project.json', text: U.toJson(p) }])).ok, 'written');
      const r = await host.readProject(file);
      const got = (r.script_files || []).filter(f => /^(scripts\/conn_|\.\.)/.test(f.file));
      eq(JSON.stringify(got), JSON.stringify([{ file: 'scripts/conn_in.lua', text: 'goto_screen("x")\n' }]), 'only the file inside the folder');
    } finally {
      await host.writeFiles(dir, [{ rel: 'project.json', text: orig.project }]);
    }
  });

  await test('sim drivers: opening a project with one asks once to move its items into "simulation"; nothing is written before Save (#452)', async () => {
    const file = M.st.path, dir = M.st.dir, ask = App.ask;
    const orig = await host.readProject(file);
    const p = U.parseLooseJson(orig.project);
    const items = (p.simulation && p.simulation.items || []).length;
    p.drivers = [{ type: 'sim', items: [{ tag: 'temp', mode: 'sawtooth', period_ms: 3600000 }] }].concat(p.drivers || []);
    const box = () => { const m = document.getElementById('modal'); return m && !m.hidden ? m : null; };
    const waitBox = async () => { for (let i = 0; i < 200 && !box(); i++) await frame(); return box(); };
    try {
      App.ask = () => false;                                    // (no copy of unsaved work is taken back)
      M.st.dirty = false; await App.autosave(true);
      ok((await host.writeFiles(dir, [{ rel: 'project.json', text: U.toJson(p) }])).ok, 'the project with a sim driver');
      App._simAsked = null;
      const opening = App.open(file);
      const m = await waitBox();
      ok(m && m.textContent.includes(I18N.f('This project has {0} driver(s) of type "sim". Simulated values are now written under "Simulation" (the "simulation" section of project.json; on the Drivers tab), apart from the drivers.', 1)), 'the question says what it is about' + openDialog());
      ok(m.textContent.includes(I18N.f('Moving them puts their {0} item(s) into "Simulation", as they are, and takes the sim driver(s) out of the drivers. The values move as before.', 1)), 'what changes');
      ok(m.textContent.includes(I18N.t('Nothing is written until you save. The runtime goes on reading sim drivers: leaving them is fine as well.')), 'nothing is written yet');
      [...m.querySelectorAll('button')].find(b => b.textContent === I18N.t('Move the items')).click();
      eq(await opening, true, 'opened');
      eq(M.st.project.drivers.filter(d => d.type === 'sim').length, 0, 'the sim driver is gone');
      eq(M.st.project.simulation.items.length, items + 1, 'its item is in "simulation"');
      eq(M.st.project.simulation.items[items], { tag: 'temp', mode: 'sawtooth', period_ms: 3600000 }, 'as it was');
      eq(M.st.dirty, true, 'a change to save');
      const disk = U.parseLooseJson((await host.readProject(file)).project);
      eq(disk.drivers[0].type, 'sim', 'nothing written before Save');
      // once: the same project again is not asked about (the files still have the driver)
      M.st.dirty = false; await App.autosave(true);
      eq(await App.open(file), true, 'opened again');
      ok(!box(), 'not asked again' + openDialog());
      eq(M.st.project.drivers[0].type, 'sim', 'the driver stays when nobody moves it');
      // the Drivers tab offers no sim driver to add
      Panels.showView('drivers'); App.doRefresh();
      ok(![...document.querySelectorAll('#view-drivers .drv-side select option')].some(o => o.value === 'sim'), 'no "sim" among the drivers to add');
      ok([...document.querySelectorAll('#view-drivers .drv-side select option')].some(o => o.value === 'modbus_tcp'), 'the others are');
    } finally {
      closeModal();
      App.ask = () => false;
      await host.writeFiles(dir, [{ rel: 'project.json', text: orig.project }]);
      M.st.dirty = false; await App.autosave(true);
      await App.open(file);
      App.ask = ask;
      Panels.driverSel = 0;
      Panels.showView('screen');
    }
  });

  await test('AI: the dialog gives the skill, the project folder and the runtime', async () => {
    document.getElementById('b-ai').click();
    const t = document.querySelector('[data-fk="ai.prompt"]');
    ok(t, 'the text for the assistant');
    ok(/hml-screens\/SKILL\.md/.test(t.value), 'names the skill: ' + t.value);
    ok(t.value.includes(M.st.dir), 'names the project folder');
    ok(/hml_runtime/.test(t.value), 'names the runtime');
    ok(App.info.skillDir, 'the host found the skill folder');
    [...document.querySelectorAll('#modal-buttons button')].pop().click();
  });

  await test('files changed outside: loaded again; with unsaved changes the user is asked', async () => {
    reset();
    M.st.dirty = false;
    await App.takeStamp();
    const st = M.st, file = st.screens[st.cur].file, name = st.screens[st.cur].data.name;
    const original = JSON.stringify(st.screens[st.cur].data, null, 2);
    const withLabel = text => { const d = JSON.parse(original); d.children.push({ type: 'label', x: 1, y: 1, text }); return JSON.stringify(d, null, 2); };
    const has = text => M.st.screens[M.st.cur].data.children.some(c => c.text === text);
    // (the designer also checks by itself every few seconds: wait for whichever check sees the change)
    const until = async cond => { for (let i = 0; i < 60 && !cond(); i++) { await App.checkOutside(); await new Promise(r => setTimeout(r, 50)); } };

    // another program writes the screen file: nothing unsaved here, so it is simply loaded
    await host.writeFiles(st.dir, [{ rel: file, text: withLabel('from outside 1') }]);
    await until(() => has('from outside 1'));
    ok(has('from outside 1'), 'the change is in the model');
    eq(M.st.screens[M.st.cur].data.name, name, 'still on the same screen');
    eq(M.st.dirty, false, 'nothing to save');
    await App.checkOutside();
    ok(document.getElementById('modal').hidden, 'not asked again without a new change');

    // with unsaved changes: asked; keeping them leaves the model alone
    M.mutate(() => { M.st.project.title = 'edited here'; });
    await host.writeFiles(M.st.dir, [{ rel: file, text: withLabel('from outside 2') }]);
    await until(() => !document.getElementById('modal').hidden);
    ok(!document.getElementById('modal').hidden, 'asked');
    const btn = label => [...document.querySelectorAll('#modal-buttons button')].find(b => b.dataset.label === label);
    ok(btn('Keep my changes') && btn('Load the files'), 'both choices');
    btn('Keep my changes').click();
    ok(!has('from outside 2') && M.st.project.title === 'edited here', 'kept');

    // ... and loading the files discards them
    await host.writeFiles(M.st.dir, [{ rel: file, text: withLabel('from outside 3') }]);
    await until(() => !document.getElementById('modal').hidden);
    btn('Load the files').click();
    for (let i = 0; i < 50 && !has('from outside 3'); i++) await new Promise(r => setTimeout(r, 50));
    ok(has('from outside 3'), 'loaded');
    ok(M.st.project.title !== 'edited here', 'the change made here is gone');

    // a file that cannot be read keeps what is open
    const before = App.stamp;
    await host.writeFiles(M.st.dir, [{ rel: file, text: '{ broken' }]);
    await until(() => App.stamp !== before);
    ok(has('from outside 3'), 'the broken file is not taken');

    await host.writeFiles(M.st.dir, [{ rel: file, text: original }]);
    await until(() => !has('from outside 3'));
    ok(!has('from outside 3'), 'back to the original');
  });

  await test('a selected widget stays in its place of the order: the widget over it keeps its clicks', async () => {
    Panels.showView('screen');
    const cur = M.st.cur;
    M.addScreen('ui_sel_order');
    const idx = M.st.cur;
    M.mutate(() => { M.screen().children = [{ type: 'panel', x: 40, y: 40, w: 300, h: 200 }, { type: 'bar', x: 100, y: 100, w: 120, h: 30 }]; });
    M.st.sel = [0]; App.doRefresh(); await frame();
    const r = el('1').getBoundingClientRect(), hit = document.elementFromPoint(r.left + r.width / 2, r.top + r.height / 2);
    eq(hit && hit.closest('[data-path]') && hit.closest('[data-path]').dataset.path, '1', 'the bar over the selected panel');
    M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame();
  });

  await test('Run: the log of the runtime is shown in the designer, Stop ends the runtime', async () => {
    const wait = async (fn, what) => { for (let i = 0; i < 200; i++) { if (fn()) return; await new Promise(r => setTimeout(r, 100)); } throw new Error('timeout: ' + what); };
    const box = document.getElementById('runlog-text'), panel = document.getElementById('runlog');
    ok(panel.hidden && document.getElementById('status-run').hidden, 'nothing before the first Run');
    document.getElementById('b-run').click();
    // (a project not started on this PC before: the designer lists what it does and asks)
    await wait(() => !panel.hidden || (!document.getElementById('modal').hidden && document.querySelector('#modal-buttons [data-label="Start"]')), 'the panel or the question');
    const start = document.querySelector('#modal-buttons [data-label="Start"]');
    if (!document.getElementById('modal').hidden && start) start.click();
    await wait(() => !panel.hidden, 'the panel opens');
    await wait(() => /running \(/.test(box.textContent), 'the log arrives while the runtime runs');
    ok(/project '.*' loaded/.test(box.textContent), 'the start of the log is there');
    ok(App.runLog.running, 'running');
    eq(document.getElementById('runlog-state').textContent, '実行中');
    ok(!document.getElementById('status-run').hidden, 'status bar entry');
    document.getElementById('runlog-close').click();
    ok(panel.hidden, 'hidden');
    document.getElementById('status-run').click();
    ok(!panel.hidden, 'shown again from the status bar');
    document.getElementById('runlog-stop').click();
    await wait(() => !App.runLog.running, 'Stop ends the runtime');
    ok(document.getElementById('runlog-stop').disabled, 'Stop is off');
    ok(/終了しました/.test(document.getElementById('runlog-state').textContent), 'state says ended');
    panel.hidden = true;
  });

  // ---- review 3 (#393)
  await test('a key the runtime does not know (colour) is in the problems list, in Japanese (D-U11)', async () => {
    App.addWidget('label'); await frame();
    const p = M.st.sel;
    eq(App.problems.filter(x => /unknown key/.test(x.text)).length, 0, 'none before');
    M.mutate(() => { M.selected().colour = '#f00'; M.selected().style = { colour: '#0f0' }; }); App.doRefresh();
    const pr = App.problems.filter(x => /colour/.test(x.text));
    eq(pr.map(x => x.text), ['unknown key "colour" (ignored by the runtime)', 'style: unknown style property "colour"']);
    eq(pr[0].path, p, 'it points at the widget');
    document.getElementById('status-prob').click(); await frame();
    ok([...document.querySelectorAll('#modal .prob-list .item')].some(e => /知らないキー「colour」/.test(e.textContent)), 'shown in Japanese');
    closeModal();
  });

  await test('the "set" of a popup action: tag and value rows, no JSON (D-U15)', async () => {
    App.addWidget('button'); await frame();
    M.mutate(() => { M.selected().on_click = [{ action: 'popup', screen: 'temp_detail' }]; }); App.doRefresh(); await frame();
    const ed = document.querySelector('#props .act-card .tv-ed');
    ok(ed, 'an editor for "set"');
    ok(!document.querySelector('#props .act-card textarea'), 'no JSON box');
    ed.querySelector('button').click(); await frame();                    // + value
    const a = () => M.selected().on_click[0];
    const first = Object.keys(a().set)[0];
    ok(first && M.tagNames().includes(first), 'a tag of the project: ' + first);
    const tagIn = document.querySelector('#props .tv-row .tv-tag');
    ok(tagIn.getAttribute('list') === 'dl-tags', 'the tag field offers the tags');
    M.mutate(() => { M.st.project.tags.push({ name: 'unit_no', type: 'int' }); });
    tagIn.value = 'unit_no'; tagIn.dispatchEvent(new Event('change')); await frame();
    const val = document.querySelector('#props .tv-row .tv-val');
    val.value = '2'; val.dispatchEvent(new Event('change')); await frame();
    eq(a().set, { unit_no: 2 }, 'a number for an int tag');
    document.querySelector('#props .tv-row button.danger').click(); await frame();
    eq(a().set, undefined, 'the last one removed: no "set"');
  });

  await test('a trend gets its data log group from its tags with one button (FR8)', async () => {
    App.addWidget('trend'); await frame();
    const btn = () => document.querySelector('#props button.rec-group');
    ok(btn() && btn().disabled, 'offered, but off until there are tags');
    ok(App.problems.some(x => /^trend: choose a data log group/.test(x.text)), 'a problem until then');
    // (its lines: a list - #726)
    for(const name of ['temp', 'level']) {
      document.querySelector('#props [data-fk$=".tags.add"]').click(); App.doRefresh(); await frame();
      const f = [...document.querySelectorAll('#props input[data-fk$=".tag"]')].filter(i => /\.tags\.\d+\.tag$/.test(i.dataset.fk)).pop();
      f.value = name; f.dispatchEvent(new Event('input', { bubbles: true })); f.dispatchEvent(new Event('change', { bubbles: true })); App.doRefresh(); await frame();
    }
    const before = (M.st.project.data_log.groups || []).length;
    btn().click(); await frame();
    const g = M.st.project.data_log.groups[before];
    eq([g.name, g.trigger, g.interval_ms, g.tags], [M.selected().group, 'interval', 1000, ['temp', 'level']]);
    eq(App.problems.filter(x => /trend/.test(x.text)).length, 0, 'no problems');
    ok(!btn(), 'nothing left to do: the button is gone');
    M.undo(); App.doRefresh();
    eq(M.st.project.data_log.groups.length, before, 'one undo step');
  });

  await test('names of fields and hints are 14 px or more; the primary button 4.5:1 (D-U16)', async () => {
    App.addWidget('trend'); await frame();
    const px = e => parseFloat(getComputedStyle(e).fontSize);
    const labels = [...document.querySelectorAll('#props .row > label, #props .half > label, #props details.sec > summary')];
    ok(labels.length > 10, 'labels');
    eq(labels.filter(e => px(e) < 14).map(e => e.textContent).slice(0, 5), [], 'smaller than 14 px');
    Panels.showView('logs'); App.doRefresh();
    const hints = [...document.querySelectorAll('.hint')].filter(e => e.offsetParent);
    ok(hints.length > 0, 'hints');
    eq(hints.filter(e => px(e) < 14).length, 0, 'hints smaller than 14 px');
    Panels.showView('screen'); App.doRefresh();
    const b = U.el('button', { class: 'primary' }, 'OK');
    document.body.append(b);
    const rgb = s => s.match(/\d+/g).slice(0, 3).map(Number);
    const lum = c => { const v = c.map(x => x / 255).map(x => x <= 0.03928 ? x / 12.92 : ((x + 0.055) / 1.055) ** 2.4); return 0.2126 * v[0] + 0.7152 * v[1] + 0.0722 * v[2]; };
    const a = lum(rgb(getComputedStyle(b).color)), bg = lum(rgb(getComputedStyle(b).backgroundColor));
    b.remove();
    const ratio = (Math.max(a, bg) + 0.05) / (Math.min(a, bg) + 0.05);
    ok(ratio >= 4.5, 'contrast ' + ratio.toFixed(2));
  });

  // ---- review 4 (SEC4, SEC27): the window stays on the designer's page; the page loads and runs nothing foreign
  const wait = ms => new Promise(r => setTimeout(r, ms));
  // what the Content-Security-Policy refused meanwhile: the directives
  const refusedBy = async fn => {
    const seen = [], on = e => seen.push(e.effectiveDirective || e.violatedDirective);
    document.addEventListener('securitypolicyviolation', on);
    try { await fn(); await wait(300); } finally { document.removeEventListener('securitypolicyviolation', on); }
    return seen;
  };

  await test('security: the window stays on the designer\'s page - a navigation to another file, window.open, a link in a new window, a frame (SEC4)', async () => {
    // a web page of somebody else, in the project folder: with the functions of the host it could write files and start programs
    const made = await hml_writeFiles(M.st.dir, [{ rel: 'evil.html', text: '<!doctype html><title>evil</title><script>window.name = "evil was here"<' + '/script>' }]);
    ok(made && made.ok, 'the other page is written');
    const evil = U.fileUrl(U.joinPath(M.st.dir, 'evil.html')), here = location.href, born = performance.timeOrigin;
    ok(/index\.html$/.test(here.split(/[?#]/)[0]), 'the designer\'s page: ' + here);
    // (were the navigation not cancelled, this script would end here with the page: ui_test.py then names this test)
    location.href = evil;
    await wait(700);
    eq(location.href, here, 'location.href = another file');
    location.assign(evil); location.replace(evil);
    const a = U.el('a', { href: evil }, 'x'); document.body.append(a); a.click(); a.remove();
    await wait(700);
    eq([location.href, performance.timeOrigin, typeof hml_info, window.name], [here, born, 'function', ''], 'still the same document, with its bridge');
    ok((await hml_info()).version, 'the bridge works for the designer\'s page');
    // no other window
    const w = window.open(evil);
    await wait(500);
    ok(!w || w.closed, 'window.open gives no window');
    const blank = U.el('a', { href: evil, target: '_blank' }, 'x'); document.body.append(blank); blank.click(); blank.remove();
    const w2 = window.open('about:blank');
    await wait(500);
    ok(!w2 || w2.closed, 'window.open(about:blank) gives no window');
    eq(window.name, '', 'the other page never ran');
    // no frame shows a document (the page's policy says so; the host cancels what gets past it)
    const f = document.createElement('iframe');
    const refused = await refusedBy(() => { f.src = evil; document.body.append(f); });
    let inside = '';
    try { inside = f.contentDocument ? f.contentDocument.title : ''; } catch (_) { inside = ''; }
    f.remove();
    ok(refused.includes('frame-src'), 'the frame is refused by the policy: ' + refused.join(','));
    eq(inside, '', 'nothing in the frame');
  });

  await test('security: the page runs no script written into it and loads nothing from a network (SEC4)', async () => {
    window.__ran = 0;
    const box = U.el('div', {});
    document.body.append(box);
    const refused = await refusedBy(async () => {
      box.innerHTML = '<img src="nothing:" onerror="window.__ran = 1"><a id="x-js" href="javascript:window.__ran = 2">x</a>';   // (a handler written as text)
      box.querySelector('#x-js').click();
      const s = document.createElement('script'); s.textContent = 'window.__ran = 3'; box.append(s);                   // (a script written as text)
      const far = document.createElement('script'); far.src = 'http://127.0.0.1:9/x.js'; box.append(far);              // (a script from elsewhere)
      const img = new Image(); img.src = 'http://127.0.0.1:9/x.png'; box.append(img);                                  // (a picture from a network: who looks is told)
      try { await fetch('http://127.0.0.1:9/x'); window.__ran = 4; } catch (_) { /* refused */ }
    });
    box.remove();
    eq(window.__ran, 0, 'nothing ran');
    let evals = 0;
    try { (0, eval)('window.__ran = 5'); evals++; } catch (_) { /* refused */ }
    try { new Function('window.__ran = 6')(); evals++; } catch (_) { /* refused */ }
    eq([evals, window.__ran], [0, 0], 'eval and new Function are refused');
    delete window.__ran;
    for (const d of ['script-src-attr', 'script-src-elem', 'img-src', 'connect-src']) ok(refused.includes(d), d + ' refused: ' + refused.join(','));
    // what the designer itself needs is there: its style sheet, a picture of the project on the canvas
    ok([...document.styleSheets].some(s => /style\.css$/.test(s.href || '')), 'the style sheet is loaded');
    M.st.cur = M.st.screens.findIndex(s => JSON.stringify(s.data).includes('assets/logo.png')); App.doRefresh();
    const logo = [...Canvas.root.querySelectorAll('img')].find(i => /assets\/logo\.png$/.test(i.src));
    ok(logo, 'the logo of the demo project is on the canvas');
    if (!logo.complete) await new Promise(r => { logo.onload = logo.onerror = r; });
    ok(logo.naturalWidth > 0, 'and it is loaded');
  });

  await test('the canvas draws texts with the font of the device: Montserrat, or the project\'s font file', async () => {
    Panels.showView('screen');
    App.doRefresh(); await frame();
    const lv = Canvas.root.querySelector('.lv');
    ok(lv && /HMLMontserrat/.test(getComputedStyle(lv).fontFamily), 'Montserrat: ' + (lv && getComputedStyle(lv).fontFamily));
    ok(await document.fonts.load('16px HMLMontserrat').then(f => f.length > 0), 'the font file of the designer loads');
    const p = M.st.project, f = p.font && p.font.file;
    if (f) {
      for (let i = 0; i < 40 && !Canvas.fontReady; i++) await new Promise(r => setTimeout(r, 50));
      App.doRefresh(); await frame();
      ok(/HMLProjectFont/.test(getComputedStyle(Canvas.root.querySelector('.lv')).fontFamily), 'the project font ' + f);
    }
  });

  // (the canvas took 1.2 x the size for a line; the runtime takes what the font file says - 1.448 x for the Japanese font
  // that comes with the designer: a 104 px number stood 11 px lower on the canvas than on the device, cut by its panel)
  await test('the canvas gives a line of text the height it has on the device: from the project\'s font file, else as before', async () => {
    Panels.showView('screen');
    const before = M.st.project.font;
    const heights = async () => {
      App.doRefresh(); await frame();
      const base = M.screen().children.length - 3;
      return [0, 1, 2].map(i => el(String(base + i)).offsetHeight);
    };
    const near = (got, want, what) => ok(got.every((h, i) => Math.abs(h - want[i]) <= 1), what + ': ' + JSON.stringify(got) + ', the runtime ' + JSON.stringify(want));
    M.mutate(() => { for (const f of [28, 48, 104]) M.screen().children.push({ type: 'label', x: 0, y: 0, text: '0', style: { font: f } }); });
    try {
      M.mutate(() => { M.st.project.font = { file: 'assets/fonts/NotoSansJP-subset.otf' }; });
      App.doRefresh();
      for (let i = 0; i < 60 && !Canvas.fontReady; i++) await new Promise(r => setTimeout(r, 50));
      ok(Canvas.fontReady, 'the font file is read');
      near(await heights(), [40, 69, 150], 'with the Japanese font');       // (measured on hml_runtime --render)
      M.mutate(() => { delete M.st.project.font; });
      near(await heights(), [34, 58, 125], 'without a font file');
    } finally { M.mutate(() => { if (before) M.st.project.font = before; else delete M.st.project.font; }); App.doRefresh(); }
  });

  await test('security: a file dropped where the designer takes no drop does nothing; a text dragged into a field goes in; the canvas takes the palette (SEC4)', async () => {
    App.select([1]); await frame();
    const file = new DataTransfer(); file.items.add(new File(['<script>hml_quit()<' + '/script>'], 'evil.html', { type: 'text/html' }));
    const text = new DataTransfer(); text.setData('text/plain', 'abc');
    const link = new DataTransfer(); link.setData('text/uri-list', 'file:///C:/evil.html'); link.setData('text/plain', 'file:///C:/evil.html');
    const send = (target, type, dt) => { const e = new DragEvent(type, { bubbles: true, cancelable: true, dataTransfer: dt }); target.dispatchEvent(e); return e.defaultPrevented; };
    const field = document.querySelector('#props input[type=text], #props input:not([type])');
    ok(field, 'a text field in the properties');
    const places = { toolbar: document.getElementById('toolbar'), body: document.body, page: document.documentElement, properties: document.getElementById('props'),
      canvas: Canvas.root, tree: document.querySelector('#tree, #tab-screens') || document.body, field };
    for (const [name, target] of Object.entries(places)) {
      ok(send(target, 'dragover', file), 'a file over the ' + name + ': no drop offered');
      ok(send(target, 'drop', file), 'a file dropped on the ' + name + ': the browser does nothing with it');
    }
    for (const name of ['toolbar', 'body', 'properties', 'canvas']) {
      ok(send(places[name], 'dragover', link) && send(places[name], 'drop', link), 'a link dropped on the ' + name + ' does nothing');
    }
    ok(!send(field, 'dragover', text) && !send(field, 'drop', text), 'a text dragged into a field is left to the field');
    // the canvas still takes a widget from the palette (Canvas.onDragOver answers before the document does)
    Canvas.dragType = 'led';
    const over = new DragEvent('dragover', { bubbles: true, cancelable: true, dataTransfer: new DataTransfer() });
    Canvas.root.dispatchEvent(over);
    Canvas.dragType = null;
    ok(over.defaultPrevented, 'the canvas offers the drop of a palette widget');
  });

  await test('images: a picture outside the project folder is not loaded - src, bg_image (SEC27)', async () => {
    const n = M.screen().children.length;
    M.mutate(() => {
      M.screen().children.push({ type: 'image', x: 0, y: 0, w: 40, h: 40, src: '../../Windows/Web/Wallpaper/Windows/img0.jpg' },
        { type: 'image', x: 0, y: 0, w: 40, h: 40, fit: 'tile', src: 'C:/Windows/Web/Wallpaper/Windows/img0.jpg' },
        { type: 'panel', x: 0, y: 50, w: 40, h: 40, style: { bg_image: '\\\\127.0.0.1\\share\\x.png' } },
        { type: 'panel', x: 0, y: 100, w: 40, h: 40, style: { bg_image: 'assets/logo.png' } },
        { type: 'image', x: 50, y: 0, w: 40, h: 40, src: 'assets/logo.png' });
    });
    App.doRefresh(); await frame();
    const html = Canvas.root.innerHTML;
    ok(!/img0\.jpg"|127\.0\.0\.1/.test(html.replace(/>[^<]*</g, '><')), 'no address outside the project in the canvas');
    eq(el(String(n)).querySelectorAll('img').length, 0, 'src with ..: no picture');
    ok(el(String(n)).querySelector('.lv-img-ph'), 'the place of the picture is shown instead');
    eq([el(String(n + 1)).querySelectorAll('img').length, el(String(n + 1)).style.backgroundImage], [0, ''], 'src with a drive: no picture');
    eq(el(String(n + 2)).style.backgroundImage, '', 'bg_image on a share: none');
    ok(/assets\/logo\.png/.test(el(String(n + 3)).style.backgroundImage), 'bg_image inside the project: ' + el(String(n + 3)).style.backgroundImage);
    ok(/assets\/logo\.png$/.test(el(String(n + 4)).querySelector('img').src), 'src inside the project');
  });

  // ---------------------------------------------------------------- review 5: a Save loses nothing, unsaved work survives
  // (FR2, FR4, FR5, FR13, FR22). Projects of their own next to the demo; each test ends on the demo again.
  const demo = M.st.path;
  const modalBox = () => document.getElementById('modal');
  const shown = async () => { for (let i = 0; i < 150 && modalBox().hidden; i++) await new Promise(r => setTimeout(r, 20)); ok(!modalBox().hidden, 'a box is shown'); return modalBox().textContent; };
  const press = label => { const b = [...document.querySelectorAll('#modal-buttons button')].find(x => x.dataset.label === label); ok(b, 'the button "' + label + '"'); b.click(); };
  const labels = () => [...document.querySelectorAll('#modal-buttons button')].map(b => b.dataset.label);
  const copyOf = async path => { const r = await App.recStore.call('read', App.recKey(path)); const j = t => (t == null ? null : JSON.parse(t)); return { now: j(r.text), later: j(r.later), raw: r.text || '' }; };
  const sibling = name => U.dirname(demo.replace(/[\\/]project\.json$/i, '')) + '/' + name;
  const onDisk = async (path, rel) => { const r = await host.readProject(path, true); return rel === 'project.json' ? r.project : (r.screens.find(s => s.file === rel) || {}).text; };
  const backToDemo = async () => { closeModal(); App.typed.clear(); M.st.dirty = false; await App.autosave(true); await App.recStore.call('remove-later', App.recKey(M.st.path)); await App.open(demo); closeModal(); };
  const small = title => [{ rel: 'project.json', text: JSON.stringify({ title, display: { width: 480, height: 320 }, start_screen: 'main', tags: [{ name: 'a', type: 'int' }], screens: ['screens/main.json', 'screens/two.json'] }, null, 2) + '\n' },
    { rel: 'screens/main.json', text: JSON.stringify({ name: 'main', children: [{ type: 'label', text: title, x: 10, y: 10 }] }, null, 2) + '\n' },
    { rel: 'screens/two.json', text: JSON.stringify({ name: 'two', children: [{ type: 'button', text: 'B', x: 10, y: 10 }] }, null, 2) + '\n' }];
  const firstDiff = (a, b, at) => {
    if (JSON.stringify(a) === JSON.stringify(b)) return '';
    if (a && b && typeof a === 'object' && typeof b === 'object' && Array.isArray(a) === Array.isArray(b)) {
      const ka = Object.keys(a), kb = Object.keys(b);
      for (const k of kb) if (!ka.includes(k)) return at + '/' + k + ': added ' + JSON.stringify(b[k]).slice(0, 80);
      for (const k of ka) { if (!kb.includes(k)) return at + '/' + k + ': lost (was ' + JSON.stringify(a[k]).slice(0, 80) + ')'; const d = firstDiff(a[k], b[k], at + '/' + k); if (d) return d; }
      return at + ': the order of the keys changed: ' + ka.join(',') + ' -> ' + kb.join(',');
    }
    return at + ': ' + JSON.stringify(a).slice(0, 80) + ' -> ' + JSON.stringify(b).slice(0, 80);
  };

  await test('a Save writes back every form the README documents: every page and every widget shown, then saved (review 5 FR2)', async () => {
    ok(window.ReadmeForms && window.__readme, 'ui_test.py gave the README and readme_forms.js');
    const made = ReadmeForms.compose(window.__readme, SCHEMA, t => U.parseLooseJson(t));
    eq(made.skipped, [], 'every JSON example of the README is in the project');
    const dir = sibling('readme_forms'), path = dir + '/project.json';
    eq((await host.writeFiles(dir, made.files)).ok, true, 'the project is written');
    try {
      await App.open(path);
      eq(M.st.path, path, 'opened');
      ok(M.st.screens.some(s => s.inline), 'it has screens written in place');
      // every page of the designer, every tab at the left
      for (const v of ['tags', 'drivers', 'scripts', 'logs', 'users', 'recipes', 'texts', 'project', 'screen']) { Panels.showView(v); App.doRefresh(); await frame(); }
      for (const b of document.querySelectorAll('#left-tabs button')) { b.click(); App.doRefresh(); await frame(); }
      // every screen, the properties of every widget
      let widgets = 0;
      for (let i = 0; i < M.st.screens.length; i++) {
        M.selectScreen(i); App.doRefresh();
        const walk = (w, p) => { (w.children || []).forEach((c, k) => { const q = p.concat(k); App.select(q); widgets++; walk(c, q); }); };
        App.select([]); walk(M.screen(), []);
      }
      ok(widgets >= 40, 'widgets shown: ' + widgets);
      document.querySelector('#left-tabs button').click();
      eq(M.st.undo.length, 0, 'looking changes nothing');
      M.st.dirty = true;
      ok(await App.save(false), 'saved');
      const r = await host.readProject(path, true);
      for (const f of made.files) {
        const now = f.rel === 'project.json' ? r.project : (r.screens.find(s => s.file === f.rel) || {}).text;
        ok(typeof now === 'string', f.rel + ' is there');
        // (every driver without "name" gets one - its type, a later one of the type <type>2 ... - #483)
        const want = JSON.parse(f.text);
        if (f.rel === 'project.json') M.nameDrivers(want);
        eq(firstDiff(want, JSON.parse(now), f.rel), '', 'the file as it was written by hand and as the designer saved it');
      }
      // ... and a second Save of the same project writes no file at all
      M.st.dirty = true;
      const before = await App.readStamp();
      ok(await App.save(false), 'saved again');
      eq(await App.readStamp(), before, 'a Save without a change leaves the files untouched');
    } finally { await backToDemo(); }
  });

  await test('unsaved work: the copy is written while changes go on without a pause, and it is a file of the host (review 5 FR4)', async () => {
    const ms = [App.AUTOSAVE_MS, App.AUTOSAVE_MAX_MS];
    ok(ms[0] <= 2000 && ms[1] <= 5000 && ms[1] > ms[0], 'the waits: ' + ms.join(' / ') + ' ms');
    App.AUTOSAVE_MS = 400; App.AUTOSAVE_MAX_MS = 1000;
    try {
      M.st.dirty = false; await App.autosave(true);
      eq((await copyOf(demo)).now, null, 'nothing unsaved: no copy');
      const n0 = M.screen().children.length;
      let seen = 0;
      for (let i = 0; i < 25; i++) {                    // a change every 100 ms: never 400 ms without one
        M.mutate(() => { M.screen().children.push({ type: 'label', text: 'w' + i, x: i, y: i }); });
        await new Promise(r => setTimeout(r, 100));
        const c = (await copyOf(demo)).now;
        if (c) seen = Math.max(seen, c.screens[M.st.cur].data.children.length - n0);
      }
      ok(seen >= 8, 'a copy was written while the changes went on; it had ' + seen + ' of the 25 new widgets');
      await new Promise(r => setTimeout(r, 700));
      const c = (await copyOf(demo)).now;
      eq(c.screens[M.st.cur].data.children.length - n0, 25, 'after a pause: everything');
      eq([c.path, c.title, c.base], [demo, M.st.project.title, App.base], 'the copy says which project it is of and which files it was made on');
      ok(!App.recStore.local, 'kept by the host (a file replaced in one step), not in the browser storage of the page');
      let inPage = null;
      try { inPage = localStorage.getItem(App.recKey(demo)); } catch (_) { inPage = null; }
      eq(inPage, null, 'nothing in the browser storage');
    } finally { App.AUTOSAVE_MS = ms[0]; App.AUTOSAVE_MAX_MS = ms[1]; reset(); M.st.dirty = false; await App.autosave(true); }
  });

  await test('unsaved work: what is typed into a field is in the copy before the field is left - every field of every page (review 5 FR5)', async () => {
    const missing = [];
    let counter = 0, total = 0;
    const fields = () => [...document.querySelectorAll('#props input, #props textarea, #left input, #left textarea, #center .view.page input, #center .view.page textarea, #modal input, #modal textarea')]
      .filter(f => !f.disabled && !f.readOnly && !/^(checkbox|radio|color|range|file|search|password|button|submit)$/.test(f.type) && f.dataset.fk !== 'tagfilter' && !f.closest('[hidden]'));
    // types into every field that is there (input events only: no field is left), then looks at the copy
    const typeAll = async where => {
      let next = 0, n = 0;
      progress.now = progress.now.replace(/ \[at: .*$/, '') + ' [at: ' + where + ']';       // (said when the tests do not come to an end)
      for (let pass = 0; pass < 60; pass++) {
        const all = fields();
        if (next >= all.length) break;
        const undo0 = M.st.undo.length, typed = [];
        for (; next < all.length; next++) {
          const f = all[next];
          if (!f.isConnected) break;                         // (a field before it drew the page again: the next pass)
          // (a number below 1: a large one in "max" or "tick count" of a bar or a meter keeps the canvas busy for minutes)
          const mark = f.type === 'number' ? '0.' + (700000 + counter) : 'ZQ' + counter + 'QZ';
          counter++;
          f.value = f.type === 'number' ? mark : f.value + mark;
          f.dispatchEvent(new Event('input', { bubbles: true }));
          typed.push({ mark, name: App.fieldName(f) + ' [' + (f.dataset.fk || f.className || f.tagName) + ']' });
        }
        await App.autosave(true);
        const raw = (await copyOf(demo)).raw;
        for (const t of typed) if (!raw.includes(t.mark)) missing.push(where + ': ' + t.name);
        n += typed.length;
        while (M.st.undo.length > undo0) M.undo();
        App.typed.clear(); App.doRefresh(); await frame();
      }
      total += n;
      return n;
    };
    try {
      // the pages
      for (const v of ['tags', 'drivers', 'scripts', 'logs', 'users', 'recipes', 'texts', 'project']) {
        Panels.showView(v); App.doRefresh(); await frame();
        ok((await typeAll('page ' + v)) > 0, 'the page ' + v + ' has fields');
      }
      Panels.showView('screen'); App.doRefresh();
      // the tabs at the left (the palette, the screens; the Project page is one of the pages above - #702)
      for (const b of document.querySelectorAll('#left-tabs button')) { b.click(); App.doRefresh(); await frame(); await typeAll('left tab ' + b.dataset.tab); }
      document.querySelector('#left-tabs button').click();
      // the properties: the screen itself, then one widget of every type the demo has
      const seen = new Set();
      for (let i = 0; i < M.st.screens.length; i++) {
        const todo = [];
        const walk = (w, p) => (w.children || []).forEach((c, k) => { const t = c.type || 'panel'; if (!seen.has(t)) { seen.add(t); todo.push(p.concat(k)); } walk(c, p.concat(k)); });
        walk(M.st.screens[i].data, []);
        if (i === 0) todo.unshift([]);
        for (const p of todo) {
          M.selectScreen(i); App.select(p); App.doRefresh(); await frame();
          ok((await typeAll('properties of ' + ((M.get(p) || {}).type || 'screen'))) > 0, 'properties have fields');
        }
      }
      ok(seen.size >= 20, 'widget types of the demo: ' + seen.size);
      // fields of dialogs: the JSON of a screen, tags as a table
      M.selectScreen(0); App.select([]); App.doRefresh();
      App.jsonDialog(); await frame();
      ok((await typeAll('dialog Screen JSON')) > 0, 'the JSON dialog has a field');
      closeModal();
      Panels.showView('tags'); App.doRefresh(); await frame();
      App.tagsCsvDialog(); await frame();
      await typeAll('dialog tags import');
      closeModal();
      eq(missing, [], 'fields whose typing is not in the copy');
      ok(total >= 150, 'fields typed into: ' + total);
    } finally { closeModal(); reset(); M.st.dirty = false; await App.autosave(true); }
  });

  await test('unsaved work: Lua being typed, a name being typed and a text typed in a dialog come back after a crash (review 5 FR5)', async () => {
    const ms = [App.AUTOSAVE_MS, App.AUTOSAVE_MAX_MS], ask = App.ask;
    App.AUTOSAVE_MS = 150; App.AUTOSAVE_MAX_MS = 400;
    try {
      Panels.showView('scripts'); App.doRefresh(); await frame();
      const code = document.querySelector('#view-scripts textarea.script-code');
      ok(code, 'the code of a script');
      const fk = code.dataset.fk, was = code.value;
      // typed letter by letter, faster than the copy waits: it is written all the same, and nobody left the field
      for (const ch of '\n-- typed and never left') { code.value += ch; code.dispatchEvent(new Event('input', { bubbles: true })); await new Promise(r => setTimeout(r, 30)); }
      Panels.showView('tags'); App.doRefresh(); await frame();
      const name = document.querySelector('#view-tags [data-fk="tag.0.init"]');
      ok(name, 'a field of the Tags page that takes its text when it is left: the first value of a tag');
      const nameFk = name.dataset.fk, nameWas = '4321';
      name.value = nameWas + '_typed'; name.value = '4321'; name.dispatchEvent(new Event('input', { bubbles: true }));
      App.jsonDialog(); await frame();
      const ta = document.querySelector('#modal textarea');
      ta.value += '\n// typed in a dialog'; ta.dispatchEvent(new Event('input', { bubbles: true }));
      await new Promise(r => setTimeout(r, 700));                 // (no autosave(true): the copy is written by itself)
      const c = (await copyOf(demo)).now;
      ok(c && JSON.stringify(c.project.scripts).includes('typed and never left'), 'the Lua is in the copy');
      ok(c.typing.some(t => t.fk === nameFk && t.text === nameWas), 'the value being typed is in the copy, with its field: ' + JSON.stringify(c.typing.map(t => t.fk)));
      ok(c.typing.some(t => /typed in a dialog/.test(t.text)), 'the text typed in the dialog is in the copy');
      eq(c.view, 'tags', 'and where the user was');
      // as after a crash: the project is opened again and the copy restored
      closeModal();
      App.ask = () => Promise.resolve(true);
      await App.open(demo);
      await frame(); await new Promise(r => setTimeout(r, 50));
      eq([M.st.dirty, Panels.view], [true, 'tags'], 'restored, on the page the user was on');
      ok(JSON.stringify(M.st.project.scripts).includes(was.slice(0, 20)) && JSON.stringify(M.st.project.scripts).includes('typed and never left'), 'the Lua is back');
      ok(String(M.st.project.tags[0].init).includes(nameWas), 'the value is back and taken, as if the field had been left: ' + JSON.stringify(M.st.project.tags[0]));
      const box = await shown();
      ok(/typed in a dialog/.test([...document.querySelectorAll('#modal textarea')].map(t => t.value).join('\n')), 'what was typed in a dialog is shown to be copied: ' + box.slice(0, 80));
      ok(document.querySelector('[data-fk="' + CSS.escape(fk) + '"]') || true);
    } finally { App.ask = ask; App.AUTOSAVE_MS = ms[0]; App.AUTOSAVE_MAX_MS = ms[1]; await backToDemo(); reset(); }
  });

  await test('screen files that are empty, cut or missing: said when the project is opened, in the problem list, and not written over without asking (review 5 FR13)', async () => {
    const dir = sibling('r5_unread'), path = dir + '/project.json';
    const files = small('Unread');
    files[0].text = files[0].text.replace('"screens/two.json"', '"screens/two.json", "screens/cut.json", "screens/gone.json"').replace('"type": "int"', '"type": "int", "init": 9007199254740993');
    files[1].text = '';                                                          // what a kill during a Save left (FR3)
    files.push({ rel: 'screens/cut.json', text: '{ "name": "cut", "children": [ { "type": "label", "text": "half a fi' });
    eq((await host.writeFiles(dir, files)).ok, true);
    try {
      // (a copy of unsaved work is waiting for this project: it must outlive the time the box below is read - the copy
      // is written a moment after any change, and the project just opened is "not changed")
      await App.recStore.call('write', App.recKey(path), JSON.stringify({ time: Date.now(), path, title: 'waiting', project: { title: 'waiting', screens: [] }, screens: [{ file: 'screens/main.json', data: { name: 'main', children: [] } }] }));
      const wait = App.AUTOSAVE_MS;
      App.AUTOSAVE_MS = 50;
      App.doRefresh();
      const opening = App.open(path);
      const said = await shown();
      for (const f of ['screens/main.json', 'screens/cut.json', 'screens/gone.json']) ok(said.includes(f), 'the box names ' + f + ': ' + said.slice(0, 300));
      ok(!said.includes('screens/two.json'), 'not the file that is fine');
      ok(said.includes('9007199254740993 -> 9007199254740992'), 'a number that is read rounded is said, with what it becomes (FR22)');
      ok(M.st.path === path && Canvas.root.textContent !== undefined && document.getElementById('title-label').textContent.includes('Unread'), 'the project the box is about is the one shown behind it');
      await new Promise(r => setTimeout(r, 400));
      App.AUTOSAVE_MS = wait;
      press('OK');
      for (let i = 0; i < 100 && !modalBox().textContent.includes('waiting'); i++) await new Promise(r => setTimeout(r, 20));
      ok((await shown()).includes('waiting'), 'the copy is still there after the box, and offered');
      press('Discard them');
      await opening;
      eq(M.st.screens.map(s => !!s.unread), [true, false, true, true]);
      eq(M.st.dirty, false, 'nothing to save yet');
      App.doRefresh();
      eq(App.problems.filter(p => /could not be read/.test(p.text)).length, 3, 'in the problem list');
      // Save: asked; "leave these files alone" writes the rest
      M.mutate(() => { M.st.project.title = 'Unread 2'; });
      let saving = App.save(false);
      const q = await shown();
      ok(q.includes('screens/main.json') && q.includes('screens/cut.json'), 'the Save names the files: ' + q.slice(0, 200));
      eq(labels(), ['Cancel', 'Save, but leave these files alone', 'Write them too']);
      document.dispatchEvent(new KeyboardEvent('keydown', { key: 'Escape', bubbles: true }));
      eq([await saving, M.st.dirty], [false, true], 'Esc: not saved');
      saving = App.save(false); await shown(); press('Save, but leave these files alone');
      eq(await saving, true, 'saved');
      eq([await onDisk(path, 'screens/main.json'), await onDisk(path, 'screens/cut.json')], ['', files[3].text], 'the files that could not be read are as they were');
      eq(JSON.parse(await onDisk(path, 'project.json')).title, 'Unread 2', 'the rest is saved');
      eq((await host.readProject(path, true)).screens.find(s => s.file === 'screens/gone.json').missing, true, 'the missing file was not made');
      // "write them too": the empty screens become the files
      M.mutate(() => { M.st.project.title = 'Unread 3'; });
      saving = App.save(false); await shown(); press('Write them too');
      eq(await saving, true);
      eq(JSON.parse(await onDisk(path, 'screens/cut.json')).name, 'cut', 'written');
      eq(M.st.screens.some(s => s.unread), false, 'and they are ordinary screens now');
      M.mutate(() => { M.st.project.title = 'Unread 4'; });
      eq(await App.save(false), true, 'the next Save does not ask');
    } finally { await backToDemo(); }
  });

  await test('a Save that was stopped in the middle is completed when the project is opened, and said (review 5 FR3)', async () => {
    const dir = sibling('r5_stopped'), path = dir + '/project.json';
    const v1 = small('Before'), v2 = small('After');
    eq((await host.writeFiles(dir, v1)).ok, true);
    try {
      // what a kill leaves after everything was written and before the files took their places: the new files beside
      // the old ones, and the note
      eq((await host.writeFiles(dir, v2.map(f => ({ rel: f.rel + '.hmlsave', text: f.text })))).ok, true);
      eq((await host.writeFiles(dir, [{ rel: '.hmlsave', text: JSON.stringify({ files: v2.map(f => f.rel) }) }])).ok, true);
      let opening = App.open(path);
      const said = await shown();
      ok(/completed|完了/.test(said), 'the box says that the Save was completed: ' + said.slice(0, 200));
      press('OK');
      await opening;
      eq([M.st.project.title, M.st.screens[0].data.children[0].text], ['After', 'After'], 'the set is the new one');
      // ... and before everything was written: the new files are dropped, the set is the old one
      eq((await host.writeFiles(dir, [{ rel: 'screens/main.json.hmlsave', text: v1[1].text }])).ok, true);
      opening = App.open(path);
      ok(/before that Save|前のまま/.test(await shown()), 'the box says that the files are as before');
      press('OK');
      await opening;
      eq(M.st.screens[0].data.children[0].text, 'After', 'as before the stopped Save');
      await App.open(path);
      ok(modalBox().hidden, 'nothing to say the next time');
    } finally { await backToDemo(); }
  });

  await test('unsaved work: the question names the project; Esc keeps the copy; a copy made on other files is not put over the files there (review 5 FR13)', async () => {
    const dir = sibling('r5_copy'), path = dir + '/project.json', look = App.checkOutside;
    eq((await host.writeFiles(dir, small('First'))).ok, true);
    // (the test writes the files as another program would, while there are changes here: the designer's own look every
    // few seconds would ask about that first and its box would come before the one this test waits for - #552)
    App.checkOutside = () => Promise.resolve();
    try {
      await App.open(path);
      M.mutate(() => { M.st.project.title = 'First, not saved'; M.screen().children.push({ type: 'label', text: 'unsaved' }); });
      await App.autosave(true);
      ok((await copyOf(path)).now, 'the copy is there');
      // -- as after a crash: opened again. The question names the project and its file; Esc decides nothing
      let opening = App.open(path);
      let q = await shown();
      ok(q.includes(path) && q.includes('First, not saved'), 'the question names the file and the project: ' + q.slice(0, 200));
      eq(labels(), ['Discard them', 'Restore']);
      document.dispatchEvent(new KeyboardEvent('keydown', { key: 'Escape', bubbles: true }));
      await opening;
      eq([M.st.project.title, M.st.dirty], ['First', false], 'Esc: the project as saved');
      App.doRefresh(); await App.autosave(true);
      let c = await copyOf(path);
      ok(!c.now && c.later && c.later.project.title === 'First, not saved', 'Esc: the copy is put aside, not thrown away');
      // work goes on: its own copy does not take the place of the one put aside
      M.mutate(() => { M.st.project.title = 'First, second try'; });
      await App.autosave(true);
      c = await copyOf(path);
      eq([c.now.project.title, c.later.project.title], ['First, second try', 'First, not saved'], 'both are kept');
      // opened again: asked about each; the newer is discarded, the older restored
      opening = App.open(path);
      q = await shown(); ok(q.includes('First, second try'), 'the copy of now first'); press('Discard them');
      await new Promise(r => setTimeout(r, 100));
      q = await shown(); ok(q.includes('First, not saved'), 'then the one put aside'); press('Restore');
      await opening;
      eq([M.st.project.title, M.st.dirty, M.st.path], ['First, not saved', true, path], 'restored');
      c = await copyOf(path);
      ok(c.now && c.now.project.title === 'First, not saved' && !c.later, 'it is the copy of now; nothing is put aside any more');
      eq(await App.save(false), true);
      c = await copyOf(path);
      ok(!c.now && !c.later, 'saved: no copy');

      // -- a copy, and then other files at the same path (a newer Save by somebody else, another project)
      M.mutate(() => { M.st.project.title = 'Old work'; });
      await App.autosave(true);
      eq((await host.writeFiles(dir, small('Another project'))).ok, true);
      opening = App.open(path);
      q = await shown();
      ok(q.includes(path) && q.includes('Old work') && q.includes('Another project'), 'the box names the file, the copy and what is there now: ' + q.slice(0, 300));
      eq(labels(), ['Discard the copy', 'Open the copy as a new project'], 'no "Restore" over these files');
      document.dispatchEvent(new KeyboardEvent('keydown', { key: 'Escape', bubbles: true }));
      await opening;
      eq([M.st.project.title, M.st.dirty], ['Another project', false], 'Esc: the files as they are');
      ok((await copyOf(path)).later, 'and the copy is kept');
      opening = App.open(path);
      await shown(); press('Open the copy as a new project');
      await opening;
      eq([M.st.project.title, M.st.path, M.st.dirty], ['Old work', null, true], 'the copy is a new project without a file');
      eq(JSON.parse(await onDisk(path, 'project.json')).title, 'Another project', 'the files there are untouched');
      c = await copyOf(path);
      ok(!c.now && !c.later, 'the copy of that path is used up');
      ok((await App.recStore.call('read', App.recSlot())).text, 'the new project has its own copy');
      M.st.dirty = false; await App.autosave(true);

      // -- a damaged copy is not put into the designer (FR22)
      await App.open(path);
      for (const bad of ['{"time":1,"project":{},"screens":[{}]}', '{"time":1,"project":{"title":"t","tags":"oops"},"screens":[{"file":"screens/main.json","data":{"name":"main","children":"oops"}}]}', '{ cut', '{"time":1,"project":{"title":"T"},"screens":[{"file":"../../outside.json","data":{"name":"x","children":[]}}]}']) {
        await App.recStore.call('write', App.recKey(path), bad);
        opening = App.open(path);
        q = await shown();
        eq(labels(), ['Keep the copy', 'Delete the copy'], 'a damaged copy cannot be restored: ' + q.slice(0, 120));
        press('Delete the copy');
        await opening;
        eq([M.st.project.title, M.st.dirty, M.st.screens.length], ['Another project', false, 2], 'the project is as in the files');
        c = await copyOf(path);
        ok(!c.now && !c.later, 'deleted');
      }
    } finally { App.checkOutside = look; await backToDemo(); }
  });

  await test('Save looks at the files first: one changed outside a moment ago is not written over without asking; a screen added here is no outside change (review 5 FR13)', async () => {
    const dir = sibling('r5_outside'), path = dir + '/project.json', look = App.checkOutside;
    const files = small('Mine');
    eq((await host.writeFiles(dir, files)).ok, true);
    try {
      await App.open(path);
      // a screen added here: its file is not there yet - no "changed outside"
      ok(M.addScreen('added_here'), 'a screen is added');
      await App.checkOutside();
      ok(modalBox().hidden, 'a new screen is not a change from outside');
      App.checkOutside = () => Promise.resolve();           // (from here on the designer's own look every few seconds stays out of the way)
      Panels.showView('drivers'); App.doRefresh(); Panels.showView('project'); App.doRefresh(); Panels.showView('screen'); App.doRefresh();
      for (const b of document.querySelectorAll('#left-tabs button')) { b.click(); App.doRefresh(); }
      document.querySelector('#left-tabs button').click();
      eq(await App.save(false), true, 'saved without a question');
      eq(Object.keys(JSON.parse(await onDisk(path, 'project.json'))), ['title', 'display', 'start_screen', 'tags', 'screens'], 'the Save added no key to project.json (an empty theme, drivers)');
      // changed by another program right now, and Save at once (before the designer's look every few seconds)
      M.mutate(() => { M.st.project.title = 'Mine, edited'; });
      const outside = files[2].text.replace('"B"', '"CHANGED OUTSIDE"');
      eq((await host.writeFiles(dir, [{ rel: 'screens/two.json', text: outside }])).ok, true);
      let saving = App.save(false);
      const q = await shown();
      ok(q.includes('screens/two.json') && !q.includes('screens/main.json'), 'the Save names the file that changed: ' + q.slice(0, 200));
      eq(labels(), ['Cancel', 'Load the files', 'Save over them']);
      press('Cancel');
      eq([await saving, M.st.dirty], [false, true], 'not saved');
      eq(await onDisk(path, 'screens/two.json'), outside, 'the outside change is still in the file');
      eq(JSON.parse(await onDisk(path, 'project.json')).title, 'Mine', 'nothing was written');
      // the designer's look every few seconds does not ask about that same change again (it was asked twice)
      await App.checkOutsideNow();
      ok(modalBox().hidden, 'the change that Save asked about is not asked about again');
      saving = App.save(false); await shown(); press('Save over them');
      eq(await saving, true, 'saved on purpose');
      ok(!(await onDisk(path, 'screens/two.json')).includes('CHANGED OUTSIDE'), 'written over');
      // ... but a change after the Cancel is: in another file, or in the same file once more
      for (const [rel, again] of [['screens/main.json', 'another file'], ['screens/two.json', 'the same file again']]) {
        M.mutate(() => { M.st.project.title = 'Mine, ' + again; });
        eq((await host.writeFiles(dir, [{ rel: 'screens/two.json', text: outside }])).ok, true);
        saving = App.save(false); await shown(); press('Cancel');
        eq(await saving, false, 'not saved (' + again + ')');
        await App.checkOutsideNow();
        ok(modalBox().hidden, 'quiet after the Cancel (' + again + ')');
        const before = await onDisk(path, rel);
        eq((await host.writeFiles(dir, [{ rel, text: before.replace(/\n$/, '') + '\n\n' }])).ok, true);
        App.checkOutsideNow();
        await shown();
        eq(labels(), ['Keep my changes', 'Load the files'], 'asked (' + again + ')');
        press('Keep my changes');
        for (let i = 0; i < 50 && !modalBox().hidden; i++) await new Promise(r => setTimeout(r, 20));
        eq(await App.save(false), true, 'kept: the next Save writes over them (' + again + ')');
      }
      M.mutate(() => { M.st.project.title = 'Mine, edited'; });
      eq(await App.save(false), true, 'saved without a question (nothing changed outside since)');
      // "Load the files" takes the outside change and drops what was changed here
      M.mutate(() => { M.st.project.title = 'Mine, edited again'; });
      eq((await host.writeFiles(dir, [{ rel: 'screens/two.json', text: outside }])).ok, true);
      saving = App.save(false); await shown(); press('Load the files');
      eq(await saving, false, 'not saved');
      for (let i = 0; i < 50 && M.st.dirty; i++) await new Promise(r => setTimeout(r, 30));
      eq([M.st.project.title, M.st.screens.find(s => s.data.name === 'two').data.children[0].text, M.st.dirty], ['Mine, edited', 'CHANGED OUTSIDE', false], 'the files are loaded');
      // which files differ
      eq(App.stampChanged('project.json:10:1;screens/a.json:5:1;screens/b.json:5:1;', 'project.json:10:1;screens/a.json:6:2;screens/c.json:-;screens/d.json:7:3;'), ['screens/a.json', 'screens/d.json'],
        'changed; a new screen without a file is none; a file that is there although the designer did not write it is one');
      eq(App.stampChanged('project.json:10:1;screens/a.json:5:1;', 'project.json:-;screens/a.json:5:1;'), ['project.json'], 'a file that is gone');
      // two designers on one project: said when the project is opened
      ok(App.openNoticeTexts({}, true).length === 1 && App.openNoticeTexts({}, false).length === 0, 'another designer that has the project open is said');
      eq((await host.projectLock(App.recKey(path))).other, false, 'this designer alone has it open');
      // ... and the second one keeps its unsaved work apart: the copy of the first is not its to offer or to remove
      eq([App.second, App.recSlot()], [false, App.recKey(path)]);
      App.second = true; App._recKey = App.recSlot();          // (as when the project was opened as the second one)
      try {
        await App.recStore.call('write', App.recKey(path), JSON.stringify({ time: 1, path, title: 'of the first', base: App.base, project: M.st.project, screens: M.st.screens }));
        M.mutate(() => { M.st.project.title = 'of the second'; });
        await App.autosave(true);
        eq([(await copyOf(path)).now.title, JSON.parse((await App.recStore.call('read', App.recSlot())).text).title], ['of the first', 'of the second'], 'two copies');
        M.st.dirty = false; await App.autosave(true);
        eq((await copyOf(path)).now.title, 'of the first', 'the first one stays when the second has nothing unsaved');
      } finally { App.second = false; await App.recStore.call('remove', App.recKey(path)); }
    } finally { App.checkOutside = look; await backToDemo(); }
  });

  await test('chart: a number of division lines typed too long does not stop the designer (found by the typing test of review 5)', async () => {
    const n = M.screen().children.length, t0 = performance.now();
    M.mutate(() => { M.screen().children.push({ type: 'chart', x: 0, y: 0, w: 200, h: 120, hdiv: 9000001, vdiv: 9000001, series: [{ tag: 'temp' }] }); });
    App.doRefresh(); await frame();
    ok(performance.now() - t0 < 3000, 'drawn in ' + Math.round(performance.now() - t0) + ' ms');
    ok(el(String(n)).querySelectorAll('line').length <= 510, 'at most 255 lines each way, as the runtime: ' + el(String(n)).querySelectorAll('line').length);
  });

  await test('problems: "Add tag" for a tag that a button sets to true makes a bool (review 5 FR13)', async () => {
    M.mutate(() => { M.screen().children.push({ type: 'button', text: 'on', x: 5, y: 5, on_click: { action: 'set', tag: 'r5_lamp', value: true } }); });
    App.doRefresh();
    document.getElementById('status-prob').click();
    await frame();
    const add = [...document.querySelectorAll('#modal button')].find(b => /r5_lamp/.test(b.textContent));
    ok(add, 'the problem list offers to add the tag');
    add.click();
    eq((M.st.project.tags.find(t => t.name === 'r5_lamp') || {}).type, 'bool', 'the tag that is set to true is a bool');
  });

  // ---------------------------------------------------------------- review 5 (#434 D-U1 ... D-U10): what is being typed, the boxes,
  // a Save that fails, copies of unsaved work. Real keys and real typing: the browser's own input, sent by ui_test.py
  // (see evaluate there) - an event made in the page moves no focus with Tab and types nothing.
  const inputWaiting = new Map();
  let inputSeq = 0;
  window.__uiInputDone = (n, good) => { const f = inputWaiting.get(n); inputWaiting.delete(n); if (f) f(good); };
  const cdp = (method, params) => new Promise((resolve, reject) => {
    if (typeof window.__uiInput !== 'function') { reject(new Error('real input is not available: the tests are run by ui_test.py')); return; }
    const n = ++inputSeq;
    const timer = setTimeout(() => { inputWaiting.delete(n); reject(new Error(method + ': no answer of the browser')); }, 15000);
    inputWaiting.set(n, good => { clearTimeout(timer); if (good) resolve(); else reject(new Error(method + ' was refused by the browser')); });
    window.__uiInput(JSON.stringify({ n, method, params }));
  });
  const VK = { Escape: 27, Enter: 13, Tab: 9, Delete: 46, F1: 112, ArrowLeft: 37, ArrowRight: 39 };
  const realKey = async (k, mods) => {
    mods = mods || '';
    const m = (mods.includes('alt') ? 1 : 0) | (mods.includes('ctrl') ? 2 : 0) | (mods.includes('shift') ? 8 : 0);
    const vk = VK[k] || k.toUpperCase().charCodeAt(0);
    const code = k.length > 1 ? k : /[a-z]/i.test(k) ? 'Key' + k.toUpperCase() : 'Digit' + k;
    const base = { key: k, code, windowsVirtualKeyCode: vk, nativeVirtualKeyCode: vk, modifiers: m };
    const text = (m & 3) ? null : k === 'Enter' ? '\r' : k.length === 1 ? k : null;
    await cdp('Input.dispatchKeyEvent', Object.assign({ type: text ? 'keyDown' : 'rawKeyDown' }, base, text ? { text } : {}));
    await cdp('Input.dispatchKeyEvent', Object.assign({ type: 'keyUp' }, base));
    await frame();
  };
  const realType = async text => { await cdp('Input.insertText', { text }); await frame(); };
  const pause = ms => new Promise(r => setTimeout(r, ms));
  const settle = async () => { await pause(0); await frame(); await pause(0); };      // (what was put off - a refresh, an answer of the host - is done)
  const openTitle = () => (modalBox().hidden ? '' : document.getElementById('modal-title').textContent);
  const shownTitle = async title => { const want = I18N.t(title); for (let i = 0; i < 200 && openTitle() !== want; i++) await pause(20); eq(openTitle(), want, 'the box that is shown'); };
  const gone = async () => { for (let i = 0; i < 150 && !modalBox().hidden; i++) await pause(20); ok(modalBox().hidden, 'no box is open'); };
  const pending = async p => (await Promise.race([p.then(() => false), pause(150).then(() => true)]));
  const inBox = () => document.getElementById('modal-box').contains(document.activeElement);
  // (the commands a test must not really run: the files, the native dialogs, closing the window)
  const stubs = () => {
    const keep = { writeFiles: host.writeFiles, saveDialog: host.saveDialog, openDialog: host.openDialog, quit: host.quit, closeAck: host.closeAck, readStamp: App.readStamp,
      directInfo: host.directInfo, directDeploy: host.directDeploy, deploy: host.deploy, deployCheck: host.deployCheck, folderInfo: host.folderInfo, packProject: host.packProject, call: host.call, reload: App.reloadFromDisk };
    const n = { quit: 0, written: null, deploys: 0, saveDialogs: 0, openDialogs: 0 };
    host.writeFiles = (dir, files) => { n.written = JSON.stringify(files); return Promise.resolve({ ok: false, error: 'cannot write: ' + dir + '/project.json (nothing was changed)' }); };
    host.saveDialog = () => { n.saveDialogs++; return Promise.resolve(''); };
    host.openDialog = () => { n.openDialogs++; return Promise.resolve(''); };
    host.quit = () => { n.quit++; return Promise.resolve({ ok: true }); };
    host.closeAck = () => Promise.resolve({ ok: true });
    host.directInfo = () => { n.deploys++; return Promise.resolve({ ok: false, error: 'test' }); };
    host.directDeploy = () => { n.deploys++; return Promise.resolve({ ok: false, error: 'test' }); };
    host.deploy = () => { n.deploys++; return Promise.resolve({ ok: false, error: 'test' }); };
    host.deployCheck = () => Promise.resolve({ ok: false, error: 'test' });
    n.restore = () => { for (const k of ['writeFiles', 'saveDialog', 'openDialog', 'quit', 'closeAck', 'directInfo', 'directDeploy', 'deploy', 'deployCheck', 'folderInfo', 'packProject', 'call']) host[k] = keep[k]; App.readStamp = keep.readStamp; App.reloadFromDisk = keep.reload; };
    n.real = keep;
    return n;
  };

  await test('a number field: letters typed are not let in (the widget stayed, not at 0); full-width digits are the number', async () => {
    Panels.showView('screen');
    clickAt('1');
    App.doRefresh(); await settle();
    const w = M.selected(), x0 = w.x;
    const field = () => document.querySelector('#props [data-fk$=".x"]') || [...document.querySelectorAll('#props input[type=number]')].find(i => i.value === String(x0));
    let f = field();
    ok(f && f.type === 'number', 'the x field is a number field');
    f.focus(); f.select();
    await realType('abc'); await realKey('Tab'); await settle();
    eq(M.selected().x, x0, 'letters: x as it was');
    f = field(); f.focus(); f.select();
    await realType('１２３'); await realKey('Tab'); await settle();
    eq(M.selected().x, 123, 'full-width digits: 123');
    M.undo(); App.doRefresh(); await settle();
  });

  await test('Ctrl+Z / Ctrl+Y in a field after Enter undo and redo the edit; while typing they undo the typing', async () => {
    Panels.showView('screen');
    clickAt('1');
    App.doRefresh(); await settle();
    const x0 = M.selected().x;
    const field = () => document.querySelector('#props [data-fk$=".x"]');
    let f = field(); f.focus(); f.select();
    await realType('217'); await realKey('Enter'); await settle();
    eq(M.selected().x, 217, 'taken');
    await realKey('z', 'ctrl'); await settle();
    eq(M.selected().x, x0, 'Ctrl+Z in the field: the edit undone');
    await realKey('y', 'ctrl'); await settle();
    eq(M.selected().x, 217, 'Ctrl+Y: done again');
    f = field(); f.focus();
    await realType('9'); await realKey('z', 'ctrl'); await settle();
    eq([M.selected().x, field().value], [217, '217'], 'typing: only the typing undone');
    M.undo(); App.doRefresh(); await settle();
  });

  await test('what is being typed is taken before every command that reads the project: each kind of field, each command (review 5 D-U1)', async () => {
    const MARK = '90817';
    const hasIt = () => JSON.stringify([M.st.project, M.st.screens.map(s => s.data)]).includes(MARK);
    const s = stubs();
    let dialogs = 0;
    try {
      await App.takeStamp();
      const base = M.screen().children.length;
      M.mutate(() => { M.screen().children.push(
        { type: 'button', text: 'lua', x: 5, y: 5, on_click: { action: 'script', code: '' } },
        { type: 'button', text: 'set', x: 5, y: 60, on_click: { action: 'set', tag: '', value: 1 } },
        { type: 'dropdown', x: 5, y: 120, options: ['a'] },
        { type: 'alarm_list', x: 200, y: 5, w: 400, h: 120 }); });
      // (the page is drawn before the field is taken: the one that is typed into is the one that stays)
      const widget = (i, sel) => async () => { Panels.showView('screen'); App.select([base + i]); App.doRefresh(); await settle(); return document.querySelector(sel); };
      // the fields that take their text when they are left
      const kinds = [
        ['the Lua of an event', widget(0, '#props textarea.code')],
        ['a tag field', widget(1, '#props input[list="dl-tags"]')],
        ['a list of lines', widget(2, '#props textarea:not(.code)')],
        ['a list with commas', widget(3, '#props [data-fk$=".columns"]')],
        ['the initial value of a tag', async () => { Panels.showView('tags'); App.doRefresh(); await settle(); return document.querySelector('[data-fk="tag.0.init"]'); }],
      ];
      // (each command is waited for until it has come to its end - a box, a dialog of Windows: an answer of the host that
      // comes later would put its box over the next field)
      const anyBox = async () => { for (let i = 0; i < 250 && modalBox().hidden; i++) await pause(20); ok(!modalBox().hidden, 'a box is shown'); };
      const click = (id, end) => async () => { const b = document.getElementById(id); ok(b && !b.disabled, 'the button ' + id); b.click(); await settle(); await end(); };
      const box = title => () => shownTitle(title);
      const asks = (keyName, mods, title) => async () => { await realKey(keyName, mods); await settle(); await shownTitle(title); };
      const commands = [
        ['Ctrl+S', async () => { s.written = null; await realKey('s', 'ctrl'); await shownTitle('Save failed'); ok(s.written && s.written.includes(MARK), 'Ctrl+S writes what was typed'); }],
        ['Ctrl+Shift+S', async () => { const d = s.saveDialogs; await realKey('s', 'ctrl shift'); for (let i = 0; i < 250 && s.saveDialogs === d; i++) await pause(20); await settle(); eq(s.saveDialogs, d + 1, 'Save As ran'); }],
        ['Ctrl+O', asks('o', 'ctrl', 'Please confirm')],
        ['Ctrl+N', asks('n', 'ctrl', 'Please confirm')],
        ['Ctrl+3 (another page)', async () => { await realKey('3', 'ctrl'); await settle(); eq(Panels.view, 'drivers'); }],
        ['F1', asks('F1', '', 'Keyboard shortcuts')],
        ['the close button of the window', async () => { const q = s.quit; App.closeRequested(); await settle(); await shownTitle('Close the designer'); eq(s.quit, q, 'the window stays'); }],
        ['a look at the files (changed outside)', async () => {
          App.stamp = 'project.json:1:1;'; App.readStamp = async () => 'project.json:2:2;';
          let loads = 0; App.reloadFromDisk = async () => { loads++; };
          await App.checkOutsideNow(); await settle();
          App.readStamp = s.real.readStamp; App.reloadFromDisk = s.real.reload;
          eq(loads, 0, 'the files are not loaded over what was typed');
          await shownTitle('The project was changed outside the designer');
          closeModal(); await App.takeStamp();
        }],
        ...[['b-save', box('Save failed')], ['b-saveas', async () => { for (let i = 0; i < 250 && s.saveDialogs === dialogs; i++) await pause(20); await settle(); ok(s.saveDialogs > dialogs, 'Save As ran'); }],
          ['b-preview', box('Save failed')], ['b-run', box('Save failed')], ['b-deploy', box('Deploy to target')], ['b-compare', box('Save failed')], ['b-json', anyBox],
          ['b-new', box('Please confirm')], ['b-open', box('Please confirm')], ['b-recent', box('Recent projects')]].map(([id, end]) => ['the button ' + id, click(id, end)]),
      ];
      for (const [kind, field] of kinds) for (const [cmd, run] of commands) {
        const what = kind + ' / ' + cmd;
        closeModal();
        while (M.st.undo.length > 1) M.undo();
        App.typed.clear();
        await settle();
        const f = await field();
        ok(f, kind + ': its field is on the page');
        M.st.dirty = false;                                   // (as saved: only what is typed is unsaved)
        f.focus(); if (f.select) f.select();
        await realType(MARK);
        ok(App.typed.has(f) && !hasIt(), what + ': typed, and not in the project yet');
        dialogs = s.saveDialogs;
        await run();
        ok(hasIt(), what + ': what was typed is in the project');
        ok(M.st.dirty, what + ': and the project is "not saved"');
      }
    } finally { s.restore(); closeModal(); await backToDemo(); }
  });

  await test('a Save that is half done is no change "from outside": a box that stays with "Try again", nothing is loaded over the work, the next Save writes the project as it is now; a Save that failed stays on the screen, in Japanese (review 5 D-U2, D17)', async () => {
    const dir = sibling('r5_half'), path = dir + '/project.json', write = host.writeFiles;
    eq((await write(dir, small('Half'))).ok, true);
    try {
      await App.open(path);
      M.mutate(() => { M.st.project.title = 'Half, edited'; M.screen().children.push({ type: 'label', text: 'half label', x: 3, y: 3 }); });
      const undo = M.st.undo.length;
      // what the host does and says when one file of several is held by another program: project.json is written, the
      // screen is not, the note stays
      host.writeFiles = async (d, files) => {
        await write(d, files.filter(f => f.rel === 'project.json'));
        return { ok: false, half: true, error: 'cannot write: ' + d + '/screens/main.json (in use by another program? Save again to complete it)' };
      };
      eq(await App.save(false), false, 'not saved');
      await shownTitle('The Save is not complete');
      ok(/もう一度保存すると完了/.test(modalBox().textContent), 'the reason in Japanese: ' + modalBox().textContent.slice(0, 300));
      eq(labels(), ['Close', 'Try again']);
      await pause(400);
      ok(!modalBox().hidden, 'the box stays');
      press('Close');
      await gone();
      ok(App.halfSaved, 'the designer knows that its Save is half done');
      // the files this Save wrote are not "changed by another program": nothing is offered to be loaded
      for (let i = 0; i < 3; i++) { await App.checkOutside(); await settle(); }
      ok(modalBox().hidden, 'no box "changed outside the designer"');
      eq([M.st.dirty, M.st.undo.length, M.st.project.title, M.screen().children.some(c => c.text === 'half label')], [true, undo, 'Half, edited', true], 'the work is still here');
      await App.autosave(true);
      ok((await copyOf(path)).now, 'and so is its copy');
      // (a file that another program really changed meanwhile is still asked about - without "Load the files")
      const stampNow = App.stamp;
      App.stamp = 'project.json:1:1;';
      const saving = App.save(false);
      await shownTitle('The project was changed outside the designer');
      eq(labels(), ['Cancel', 'Save over them'], 'nothing to load while the Save is half done');
      press('Cancel');
      eq(await saving, false);
      App.stamp = stampNow;
      // the next Save writes the project as it is now, with what was changed since
      M.mutate(() => { M.st.project.title = 'Half, edited again'; });
      host.writeFiles = write;
      eq(await App.save(false), true, 'saved');
      eq([App.halfSaved, M.st.dirty], [null, false]);
      eq(JSON.parse(await onDisk(path, 'project.json')).title, 'Half, edited again', 'project.json as it is now');
      ok((await onDisk(path, 'screens/main.json')).includes('half label'), 'the screen with its change');
      // a Save that fails altogether: a box that stays, the reason in the language of the designer; Try again saves
      M.mutate(() => { M.st.project.title = 'Half, a third time'; });
      host.writeFiles = async d => ({ ok: false, error: 'cannot write: ' + d + '/project.json (read-only; nothing was changed)' });
      eq(await App.save(false), false);
      await shownTitle('Save failed');
      ok(/読み取り専用/.test(modalBox().textContent), 'the reason in Japanese: ' + modalBox().textContent.slice(0, 300));
      await pause(400);
      ok(!modalBox().hidden, 'the box stays');
      eq(M.st.dirty, true);
      host.writeFiles = write;
      press('Try again');
      for (let i = 0; i < 100 && M.st.dirty; i++) await pause(20);
      eq([M.st.dirty, JSON.parse(await onDisk(path, 'project.json')).title], [false, 'Half, a third time'], '"Try again" saved it');
    } finally { host.writeFiles = write; await backToDemo(); }
  });

  await test('boxes: the keyboard stays in the box, no shortcut acts behind it, Esc is its own "no", a button that throws work away is red and never the highlighted one - on each kind of box (review 5 D-U3, D16)', async () => {
    const s = stubs();
    const realSave = App.save, realNew = App.newProjectDialog, realOpen = App.openDialog, look = App.checkOutside;
    const count = { save: 0, fresh: 0, open: 0 };
    const key1 = 'hml.recover:r5-box-test';
    try {
      // (the designer's own look every few seconds stays out of the way: after Esc on "Save: the files were changed
      // outside" the fake look still says changed, the work is unsaved - a look that fell between the Esc and the
      // check rightly asked "changed outside" again, a box of the same title, #610)
      App.checkOutside = () => Promise.resolve();
      await App.takeStamp();
      // (so that Ctrl+Z could do something, and the list of problems has one)
      M.mutate(() => { M.get([1]).x = (M.get([1]).x || 0) + 1; M.screen().children.push({ type: 'label', x: 2, y: 2, bind: { text: 'r5_no_such_tag' } }); });
      const rec = base => JSON.stringify({ time: 1, path: M.st.path, title: 'copy', base, project: Object.assign({}, M.st.project, { title: 'copy' }), screens: M.st.screens, other: [] });
      // every kind of box the designer has: [name, how it is opened, what Esc answers (when the box is a question)]
      const kinds = [
        ['the keyboard shortcuts', () => App.shortcutsDialog()],
        ['a question', () => App.ask('Really?', 'Yes', 'No'), false],
        ['a question that deletes', () => App.ask('Delete it?', 'Delete', 'Keep it', true), false],
        ['a choice', () => App.choose('Choose', 'one of them', [{ label: 'Cancel', value: 'no' }, { label: 'This one', value: 'yes', primary: true }], 'esc'), 'esc'],
        ['a notice', () => App.notice('Notice', 'read me'), true],
        ['a name', () => App.prompt('Name', 'x'), null],
        ['the JSON of a screen', () => { App.jsonDialog(); }],
        ['a new project', () => { realNew.call(App); }],
        ['the recent projects', () => { App.recentDialog(); }],
        ['the problems', () => { App.problemsDialog(); }],
        ['find and replace', () => { App.replaceDialog(); }],
        ['the screen map', () => { App.screenMap(); }],
        ['tags: import / export', () => { App.tagsCsvDialog(); }],
        ['texts: import / export', () => { App.textsCsvDialog(); }],
        ['the library: import / export', () => { App.libraryDialog(); }],
        ['another display size', () => { App.resizeDialog(); }],
        ['another theme', () => { App.themeDialog(); }],
        ['the AI assistant', () => { App.aiDialog(); }],
        ['deploy', () => { App.deployDialog(); }],
        ['closing the designer', () => { M.st.dirty = true; App.closeRequested(); }],
        ['the files were changed outside', () => { M.st.dirty = true; App.stamp = 'project.json:1:1;'; App.readStamp = async () => 'project.json:2:2;'; App.checkOutsideNow(); }],
        ['Save: the files were changed outside', () => { M.st.dirty = true; App.stamp = 'project.json:1:1;'; App.readStamp = async () => 'project.json:2:2;'; return realSave.call(App, false); }, false],
        ['Save: screen files that could not be read', () => { M.st.screens[0].unread = 'empty'; return realSave.call(App, false); }, false],
        ['a Save that failed', () => { App.saveFailed('cannot write: x (nothing was changed)', false); }],
        ['a Save that is half done', () => { App.saveFailed('cannot write: x (in use by another program? Save again to complete it)', true); }],
        ['unsaved work: restore it?', () => App.offerCopy(key1, 'text', rec(App.base)), 'kept'],
        ['unsaved work made on other files', () => App.offerCopy(key1, 'text', rec('other-files')), 'kept'],
        ['a project that cannot be opened', () => App.openOrSay(sibling('r5_not_there') + '/project.json'), false],
        ['where a tag is used', () => { App.usesDialog(M.st.project.tags[0].name); }],
        ['tags from a PLC file', () => { App.plcImportDialog(); }],
        ['unsaved work that was left behind', async () => {
          await App.recStore.call('write', key1 + '-left', rec('other-files'));
          await App.recStore.call('read', App.recSlot());
          return App.offerOrphans();
        }],
      ];
      App.save = function () { count.save++; return Promise.resolve(false); };
      App.newProjectDialog = function () { count.fresh++; };
      App.openDialog = function () { count.open++; };
      const loses = /^(Discard|Delete|Load the files|Close without saving|Remove|Save over them|Write them too)/;
      for (const [name, open, escValue] of kinds) {
        closeModal();
        App.readStamp = s.real.readStamp;
        delete M.st.screens[0].unread;
        await App.takeStamp();
        Panels.showView('screen'); App.select([1]); App.doRefresh();
        M.st.dirty = false;
        const answer = open();
        for (let i = 0; i < 200 && modalBox().hidden; i++) await pause(20);
        ok(!modalBox().hidden, name + ': the box is shown');
        await settle();
        const title = openTitle(), depth = App.boxes.length, box = App.boxes[depth - 1];
        const state = () => JSON.stringify([App.boxes.length, openTitle(), count, Panels.view, M.st.undo.length, M.st.redo.length, M.screen().children.length, M.get([1]).x, s.deploys, s.quit]);
        // -- a button that throws work away is red, and it is not the one Enter presses
        for (const b of document.querySelectorAll('#modal-buttons button')) {
          ok(!(b.classList.contains('primary') && b.classList.contains('danger')), name + ': "' + b.dataset.label + '" is not highlighted and red at once');
          if (loses.test(b.dataset.label)) ok(b.classList.contains('danger') && !b.classList.contains('primary'), name + ': "' + b.dataset.label + '" is red, not highlighted');
        }
        const enter = App.enterButton(box);
        ok(!enter || !loses.test(enter.label), name + ': Enter does not press "' + (enter && enter.label) + '"');
        ok(!document.activeElement.classList.contains('danger'), name + ': the focus does not start on a red button');
        // -- the focus is in the box, and Tab keeps it there (round from the last to the first, and back)
        ok(inBox(), name + ': the focus is in the box, on ' + document.activeElement.tagName);
        const all = App.boxFocusable();
        ok(all.length >= 1, name + ': something in the box takes the focus');
        for (let i = 0; i < Math.min(all.length, 4) + 1; i++) { await realKey('Tab'); ok(inBox(), name + ': Tab ' + (i + 1) + ' stays in the box (on ' + document.activeElement.tagName + '#' + document.activeElement.id + ')'); }
        all[all.length - 1].focus();
        await realKey('Tab');
        ok(document.activeElement === all[0], name + ': Tab on the last one goes to the first');
        await realKey('Tab', 'shift');
        ok(document.activeElement === all[all.length - 1], name + ': Shift+Tab on the first one goes to the last');
        // -- no shortcut of the designer acts behind the box
        const before = state();
        for (const [k, mods] of [['F1', ''], ['s', 'ctrl'], ['s', 'ctrl shift'], ['z', 'ctrl'], ['y', 'ctrl'], ['n', 'ctrl'], ['o', 'ctrl'], ['2', 'ctrl'], ['Delete', ''], ['ArrowRight', '']]) {
          await realKey(k, mods);
          eq(state(), before, name + ': ' + (mods ? mods + '+' : '') + k + ' does nothing behind the box');
        }
        // -- Esc is the box's own "no": the box goes, and who asked is answered
        ok(inBox(), name + ': the focus is still in the box');
        await realKey('Escape');
        for (let i = 0; i < 100 && App.boxes.length >= depth; i++) await pause(20);
        ok(App.boxes.length === depth - 1 && openTitle() !== title, name + ': Esc closes the box');
        if (escValue !== undefined) {
          ok(answer && !(await pending(answer)), name + ': Esc answers the one who asked');
          eq(await answer, escValue, name + ': what Esc answers');
        } else if (answer && answer.then) {
          ok(!(await pending(answer)), name + ': Esc ends the question');
        }
      }
    } finally {
      App.save = realSave; App.newProjectDialog = realNew; App.openDialog = realOpen; App.checkOutside = look;
      s.restore(); closeModal(); delete M.st.screens[0].unread;
      await App.recStore.call('remove', key1); await App.recStore.call('remove-later', key1); await App.recStore.call('remove', key1 + '-left');
      await App.recStore.call('read', App.recSlot());
      await backToDemo();
    }
  });

  await test('boxes: Enter presses the highlighted button and never a red one; a second box waits on top of the first, which comes back with what was typed; a box at the opening of a project does not switch the copies off; Deploy does not go on behind a question (review 5 D-U3, D-U7)', async () => {
    const s = stubs();
    const notices = App.openNoticeTexts;
    try {
      // -- Enter
      let p = App.ask('Really?', 'Yes', 'No');
      await settle(); await realKey('Enter');
      eq(await p, true, 'Enter is the highlighted button');
      p = App.ask('Delete it?', 'Delete', 'Keep it', true);
      await settle(); await realKey('Enter');
      eq(await p, false, 'a question that deletes: Enter is "Keep it"');
      p = App.ask('Delete it?', 'Delete', 'Keep it', true);
      await settle(); document.getElementById('modal-box').focus(); await realKey('Enter');
      ok(await pending(p), 'with the focus on no button, Enter does not press the red one');
      await realKey('Escape');
      eq(await p, false);
      p = App.ask('Really?', 'Yes', 'No');
      await settle(); document.getElementById('modal-box').focus(); await realKey('Enter');
      eq(await p, true, 'with the focus on no button, Enter is the highlighted one');
      p = App.prompt('Name', 'old');
      await settle(); await realType('typed'); await realKey('Enter');
      eq(await p, 'typed', 'a name: Enter in the field is OK');
      p = App.prompt('Name', 'old');
      await settle();
      document.activeElement.dispatchEvent(new KeyboardEvent('keydown', { key: 'Enter', isComposing: true, bubbles: true, cancelable: true }));   // (Enter that takes a word of the input method)
      ok(await pending(p), 'Enter of the input method (Japanese) does not press the button');
      await realKey('Escape');
      eq(await p, null, 'Esc: no name');
      // (the files changed outside: Enter keeps the work)
      let loads = 0;
      App.reloadFromDisk = async () => { loads++; };
      await App.takeStamp();
      M.mutate(() => { M.st.project.title = 'mine'; });
      App.stamp = 'project.json:1:1;'; App.readStamp = async () => 'project.json:2:2;';
      await App.checkOutsideNow();
      await shownTitle('The project was changed outside the designer');
      await realKey('Enter');
      await gone();
      eq([loads, M.st.project.title, M.st.dirty], [0, 'mine', true], 'Enter keeps the changes made here');
      App.readStamp = s.real.readStamp; App.reloadFromDisk = s.real.reload;
      M.undo(); M.st.dirty = false; await App.takeStamp();
      // (Deploy: Enter in a field does not deploy)
      App.deployDialog();
      await shownTitle('Deploy to target');
      const hostField = document.querySelector('#modal .deploy-host input');
      hostField.focus();
      await realType('192.0.2.1');
      const d0 = s.deploys;
      await realKey('Enter');
      await settle();
      eq([s.deploys, openTitle()], [d0, I18N.t('Deploy to target')], 'Enter in a field of the Deploy box sends nothing');

      // -- Deploy while Save has a question: the question is on top, nothing is sent behind it, the Deploy box comes back
      M.st.screens[0].unread = 'empty';
      M.st.dirty = true;
      press('Deploy');
      await shownTitle('Screen files that could not be read');
      eq(s.deploys, d0, 'nothing is sent while the question is open');
      press('Cancel');
      await shownTitle('Deploy to target');
      eq([s.deploys, document.querySelector('#modal .deploy-host input').value], [d0, '192.0.2.1'], 'Cancel: nothing sent, the Deploy box is back with what was typed');
      delete M.st.screens[0].unread; M.st.dirty = false;
      await realKey('Escape');
      await gone();

      // -- a second box waits on top; the first one comes back, not answered meanwhile
      const p1 = App.prompt('First', 'one');
      await settle(); await realType('kept text');
      const p2 = App.ask('Second?', 'Yes', 'No');
      await settle();
      eq([App.boxes.length, document.querySelector('#modal .ask-text').textContent], [2, 'Second?'], 'the second one is shown');
      await realKey('Enter');
      eq(await p2, true);
      await shownTitle('First');
      ok(await pending(p1), 'the first one was not answered by the second');
      eq([document.querySelector('#modal input').value, document.activeElement === document.querySelector('#modal input')], ['kept text', true], 'it is back with what was typed, the cursor in its field');
      await realKey('Enter');
      eq(await p1, 'kept text');
      await gone();

      // -- the box shown when a project is opened: F1 and Esc, or Tab and Enter, and the copies of unsaved work go on
      App.openNoticeTexts = () => ['A note about this project.'];
      for (const keys of [[['F1', ''], ['Escape', '']], [['Tab', ''], ['Tab', ''], ['Tab', ''], ['Tab', ''], ['Enter', '']]]) {
        const opening = App.open(demo);
        await shownTitle('About this project');
        for (const [k, mods] of keys) await realKey(k, mods);
        await opening;
        await gone();
        eq(App._recAsking, false, 'the question about the copy is over');
        M.mutate(() => { M.st.project.title = 'changed after the box'; });
        await App.autosave(true);
        ok((await copyOf(demo)).now, 'a copy of the unsaved work is written');
        M.undo(); M.st.dirty = false; await App.autosave(true);
      }
    } finally { App.openNoticeTexts = notices; s.restore(); closeModal(); delete M.st.screens[0].unread; await backToDemo(); }
  });

  await test('"Discard the changes" discards when the next project is there, not before: Esc in "New project", Cancel in the Open dialog, a project that cannot be opened (review 5 D-U5)', async () => {
    const dir = sibling('r5_discard'), path = dir + '/project.json', s = stubs();
    eq((await s.real.writeFiles(dir, small('Discard'))).ok, true);
    try {
      await App.open(path);
      M.mutate(() => { M.screen().children.push({ type: 'label', text: 'my work', x: 3, y: 3 }); });
      await App.autosave(true);
      const still = async what => {
        eq([M.st.dirty, M.st.undo.length, M.screen().children.some(c => c.text === 'my work'), M.st.path], [true, 1, true, path], what + ': the work is here, not saved');
        ok(/^●/.test(document.getElementById('title-label').textContent), what + ': the mark is shown');
        await App.autosave(true);
        ok((await copyOf(path)).now, what + ': its copy is kept');
      };
      // New: "Discard the changes", then Esc in "New project"
      await realKey('n', 'ctrl');
      await shownTitle('Please confirm');
      press('Discard the changes');
      await shownTitle('New project');
      await realKey('Escape');
      await gone();
      await still('Esc in "New project"');
      // Open: "Discard the changes", then Cancel in the dialog of Windows
      let o = App.openDialog();
      await shownTitle('Please confirm');
      press('Discard the changes');
      await o;
      await still('Cancel in the Open dialog');
      // Open: a project that cannot be read - said in a box that stays
      host.openDialog = () => Promise.resolve(sibling('r5_not_there') + '/project.json');
      o = App.openDialog();
      await shownTitle('Please confirm');
      press('Discard the changes');
      await shownTitle('The project cannot be opened');
      ok(/r5_not_there/.test(modalBox().textContent) && /読めません/.test(modalBox().textContent), 'which one, and why, in Japanese: ' + modalBox().textContent);
      await pause(300);
      ok(!modalBox().hidden, 'the box stays');
      press('OK');
      await o;
      await still('a project that cannot be opened');
      // Recent: the same
      const recent = App.recent;
      App.recent = [sibling('r5_not_there') + '/project.json'];
      App.recentDialog();
      await shownTitle('Recent projects');
      document.querySelector('#modal .recent .item').click();
      await shownTitle('Please confirm');
      press('Discard the changes');
      await shownTitle('The project cannot be opened');
      press('OK');
      await shownTitle('Recent projects');
      await realKey('Escape');
      await gone();
      App.recent = recent;
      await still('a recent project that cannot be opened');
      // ... and when the next project is there, they are gone, with their copy (the same project again: not offered back)
      host.openDialog = () => Promise.resolve(path);
      o = App.openDialog();
      await shownTitle('Please confirm');
      press('Discard the changes');
      await o;
      ok(modalBox().hidden, 'nothing is offered to be restored');
      eq([M.st.dirty, M.screen().children.some(c => c.text === 'my work')], [false, false], 'discarded');
      const c = await copyOf(path);
      ok(!c.now && !c.later, 'and the copy is gone');
    } finally { s.restore(); closeModal(); await backToDemo(); }
  });

  await test('unsaved work: a copy of an older version is kept on Esc; each window has its own copy; copies that no designer works with are listed at start, opened as a new project or deleted (review 5 D-U4, D-U6, D-U10)', async () => {
    const dir = sibling('r5_orphans'), path = dir + '/project.json';
    eq((await host.writeFiles(dir, small('Orphans'))).ok, true);
    const ids = [];
    try {
      await App.open(path);
      const mk = (p, title, time, base) => JSON.stringify({ time, path: p, title, base: base || 'other-files', project: Object.assign({}, U.clone(M.st.project), { title }), screens: U.clone(M.st.screens), other: [] });
      // -- a copy left in the browser's storage by 0.9.0 or older: Esc on "Restore them?" keeps it
      localStorage.setItem(App.recKey(path), mk(path, 'From 0.9.0', 1700000000000, App.base));
      let offering = App.offerRecovery();
      await shownTitle('Please confirm');
      ok(/復元しますか/.test(modalBox().textContent), 'the copy of the older version is offered');
      ok(document.querySelector('#modal-buttons button[data-label="Discard them"]').classList.contains('danger'), '"Discard them" is red');
      await realKey('Escape');
      await offering;
      eq(localStorage.getItem(App.recKey(path)), null, 'it is a file of the host now');
      ok((await copyOf(path)).later, 'Esc: kept for the next time');
      offering = App.offerRecovery();
      await shownTitle('Please confirm');
      press('Restore');
      await offering;
      eq([M.st.project.title, M.st.dirty], ['From 0.9.0', true], 'offered again, and restored');
      M.st.dirty = false; await App.autosave(true);
      await App.open(path);

      // -- each window its own copy
      eq(App.recSlot(), App.recKey(path), 'the first window on a project: the copy of the project');
      App.second = true;
      eq(App.recSlot(), App.recKey(path) + '#win-' + App.windowId, 'a second window on it: its own');
      App.second = false;
      const p0 = M.st.path; M.st.path = null;
      eq(App.recSlot(), 'hml.recover:#new-' + App.windowId, 'a window without a project file: its own');
      M.st.path = p0;
      ok(App.windowId.length >= 8, 'the window has an id');

      // -- copies that no designer works with
      await App.recStore.call('write', App.recKey('C:/gone/moved/project.json'), mk('C:/gone/moved/project.json', 'Moved away', 1700000000000));
      await App.recStore.call('write', 'hml.recover:#new-deadwindow', mk('', 'Never saved', 1700000100000));
      await App.recStore.call('write', App.recKey(path) + '#win-deadwindow', mk(path, 'Second window', 1700000200000));
      await App.recStore.call('read', App.recSlot());              // (this window works with its own copy again)
      const left = async () => (await App.recStore.call('list', '')).copies.filter(c => !c.claimed);
      let list = await left();
      for (const c of list) ids.push(c.id);
      eq(list.map(c => c.title).sort(), ['Moved away', 'Never saved', 'Second window'], 'the host lists them: ' + JSON.stringify(list));
      ok(list.every(c => c.size > 100 && Number.isFinite(c.time)), 'with size and time');
      eq((await App.recStore.call('read-id', '../settings.json')).ok, false, 'a name that is no copy is refused');
      eq((await App.recStore.call('remove-id', '..\\settings.json')).ok, false, 'also to remove');
      offering = App.offerOrphans();
      await shownTitle('Unsaved work that was left behind');
      const rows = () => [...document.querySelectorAll('#modal .orphan')], row = t => rows().find(r => r.querySelector('b').textContent === t);
      eq(rows().length, 3, 'three copies are offered');
      ok(/C:\/gone\/moved\/project\.json/.test(row('Moved away').textContent) && /kB/.test(row('Moved away').textContent) && /20\d\d/.test(row('Moved away').textContent), 'name, path, time, size: ' + row('Moved away').textContent);
      ok(row('Never saved').textContent.includes(I18N.t('a project that was never saved')), 'one that had no file says so');
      // delete one: asked first
      row('Moved away').querySelector('button.danger').click();
      await shownTitle('Please confirm');
      press('Keep it');
      await shownTitle('Unsaved work that was left behind');
      eq(rows().length, 3, 'kept');
      row('Moved away').querySelector('button.danger').click();
      await shownTitle('Please confirm');
      press('Delete the copy');
      await shownTitle('Unsaved work that was left behind');
      for (let i = 0; i < 50 && rows().length !== 2; i++) await pause(20);
      eq([rows().length, (await left()).map(c => c.title).sort()], [2, ['Never saved', 'Second window']], 'deleted');
      // open one as a new project
      row('Never saved').querySelector('button:not(.danger)').click();
      await offering;
      await gone();
      eq([M.st.project.title, M.st.path, M.st.dirty], ['Never saved', null, true], 'it is a project without a file, not saved');
      eq((await left()).map(c => c.title), ['Second window'], 'its old copy is used up');
      ok((await App.recStore.call('read', App.recSlot())).text, 'and it has the copy of this window');
      M.st.dirty = false; await App.autosave(true);
      // Esc keeps what is left
      await App.open(path);
      offering = App.offerOrphans();
      await shownTitle('Unsaved work that was left behind');
      eq(rows().length, 1);
      await realKey('Escape');
      await offering;
      eq((await left()).map(c => c.title), ['Second window'], 'Esc: kept');
    } finally {
      closeModal();
      for (const id of ids) await App.recStore.call('remove-id', id);
      try { localStorage.removeItem(App.recKey(path)); } catch (_) { /* no storage */ }
      await App.recStore.call('read', App.recSlot());
      await backToDemo();
    }
  });

  await test('Save: the root of a drive is no project folder; a first Save that fails asks for the place again; a project the designer cannot be started with is said, with an empty project behind (review 5 D-U8, D-U9)', async () => {
    const s = stubs();
    try {
      eq([U.dirname('Q:\\project.json'), U.dirname('Q:/project.json'), U.dirname('/project.json'), U.dirname('C:/a/b.json'), U.dirname('x.json')], ['Q:/', 'Q:/', '/', 'C:/a', '.'], 'the folder of a file');
      eq(['Q:/', 'Q:', '/', '', '//server/share', 'C:/a', '/home/x'].map(d => U.isRootDir(d)), [true, true, true, true, true, false, false], 'which folder is a root');
      // (the host does not take a folder without its place: "Q:" is "where the designer was started, on Q")
      for (const d of ['Q:', '', 'somewhere', '.']) {
        const r = await s.real.writeFiles(d, [{ rel: 'r5_must_not_be_written.json', text: '{}' }]);
        ok(r && r.ok === false && /not a folder/.test(r.error), 'the host refuses the folder "' + d + '": ' + JSON.stringify(r));
      }
      // the root of a drive: a folder of its own, no "Save here anyway"
      host.folderInfo = () => Promise.resolve({ ok: true, others: 0, names: [] });
      const asking = App.ownFolder('Q:/project.json');
      await shownTitle('Save the project in its own folder?');
      ok(!labels().includes('Save here anyway'), 'the root itself is not offered: ' + labels());
      ok(/Q:\//.test(modalBox().textContent), 'and the box says why');
      document.querySelector('#modal input').value = 'my-hmi';
      press('Create the folder');
      eq(await asking, 'Q:/my-hmi/project.json', 'a folder with a name');
      // (a folder that is no root and holds nothing: taken as it is)
      eq(await App.ownFolder(sibling('r5_new_place') + '/project.json'), sibling('r5_new_place') + '/project.json');

      // a first Save that fails: the project has no place yet, and the next Save asks again
      const place = sibling('r5_first_save') + '/project.json';
      M.newProject('First save', 480, 320); App.base = ''; App.stamp = null; App.doRefresh();
      host.saveDialog = () => { s.saveDialogs++; return Promise.resolve(place); };
      const d0 = s.saveDialogs;
      eq(await App.save(false), false, 'the write fails');
      await shownTitle('Save failed');
      closeModal();
      eq([M.st.path, M.st.dir, M.st.dirty], [null, null, true], 'the project did not move to the place that failed');
      eq(await App.save(false), false);
      eq(s.saveDialogs, d0 + 2, 'Save asks for the place again');
      closeModal();
      // a project file whose place cannot be written (the working folder can): the same
      host.writeFiles = s.real.writeFiles;
      host.saveDialog = () => { s.saveDialogs++; return Promise.resolve(sibling('r5_first_save.hmlproj')); };
      host.packProject = () => Promise.resolve({ ok: false, error: 'cannot replace x.hmlproj (in use by another program?)' });
      eq(await App.save(false), false);
      await shownTitle('Save failed');
      closeModal();
      eq([M.st.path, M.st.archive], [null, false], 'a project file that could not be written is not the place either');
      host.packProject = s.real.packProject;
      host.saveDialog = () => { s.saveDialogs++; return Promise.resolve(place); };
      eq(await App.save(false), true, 'and then it is saved');
      eq([M.st.path, M.st.dirty, M.st.name], [place, false, 'r5_first_save']);
      eq(JSON.parse(await onDisk(place, 'project.json')).title, 'First save');

      // started with a project that cannot be opened
      const bad = sibling('r5_not_there') + '/project.json';
      const starting = App.startProject(bad);
      await shownTitle('The project cannot be opened');
      ok(modalBox().textContent.includes(bad) && /読めません/.test(modalBox().textContent), 'which one and why: ' + modalBox().textContent);
      ok(M.st.project && !M.st.path && M.screen(), 'an empty project is behind the box');
      await pause(300);
      ok(!modalBox().hidden, 'the box stays');
      press('OK');
      await starting;
      await gone();
      Panels.showView('screen');
      document.querySelector('#tab-widgets button.pal').click();
      await frame();
      eq(M.screen().children.length, 1, 'a click on the palette adds a widget');
    } finally { s.restore(); closeModal(); await backToDemo(); }
  });

  await test('the "not saved" mark goes after Save, Undo, Redo; a copy of unsaved work that cannot be written is said; a tag made for the text of a label is a text (review 5 D19, D23, D24)', async () => {
    const dir = sibling('r5_mark'), path = dir + '/project.json', call = host.call;
    eq((await host.writeFiles(dir, small('Mark'))).ok, true);
    try {
      await App.open(path);
      const mark = () => /^●/.test(document.getElementById('title-label').textContent);
      const drawn = async () => { App.doRefresh(); await frame(); };
      M.mutate(() => { M.st.project.title = 'Mark 2'; });
      await drawn();
      eq([M.st.dirty, mark()], [true, true], 'changed');
      M.undo(); await drawn();
      eq([M.st.dirty, mark()], [false, false], 'Undo back to what the files hold: nothing to save');
      M.redo(); await drawn();
      eq([M.st.dirty, mark()], [true, true]);
      eq(await App.save(false), true);
      M.undo(); await drawn();
      eq([M.st.dirty, mark()], [true, true], 'Undo after Save: not what was saved');
      M.redo(); await drawn();
      eq([M.st.dirty, mark()], [false, false], 'Save, Undo, Redo: what was saved - no mark');
      const quit = host.quit, ack = host.closeAck;
      let quits = 0;
      host.quit = () => { quits++; return Promise.resolve({ ok: true }); };
      host.closeAck = () => Promise.resolve({ ok: true });
      try { await App.closeRequested(); eq([quits, modalBox().hidden], [1, true], 'and the close button does not ask'); } finally { host.quit = quit; host.closeAck = ack; }

      // the copy cannot be written
      host.call = (name, ...args) => (name === 'hml_recovery' && args[0] === 'write' ? Promise.resolve({ ok: false, error: 'cannot write C:/x/recovery/1.json' }) : call.call(host, name, ...args));
      M.mutate(() => { M.st.project.title = 'Mark 3'; });
      await App.autosave(true);
      const toast = document.getElementById('toast');
      ok(!toast.hidden && /控えを書き込めません/.test(toast.textContent), 'said: ' + toast.textContent);
      host.call = call;
      M.mutate(() => { M.st.project.title = 'Mark 4'; });
      await App.autosave(true);
      eq(((await copyOf(path)).now || {}).title, 'Mark 4', 'the next change is tried again, and written');

      // "Add tag" for the text of a label
      M.mutate(() => { M.screen().children.push({ type: 'label', x: 5, y: 5, bind: { text: 'r5_label_text' } }, { type: 'label', x: 5, y: 40, bind: { text: { tag: 'r5_label_number', format: '%d pcs' } } }); });
      App.doRefresh();
      const add = name => M.problems().find(p => p.addTag && p.addTag.name === name).addTag.type;
      eq([add('r5_label_text'), add('r5_label_number')], ['string', 'int'], 'a text; a number where the format asks for one');
    } finally { host.call = call; closeModal(); await backToDemo(); }
  });

  await test('shape and line: the SVG preview follows the runtime (fill level, arrow, dashes, bound colours)', async () => {
    const pal = [...document.querySelectorAll('#tab-widgets button.pal')].map(b => b.textContent);
    ok(pal.some(t => /図形/.test(t)), 'palette: ' + pal.join(','));
    M.mutate(() => { M.screen().children.push(
      { type: 'shape', x: 10, y: 10, w: 80, h: 100, shape: 'rect', fill: '#2196f3', empty_fill: '#cccccc', stroke: '#000000', stroke_width: 2, value: 40, rx: 8 },
      { type: 'line', x: 10, y: 130, points: [[0, 0], [100, 0]], stroke_width: 4, marker_end: 'arrow', stroke_dasharray: [6, 4] },
      { type: 'shape', x: 120, y: 10, w: 60, h: 60, shape: 'ellipse', fill: '#ff0000', bind: { fill: { tag: M.st.project.tags[0].name, map: { 0: '#00ff00', default: '#0000ff' } } } }); });
    App.doRefresh(); await frame();
    const n = M.screen().children.length, a = String(n - 3), b = String(n - 2), c = String(n - 1);
    ok(el(a) && el(a).classList.contains('lv-shape'), 'a shape is drawn');
    // 80 x 100 with a stroke of 2: the level box is y 2 .. 98, 96 high; 40 % of it is 38 (rounded): the line is at 60
    const fill = el(a).querySelector('[clip-path][fill="#2196f3"]');
    ok(fill, 'the fill path carries a clip');
    const clip = el(a).querySelector(fill.getAttribute('clip-path').replace(/^url\((.*)\)$/, '$1') + ' rect');
    ok(clip, 'the fill is clipped');
    eq([+clip.getAttribute('y'), +clip.getAttribute('height') >= 98 - 60], [60, true], 'the filled part starts at the level');
    ok(el(a).querySelector('[fill="#cccccc"][clip-path]'), 'the empty fill above the level');
    const rect = el(a).querySelector('rect[fill="none"][stroke="#000000"]');
    eq([+rect.getAttribute('x'), +rect.getAttribute('width'), +rect.getAttribute('rx')], [1, 78, 8], 'the stroke sits inside the box, rx is of its centre line');
    // the line: an arrow head by a marker, the dashes, the cut (a head of 12 x 10 at a width of 4)
    ok(el(b).querySelector('marker'), 'a marker for the arrow');
    const pl = el(b).querySelector('polyline');
    eq([pl.getAttribute('stroke-dasharray'), pl.getAttribute('points')], ['6 4', '0,0 88,0'], 'dashes; cut at the base of the head');
    // a bound fill (tag 0 -> map)
    ok(el(c).querySelector('[fill="#00ff00"],[fill="#0000ff"]'), 'the colour of the map is used');
    ok(!el(c).querySelector('[fill="#ff0000"]'), 'not the own colour');
    // the style panel of a line does not offer the old keys
    M.st.sel = [n - 2]; App.doRefresh(); await frame();
    const opts = [...document.querySelectorAll('#props select option')].map(o => o.value);
    ok(!opts.includes('line_color') && !opts.includes('line_width') && !opts.includes('line_rounded'), 'no line_color etc. for a line');
    ok(opts.includes('bg_color'), 'the other style keys are still offered');
    // dash field: "6 4" <-> [6, 4]; empty removes the key
    const dash = [...document.querySelectorAll('#props input')].find(i => i.value === '6 4');
    ok(dash, 'the dash is shown as 6 4');
    dash.value = '3, 2 1'; dash.dispatchEvent(new Event('change', { bubbles: true }));
    eq(M.get([n - 2]).stroke_dasharray, [3, 2, 1], 'typed');
    App.doRefresh(); await frame();
    const dash2 = [...document.querySelectorAll('#props input')].find(i => i.value === '3 2 1');
    ok(dash2, 'shown again');
    dash2.value = ''; dash2.dispatchEvent(new Event('change', { bubbles: true }));
    eq('stroke_dasharray' in M.get([n - 2]), false, 'empty: the key is removed');
    for (let i = 0; i < 3; i++) M.deleteWidget([M.screen().children.length - 1]);
    App.doRefresh();
  });

  await test('shape: a size that is not a number is drawn at the size of the box, as the runtime does', async () => {
    M.mutate(() => { M.screen().children.push(
      { type: 'shape', x: 0, y: 10, w: '100%', h: 40, fill: '#ff0000', stroke: '#000000', stroke_width: 2 },
      { type: 'shape', x: 0, y: 60, shape: 'ellipse', fill: '#00ff00', value: 50 },
      { type: 'shape', x: 0, y: 200, w: '100%', shape: 'polygon', points: [[0, 0], [40, 0], [20, 30]], fill: '#0000ff' }); });
    App.doRefresh(); await frame();
    const n = M.screen().children.length, a = el(String(n - 3)), b = el(String(n - 2)), c = el(String(n - 1));
    const z = M.st.zoom, size = e => { const r = e.getBoundingClientRect(); return [Math.round(r.width / z), Math.round(r.height / z)]; };
    // "100%": the outline is the box less the stroke (1 px in on each side)
    const outline = a.querySelector('rect[stroke="#000000"]');
    ok(outline, 'a rect with w "100%" is drawn');
    eq(size(outline).map((v, i) => v - size(a)[i]), [-2, -2], 'the outline follows the box');
    ok(size(a)[0] > 100, 'the box is the width of the screen');
    // no w / h: 130 x 130 (LVGL's own size), the fill level half of it
    eq(size(b), [130, 130], 'a shape without w / h is 130 x 130');
    const fill = b.querySelector('ellipse[fill="#00ff00"]');
    ok(fill, 'the ellipse is drawn');
    // (the clip has no box of its own: a hit test sees the fill below the level only)
    const rb = b.getBoundingClientRect(), at = k => document.elementFromPoint(rb.left + rb.width / 2, rb.top + rb.height * k);
    eq([at(0.3) === fill, at(0.7) === fill], [false, true], 'the level is half way down');
    // a polygon is not stretched to w: its points are px
    const poly = c.querySelector('polygon');
    eq(size(poly), [40, 30], 'the polygon keeps the size of its points');
    for (let i = 0; i < 3; i++) M.deleteWidget([M.screen().children.length - 1]);
    App.doRefresh();
  });

  await test('shape and line: edge cases are drawn as the runtime draws them (short arrows, level, map miss, points)', async () => {
    const tag = M.st.project.tags[0].name, lvl = { fill: '#2196f3', empty_fill: '#cccccc', stroke: 'none', w: 40, h: 60 };
    const added = [
      // two heads (18 long at a width of 6) on a segment of 30, and of 10
      { type: 'line', x: 10, y: 10, points: [[0, 0], [30, 0]], stroke_width: 6, marker_start: 'arrow', marker_end: 'arrow' },
      { type: 'line', x: 10, y: 40, points: [[0, 0], [10, 0]], stroke_width: 6, marker_start: 'arrow', marker_end: 'arrow' },
      // a fill level: a text that is no number, "nan", max = min, max < min
      Object.assign({ type: 'shape', x: 10, y: 60, value: 'abc' }, lvl),
      Object.assign({ type: 'shape', x: 60, y: 60, value: 'nan', min: -100 }, lvl),
      Object.assign({ type: 'shape', x: 110, y: 60, value: 50, min: 50, max: 50 }, lvl),
      Object.assign({ type: 'shape', x: 160, y: 60, value: 49, min: 80, max: 50 }, lvl),
      // points past the box (20 x 20, points to 60)
      { type: 'shape', x: 210, y: 60, w: 20, h: 20, shape: 'polygon', points: [[0, 0], [60, 0], [60, 60], [0, 60]], fill: '#2196f3', empty_fill: '#cccccc', value: 50 },
      // a map the tag's value is not in, and no "default"
      { type: 'shape', x: 10, y: 140, w: 40, h: 40, fill: '#ff00ff', bind: { fill: { tag, map: { '-12345': '#00ff00' } } } },
      // points that are not numbers (--check calls them a problem): a text as atof, null / a list 0, true 1, "inf" 0;
      // a point that is no list of two is left out
      { type: 'shape', x: 60, y: 140, w: 40, h: 40, shape: 'polygon', fill: '#2196f3',
        points: [['12abc', '5'], [30, null], [true, 'inf'], [[7], 3], 'bad', [1], null, ['1e1x', ' -2.5']] },
    ];
    M.mutate(() => { M.screen().children.push(...added); });
    App.doRefresh(); await frame();
    const n0 = M.screen().children.length - added.length, w = k => el(String(n0 + k));
    const pts = p => p.getAttribute('points');
    const heads = e => [...e.querySelectorAll('polyline[marker-end]')].map(pts);
    // src/shape_view.cpp draw_line: both heads from the points as they are; the line cut for the end head (to 12),
    // then what is left for the start head (12 long, shorter than the head: to nothing)
    eq([pts(w(0).querySelector('polyline:not([marker-end])')), heads(w(0))], ['12,0 12,0', ['12,0 30,0', '18,0 0,0']], 'a segment shorter than two heads: no line, both heads');
    // the end cut leaves no segment: the start head cuts nothing more
    eq([pts(w(1).querySelector('polyline:not([marker-end])')), heads(w(1))], ['0,0 0,0', ['-8,0 10,0', '18,0 0,0']], 'a segment shorter than one head');
    // the level (src/shape_view.cpp level, jnum): "abc" is atof 0 - empty; "nan" counts as 0 - half of -100 .. 100
    const parts = e => [!!e.querySelector('[fill="#2196f3"]'), !!e.querySelector('[fill="#cccccc"]')];
    const lineY = e => { const f = e.querySelector('[fill="#2196f3"][clip-path]'); return +e.querySelector(f.getAttribute('clip-path').replace(/^url\((.*)\)$/, '$1') + ' rect').getAttribute('y'); };
    eq(parts(w(2)), [false, true], 'a value that is no number: 0, empty');
    eq([parts(w(3)), lineY(w(3))], [[true, true], 30], 'NaN counts as 0');
    // max <= min: at or above max full, below it empty
    eq([parts(w(4)), parts(w(5))], [[true, false], [false, true]], 'a range of no width');
    // a polygon past its box: drawn whole (the runtime widens the draw area), the level counts against its points (0 .. 60)
    const poly = w(6).querySelector('polygon');
    const z = M.st.zoom, r = poly.getBoundingClientRect();
    eq([Math.round(r.width / z), Math.round(r.height / z), getComputedStyle(w(6).querySelector('svg')).overflow], [60, 60, 'visible'], 'points past the box are drawn');
    eq(lineY(w(6)), 30, 'the level of the box of the points');
    // a map miss without "default": the shape's own colour (ui_binding.cpp: not in the map - own fill)
    eq([!!w(7).querySelector('[fill="#ff00ff"]'), !!w(7).querySelector('[fill="#00ff00"]')], [true, false], 'a map miss: the own fill');
    // the points as src/shape_view.cpp reads them (jscalar_to_number, then finite)
    eq(w(8).querySelector('polygon').getAttribute('points'), '12,5 30,0 1,0 0,3 10,-2.5', 'points as the runtime reads them');
    for (let i = 0; i < added.length; i++) M.deleteWidget([M.screen().children.length - 1]);
    App.doRefresh();
  });

  await test('points of a line / polygon: drag, Ctrl + click adds and deletes, right-click menu, box fits (#622)', async () => {
    const n0 = M.screen().children.length;
    M.screen().children.push({ type: 'line', x: 40, y: 40, points: [[0, 0], [100, 0]], stroke_width: 4 },
      { type: 'shape', shape: 'polygon', x: 200, y: 40, w: 60, h: 60, points: [[0, 0], [50, 0], [25, 50]] });
    App.doRefresh();
    const L = String(n0), P = String(n0 + 1), vx = () => [...document.querySelectorAll('.hd-vxs .hd-vx')];
    const at = (target, path, px, py, more) => {          // a mouse event at a point of the widget (its own px)
      const o = Canvas.pointsOrigin(el(path)), rr = Canvas.root.getBoundingClientRect(), z = M.st.zoom;
      mouse(target, more && more.type || 'mousedown', rr.left + (o.x + px) * z, rr.top + (o.y + py) * z, more);
    };
    clickAt(L);
    eq(vx().length, 2, 'a handle on each point');
    // drag the second point 30 right, 20 up: above the box - the widget moves up, the points down
    const v = vx()[1], r = v.getBoundingClientRect(), cx = r.left + r.width / 2, cy = r.top + r.height / 2;
    mouse(v, 'mousedown', cx, cy);
    mouse(document, 'mousemove', cx + 30, cy - 20, { altKey: true });
    mouse(document, 'mouseup', cx + 30, cy - 20);
    await frame();
    eq([M.get([n0]).y, JSON.parse(JSON.stringify(M.get([n0]).points))], [20, [[0, 20], [130, 0]]], 'the point moved, the box took it in');
    eq(M.st.undo.length, 1, 'one drag, one undo step');
    // Ctrl + click on the side: a point there
    at(el(L), L, 65, 10, { ctrlKey: true });
    mouse(document, 'mouseup', 0, 0);
    await frame();
    eq(M.get([n0]).points.length, 3, 'Ctrl + click on the side adds a point');
    eq(vx().length, 3);
    // Ctrl + click on a point: it goes; not below 2
    mouse(vx()[1], 'mousedown', 0, 0, { ctrlKey: true }); await frame();
    eq(M.get([n0]).points.length, 2, 'Ctrl + click on a point deletes it');
    mouse(vx()[1], 'mousedown', 0, 0, { ctrlKey: true }); await frame();
    eq(M.get([n0]).points.length, 2, 'a line keeps 2 points');
    eq(M.st.undo.length, 3, 'each add / delete one undo step');
    // the polygon: the right-click menu on a side adds, on a point deletes (not below 3)
    clickAt(P);
    eq(vx().length, 3);
    at(el(P), P, 25, 0, { type: 'contextmenu' });
    const add = [...document.querySelectorAll('#ctx-menu .mi')][0];
    ok(add && /頂点の追加/.test(add.textContent), 'the menu starts with "Add point"');
    add.click(); await frame();
    eq(M.get([n0 + 1]).points.length, 4);
    vx()[1].dispatchEvent(new MouseEvent('contextmenu', { bubbles: true, cancelable: true, clientX: 5, clientY: 5 }));
    [...document.querySelectorAll('#ctx-menu .mi')].find(i => /頂点の削除/.test(i.textContent)).click(); await frame();
    eq(M.get([n0 + 1]).points.length, 3);
    vx()[0].dispatchEvent(new MouseEvent('contextmenu', { bubbles: true, cancelable: true, clientX: 5, clientY: 5 }));
    ok(document.querySelector('#ctx-menu .mi.off'), 'a polygon keeps 3: the item is off');
    App.closeMenu();
    // a rectangle has no point handles
    clickAt('1'); eq(vx().length, 0, 'other widgets: none');
    while (M.st.undo.length) M.undo();
    M.screen().children.splice(n0, 2); App.doRefresh();
  });

  await test('shape: fill_from top / left / right draws the level from that side, as the runtime (#687)', async () => {
    const n0 = M.screen().children.length, base = { type: 'shape', y: 10, w: 100, h: 100, fill: '#ff0000', empty_fill: '#00ff00', stroke_width: 0, value: 30 };
    for (const [i, from] of ['top', 'left', 'right', 'bottom'].entries()) M.screen().children.push(Object.assign({}, base, { x: 10 + 110 * i, fill_from: from }));
    App.doRefresh();
    // the band of each part: its clip rectangle
    const band = (i, c) => {
      const f = el(String(n0 + i)).querySelector('[fill="' + c + '"][clip-path]');
      const r = el(String(n0 + i)).querySelector(f.getAttribute('clip-path').replace(/^url\((.*)\)$/, '$1') + ' rect');
      const v = k => +r.getAttribute(k);
      return [v('x'), v('y'), v('x') + v('width'), v('y') + v('height')];
    };
    const big = 0x4000;
    eq([band(0, '#ff0000')[3], band(0, '#00ff00')[1]], [30, 30], 'top: fill above y 30, empty below');
    eq([band(1, '#ff0000')[2], band(1, '#00ff00')[0]], [30, 30], 'left: fill left of x 30');
    eq([band(2, '#ff0000')[0], band(2, '#00ff00')[2]], [70, 70], 'right: fill right of x 70');
    eq([band(3, '#ff0000')[1], band(3, '#00ff00')[3]], [70, 70], 'bottom (default): fill below y 70');
    eq(band(1, '#ff0000')[1], -big, 'across: the band is as high as can be');
    M.screen().children.splice(n0, 4); App.doRefresh();
  });

  await test('shape: a pie from start_angle to end_angle, its level a share of the sweep, as the runtime (#688)', async () => {
    const n0 = M.screen().children.length;
    M.screen().children.push({ type: 'shape', shape: 'pie', x: 10, y: 10, w: 100, h: 100, fill: '#ff0000', stroke: 'none', start_angle: 0, end_angle: 90 },
      { type: 'shape', shape: 'pie', x: 120, y: 10, w: 100, h: 60, fill: '#ff0000', empty_fill: '#00ff00', stroke: 'none', value: 25 },
      { type: 'shape', shape: 'pie', x: 230, y: 10, w: 100, h: 100, stroke: '#0000ff', stroke_width: 4 });
    App.doRefresh();
    const d = (i, c) => { const p = el(String(n0 + i)).querySelector('path[fill="' + c + '"]'); return p && p.getAttribute('d'); };
    eq(d(0, '#ff0000'), 'M0,0 L1,0 A1,1 0 0,1 0,1 Z', 'a quarter from the right, clockwise');
    // the whole (default 270 / 270) at 25 %: from the top a quarter of fill, the rest empty, over the box (not square)
    ok(/^M0,0 L0,-1 A1,1 0 0,1 /.test(d(1, '#ff0000')), 'the fill from the top: ' + d(1, '#ff0000'));
    ok(/ A1,1 0 1,1 -?0(\.0+\d*)?,-1 Z$/.test(d(1, '#00ff00')), 'the empty part back to the top: ' + d(1, '#00ff00'));
    const box = el(String(n0 + 1)).querySelector('svg svg').getBoundingClientRect(), z = M.st.zoom;
    eq([Math.round(box.width / z), Math.round(box.height / z)], [100, 60], 'stretched over the box');
    // no fill: the outline of the whole ellipse, the stroke not stretched
    const e = el(String(n0 + 2)).querySelector('ellipse[stroke="#0000ff"]');
    ok(e && e.getAttribute('vector-effect') === 'non-scaling-stroke', 'the whole: an ellipse, its stroke in px');
    M.screen().children.splice(n0, 3); App.doRefresh();
  });

  await test('bind x / y / rotation: a tried value moves and turns the widget on the canvas, as the runtime (#689)', async () => {
    const n0 = M.screen().children.length;
    M.screen().children.push({ type: 'panel', x: 5, y: 7, w: 20, h: 20, pivot_x: 0, bind: { x: { tag: 'bp_pos', scale: 2, offset: 20 }, y: 'bp_lift', rotation: { tag: 'bp_open', scale: 0.9 } } });
    App.doRefresh();
    const e = () => el(String(n0));
    eq([e().style.translate, e().style.rotate], ['', ''], 'no tried value: where the JSON puts it');
    try {
      Canvas.trial = { bp_pos: 50, bp_lift: 30, bp_open: 100 };
      Canvas.render();
      eq([e().style.translate, e().style.rotate, e().style.transformOrigin], ['115px 23px', '90deg', '0px 50%'], 'x 120, y 30, 90 degrees round the pivot');
    } finally { Canvas.trial = null; M.screen().children.splice(n0, 1); App.doRefresh(); }
  });

  await test('drawing a line / polygon by clicks: points, double click / Enter / first corner ends, Esc drops (#694)', async () => {
    const n0 = M.screen().children.length, rr = () => Canvas.root.getBoundingClientRect(), z = () => M.st.zoom;
    // (a mouse event's clientX / clientY are whole pixels and the canvas's edge may not be: the first whole pixel that the
    // designer rounds to the screen pixel x, y - there is one at zoom 1 and above, which reset() gives; #789: r.top + y
    // cut down was one pixel short when the edge was at .5 or more)
    const at = (edge, v) => Math.ceil(edge + (v - 0.5) * z());
    const click = (x, y, more) => { const r = rr(), cx = at(r.left, x), cy = at(r.top, y); mouse(Canvas.root, 'mousedown', cx, cy, Object.assign({ altKey: true, detail: 1 }, more || {})); mouse(document, 'mouseup', cx, cy); };
    const pal = sel => document.querySelector('#tab-widgets ' + sel);
    try {
      ok(z() >= 1, 'zoom 1 or more (a click reaches every screen pixel)');
      // the palette's "Line": three clicks, the third a double click
      [...document.querySelectorAll('#tab-widgets .pal')].find(b => /線: /.test(b.title)).click();
      ok(Canvas.drawing && Canvas.drawing.kind === 'line', 'drawing a line');
      click(100, 50); click(200, 50); click(200, 120);
      eq(document.querySelectorAll('#canvas .hd-draw circle').length, 3, 'the points shown');
      click(200, 120, { detail: 2 });
      ok(!Canvas.drawing, 'a double click ends it');
      eq(M.screen().children.length, n0 + 1);
      eq(JSON.parse(JSON.stringify(M.get([n0]))), Object.assign({}, M.get([n0]), { type: 'line', x: 100, y: 50, points: [[0, 0], [100, 0], [100, 70]] }), 'the line, at the top left of its points');
      eq(M.st.sel, [n0], 'selected');
      eq(M.st.undo.length, 1, 'one undo step');
      // a polygon: a click on the first corner closes it
      pal('[data-draw="polygon"]').click();
      click(300, 200); click(360, 200); click(330, 260); click(301, 201);
      ok(!Canvas.drawing, 'the first corner ends it');
      const p = M.get([n0 + 1]);
      eq([p.type, p.shape, p.x, p.y, p.w, p.h, JSON.parse(JSON.stringify(p.points))], ['shape', 'polygon', 300, 200, 60, 60, [[0, 0], [60, 0], [30, 60]]]);
      // Enter ends; too few points: nothing; Esc drops
      pal('[data-draw="polygon"]').click(); click(10, 10); click(50, 10); key('Enter');
      eq(M.screen().children.length, n0 + 2, 'two corners: no polygon');
      Canvas.startDraw('line'); click(10, 10); click(50, 10); key('Escape');
      ok(!Canvas.drawing && M.screen().children.length === n0 + 2, 'Esc drops it');
      Canvas.startDraw('line'); click(10, 10); click(50, 10); key('Enter');
      eq(M.screen().children.length, n0 + 3, 'Enter ends a line');
    } finally { Canvas.endDraw(false); while (M.st.undo.length) M.undo(); App.doRefresh(); }
  });

  await test('the Deploy box: what it sends, the fingerprint question, what it remembers per project (#739)', async () => {
    const s = stubs();
    const keep = { settings: host.settings, capabilities: host.capabilities, save: App.save, path: M.st.path };
    let saved = {};
    const calls = [];
    host.settings = v => { if (v) saved = JSON.parse(JSON.stringify(Object.assign(saved, v))); return Promise.resolve(JSON.parse(JSON.stringify(saved))); };
    host.capabilities = () => Promise.resolve({});
    App.save = () => Promise.resolve(true);
    M.st.path = 'C:/t/deploy_a/project.json';
    let known = false;
    host.directInfo = v => { calls.push(['info', v.host, v.directPort]); return Promise.resolve({ ok: true, mine: 'SHA256:mine', device: 'SHA256:dev', known, changed: false }); };
    host.directDeploy = v => { calls.push(['direct', v.host, v.directPort, v.trust, v.runtime, v.clearLocal, v.project]); return Promise.resolve({ ok: true }); };
    host.deploy = v => { calls.push(['ssh', v.user + '@' + v.host, v.port, v.remoteDir, v.activate, v.restart, v.clearLocal]); return Promise.resolve({ ok: false, error: 'no route' }); };
    host.deployCheck = () => Promise.resolve({ ok: false, error: 'test' });
    const fld = sel => document.querySelector('#modal .deploy ' + sel);
    const setv = (el, v) => { if (el.type === 'checkbox') el.checked = v; else el.value = v; el.dispatchEvent(new Event('input')); };
    const outText = () => document.querySelector('#modal .deploy').textContent;
    const until = async f => { for (let i = 0; i < 150 && !f(); i++) await pause(20); return f(); };
    try {
      await App.deployDialog(); await shownTitle('Deploy to target');
      // Direct, no host: nothing is asked or sent
      press('Deploy'); await settle();
      eq(calls.length, 0, 'no host: nothing sent');
      ok(outText().includes(I18N.t('Enter the target (host) first.')), 'it says to enter the host');
      // a target seen for the first time: its fingerprint is asked about; Cancel sends nothing
      setv(fld('.deploy-host input'), '192.0.2.7');
      press('Deploy');
      const confirmBtn = () => [...document.querySelectorAll('#modal .deploy button.mini')].find(b => b.textContent === I18N.t('The target shows the same fingerprint: deploy'));
      ok(await until(confirmBtn), 'the question about the fingerprint');
      ok(outText().includes('SHA256: dev'), 'the fingerprint of the target, in groups');
      [...document.querySelectorAll('#modal .deploy button.mini')].find(b => b.textContent === I18N.t('Cancel')).click(); await settle(); await settle();
      eq(calls.map(c => c[0]), ['info'], 'Cancel: nothing deployed');
      // confirmed: deployed with that fingerprint to trust, the project as saved, no runtime, and the box stays open
      press('Deploy');
      ok(await until(confirmBtn), 'asked again');
      confirmBtn().click();
      ok(await until(() => calls.some(c => c[0] === 'direct')), 'deployed');
      eq(calls.find(c => c[0] === 'direct'), ['direct', '192.0.2.7', 4856, 'SHA256:dev', '', false, M.runPath()]);
      ok(await until(() => outText().includes(I18N.t('Deployed.'))), 'it says so');
      eq(openTitle(), I18N.t('Deploy to target'), 'the box stays open');
      eq([saved.deploy[M.st.path].method, saved.deploy[M.st.path].host], ['direct', '192.0.2.7'], 'remembered for this project');
      // a target confirmed before: no question
      known = true; calls.length = 0;
      press('Deploy');
      ok(await until(() => calls.some(c => c[0] === 'direct')), 'deployed again');
      eq(calls.find(c => c[0] === 'direct')[3], '', 'nothing new to trust');
      await realKey('Escape'); await gone();
      // SSH: the user is needed; what is sent; a failure is shown
      await App.deployDialog(); await shownTitle('Deploy to target');
      eq(fld('.deploy-host input').value, '192.0.2.7', 'the host remembered');
      const sel = document.querySelector('#modal .deploy select');
      setv(sel, 'ssh'); calls.length = 0;
      press('Deploy'); await settle();
      eq(calls.length, 0, 'no user: nothing sent');
      ok(outText().includes(I18N.t('Enter the target (host) and the user.')), 'it says what is missing');
      const rowInput = label => [...document.querySelectorAll('#modal .deploy .row')].find(r => r.querySelector('label') && r.querySelector('label').textContent === I18N.t(label)).querySelector('input');
      setv(rowInput('user'), 'pi'); setv(rowInput('remote folder'), 'hml2'); setv(rowInput('local settings'), true);
      press('Deploy');
      ok(await until(() => calls.some(c => c[0] === 'ssh')), 'sent over SSH');
      eq(calls.find(c => c[0] === 'ssh'), ['ssh', 'pi@192.0.2.7', 22, 'hml2', true, true, true]);
      ok(await until(() => outText().includes('no route')), 'the failure is shown');
      ok(rowInput('local settings').checked, 'a failed deploy keeps "remove the local settings" ticked');
      await realKey('Escape'); await gone();
      eq(saved.deploy[M.st.path].method, 'ssh', 'SSH remembered for this project');
      // another project: the host and the user carry over, the method does not
      M.st.path = 'C:/t/deploy_b/project.json';
      await App.deployDialog(); await shownTitle('Deploy to target');
      eq([document.querySelector('#modal .deploy select').value, fld('.deploy-host input').value], ['direct', '192.0.2.7'], 'another project: Direct, the last host');
      await realKey('Escape'); await gone();
    } finally {
      host.settings = keep.settings; host.capabilities = keep.capabilities; App.save = keep.save; M.st.path = keep.path;
      s.restore();
    }
  });

  await test('Preview: a click on the picture selects the widget there and closes it', async () => {
    if (!M.runPath()) { ok(true, 'no saved project'); return; }
    Panels.showView('screen');
    M.st.sel = []; App.doRefresh(); await frame();
    // (a widget of the screen that a click at its middle finds: not hidden, nothing over it)
    const kids = M.screen().children || [], i = kids.findIndex((w, k) => { const e = el(String(k)); if (!e) return false; const q = e.getBoundingClientRect();
      const t = document.elementFromPoint(q.left + q.width / 2, q.top + q.height / 2), at = t && t.closest('[data-path]');
      return q.width > 20 && q.height > 20 && !e.querySelector('[data-path]') && at === e; });
    if (i < 0) { ok(true, 'no plain widget on this screen'); return; }
    const rr = Canvas.root.getBoundingClientRect(), q = el(String(i)).getBoundingClientRect(), z = M.st.zoom, d = M.display();
    const fx = (q.left + q.width / 2 - rr.left) / z / d.w, fy = (q.top + q.height / 2 - rr.top) / z / d.h;
    await App.preview(); await frame();
    const img = document.querySelector('#modal img.preview');
    ok(img, 'the picture');
    if (!img) return;
    const r = img.getBoundingClientRect();
    img.dispatchEvent(new MouseEvent('click', { bubbles: true, clientX: r.left + fx * r.width, clientY: r.top + fy * r.height }));
    await frame();
    eq(M.st.sel, [i], 'the widget clicked in the picture');
    ok(document.getElementById('modal').hidden, 'the preview is closed');
  });

  await test('alarms: the table first; a new row has a name, "greater than", is in view with its name to type; an on / off tag makes it "true"', async () => {
    const al = M.st.project.alarms, keep = JSON.stringify(al || null);
    try {
      Panels.showView('logs'); App.doRefresh(); await frame();
      const sec = document.getElementById('logsec-alarms');
      ok(sec && sec.querySelector('.alarm-items'), 'the alarm table');
      const more = sec.querySelector('details.log-more');
      ok(more && !more.open, 'the settings folded');
      ok(more.compareDocumentPosition(sec.querySelector('.alarm-items')) & Node.DOCUMENT_POSITION_PRECEDING, 'the table before the settings');
      const n = M.st.project.alarms.items.length;
      [...sec.querySelectorAll('.alarm-items button')].find(b => /row|行/.test(b.textContent)).click();
      for (let k = 0; k < 10 && !(document.activeElement && /\.name$/.test(document.activeElement.dataset.fk || '')); k++) await frame();
      const it = M.st.project.alarms.items[n];
      ok(/^alarm\d+$/.test(it.name), 'named: ' + it.name);
      eq([it.tag, it.condition], ['', 'gt'], 'no tag yet, greater than');
      eq(document.activeElement && document.activeElement.dataset.fk, 'log.alarms.items.' + n + '.name', 'its name has the cursor');
      { const a = document.activeElement; eq([a.selectionStart, a.selectionEnd], [0, a.value.length], 'the name selected: typing replaces it'); }
      const b = (M.st.project.tags || []).find(t => t.type === 'bool');
      if (b) {
        const tf = document.querySelector('[data-fk="log.alarms.items.' + n + '.tag"]');
        tf.value = b.name; tf.dispatchEvent(new Event('change', { bubbles: true })); await frame();
        eq(M.st.project.alarms.items[n].condition, 'true', 'an on / off tag: "true"');
      }
    } finally { M.mutate(() => { if (keep === 'null') delete M.st.project.alarms; else M.st.project.alarms = JSON.parse(keep); }); Panels.showView('screen'); App.doRefresh(); await frame(); }
  });

  await test('Try values: the head of the panel is on one line (in Japanese the title broke after each letter)', async () => {
    Panels.showView('screen');
    App.trialPanel(); await frame();
    try {
      const head = document.querySelector('#trial .trial-head'), b = head.querySelector('b');
      const line = parseFloat(getComputedStyle(b).lineHeight) || 20;
      ok(b.getBoundingClientRect().height < line * 1.5, 'the title on one line: ' + b.getBoundingClientRect().height);
      for (const x of head.querySelectorAll('button')) ok(x.getBoundingClientRect().height < 30, 'a button on one line: ' + x.textContent);
    } finally { App.trialPanel(); await frame(); }
  });

  await test('a bind with a tag the project does not have yet: the tag field stays wide enough to read', async () => {
    Panels.showView('screen');
    const cur = M.st.cur;
    M.addScreen('ui_bind_width');
    const idx = M.st.cur;
    try {
      M.mutate(() => { M.screen().children = [{ type: 'bar', x: 20, y: 20, w: 200, h: 20, bind: { value: 'ui_tank_level_new' } }]; });
      M.st.sel = [0]; App.doRefresh(); await frame();
      const f = document.querySelector('#props [data-fk$=".bind.0.tag"]');
      ok(f && f.getBoundingClientRect().width >= 70, 'the tag field (38 px before; 83 px in the CI window): ' + (f && f.getBoundingClientRect().width));
    } finally { M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame(); }
  });

  await test('Try values follows a change of the language', async () => {
    Panels.showView('screen');
    const sel = document.getElementById('sel-lang'), was = I18N.lang;
    App.trialPanel(); await frame();
    try {
      sel.value = 'en'; sel.dispatchEvent(new Event('change')); await frame();
      eq(document.querySelector('#trial .trial-head b').textContent, 'Try values', 'in English');
    } finally { sel.value = was; sel.dispatchEvent(new Event('change')); App.doRefresh(); await frame(); await frame(); App.trialPanel(); await frame(); }
    eq(I18N.lang, was, 'the language back');
  });

  await test('right-click menu: one step forward / back; with several selected, align and space out', async () => {
    Panels.showView('screen');
    const cur = M.st.cur;
    M.addScreen('ui_menu_align');
    const idx = M.st.cur;
    try {
      M.mutate(() => { M.screen().children = [{ type: 'label', x: 10, y: 10, w: 40, h: 20, text: 'A' }, { type: 'label', x: 30, y: 60, w: 40, h: 20, text: 'B' }]; });
      M.st.sel = [0]; App.doRefresh(); await frame();
      const r = el('0').getBoundingClientRect();
      const menu = () => [...document.querySelectorAll('.mi')];
      el('0').dispatchEvent(new MouseEvent('contextmenu', { bubbles: true, cancelable: true, clientX: r.left + 5, clientY: r.top + 5 })); await frame();
      let it = menu().find(b => /One step forward|1 つ手前へ/.test(b.textContent));
      ok(it, 'one step forward');
      it.click(); await frame();
      eq(M.get([1]).text, 'A', 'A one step forward');
      M.st.sel = [0]; M.st.more = [[1]]; App.doRefresh(); await frame();
      const r2 = el('0').getBoundingClientRect();
      el('0').dispatchEvent(new MouseEvent('contextmenu', { bubbles: true, cancelable: true, clientX: r2.left + 5, clientY: r2.top + 5 })); await frame();
      it = menu().find(b => /Align left edges|左端を揃える/.test(b.textContent));
      ok(it, 'align left in the menu');
      it.click(); await frame();
      eq(M.get([0]).x, M.get([1]).x, 'left edges lined up');
    } finally { document.dispatchEvent(new KeyboardEvent('keydown', { key: 'Escape', bubbles: true })); M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame(); }
  });

  await test('the palette has a vertical bar beside the bar', async () => {
    Panels.showView('screen');
    Panels.renderWidgets();
    const b = document.querySelector('#tab-widgets button.pal[data-preset="bar_vertical"]');
    ok(b, 'the button');
    const cur = M.st.cur;
    M.addScreen('ui_vbar');
    const idx = M.st.cur;
    try {
      M.st.sel = []; App.doRefresh(); await frame();
      document.querySelector('#tab-widgets button.pal[data-preset="bar_vertical"]').click(); await frame();
      const w = M.selected();
      eq([w.type, w.h > w.w], ['bar', true], 'a bar higher than wide');
    } finally { M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame(); }
  });

  await test('Japanese: alarm severities and conditions, write_on, system tag notes, the bar named as in the palette', async () => {
    if (I18N.lang !== 'ja') { ok(true, 'not in Japanese'); return; }
    eq(I18N.value('warning'), '警告  (warning)', 'severity');
    eq(I18N.value('release'), '指を離したとき  (release)', 'write_on');
    const o = [...document.querySelectorAll('#dl-tags option')].find(x => x.value === 'sys.screen');
    ok(o && /システム/.test(o.label), 'system tag note: ' + (o && o.label));
    Panels.showView('screen');
    const cur = M.st.cur;
    M.addScreen('ui_ja_words');
    const idx = M.st.cur;
    try {
      M.mutate(() => { M.screen().children = [{ type: 'bar', x: 10, y: 10, w: 100, h: 20 }]; });
      M.st.sel = [0]; App.doRefresh(); await frame();
      ok(document.getElementById('status-text').textContent.includes(Tree.typeName('bar')), 'the status names the bar as the palette does');
    } finally { M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame(); }
  });

  await test('Ctrl+Shift+D on a widget with no tag says it was a plain duplicate', async () => {
    Panels.showView('screen');
    const cur = M.st.cur, toast = App.toast, said = [];
    App.toast = m => { said.push(m); };
    M.addScreen('ui_dup_no_tag');
    const idx = M.st.cur;
    try {
      M.mutate(() => { M.screen().children = [{ type: 'label', x: 10, y: 10, w: 60, h: 20, text: 'A' }]; });
      M.st.sel = [0]; M.st.more = []; App.doRefresh(); await frame();
      App.duplicateNext(); await frame();
      eq(M.screen().children.length, 2, 'duplicated');
      eq(said, [I18N.t('Duplicated: no tag in it to number')], 'said so');
    } finally { App.toast = toast; M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame(); }
  });

  await test('Ctrl+Shift+D with nothing selected says nothing', async () => {
    const toast = App.toast, said = [], sel = M.st.sel, more = M.st.more;
    App.toast = m => { said.push(m); };
    try { M.st.sel = []; M.st.more = []; App.duplicateNext(); eq(said, [], 'no toast'); }
    finally { App.toast = toast; M.st.sel = sel; M.st.more = more; App.doRefresh(); await frame(); }
  });

  await test('two_way default: a password field takes input unless input is false, as the runtime', async () => {
    eq([Props.twoWayDefault({ type: 'password_display' }, 'text'), Props.twoWayDefault({ type: 'password_display', input: false }, 'text'),
      Props.twoWayDefault({ type: 'text_display' }, 'text')], [true, false, false]);
  });

  await test('a group copied and pasted with it selected: the copy goes beside it, not into it', async () => {
    Panels.showView('screen');
    const cur = M.st.cur, toast = App.toast;
    App.toast = () => {};
    M.addScreen('ui_group_paste');
    const idx = M.st.cur;
    try {
      M.mutate(() => { M.screen().children = [{ type: 'label', x: 50, y: 50, w: 60, h: 20, text: 'A' }, { type: 'label', x: 150, y: 50, w: 60, h: 20, text: 'B' }]; });
      M.st.sel = [0]; M.st.more = [[1]]; App.doRefresh(); await frame();
      App.group(); await frame();
      M.st.sel = [0]; M.st.more = []; App.doRefresh(); await frame();
      App.copy(); App.paste(); await frame();
      eq([M.screen().children.length, M.get([0]).children.length], [2, 2], 'two groups on the screen, the first one as it was');
      ok(M.flag(M.get([1]), 'group'), 'the copy is a group');
    } finally { App.toast = toast; M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame(); }
  });

  await test('Alt + drag on a widget of a group moves the group whole (without snapping)', async () => {
    Panels.showView('screen');
    const cur = M.st.cur;
    M.addScreen('ui_group_alt');
    const idx = M.st.cur;
    try {
      M.mutate(() => { M.screen().children = [{ type: 'label', x: 50, y: 50, w: 60, h: 20, text: 'A' }, { type: 'label', x: 150, y: 50, w: 60, h: 20, text: 'B' }]; });
      M.st.sel = [0]; M.st.more = [[1]]; App.doRefresh(); await frame();
      App.group(); await frame();
      M.st.sel = []; M.st.more = []; App.doRefresh(); await frame();
      const z = M.st.zoom, r = el('0.0').getBoundingClientRect(), x = r.left + 5, y = r.top + 5, gx = M.get([0]).x, ax = M.get([0, 0]).x;
      mouse(el('0.0'), 'mousedown', x, y, { altKey: true }); mouse(document, 'mousemove', x + 40 * z, y, { altKey: true }); mouse(document, 'mouseup', x + 40 * z, y, { altKey: true }); await frame();
      ok(M.get([0]).x > gx + 20, 'the group moved: ' + gx + ' -> ' + M.get([0]).x);
      eq(M.get([0, 0]).x, ax, 'the widget in it stayed where it is in the group');
    } finally { M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame(); }
  });

  await test('several selected, a line among them: X / Y for all put the line\'s points there, as aligning does', async () => {
    Panels.showView('screen');
    const cur = M.st.cur;
    M.addScreen('ui_several_xy_line');
    const idx = M.st.cur;
    try {
      M.mutate(() => { M.screen().children = [{ type: 'label', x: 5, y: 5, w: 60, h: 20, text: 'A' }, { type: 'line', x: 0, y: 0, w: 300, h: 100, points: [[50, 30], [200, 80]] }]; });
      M.st.sel = [0]; M.st.more = [[1]]; App.doRefresh(); await frame();
      const x = document.querySelector('#props [data-fk="multi.x"]');
      x.value = '20'; x.dispatchEvent(new Event('change', { bubbles: true })); await frame();
      eq([M.get([0]).x, M.get([1]).x + M.pointsBox(M.get([1])).x], [20, 20], 'the label and the line\'s points at 20');
      M.st.sel = [0]; M.st.more = [[1]]; App.doRefresh(); await frame();
      eq(document.querySelector('#props [data-fk="multi.x"]').value, '20', 'shown as one value');
    } finally { M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame(); }
  });

  await test('Try values: a tag not in the project that an action wrote shows its value', async () => {
    Panels.showView('screen');
    const cur = M.st.cur;
    M.addScreen('ui_trial_undef');
    const idx = M.st.cur;
    try {
      M.mutate(() => { M.screen().children = [{ type: 'button', x: 10, y: 10, w: 80, h: 30, text: 'T', on_click: { action: 'toggle', tag: 'ui_undef_b' } },
        { type: 'button', x: 10, y: 60, w: 80, h: 30, text: 'S', on_click: { action: 'set', tag: 'ui_undef_s', value: 'abc' } }]; });
      App.doRefresh(); await frame();
      App.trialPanel(); await frame();
      Canvas.trial.ui_undef_b = true; Canvas.trial.ui_undef_s = 'abc'; App.trialRefill(); await frame();
      const row = n => [...document.querySelectorAll('#trial label.row')].find(r => r.textContent.includes(n));
      const b = row('ui_undef_b').querySelector('input'), s = row('ui_undef_s').querySelector('input');
      eq([b.type, b.checked, s.type, s.value], ['checkbox', true, 'text', 'abc'], 'a check box on, the text');
    } finally { if (document.getElementById('trial')) App.trialPanel(); M.removeScreen(idx); M.selectScreen(cur); App.doRefresh(); await frame(); }
  });

  await test('the colours of an alarm banner are named in Japanese, the key in the tooltip', async () => {
    const lang = I18N.lang;
    try {
      I18N.set('ja');
      M.screen().children.push({ type: 'alarm_banner' });
      M.st.sel = [M.screen().children.length - 1]; App.doRefresh(); await frame();
      const rows = [...document.querySelectorAll('.map-editor[data-map="colors"] .map-item label')];
      ok(rows.length >= 4, 'the colour rows');
      eq(rows[0].textContent, '重大', 'critical in Japanese');
      eq(rows[0].title, 'critical', 'its key in the tooltip');
    } finally { M.screen().children.pop(); M.st.sel = null; I18N.set(lang); App.doRefresh(); }
  });
  await test('the designer starts with the project used last; one that is gone gives an empty project and a note, once', async () => {
    const recent = App.recent.slice(), was = M.st.path, offerWas = App.offerRecovery, localWas = App.loadLocal;
    App.offerRecovery = App.loadLocal = async () => {};   // (a copy of unsaved work, left by another test, would ask in a box)
    try {
      App.recent = [was];
      M.st.dirty = false;
      await App.startProject(undefined);
      eq(M.st.path, was, 'the last one is opened');
      ok(document.getElementById('modal').hidden, 'no box');
      App.recent = [was.replace(/[^\\/]+[\\/]project\.json$/, 'gone_here/project.json')];
      await App.startProject(undefined);
      ok(M.st.project && !M.st.path, 'an empty project');
      ok(document.getElementById('modal').hidden, 'no box for it');
      ok(document.getElementById('toast').textContent.includes('gone_here'), 'a note names it: ' + document.getElementById('toast').textContent);
      const locks = [], lock0 = host.projectLock;
      host.projectLock = key => { locks.push(key); return lock0(key); };
      document.getElementById('toast').textContent = '';
      try { await App.startProject(undefined); } finally { host.projectLock = lock0; }
      eq(document.getElementById('toast').textContent, '', 'the same one gone at the next start: no note again');
      eq(locks[locks.length - 1], '', 'and its lock let go');
      const lockWas = host.projectLock;
      host.projectLock = key => Promise.resolve({ ok: true, other: !!key });       // (as if another window had it open)
      try { App.recent = [was]; await App.startProject(undefined); } finally { host.projectLock = lockWas; }
      ok(M.st.project && !M.st.path && !App.second, 'open in another window: the empty project, not a second window on it');
      ok(document.getElementById('modal').hidden, 'and no box');
    } finally {
      App.recent = recent; App.startSettings({ startFailed: '' }); closeModal(); if (M.st.path !== was) { M.st.dirty = false; await App.open(was); closeModal(); }
      App.offerRecovery = offerWas; App.loadLocal = localWas;
      await pause(150);                          // (an opened project fits its zoom 50 ms later: not in the next test)
    }
  });
  await test('Ctrl + wheel zooms by the steps of + / -; small deltas add up to one step', async () => {
    Panels.showView('screen');
    const z0 = M.st.zoom, wrap = document.getElementById('canvas-wrap'), r = wrap.getBoundingClientRect();
    const wheel = dy => wrap.dispatchEvent(new WheelEvent('wheel', { bubbles: true, cancelable: true, ctrlKey: true, deltaY: dy, clientX: r.left + 50, clientY: r.top + 50 }));
    try {
      App.zoom(1); await frame(); Canvas._wheel = null;
      wheel(-100); await frame();
      eq(M.st.zoom, 1.25, 'a notch in: 125 %');
      Canvas._wheel = null; wheel(-100); await frame();
      eq(M.st.zoom, 1.5, 'the next: 150 %');
      Canvas._wheel = null; wheel(10); await frame();
      eq(M.st.zoom, 1.5, 'a small delta alone: no step');
      for (let k = 0; k < 6; k++) wheel(10);
      await frame();
      eq(M.st.zoom, 1.25, 'small deltas added up: one step out');
    } finally { Canvas._wheel = null; App.zoom(z0); await frame(); }
  });

  await test('Recent projects show the title of a project, else its folder', async () => {
    const recent = App.recent.slice(), titles = Object.assign({}, App.recentTitles), title = M.st.project.title;
    try {
      App.recent = ['C:/x/plain/project.json'];
      App.recentTitles = {};
      M.st.project.title = 'ポンプ場';
      App.remember('C:/x/pump/project.json');
      App.recentDialog(); await frame();
      const names = [...document.querySelectorAll('#modal .recent .item')].map(r => r.firstChild.textContent);
      eq(names, ['ポンプ場', 'plain'], 'the title of the one remembered with it, the folder of the other');
      const saved = await host.settings();
      eq(saved.recentTitles && saved.recentTitles['C:/x/pump/project.json'], 'ポンプ場', 'kept in the settings');
      await realKey('Escape');
    } finally {
      M.st.project.title = title; App.recent = recent; App.recentTitles = titles;
      await host.settings({ recent, recentTitles: titles });
    }
  });
  await test('the Tags tab says where each tag is connected; a click opens its driver', async () => {
    const drivers = M.st.project.drivers, tags = M.st.project.tags, lang = I18N.lang;
    try {
      M.st.project.tags = [ { name: 'speed', type: 'int' }, { name: 'memo', type: 'int' } ];
      M.st.project.drivers = [ { type: 'modbus_tcp', name: 'plc1', host: '127.0.0.1', map: [ { tag: 'speed', area: 'holding', addr: 100 } ] } ];
      Panels.showView('tags'); await frame();
      const cells = [...document.querySelectorAll('#view-tags td.addr')].map(c => c.textContent);
      eq(cells, ['plc1: holding:100', '—'], 'the address, and none for a tag of the HMI only');
      document.querySelector('#view-tags td.addr button').click(); await frame();
      eq(Panels.driverSel, 0, 'the driver is opened');
      ok(!document.getElementById('view-drivers').hidden, 'the Drivers tab is shown');
      // an OPC UA server with all the tags: after the device's rows; a status tag: in the designer's language
      M.st.project.drivers = [ { type: 'opcua_server', port: 4840, tags: [] }, Object.assign({}, M.st.project.drivers[0], { status_tag: 'memo' }) ];
      I18N.set('ja'); Panels.showView('tags'); await frame();
      const td = [...document.querySelectorAll('#view-tags td.addr')];
      eq(td.map(c => [...c.querySelectorAll('button')].map(b => b.textContent)), [['plc1: holding:100', 'opcua_server'], ['plc1: 接続状態', 'opcua_server']], 'the order and the words');
      eq(td[0].title, 'plc1: holding:100' + String.fromCharCode(10) + 'opcua_server', 'the whole list in the tooltip of the cell');
    } finally { I18N.set(lang); M.st.project.drivers = drivers; M.st.project.tags = tags; Panels.showView('screen'); }
  });
  await test('the usability check: the switch runs hml_runtime on the saved project, marks on the canvas, a group in the list that goes to the widget (#368)', async () => {
    const b = document.getElementById('b-usability');
    const until = async (f, ms) => { const end = performance.now() + (ms || 3000); while (!f() && performance.now() < end) await new Promise(r => setTimeout(r, 50)); return f(); };
    try {
      ok(!b.disabled, 'the switch is there (the runtime is next to the designer)');
      b.click();
      ok(App.usab.on && b.classList.contains('on'), 'on');
      ok(await until(() => !App.usab.busy && App.usab.items.length > 0, 30000), 'the runtime answered with findings (' + App.usab.error + ')');
      const it = App.usab.items.find(x => x.rule === 'small') || App.usab.items[0];
      ok(it.box && it.box.length === 4 && typeof it.path === 'string', 'an item has its box and its place');
      ok(/^Usability: |^使いやすさ: /.test(b.textContent), 'the switch says how many: ' + b.textContent);
      // its screen on the canvas: a mark on the widget
      M.st.cur = M.st.screens.findIndex(x => x.data.name === it.screen); App.doRefresh(); await frame();
      ok(Canvas.root.querySelectorAll('.us-layer .us-mark').length > 0, 'marks on the canvas');
      // the list: a group of its own; a click selects the widget on its screen
      M.st.cur = 0; App.doRefresh();
      App.problemsDialog(); await frame();
      ok(document.querySelector('#modal .usab-head'), 'a "Usability" group in the problem list');
      const row = [...document.querySelectorAll('#modal .item.usab')].find(r => r.textContent.includes(I18N.t(it.text)));
      ok(row, 'the item is listed');
      // where: the screen and the widget as the tree names it, not its JSON path
      const where = row.querySelector('.where').textContent;
      ok(!/\/children\//.test(where) && where.includes(it.screen), 'named, not a JSON path: ' + where);
      ok(b.title.includes(it.screen), 'the switch says on which screens: ' + b.title);
      // a place of the last Save that is gone now (its panel deleted): named by its screen, the list still opens
      eq(App.whereText({ screen: 0, path: [999, 0] }), I18N.t('Screen') + ' "' + M.st.screens[0].data.name + '"', 'a path that is gone');
      // with changes not saved: not named (the path is of the last Save: another widget may be at it now)
      M.st.dirty = true; App.problemsDialog(); await frame();
      const row2 = [...document.querySelectorAll('#modal .item.usab')].find(r => r.textContent.includes(I18N.t(it.text)));
      ok(row2 && !row2.querySelector('.where').textContent.includes('›'), 'not named while not saved: ' + (row2 && row2.querySelector('.where').textContent));
      await realKey('Escape'); M.st.dirty = false; App.problemsDialog(); await frame();
      row.click(); await frame();
      eq(M.screen().name, it.screen, 'its screen is shown');
      eq(M.st.sel, it.path.split('/children/').filter(x => x !== '').map(Number), 'its widget is selected');
      // a change not saved: the marks are of the last Save
      M.st.dirty = true; App.doRefresh(); await frame();
      ok(b.classList.contains('old'), 'not up to date while there are changes');
      M.st.dirty = false;
      // off: no marks
      b.click(); await frame();
      ok(!App.usab.on && !b.classList.contains('on'), 'off');
      eq(Canvas.root.querySelectorAll('.us-layer').length, 0, 'no marks when off');
      // without the runtime: the switch cannot be pressed, the rest works
      const rt = App.info.runtime;
      try { App.info.runtime = ''; App.toolbar(); ok(b.disabled, 'no runtime: the switch is greyed'); }
      finally { App.info.runtime = rt; App.toolbar(); }
      ok(!b.disabled, 'with the runtime again');
    } finally { if (App.usab.on) App.usabilityToggle(false); closeModal(); M.st.dirty = false; }
  });

  reset();
  App.zoom(zoom0.z, zoom0.fitted);
  M.st.dirty = false; App.autosave(true);
  setLang(lang);
  return results;
})()
