// Spec drift: the keys of a project and their defaults, as the runtime reads them, against THE table of keys
// (tools/designer/renderer/js/schema.js; tools/skill/gen_reference.js turns it into src/check_schema.inc and the
// skill's widgets.md / drivers.md) and against what the designer and the README say. Issue #452, step "U0".
//
// It finds, place by place (a section such as "mail", the rows of a list such as "alarms.items", a widget type, a
// driver type and its tables):
//   not-in-table  a key that the runtime reads in that place (a literal in jstr / jnum / jbool / jhas / jget /
//                 driver_number / .contains / .value in the files of that place) and that the table does not list
//   not-read      a key that the table lists for a place and that no file of that place names
//   default       a default of the table ("d" of a key in schema.js, U1) that is not what the runtime uses (the literal
//                 default of its jnum / jstr ... call); a default that the README states (a "Default" column, or
//                 "Default N" in the row of the key) or the shown value of an empty select of the designer, that is
//                 not the table's (where the table has none: not the runtime's); a designer hint of a key the table
//                 has no default of ("default N" in schema.js / panels.js / props.js), that is not the runtime's
//   hint-default  a designer hint that still states a default the table has (the tooltip shows the table's: twice)
//   designer-name a name in a designer table's `always` list that is no column of that table
// Each known difference of today is a line of tools/spec_drift_allow.txt, with the reason. A new one fails; a line
// that no longer matches anything fails too (take it out).
//
//   node tools/spec_drift.js            report; exit 1 when there is something new or a stale allow-list line
//   node tools/spec_drift.js --all      also list what the allow-list covers
//   node tools/spec_drift.js --json     every finding as JSON (to make or check the allow-list)
// Plain Node, no packages. The test: tools/spec_drift.test.js (node --test; CI "Designer JS", CTest "spec_drift").
'use strict';
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');

const ROOT = path.join(__dirname, '..');
const SRC = path.join(ROOT, 'src');
const JS = path.join(ROOT, 'tools', 'designer', 'renderer', 'js');
const ALLOW = path.join(__dirname, 'spec_drift_allow.txt');
// (a test gives files of its own: run({ files: { 'src/mail.cpp': '...' } }) - the path from the root of the repository)
let GIVEN = {};
const read = f => { const rel = path.relative(ROOT, f).split(path.sep).join('/'); return (rel in GIVEN ? GIVEN[rel] : fs.readFileSync(f, 'utf8')).replace(/\r\n/g, '\n'); };

function loadSchema() {
  const ctx = vm.createContext({});
  vm.runInContext(read(path.join(JS, 'schema.js')), ctx, { filename: 'schema.js' });
  return vm.runInContext('SCHEMA', ctx);
}

// ------------------------------------------------------------------------------------------------ runtime files
// Which files of src/ read which place. A place of the table that is not here fails the test (say where it is read).
// own: files that read only (or mostly) this place - a key they read must be in the table of one of their places.
// shared: files that read the place among many others (driver.cpp, ui_widget.cpp ...): they count for "is it read"
// and give a default when the own files do not.
const LOG_SECTIONS = { alarms: 'alarm.cpp', data_log: 'data_log.cpp', operation_log: 'operation_log.cpp', system_log: 'project.cpp' };
const PROJECT_FILES = {
  display: { own: ['frame_pacer.cpp'], shared: ['project.cpp', 'main.cpp', 'platform_linux.cpp', 'platform_sdl.cpp', 'ui.cpp', 'splash.cpp'] },
  'display.touch': { own: ['touch_filter.cpp'], shared: ['project.cpp', 'platform_linux.cpp'] },
  theme: { shared: ['project.cpp', 'ui.cpp', 'ui_style.cpp'] },
  font: { shared: ['project.cpp', 'ui_style.cpp', 'font_cmap.cpp'] },
  tags: { own: ['tag.cpp'], shared: ['project.cpp'] },
  alarms: { own: ['alarm.cpp'] }, 'alarms.items': { own: ['alarm.cpp'] }, 'alarms.items.procedure': { own: ['alarm.cpp'] },
  'alarms.items.procedure.steps': { own: ['alarm.cpp'] }, comm_alarm: { own: ['alarm.cpp'], shared: ['driver.cpp'] },
  data_log: { own: ['data_log.cpp'] }, 'data_log.groups': { own: ['data_log.cpp'] },
  operation_log: { own: ['operation_log.cpp'] }, system_log: { own: ['system_log.cpp'], shared: ['project.cpp'] },
  recipes: { own: ['recipe.cpp'], shared: ['recipe_view.cpp'] }, 'recipes.books': { own: ['recipe.cpp'] },
  'recipes.books.items': { own: ['recipe.cpp'] }, 'recipes.books.recipes': { own: ['recipe.cpp'] },
  'recipes.messages': { own: ['recipe.cpp'], shared: ['recipe_view.cpp'] },
  scripts: { own: ['script.cpp'] }, simulation: { shared: ['project.cpp', 'driver_sim.cpp', 'driver.cpp'] },
  'simulation.items': { own: ['driver_sim.cpp'] },
  key_management: { own: ['key_service.cpp'], shared: ['system_keys.cpp'] }, screen_saver: { own: ['screen_saver.cpp'] },
  locale: { own: ['locale_fmt.cpp'] }, remote: { own: ['vnc.cpp'] }, mail: { own: ['mail.cpp'] }, 'mail.alarms': { own: ['mail.cpp'] },
  uploads: { own: ['upload.cpp'], shared: ['net_upload.cpp'] }, scanner: { own: ['scanner.cpp'], shared: ['pcsc_reader.cpp'] },
  equipment: { own: ['check_equipment.cpp'] },     // (names only: the check reads it, the runtime does not)
  usability: { shared: ['usability.cpp'] }, widget_usability: { shared: ['usability.cpp'] },     // (the usability check only: #368)
  transfers: { own: ['data_transfer.cpp'] }, 'transfers.when': { own: ['data_transfer.cpp'] }, sound: { own: ['sound.cpp'], shared: ['sound_output.cpp'] }, schedules: { own: ['schedule.cpp'] },
  // objects inside a widget
  bind: { shared: ['ui_binding.cpp', 'ui_input.cpp'] }, 'chart.series': { shared: ['ui_widget.cpp'] }, 'trend.tags': { own: ['trend_view.cpp'] }, 'trend.limits': { own: ['trend_view.cpp'] },
  'xy_chart.series': { own: ['xy_chart_view.cpp'] }, 'table.columns': { own: ['table_view.cpp'] }, 'table.cell': { own: ['table_view.cpp'], shared: ['ui_binding.cpp'] },
  'meter.zones': { own: ['meter_view.cpp'] }, held_feedback: { own: ['held_feedback.cpp'] }, 'alarm_list.labels': { own: ['alarm_view.cpp'] }, 'alarm_summary.labels': { own: ['alarm_summary_view.cpp'] },
  'recipe_table.labels': { own: ['recipe_view.cpp'] }, 'trend.labels': { own: ['trend_view.cpp'] },
};
const WIDGET_SHARED = ['ui_widget.cpp', 'ui_input.cpp', 'ui_binding.cpp', 'ui_style.cpp', 'ui.cpp', 'ui_action.cpp', 'access.cpp'];
const WIDGET_OWN = { trend: ['trend_view.cpp'], bar_chart: ['bar_chart_view.cpp'], recipe_table: ['recipe_view.cpp'], xy_chart: ['xy_chart_view.cpp'],
  table: ['table_view.cpp'], datetime_input: ['datetime_view.cpp'], meter: ['meter_view.cpp'], log_view: ['log_view.cpp'],
  alarm_summary: ['alarm_summary_view.cpp'], alarm_list: ['alarm_view.cpp'], alarm_banner: ['alarm_view.cpp'], shape: ['shape_view.cpp'], line: ['shape_view.cpp'] };
