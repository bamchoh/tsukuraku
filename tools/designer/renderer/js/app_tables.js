// App, continued: tables in and out - texts, recipes and tags to and from a spreadsheet,
// tags and addresses from a PLC program's export (plc_import.js). Loaded after app.js.
'use strict';

Object.assign(App, {
  // ---- texts to and from a spreadsheet (translators work in one) ---------------------
  textsCsvDialog() {
    const ta = U.el('textarea', { class: 'csv', spellcheck: false, value: M.textsCsv() });
    const out = U.el('div');
    const body = U.el('div', null, U.el('div', { class: 'hint' }, 'One text per line: id, then one column per language (the first line names them). Copy this into a spreadsheet for the translators, or paste their lines here (commas or tabs) and press Import: the texts are replaced, new languages are added.'), ta, out);
    this.modal({ title: 'Texts: import / export', body, buttons: [
      { label: 'Copy', onclick: () => { ta.select(); try { document.execCommand('copy'); } catch (_) {} return false; } },
      { label: 'Close' },
      { label: 'Import', primary: true, onclick: () => {
        const r = M.importTextsCsv(ta.value);
        out.innerHTML = '';
        if (r.errors.length) { out.append(U.el('div', { class: 'warn' }, I18N.t('Nothing was imported:')), U.el('pre', null, r.errors.join('\n'))); return false; }
        this.toast(I18N.f('{0} text(s) imported', r.count), 2500);
      } }] });
  },

  // ---- recipes to and from a spreadsheet ----------------------------------------
  recipesCsvDialog(bi) {
    const b = M.recipeBooks()[bi];
    if (!b) return;
    const ta = U.el('textarea', { class: 'csv', spellcheck: false, value: M.recipesCsv(bi) });
    const out = U.el('div');
    const body = U.el('div', null, U.el('div', { class: 'hint' }, 'One recipe per line: name, then one value per item. Copy this into a spreadsheet, or paste lines from one here (commas or tabs) and press Import: the recipes of the book are replaced. Cells that a spreadsheet would read as a formula get a leading apostrophe.'), ta, out);
    this.modal({ title: I18N.f('Recipes "{0}": import / export', b.name), body, buttons: [
      { label: 'Copy', onclick: () => { ta.select(); try { document.execCommand('copy'); } catch (_) {} return false; } },
      { label: 'Close' },
      { label: 'Import', primary: true, onclick: () => {
        const r = M.importRecipesCsv(bi, ta.value);
        out.innerHTML = '';
        if (r.errors.length) { out.append(U.el('div', { class: 'warn' }, I18N.t('Nothing was imported:')), U.el('pre', null, r.errors.join('\n'))); return false; }
        this.toast(I18N.f('{0} recipe(s) imported', r.count), 2500);
      } }] });
  },

  // ---- tags to and from a spreadsheet -------------------------------------------
  tagsCsvDialog() {
    const ta = U.el('textarea', { class: 'csv', spellcheck: false, value: M.exportTags() });
    const out = U.el('div');
    const body = U.el('div', null,
      U.el('div', { class: 'hint' }, 'One tag per line: name, type, init, min, max. Copy this into a spreadsheet, or paste lines from one here (commas or tabs) and press Import. A tag that already exists is updated; nothing is deleted.'),
      ta, out);
    this.modal({ title: 'Tags: import / export', body, buttons: [
      { label: 'Copy', onclick: () => { ta.select(); try { document.execCommand('copy'); } catch (_) {} return false; } },
      { label: 'Close' },
      { label: 'Import', primary: true, onclick: () => {
        const r = M.importTags(ta.value);
        out.innerHTML = '';
        if (r.errors.length) { out.append(U.el('div', { class: 'warn' }, I18N.t('Nothing was imported:')), U.el('pre', null, r.errors.join('\n'))); return false; }
        this.toast(I18N.f('{0} tag(s) added, {1} updated', r.added, r.updated), 2500);
      } },
      { label: 'From a PLC file …', onclick: () => { setTimeout(() => this.plcImportDialog(), 0); } }] });
  },

  // ---- tags and their addresses from a PLC program's export (plc_import.js) -------
  // Bytes of a file as text: UTF-8 / UTF-16 by their BOM, else UTF-8, else Shift_JIS (GX Works2)
  decodeText(buf) {
    const b = new Uint8Array(buf);
    if (b[0] === 0xFF && b[1] === 0xFE) return new TextDecoder('utf-16le').decode(b);
    if (b[0] === 0xFE && b[1] === 0xFF) return new TextDecoder('utf-16be').decode(b);
    try { return new TextDecoder('utf-8', { fatal: true }).decode(b); }
    catch (_) { try { return new TextDecoder('shift_jis').decode(b); } catch (e) { return new TextDecoder('utf-8').decode(b); } }
  },
  plcImportDialog() {
    let parsed = null, chosen = new Set(), q = '';
    const LIMIT = 500;                                   // rows drawn at once (a filter finds the others)
    const out = U.el('div'), list = U.el('div', { class: 'plc-list' });
    const ta = U.el('textarea', { class: 'csv', spellcheck: false, placeholder: I18N.t('… or paste the exported text here') });
    const drvSel = U.el('select');
    const ro = U.el('input', { type: 'checkbox', checked: true });
    let last = null;                                     // [text, file name]: read again when the node pattern changes
    // (the pattern: kept on this PC - the name of the device in it is typed once)
    let keptNode = '';
    try { keptNode = localStorage.getItem('hml.plcopen.node') || ''; } catch (_) {}
    const nodeInp = U.el('input', { type: 'text', value: keptNode || PLCI.nodePattern, style: { flex: 1 }, onchange: () => {
      try { localStorage.setItem('hml.plcopen.node', nodeInp.value); } catch (_) {}
      if (last) read(last[0], last[1]);
    } });
    const nodeRow = U.el('div', { hidden: true }, U.el('div', { class: 'row' }, U.el('span', null, I18N.t('OPC UA node id') + ' '), nodeInp),
      U.el('div', { class: 'hint' }, I18N.t('{path} = GVL.Var, {name} = Var. CODESYS: put the name of the device in, and the variables in the Symbol Configuration (only those are published)')));
    const filter = U.el('input', { type: 'search', placeholder: I18N.t('filter'), oninput: e => { q = e.target.value.toLowerCase(); draw(); } });
    const file = U.el('input', { type: 'file', accept: '.l5x,.xml,.csv,.txt,.tsv', onchange: () => {
      const f = file.files && file.files[0];
      if (!f) return;
      const rd = new FileReader();
      rd.onload = () => { ta.value = ''; read(this.decodeText(rd.result), f.name); };
      rd.readAsArrayBuffer(f);
    } });
    ta.addEventListener('input', () => { clearTimeout(ta._t); ta._t = setTimeout(() => read(ta.value, ''), 300); });
    const visible = () => parsed.items.map((it, i) => i).filter(i => { const it = parsed.items[i]; return !q || (it.plc + ' ' + (it.name || '') + ' ' + (it.addr || '') + ' ' + (it.comment || '')).toLowerCase().includes(q); });
    const read = (text, name) => {
      last = [text, name];
      parsed = PLCI.parse(text, name, { node: nodeInp.value });
      nodeRow.hidden = parsed.format !== 'plcopen';
      chosen = new Set(parsed.items.map((it, i) => it.reason ? -1 : i).filter(i => i >= 0));
      drvSel.innerHTML = '';
      const drivers = (M.st.project && M.st.project.drivers) || [];
      drivers.forEach((d, i) => { if (d.type === parsed.driver) drvSel.append(U.el('option', { value: String(i) }, (d.name || d.type) + ' (#' + (i + 1) + ')')); });
      drvSel.append(U.el('option', { value: '-1' }, I18N.f('a new {0} driver', parsed.driver || '?')));
      draw();
    };
    const draw = () => {
      out.innerHTML = ''; list.innerHTML = '';
      if (!parsed) return;
      if (parsed.error) { out.append(U.el('div', { class: 'warn' }, I18N.t(parsed.error))); return; }
      const bad = parsed.items.filter(it => it.reason).length;
      out.append(U.el('div', { class: 'row' }, U.el('b', null, I18N.t(parsed.label)), U.el('span', { class: 'dim' }, '·'), U.el('span', { class: 'dim' }, I18N.f('{0} tag(s), {1} cannot be imported', parsed.items.length, bad)),
        U.el('span', { class: 'grow' }), U.el('span', null, I18N.t('into') + ' '), drvSel));
      const vis = visible();
      const all = U.el('input', { type: 'checkbox', title: I18N.t('all / none (of those shown)'), checked: vis.some(i => chosen.has(i)), onchange: e => {
        for (const i of vis) if (!parsed.items[i].reason) { if (e.target.checked) chosen.add(i); else chosen.delete(i); }
        draw();
      } });
      out.append(U.el('div', { class: 'row' }, filter, U.el('span', { class: 'dim' }, I18N.f('{0} chosen', chosen.size))));
      const tbl = U.el('table', { class: 'grid' });
      tbl.append(U.el('tr', null, U.el('th', null, all), ...['in the PLC', 'tag', 'type', 'address', 'comment'].map(h => U.el('th', null, I18N.t(h)))));
      for (const i of vis.slice(0, LIMIT)) {
        const it = parsed.items[i];
        if (it.reason) { tbl.append(U.el('tr', { class: 'dim' }, U.el('td'), U.el('td', null, it.plc), U.el('td', { colspan: 4 }, '⚠ ' + I18N.t(it.reason)))); continue; }
        const cb = U.el('input', { type: 'checkbox', checked: chosen.has(i), onchange: e => { if (e.target.checked) chosen.add(i); else chosen.delete(i); } });
        tbl.append(U.el('tr', null, U.el('td', null, cb), U.el('td', null, it.plc), U.el('td', null, it.name), U.el('td', null, it.type + (it.dtype ? ' (' + it.dtype + ')' : '')),
          U.el('td', null, it.addr + (it.access === 'ro' ? ' · ro' : '')), U.el('td', { class: 'dim' }, it.comment || '')));
      }
      list.append(tbl);
      if (vis.length > LIMIT) list.append(U.el('div', { class: 'hint' }, I18N.f('{0} more: narrow the filter to see them', vis.length - LIMIT)));
      setTimeout(() => filter.focus(), 0);
    };
    const body = U.el('div', { class: 'plc-import' },
      U.el('div', { class: 'hint' }, I18N.t('Read the tags and their addresses from what the PLC software exports: an L5X of Studio 5000 (EtherNet/IP), a tag table of TIA Portal (XML, or the table copied as text; S7), the global labels or device comments of GX Works (CSV; SLMP), PLCopen XML of CODESYS and others (OPC UA). Choose the tags, then Import: the tags are made and the rows go into the driver\'s map. Ctrl+Z undoes it.')),
      U.el('div', { class: 'row' }, file), ta, nodeRow, out, list,
      U.el('label', { class: 'row' }, ro, I18N.t('Read only (ro): make the rows that write rw afterwards (and put them in write_ranges, where the driver has it)')));
    this.modal({ title: 'Tags from a PLC file', body, buttons: [
      { label: 'Close' },
      { label: 'Import', primary: true, onclick: () => {
        if (!parsed) { out.innerHTML = ''; out.append(U.el('div', { class: 'warn' }, I18N.t('No file is read yet: choose an export of the PLC software, or paste its text.'))); return false; }
        if (parsed.error) return false;
        const items = [...chosen].sort((a, b) => a - b).map(i => parsed.items[i]);
        if (!items.length) { this.toast(I18N.t('No tag is chosen'), 2500); return false; }
        const r = M.importPlc(parsed.driver, Number(drvSel.value), items, ro.checked);
        this.toast(I18N.f('{0} tag(s) added, {1} updated', r.added, r.updated) + ' · ' + I18N.f('{0} row(s) in {1}', r.rows, parsed.driver)
          + (r.renamed.length ? ' · ' + I18N.f('renamed: {0}', r.renamed.slice(0, 5).map(x => x[0] + ' → ' + x[1]).join(', ')) : ''), 6000);
      } }] });
  },

  // The rows of a table (a driver's map, alarms, ...) to and from a spreadsheet.
  rowsCsvDialog(obj, tdef) {
    const ta = U.el('textarea', { class: 'csv', spellcheck: false, value: M.exportRows(obj[tdef.key], tdef.columns) });
    const out = U.el('div');
    const hasTag = tdef.columns.some(c => c.k === 'tag');
    const make = U.el('input', { type: 'checkbox', checked: true });
    const body = U.el('div', null,
      U.el('div', { class: 'hint' }, I18N.f('One row per line: {0}. Copy this into a spreadsheet, or paste lines from one here (commas or tabs) and press Import: the lines replace the rows of the table. The first line may name the columns in another order.', tdef.columns.map(c => c.k).join(', '))),
      ta, hasTag ? U.el('label', { class: 'row' }, make, I18N.t('Also make the tags that are not in the project yet (their type from dtype; float for a scale or offset with a fraction)')) : null, out);
    this.modal({ title: I18N.f('{0}: import / export', I18N.t(tdef.label)), body, buttons: [
      { label: 'Copy', onclick: () => { ta.select(); try { document.execCommand('copy'); } catch (_) {} return false; } },
      { label: 'Close' },
      { label: 'Import', primary: true, onclick: () => {
        const r = M.importRows(obj, tdef.key, tdef.columns, ta.value, hasTag && make.checked);
        out.innerHTML = '';
        if (r.errors.length) { out.append(U.el('div', { class: 'warn' }, I18N.t('Nothing was imported:')), U.el('pre', null, r.errors.slice(0, 50).join('\n'))); return false; }
        if (!r.rows.length) { out.append(U.el('div', { class: 'warn' }, I18N.t('There is no row to import.'))); return false; }
        const missing = r.unknownTags.filter(n => !r.made.includes(n));
        this.toast(I18N.f('{0} row(s) imported', r.rows.length) + (r.made.length ? ' · ' + I18N.f('{0} tag(s) made', r.made.length) : '')
          + (missing.length ? ' · ' + I18N.f('{0} tag(s) are not in the project yet: {1}', missing.length, missing.slice(0, 5).join(', ')) : ''), 5000);
      } }] });
  },
});
