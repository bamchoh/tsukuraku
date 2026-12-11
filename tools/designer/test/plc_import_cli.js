// What the designer's "Tags from a PLC file" makes of an export, without the designer (developer only):
//   node tools/designer/test/plc_import_cli.js <file> [<OPC UA node pattern>]   ->  JSON { format, driver, tags, map, skipped }
// tools/karakuri_check.py (plc-import) runs the result against a PLC simulator.
'use strict';
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');

const JS_DIR = path.join(__dirname, '..', 'renderer', 'js');
const file = process.argv[2];
if (!file) { console.error('usage: node plc_import_cli.js <file>'); process.exit(2); }
const ctx = vm.createContext({ console, refreshes: 0 });
vm.runInContext('var App = { refresh() {} };', ctx);
for (const f of ['util.js', 'schema.js', 'model.js', 'model_tags.js', 'model_design.js', 'model_texts.js', 'model_project.js', 'model_problems.js', 'model_connect.js', 'plc_import.js']) vm.runInContext(fs.readFileSync(path.join(JS_DIR, f), 'utf8'), ctx, { filename: f });
const { M, PLCI } = vm.runInContext('({ M, PLCI })', ctx);
const r = PLCI.parse(fs.readFileSync(file, 'utf8'), path.basename(file), { node: process.argv[3] });
if (r.error) { console.error(r.error); process.exit(1); }
M.newProject('plc', 320, 240);
M.st.project.tags = [];
M.st.project.drivers = [];
M.importPlc(r.driver, -1, r.items);
const p = JSON.parse(JSON.stringify(M.st.project));
console.log(JSON.stringify({ format: r.format, driver: r.driver, tags: p.tags, map: p.drivers[0].map,
  skipped: r.items.filter(it => it.reason).map(it => ({ plc: it.plc, reason: it.reason })) }, null, 1));