const DRIVER_OWN = { sim: ['driver_sim.cpp'], modbus_tcp: ['driver_modbus.cpp', 'modbus_link.cpp'], modbus_rtu: ['driver_modbus.cpp', 'modbus_link.cpp', 'serial_ports.cpp'],
  modbus_ascii: ['driver_modbus.cpp', 'modbus_link.cpp'], slmp: ['driver_slmp.cpp', 'slmp.cpp'], fins: ['driver_fins.cpp', 'fins.cpp'],
  s7: ['driver_s7.cpp', 's7.cpp'], enip: ['driver_enip.cpp', 'enip.cpp'], mqtt: ['driver_mqtt.cpp', 'mqtt.cpp'],
  opcua_client: ['driver_opcua_client.cpp'], opcua_server: ['driver_opcua.cpp'] };
const DRIVER_SHARED = ['driver.cpp', 'alarm.cpp', 'comm_watch.cpp', 'device_state.cpp', 'system_driver.cpp'];

// ------------------------------------------------------------------------------------------------ the C++ reads
// A read: the call up to its key. What follows the key, up to the end of the call, is the default (defaultsOf).
const KEY = String.raw`"([A-Za-z_][A-Za-z0-9_.]*)"`;
const READS = [
  new RegExp(String.raw`\b(?:jstr|jstr_opt|jnum|jbool|jhas|jget|jint)\(\s*[^;]*?,\s*` + KEY + String.raw`\s*(?=[,)])`, 'g'),
  new RegExp(String.raw`(?:\.|->)(?:contains|value)\(\s*` + KEY + String.raw`\s*(?=[,)])`, 'g'),
];
// driver_number(cfg, "modbus_tcp" | type(), "key", dflt): the type is a literal or the type of the file's drivers
const DRIVER_NUMBER = new RegExp(String.raw`\bdriver_number(?:_range)?\(\s*[^,]+,\s*(?:"([a-z_0-9]+)"|[^,]+),\s*` + KEY + String.raw`\s*(?=[,)])`, 'g');
// if(... !jget(*section, "commit_s")) cfg.commit_s = 1;  - the default of this file, over the one of a shared file
const OVERRIDE = new RegExp(String.raw`!\s*(?:jget|jhas)\([^;]*?` + KEY + String.raw`\s*\)\s*\)\s*[\w.>\-\[\]]+\s*=\s*([^;]+);`, 'g');
// the log sections: parse_log_config(section, dir, "logs/x.db", rows) / log_max_rows(section, rows, ...)
const LOG_CONFIG = /\bparse_log_config\([^,]+,[^,]+,\s*"([^"]+)",\s*(\d+)\)/g;
const LOG_ROWS = /\blog_max_rows\([^,]+,\s*(\d+)\s*,/g;

// The named numbers of src/ (constexpr int kAlarmFloodCount = 10;) - a default may be one. One name, one value.
let CONSTANTS = null;
function constants() {
  if (CONSTANTS) return CONSTANTS;
  const seen = new Map();
  for (const f of fs.readdirSync(SRC).filter(f => /\.(hpp|cpp)$/.test(f)))
    for (const m of read(path.join(SRC, f)).matchAll(/\b(k[A-Z]\w*)\s*(?:=\s*|\{\s*)(-?\d+(?:\.\d+)?)\s*[;}]/g)) {
      if (!seen.has(m[1])) seen.set(m[1], m[2]); else if (seen.get(m[1]) !== m[2]) seen.set(m[1], null);
    }
  CONSTANTS = new Map([...seen].filter(([, v]) => v !== null));
  return CONSTANTS;
}
// The text of the rest of a call from `i` (just after its key): ", dflt)" -> "dflt"; "" when there is no default.
function restOfCall(code, i) {
  let j = i;
  while (/\s/.test(code[j])) j++;
  if (code[j] !== ',') return '';
  let depth = 0, k = j + 1;
  for (; k < code.length; k++) {
    const c = code[k];
    if (c === '"') { k++; while (k < code.length && code[k] !== '"') k += code[k] === '\\' ? 2 : 1; continue; }
    if (c === '(' || c === '{' || c === '[') depth++;
    else if (c === ')' || c === '}' || c === ']') { if (depth === 0) break; depth--; }
    else if (c === ',' && depth === 0) break;
    else if (c === ';') return '';
  }
  return code.slice(j + 1, k).trim();
}
// The values of a default: a number, a "text", true / false, a named number (kName), or "c ? a : b" of those.
// Anything else (a variable, a call) gives none: nothing to compare with.
function defaultsOf(expr) {
  const one = e => {
    e = e.trim();
    if (/^-?\d+(\.\d+)?$/.test(e) || e === 'true' || e === 'false') return e;
    if (/^"(?:[^"\\]|\\.)*"$/.test(e)) return JSON.parse(e);
    if (/^std::string\("(?:[^"\\]|\\.)*"\)$/.test(e)) return JSON.parse(e.slice(12, -1));
    if (constants().has(e)) return constants().get(e);
    return undefined;
  };
  const t = /^[^?"]*\?\s*([^:?]+?)\s*:\s*([^:?]+)$/.exec(expr);
  const vals = t ? [one(t[1]), one(t[2])] : [one(expr)];
  return vals.every(v => v !== undefined) ? vals : [];
}

// The code of a C++ file without its comments (strings kept, line breaks kept: line numbers stay right).
function stripComments(t) {
  let out = '', i = 0;
  while (i < t.length) {
    const c = t[i], n = t[i + 1];
    if (c === '"' || c === '\'') {
      if (c === '"' && t[i - 1] === 'R') {                         // R"delim( ... )delim"
        const m = /^"([^(\s]*)\(/.exec(t.slice(i));
        if (m) { const end = t.indexOf(')' + m[1] + '"', i); const j = end < 0 ? t.length : end + m[1].length + 2; out += t.slice(i, j); i = j; continue; }
      }
      let j = i + 1;
      while (j < t.length && t[j] !== c && t[j] !== '\n') j += t[j] === '\\' ? 2 : 1;
      out += t.slice(i, j + 1); i = j + 1;
    } else if (c === '/' && n === '/') {
      while (i < t.length && t[i] !== '\n') i++;
    } else if (c === '/' && n === '*') {
      const end = t.indexOf('*/', i + 2), j = end < 0 ? t.length : end + 2;
      out += t.slice(i, j).replace(/[^\n]/g, ''); i = j;
    } else { out += c; i++; }
  }
  return out;
}

// file -> { code, lines, reads: [{key, line, dflt}], drv: [{type, key, line, dflt}], overrides: {key: [v]}, logPath, logRows }
const FILES = new Map();
function cpp(name) {
  if (FILES.has(name)) return FILES.get(name);
  const file = path.join(SRC, name);
  const f = { name, exists: fs.existsSync(file), code: '', reads: [], drv: [], overrides: {}, log: {} };
  FILES.set(name, f);
  if (!f.exists) return f;
  f.code = stripComments(read(file));
  const lineOf = idx => f.code.slice(0, idx).split('\n').length;
  for (const re of READS) for (const m of f.code.matchAll(re))
    f.reads.push({ key: m[1], line: lineOf(m.index), dflts: defaultsOf(restOfCall(f.code, m.index + m[0].length)) });
  for (const m of f.code.matchAll(DRIVER_NUMBER))
    f.drv.push({ type: m[1] || null, key: m[2], line: lineOf(m.index), dflts: defaultsOf(restOfCall(f.code, m.index + m[0].length)) });
  for (const m of f.code.matchAll(OVERRIDE)) (f.overrides[m[1]] = f.overrides[m[1]] || []).push(...defaultsOf(m[2]));
  for (const m of f.code.matchAll(LOG_CONFIG)) { f.log.path = m[1]; f.log.max_rows = m[2]; }
  for (const m of f.code.matchAll(LOG_ROWS)) f.log.max_rows = f.log.max_rows || m[1];
  return f;
}
const names = (f, key) => f.code.includes('"' + key + '"') || (key === 'max_rows' && f.log.max_rows !== undefined);

// ------------------------------------------------------------------------------------------------ the table
// place -> { keys: Set, own: [files], shared: [files], kind } from schema.js
function buildPlaces(S) {
  const P = new Map();
  const add = (place, keys, files, kind) => P.set(place, { place, keys: new Set(keys), own: files.own || [], shared: files.shared || [], kind });
  const ks = l => l.map(f => f.k);
  for (const [place, keys] of Object.entries(S.projectKeys)) {
    if (place === 'log_db') continue;
    const files = PROJECT_FILES[place];
    if (!files) throw new Error('tools/spec_drift.js: the place "' + place + '" of schema.js projectKeys has no runtime files - add it to PROJECT_FILES');
    add(place, keys, files, 'project');
  }
  // the keys of a log database are read by each log section (logdb.cpp parse_log_config, or the section itself)
  for (const [sec, file] of Object.entries(LOG_SECTIONS)) {
    const p = P.get(sec);
    for (const k of S.projectKeys.log_db) p.keys.add(k);
    p.logdb = true;
    if (sec !== 'system_log') p.shared = p.shared.concat(['logdb.cpp']);
    if (!p.own.includes(file) && !p.shared.includes(file)) p.shared = p.shared.concat([file]);
  }
  // widgets: the keys of every widget, and per type its own props
  add('widget', ks(S.common).concat(ks(S.flags), ks(S.flex), ks(S.access), S.widgetKeys, S.styleSelectors), { shared: WIDGET_SHARED.concat(...Object.values(WIDGET_OWN)) }, 'widget');
  add('screen', S.screenKeys, { shared: ['ui.cpp', 'project.cpp', 'ui_widget.cpp', 'ui_action.cpp'] }, 'widget');
  for (const [t, d] of Object.entries(S.types))
    add('widget:' + t, ks(d.props).concat(d.series ? ['series'] : [], S.typeExtraKeys[t] || []), { own: WIDGET_OWN[t] || [], shared: WIDGET_SHARED }, 'widget');
  add('style', Object.keys(S.styleKeys), { shared: ['ui_style.cpp'] }, 'widget');
  add('events', S.events, { shared: ['ui_action.cpp', 'ui_widget.cpp'] }, 'widget');
  add('bindkind', S.bindKinds, { shared: ['ui_binding.cpp'] }, 'widget');
  add('animate', S.animate.keys, { shared: ['ui_binding.cpp', 'ui_widget.cpp'] }, 'widget');
  for (const [a, fields] of Object.entries(S.actions)) add('action:' + a, ks(fields), { shared: ['ui_action.cpp', 'ui_widget.cpp'] }, 'widget');
  // drivers: as gen_reference.js generateInc
  const K = S.driverKeys;
  for (const [type, d] of Object.entries(S.drivers)) {
    if (!DRIVER_OWN[type]) throw new Error('tools/spec_drift.js: the driver "' + type + '" of schema.js has no runtime files - add it to DRIVER_OWN');
    const tables = d.tables || (d.table ? [d.table] : []);
    add('drv:' + type, K.all.concat(ks(d.fields), tables.map(t => t.key), K.more[type] || []), { own: DRIVER_OWN[type], shared: DRIVER_SHARED }, 'driver');
    for (const t of tables)
      add('drv:' + type + '.' + t.key, ks(t.columns).concat(K.rows[type + '.' + t.key] || []), { own: DRIVER_OWN[type], shared: DRIVER_SHARED }, 'driver');
  }
  return P;
}

// The runtime defaults of a key in a place: those of its own files (an override such as "commit_s = 1" first), else
// of the shared files. A Set of strings; empty = no literal default found.
function runtimeDefaults(p, key) {
  const fromFiles = list => {
    const out = new Set();
    for (const f of list.map(cpp)) {
      for (const v of f.overrides[key] || []) out.add(String(v));
      if (out.size) continue;
      for (const r of f.reads) if (r.key === key) for (const v of r.dflts) if (v !== '') out.add(String(v));   // ("": absent)
      const type = p.place.slice(4).split('.')[0];
      if (p.kind === 'driver') for (const r of f.drv) if (r.key === key && (r.type === type || (r.type === null && p.own.includes(f.name)))) for (const v of r.dflts) out.add(String(v));
      if (p.logdb && f.log[key] !== undefined && LOG_SECTIONS[p.place] === f.name) out.add(String(f.log[key]));
    }
    return out;
  };
  const own = fromFiles(p.logdb ? [LOG_SECTIONS[p.place]] : p.own);
  return own.size ? own : fromFiles(p.shared.filter(f => !(p.logdb && f === LOG_SECTIONS[p.place])));
}

// ------------------------------------------------------------------------------------------------ what the designer says
// "default 5", "default: 5", "(default on)"; the value must look like one (a number, on / off, true / false, a path).
function hintDefaults(text) {
  const out = new Set();
  for (const m of String(text || '').matchAll(/\bdefault:?\s+(`[^`]+`|"[^"]+"|-?\d[\d.]*|on|off|true|false|[\w./-]+\.[a-z]{2,4})(?![\w])/gi)) out.add(norm(m[1]));
  return out;
}
function norm(v) {
  v = String(v).trim();
  for (let w = ''; w !== v;) { w = v; v = v.replace(/^[`"']|[`"']$/g, '').trim(); }
  v = v.toLowerCase();
  v = v.replace(/\s*\(default\)$/, '');
  if (/^-?\d+\.0+$/.test(v)) v = v.replace(/\.0+$/, '');
  return { on: 'true', off: 'false' }[v] || v;
}

// The designer's hints, place by place: schema.js (from the object: widgets, actions, drivers) and panels.js / props.js
// (from the source text: the project's settings pages). -> [{ place, key, values: Set, where }]
function designerHints(S, P) {
  const out = [];
  // (the shown value of an empty select is the select's own: compared with the table, never a hint that says it twice)
  const fromField = (place, f, where) => {
    const v = hintDefaults(f.hint);
    if (v.size) out.push({ place, key: f.k, values: v, where });
    if (f.t === 'select' && typeof f.empty === 'string' && f.empty && !f.empty.startsWith('(')) out.push({ place, key: f.k, values: new Set([norm(f.empty)]), where, select: true });
  };
  for (const [t, d] of Object.entries(S.types)) for (const f of d.props) fromField('widget:' + t, f, 'schema.js types.' + t);
  for (const f of S.common.concat(S.flags, S.flex, S.access)) fromField('widget', f, 'schema.js common');
  for (const [a, fields] of Object.entries(S.actions)) for (const f of fields) fromField('action:' + a, f, 'schema.js actions.' + a);
  for (const [type, d] of Object.entries(S.drivers)) {
    for (const f of d.fields) fromField('drv:' + type, f, 'schema.js drivers.' + type);
    for (const t of d.tables || (d.table ? [d.table] : [])) for (const f of t.columns) fromField('drv:' + type + '.' + t.key, f, 'schema.js drivers.' + type + '.' + t.key);
  }
  for (const file of ['panels.js', 'props.js']) out.push(...sourceHints(read(path.join(JS, file)), file, P));
  return out;
}

// panels.js: a field is { k: 'key', ..., hint: '...' } or Props.row('key', editor, 'hint'). Its place: the only
// project place whose table has the key, else the one named by the next `fk + '.<x>'` of the form (PANEL_SUFFIX), else
// the method it is in (PANEL_METHOD). A field of a project page whose place cannot be told fails the test.
const PANEL_SUFFIX = { display: 'display', touch: 'display.touch', scanner: 'scanner', sys: 'system_access', ss: 'screen_saver', remote: 'remote',
  snd: 'sound', mail: 'mail', 'mail.alarms': 'mail.alarms', upl: 'uploads', xfer: 'transfers', sched: 'schedules', locale: 'locale', theme: 'theme', font: 'font' };
// (LOG_DB_FIELDS: the keys of every log section; renderLogs: the section('<name>' ...) the field is in)
const PANEL_METHOD = { renderUsers: 'users', renderRecipes: 'recipes', renderScripts: 'scripts', renderTexts: 'project', renderProject: 'project' };
// places of the project pages that are not in schema.js projectKeys (src/access.cpp has their keys): their hints are
// not compared (no table to compare with yet: U1)
const NOT_IN_TABLE = new Set(['project', 'users', 'system_access']);
function sourceHints(text, file, P) {
  const out = [];
  const lines = text.split('\n');
  const lineAt = idx => text.slice(0, idx).split('\n').length;
  const methodAt = idx => { for (let i = lineAt(idx) - 1; i >= 0; i--) { const m = /^  ([A-Za-z_]+)\(/.exec(lines[i]); if (m) return m[1]; } return null; };
  const projectPlaces = [...P.values()].filter(p => p.kind === 'project');
  const fields = [];
  for (const m of text.matchAll(/\{\s*k:\s*'([a-z_]+)'((?:[^{}]|\{[^{}]*\})*)\}/g)) {
    const body = m[2], hint = /hint:\s*'((?:[^'\\]|\\.)*)'/.exec(body), empty = /empty:\s*'([^']*)'/.exec(body), sel = /t:\s*'select'/.test(body);
    const values = hintDefaults(hint && hint[1]);
    if (values.size) fields.push({ key: m[1], values, idx: m.index });
    if (sel && empty && empty[1] && !empty[1].startsWith('(')) fields.push({ key: m[1], values: new Set([norm(empty[1])]), idx: m.index, select: true });
  }
  for (const m of text.matchAll(/Props\.row\('([a-z_]+)',[^\n]*?,\s*'((?:[^'\\]|\\.)*)'\)/g)) {
    const values = hintDefaults(m[2]);
    if (values.size) fields.push({ key: m[1], values, idx: m.index });
  }
  // a LOG_DB_FIELDS(path, rows, commit) call: the defaults of that log section
  for (const m of text.matchAll(/LOG_DB_FIELDS\('([^']+)',\s*(\d+)(?:,\s*(\d+))?\)/g)) {
    const sec = Object.entries(LOG_SECTIONS).find(([s]) => m[1].includes(s.replace('_log', '').replace('alarms', 'alarm')));
    if (!sec) continue;
    const where = file + ':' + lineAt(m.index);
    out.push({ place: sec[0], key: 'path', values: new Set([norm(m[1])]), where }, { place: sec[0], key: 'max_rows', values: new Set([m[2]]), where });
    if (m[3]) out.push({ place: sec[0], key: 'commit_s', values: new Set([m[3]]), where });
  }
  for (const f of fields) {
    const where = file + ':' + lineAt(f.idx), select = f.select;
    const method = methodAt(f.idx);
    if (file === 'panels.js' && method === 'LOG_DB_FIELDS') {
      // the generic keys of every log section (the ones the call gives are added above)
      if (/'\s*\+\s*\w+\s*\+\s*'/.test(lines[lineAt(f.idx) - 1])) continue;
      for (const sec of Object.keys(LOG_SECTIONS)) out.push({ place: sec, key: f.key, values: f.values, where, select });
      continue;
    }
    if (file !== 'panels.js') { const c = projectPlaces.filter(p => p.keys.has(f.key)); if (c.length === 1) out.push({ place: c[0].place, key: f.key, values: f.values, where, select }); continue; }
    let place = null;
    const cands = projectPlaces.filter(p => p.keys.has(f.key));
    if (cands.length === 1) place = cands[0].place;
    if (!place) {
      for (const m of text.slice(f.idx).matchAll(/fk \+ '\.([a-z_.]+)'/g)) {
        const p = PANEL_SUFFIX[m[1]];
        if (p && P.has(p) && P.get(p).keys.has(f.key)) { place = p; break; }
        if (p) break;
      }
    }
    if (!place && method in PANEL_METHOD && PANEL_METHOD[method]) place = PANEL_METHOD[method];
    if (!place && method === 'renderLogs') { const sec = [...text.slice(0, f.idx).matchAll(/section\('([a-z_]+)'/g)].pop(); if (sec && P.has(sec[1]) && P.get(sec[1]).keys.has(f.key)) place = sec[1]; }
    if (place && NOT_IN_TABLE.has(place)) continue;
    out.push({ place: place || '?', key: f.key, values: f.values, where, select });
  }
  return out;
}

// The names of a designer table's `always` list (the columns that are never dimmed) that are no column of the table
// (panels.js tableEditor calls and schema.js tables).
function designerNames(S, P) {
  const out = [];
  const check = (place, names, where) => {
    const p = P.get(place);
    for (const n of names) if (p && !p.keys.has(n)) out.push({ check: 'designer-name', place, key: n, what: 'in the designer table list of ' + where + ', no column of ' + place });
  };
  for (const [type, d] of Object.entries(S.drivers))
    for (const t of d.tables || (d.table ? [d.table] : [])) check('drv:' + type + '.' + t.key, t.always || [], 'schema.js drivers.' + type + '.' + t.key);
  const panels = read(path.join(JS, 'panels.js'));
  for (const m of panels.matchAll(/tableEditor\(\s*\w+,\s*\{\s*key:\s*'([a-z_]+)'[^\n]*?always:\s*\[([^\]]*)\]/g)) {
    const names = [...m[2].matchAll(/'([a-z_]+)'/g)].map(x => x[1]);
    // (its place: the project place "<section>.<key>" that has most of the names)
    const place = [...P.keys()].find(p => p.endsWith('.' + m[1]) && P.get(p).kind === 'project' &&
      [...P.get(p).keys].filter(k => names.includes(k)).length >= names.length / 2);
    const where = 'panels.js:' + panels.slice(0, m.index).split('\n').length;
    if (!place) out.push({ check: 'designer-name', place: '?', key: m[1], what: 'cannot tell the table of the tableEditor at ' + where + ' - see designerNames in tools/spec_drift.js' });
    else check(place, names, where);
  }
  return out;
}

// ------------------------------------------------------------------------------------------------ what the README says
// A Default column ("| Key | Default | Description |") or "Default N" in the row of the key. Its place: the section it is
// in (README_HEADINGS: the first heading above whose text has the words), else the only place whose table has the key.
const README_HEADINGS = [
  ['Driver: sim', 'drv:sim'], ['Driver: modbus_rtu', 'drv:modbus_rtu|drv:modbus_ascii'], ['Driver: modbus_tcp', 'drv:modbus_tcp'], ['Driver: slmp', 'drv:slmp'],
  ['Driver: fins', 'drv:fins'], ['Driver: s7', 'drv:s7'], ['Driver: enip', 'drv:enip'], ['Driver: mqtt', 'drv:mqtt'],
  ['Driver: opcua_client', 'drv:opcua_client'], ['Driver: opcua_server', 'drv:opcua_server'],
  ['Alarms (`alarms`)', 'alarms'], ['Data log (`data_log`)', 'data_log'], ['Operation log', 'operation_log'], ['System log', 'system_log'],
  ['Logging', 'log_db'], ['Recipes (`recipes`)', 'recipes'], ['Mail (`mail`)', 'mail'], ['Uploading the logs', 'uploads'],
  ['Scripts (Lua)', 'scripts'], ['Screen saver', 'screen_saver'], ['Remote display', 'remote'], ['Barcode and card readers', 'scanner'],
  ['Data transfer between devices', 'transfers'], ['Sound (touch sound', 'sound'], ['Schedules', 'schedules'], ['Key management', 'key_management'],
  ['Touch jitter', 'display.touch'], ['Dates and numbers on the screen', 'locale'], ['`trend`', 'widget:trend'], ['`bar_chart`', 'widget:bar_chart'],
  ['XY chart', 'widget:xy_chart'], ['Table: `table`', 'widget:table'], ['Meter: `meter`', 'widget:meter'], ['`log_view`', 'widget:log_view'],
  ['`alarm_summary`', 'widget:alarm_summary'], ['`alarm_list`', 'widget:alarm_list'], ['`recipe_table`', 'widget:recipe_table'],
];
function readmeDefaults(P) {
  const lines = read(path.join(ROOT, 'README.md')).split('\n');
  const out = [];
  let inCode = false, heading = null, defaultCol = -1;
  for (let i = 0; i < lines.length; i++) {
    const l = lines[i];
    if (l.startsWith('```')) { inCode = !inCode; continue; }
    if (inCode) continue;
    const h = /^#{1,6} (.*)/.exec(l);
    if (h) { const hit = README_HEADINGS.find(([w]) => h[1].includes(w)); heading = hit ? hit[1] : null; continue; }
    if (!l.startsWith('|')) { defaultCol = -1; continue; }
    const cells = l.split(/(?<!\\)\|/).slice(1, -1).map(c => c.trim());
    if (cells.some(c => /^Default$/i.test(c))) { defaultCol = cells.findIndex(c => /^Default$/i.test(c)); continue; }
    const km = /^`([a-z_][a-z0-9_]*)`$/.exec(cells[0] || '');
    if (!km) continue;                                     // (rows of several keys are not read)
    const key = km[1];
    let values = new Set();
    if (defaultCol > 0 && cells[defaultCol] !== undefined) {
      for (const m of cells[defaultCol].matchAll(/`([^`]+)`|(?<![\w.])(-?\d+(?:\.\d+)?)(?![\w.])/g)) values.add(norm(m[1] || m[2]));
    } else {
      values = hintDefaults(cells.slice(1).join(' | '));
    }
    if (!values.size) continue;
    let place = heading;
    if (place && place.includes('|') && place.split('|').every(x => P.has(x) && P.get(x).keys.has(key))) { /* a section of several places */ }
    else if (place === 'log_db' || !place || !(P.has(place) && P.get(place).keys.has(key))) {
      const c = [...P.values()].filter(p => p.keys.has(key) && (place === 'log_db' ? p.logdb : true));
      place = place === 'log_db' ? 'log_db' : (c.length === 1 ? c[0].place : null);
    }
    if (place) out.push({ place, key, values, where: 'README.md:' + (i + 1) });
  }
  return out;
}

// The keys of the other table, src/access.cpp: the sections of a project (project_sections) and the keys of "users"
// and "system_access" (access_keys). Not schema.js yet: only used to know a key at all.
function accessKeys() {
  const code = cpp('access.cpp').code;
  return [...code.matchAll(/\{\s*"([a-z_.]+)",\s*K::/g)].map(m => m[1])
    .concat([...code.matchAll(/\{\s*"(?:users|users\.list|system_access)",\s*"([a-z_]+)",\s*(?:true|false)/g)].map(m => m[1]));
}

// ------------------------------------------------------------------------------------------------ the checks
function findings() {
  const S = loadSchema();
  const P = buildPlaces(S);
  const out = [];
  // the files of a place must be there (a renamed file would make every key "not read")
  for (const p of P.values()) for (const f of p.own.concat(p.shared)) if (!cpp(f).exists) throw new Error('tools/spec_drift.js: src/' + f + ' (a file of ' + p.place + ') does not exist - fix the file lists at the top');

  // not-read: a key of the table that no file of its place names
  for (const p of P.values()) for (const key of p.keys) {
    const files = p.own.concat(p.shared);
    if (!files.some(f => names(cpp(f), key))) out.push({ check: 'not-read', place: p.place, key, what: 'in schema.js, named in none of ' + files.join(', ') });
  }

  // not-in-table: a key that an own file reads (literally) and no place of that file has
  const placesOf = new Map();
  for (const p of P.values()) for (const f of p.own) (placesOf.get(f) || placesOf.set(f, []).get(f)).push(p);
  for (const [f, ps] of placesOf) {
    const known = new Set(ps.flatMap(p => [...p.keys]));
    // (a widget's own file also reads the keys of every widget: "labels", "bind" and what a binding holds)
    if (ps.some(p => p.kind === 'widget')) for (const k of [...P.get('widget').keys, ...P.get('bind').keys]) known.add(k);
    const seen = new Set();
    for (const r of cpp(f).reads.concat(cpp(f).drv)) {
      if (known.has(r.key) || seen.has(r.key)) continue;
      seen.add(r.key);
      out.push({ check: 'not-in-table', place: ps.map(p => p.place).sort()[0], key: r.key, what: 'read in src/' + f + ':' + r.line + ', not in the table of ' + [...new Set(ps.map(p => p.place))].join(' / ') });
    }
  }
  // ... and in a shared file (project.cpp, driver.cpp, ui_widget.cpp ...), a key that no place of the table has at all.
  // Its place: the file ("src:project.cpp"). The sections, "users" and "system_access" have their keys in src/access.cpp.
  const everyKey = new Set([...P.values()].flatMap(p => [...p.keys]).concat(accessKeys()));
  const shared = [...new Set([...P.values()].flatMap(p => p.shared))].filter(f => !placesOf.has(f)).sort();
  for (const f of shared) {
    const seen = new Set();
    for (const r of cpp(f).reads.concat(cpp(f).drv)) {
      if (everyKey.has(r.key) || seen.has(r.key)) continue;
      seen.add(r.key);
      out.push({ check: 'not-in-table', place: 'src:' + f, key: r.key, what: 'read in src/' + f + ':' + r.line + ', in no place of the table' });
    }
  }

  // default (U1): the table's default ("d" of a field of schema.js, or of its `values`) against the runtime's literal one
  // (the defaults of a key in the table: "d", and "dPC" where a PC build has another - key_management.enabled)
  const tableDefault = (place, key) => { const s = S.specs(place)[key]; return s && s.d !== undefined ? [s.d].concat(s.dPC !== undefined ? [s.dPC] : []).map(norm) : undefined; };
  for (const p of P.values()) {
    if (p.kind === 'widget' && !p.place.startsWith('widget')) continue;            // (styles, events, actions: no defaults in the table)
    for (const key of p.keys) {
      const d = tableDefault(p.place, key);
      if (d === undefined) continue;
      const rt = new Set([...runtimeDefaults(p, key)].map(norm));
      if (rt.size && !d.some(x => rt.has(x))) out.push({ check: 'default', place: p.place, key, by: 'table', what: 'table ' + d.join(' / ') + ' (schema.js), runtime ' + [...rt].join(' / ') });
    }
  }
  // ... and what the README states (a "Default" column, "Default N") against the table's, or the runtime's where the table
  // has none; a designer hint that still states a default the table has is said twice (the tooltip shows the table's):
  // "hint-default". A hint of a key the table has no default of is compared with the runtime, as before.
  const said = designerHints(S, P).map(x => ({ ...x, by: 'designer' })).concat(readmeDefaults(P).map(x => ({ ...x, by: 'README' })));
  for (const s of said) {
    if (s.place === '?') { out.push({ check: 'default', place: '?', key: s.key, what: 'cannot tell the place of the hint at ' + s.where + ' - add it to PANEL_SUFFIX / PANEL_METHOD in tools/spec_drift.js' }); continue; }
    // (the README's "Logging" table: the keys of the data log, the alarms and the operation log; the system log has its own)
    // (a README section of several places - "modbus_rtu / modbus_ascii": "drv:modbus_rtu|drv:modbus_ascii")
    const several = s.place === 'log_db' || s.place.includes('|');
    const places = s.place === 'log_db' ? [...P.values()].filter(p => p.logdb && p.place !== 'system_log') : s.place.split('|').map(x => P.get(x)).filter(Boolean);
    if (!places.length) continue;
    const table = places.map(p => tableDefault(p.place, s.key));
    const fromTable = table.every(d => d !== undefined);
    if (s.by === 'designer' && fromTable && !s.select) {
      out.push({ check: 'hint-default', place: s.place, key: s.key, what: 'the hint at ' + s.where + ' states a default (' + [...s.values].join(' / ') + '): the table has it (' + table.join(' / ') + ')' });
      continue;
    }
    const ref = fromTable ? new Set(table.flat()) : new Set(places.flatMap(p => [...runtimeDefaults(p, s.key)].map(norm)));
    if (process.argv.includes('--debug')) console.error('compare', s.by, s.place, s.key, [...s.values].join('/'), '<->', [...ref].join('/'), s.where);
    if (!ref.size) continue;                             // no literal default in the code: nothing to compare with
    // ("alarm.db" for "logs/alarm.db": the README shortens a list of paths)
    const same = (a, b) => a === b || (b.includes('/') && b.endsWith('/' + a));
    const wrong = [...s.values].filter(v => ![...ref].some(r => same(v, r)));
    // a place with several defaults (commit_s: 1 for alarms, 5 for the data log) - a text that names only one is wrong
    const missing = several ? [...ref].filter(r => ![...s.values].some(v => same(v, r))) : [];
    if (wrong.length || missing.length)
      out.push({ check: 'default', place: s.place, key: s.key, by: s.by,
                 what: s.by + ' ' + [...s.values].join(' / ') + ' (' + s.where + '), ' + (fromTable ? 'table ' : 'runtime ') + [...ref].join(' / ') });
  }
  out.push(...designerNames(S, P));
  return out;
}

// ------------------------------------------------------------------------------------------------ the allow-list
// One line per known difference:  check | place | key | what differs | why | to fix in U1 / on purpose
// A line covers the findings of that check, place and key (and, for "default", of that source: designer / README,
// written first in "what differs").
function loadAllow() {
  const out = [];
  read(ALLOW).split('\n').forEach((l, i) => {
    if (!l.trim() || l.startsWith('#')) return;
    const c = l.split('|').map(x => x.trim());
    if (c.length !== 6 || !c.every(Boolean) || !/^(to fix in U1|on purpose)$/.test(c[5]))
      throw new Error('tools/spec_drift_allow.txt:' + (i + 1) + ': a line is  check | place | key | what differs | why | to fix in U1 (or: on purpose)');
    out.push({ check: c[0], place: c[1], key: c[2], what: c[3], line: i + 1, used: false });
  });
  return out;
}
const covers = (a, f) => a.check === f.check && a.place === f.place && a.key === f.key && (f.check !== 'default' || a.what.split(' ')[0] === f.by);

function run(opts = {}) {
  GIVEN = opts.files || {};
  FILES.clear();
  CONSTANTS = null;
  const all = findings();
  const allow = loadAllow();
  const fresh = [];
  for (const f of all) {
    const a = allow.find(x => covers(x, f));
    if (a) { a.used = true; f.allowed = a.line; } else fresh.push(f);
  }
  return { all, fresh, stale: allow.filter(a => !a.used) };
}

const HOW = {
  'not-in-table': 'The runtime reads a key that the table does not list. If projects may write it: add it to tools/designer/renderer/js/schema.js ' +
                  '(projectKeys / the driver\'s fields or driverKeys / the widget type\'s props) and run  node tools/skill/gen_reference.js.',
  'not-read': 'The table lists a key that no file of its place reads. Read it in the runtime, or take it out of schema.js (and run node tools/skill/gen_reference.js).',
  default: 'The table\'s default ("d" in schema.js) is not the runtime\'s, or the README or a designer select states one that is not the table\'s. Correct the table (and run node tools/skill/gen_reference.js) or the text (README.md and README.ja.md).',
  'hint-default': 'A designer hint states a default that the table has: the tooltip shows the table\'s. Take it out of the hint (panels.js / props.js / schema.js).',
  'designer-name': 'A designer table lists a name that is no column of the table. Take it out of the list (or add the column).',
};
function report(r, verbose) {
  const L = [];
  const fmt = f => '  ' + f.check + ' | ' + f.place + ' | ' + f.key + ' | ' + f.what;
  if (r.fresh.length) {
    L.push('Spec drift: ' + r.fresh.length + ' new difference(s) between the runtime, the table of keys (schema.js), the designer and the README:');
    for (const c of Object.keys(HOW)) {
      const fs_ = r.fresh.filter(f => f.check === c);
      if (fs_.length) L.push('', c + ': ' + HOW[c], ...fs_.map(fmt));
    }
    L.push('', 'When the difference is meant (or is left for the step U1 of issue #452), add a line to tools/spec_drift_allow.txt:',
      '  check | place | key | what differs | why | to fix in U1   (or: on purpose)');
  }
  if (r.stale.length) {
    L.push('', 'tools/spec_drift_allow.txt has lines that match nothing any more (fixed?) - take them out:');
    for (const a of r.stale) L.push('  line ' + a.line + ': ' + a.check + ' | ' + a.place + ' | ' + a.key);
  }
  if (verbose) { L.push('', 'Allowed (tools/spec_drift_allow.txt):'); for (const f of r.all.filter(f => f.allowed)) L.push(fmt(f) + '   [line ' + f.allowed + ']'); }
  if (!r.fresh.length && !r.stale.length) L.push('Spec drift: no new difference (' + r.all.length + ' known, in tools/spec_drift_allow.txt).');
  return L.join('\n');
}

module.exports = { run, report, hintDefaults, defaultsOf, stripComments };

if (require.main === module) {
  const r = run();
  if (process.argv.includes('--json')) console.log(JSON.stringify(r.all, null, 1));
  else console.log(report(r, process.argv.includes('--all')));
  process.exit(r.fresh.length || r.stale.length ? 1 : 0);
}
