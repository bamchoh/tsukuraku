// node --test tools/spec_drift.test.js - the keys of a project and their defaults: runtime, table (schema.js), designer
// and README agree, except the known differences of tools/spec_drift_allow.txt (issue #452, U0). See tools/spec_drift.js.
'use strict';
const test = require('node:test');
const assert = require('node:assert');
const fs = require('node:fs');
const path = require('node:path');
const { execFileSync } = require('node:child_process');
const { run, report, hintDefaults, defaultsOf, stripComments } = require('./spec_drift.js');

const ROOT = path.join(__dirname, '..');
const text = rel => fs.readFileSync(path.join(ROOT, rel), 'utf8').replace(/\r\n/g, '\n');
const change = (rel, from, to) => { const t = text(rel); assert.ok(t.includes(from), rel + ' no longer has: ' + from); return { [rel]: t.replace(from, to) }; };
const fresh = files => run({ files }).fresh.map(f => [f.check, f.place, f.key].join(' | '));

test('the runtime, the table of keys, the designer and the README: no new difference', () => {
  const r = run();
  assert.ok(!r.fresh.length && !r.stale.length, '\n' + report(r));
});

test('a key the runtime starts to read, and the table does not list, is found', () => {
  const files = change('src/mail.cpp', 'jnum(m, "attempts", 0)', 'jnum(m, "attempts", 0) + jnum(m, "new_key", 3)');
  assert.deepStrictEqual(fresh(files), ['not-in-table | mail | new_key']);
  const r = run({ files });
  assert.match(report(r), /add it to tools\/designer\/renderer\/js\/schema\.js .* node tools\/skill\/gen_reference\.js/);
  assert.match(report(r), /add a line to tools\/spec_drift_allow\.txt/);
});

test('a key the table lists, and no file of its place reads, is found', () => {
  const files = change('tools/designer/renderer/js/schema.js', "screen_saver: ['after_s',", "screen_saver: ['after_s', 'dim_after_s',");
  assert.deepStrictEqual(fresh(files), ['not-read | screen_saver | dim_after_s']);
});

test('a default of the table that is not the runtime\'s is found (D1: commit_s 5 for the alarms; U1: the table has the defaults)', () => {
  assert.deepStrictEqual(fresh(change('tools/designer/renderer/js/schema.js', "max_rows: { d: 100000 }, commit_s: { d: 1 },\n              ack_level", "max_rows: { d: 100000 }, commit_s: { d: 5 },\n              ack_level")),
    ['default | alarms | commit_s']);
  assert.deepStrictEqual(fresh(change('tools/designer/renderer/js/schema.js', "queue: { d: 50,", "queue: { d: 40,")),
    ['default | mail | queue', 'default | mail | queue']);         // (the table against the runtime, the README against the table)
  assert.deepStrictEqual(fresh(change('tools/designer/renderer/js/schema.js', "...SPEC_DRV.port(102)", "...SPEC_DRV.port(1102)")), ['default | drv:s7 | port']);
  // a widget's own default (D2: refresh_ms has five)
  assert.deepStrictEqual(fresh(change('tools/designer/renderer/js/schema.js', "{ k: 'refresh_ms', t: 'number', d: 5000,", "{ k: 'refresh_ms', t: 'number', d: 2000,")),
    ['default | widget:alarm_summary | refresh_ms', 'default | widget:alarm_summary | refresh_ms']);
});

test('a designer hint that states a default the table has is said twice (the tooltip shows the table\'s)', () => {
  assert.deepStrictEqual(fresh(change('tools/designer/renderer/js/panels.js', "'how many mails may wait to be sent; beyond", "'how many mails may wait to be sent (default 50); beyond")),
    ['hint-default | mail | queue']);
  // the shown value of an empty select is the select's: compared with the table
  assert.deepStrictEqual(fresh(change('tools/designer/renderer/js/schema.js', "empty: 'current', d: 'current'", "empty: 'history', d: 'current'")),
    ['default | widget:alarm_list | mode']);
});

test('a README default that is not the table\'s is found', () => {
  assert.deepStrictEqual(fresh(change('README.md', '| `retention_days` | `30` ', '| `retention_days` | `31` ')), ['default | log_db | retention_days']);
  // one of two defaults left out (commit_s: 5 for the data log, 1 for the alarms and the operation log)
  assert.deepStrictEqual(fresh(change('README.md', "| `commit_s`       | `5` (data log), `1` (alarms, operation log) |", "| `commit_s`       | `5` |")),
    ['default | log_db | commit_s']);
});

test('a runtime default that changes is found against the designer and the README', () => {
  const r = fresh(change('src/upload.cpp', '"keep", 20)', '"keep", 25)'));
  assert.ok(r.includes('default | uploads | keep'), r.join('\n'));
  // a README section of two drivers: both defaults named
  assert.deepStrictEqual(fresh(change('README.md', '| `data_bits` | RTU `8`, ASCII `7` |', '| `data_bits` | `8` |')), ['default | drv:modbus_rtu|drv:modbus_ascii | data_bits']);
});

test('a name in a designer table list that is no column is found (D14: latch, level, group, sound)', () => {
  assert.deepStrictEqual(fresh(change('tools/designer/renderer/js/panels.js', "'ack', 'delay_ms',", "'ack', 'latch', 'delay_ms',")),
    ['designer-name | alarms.items | latch']);
});

test('an allow-list line that matches nothing is stale', () => {
  const files = { 'tools/spec_drift_allow.txt': text('tools/spec_drift_allow.txt') + 'not-read | mail | no_such_key | x | y | to fix in U1\n' };
  const r = run({ files });
  assert.deepStrictEqual(r.stale.map(a => a.key), ['no_such_key']);
  assert.match(report(r), /take them out/);
  assert.throws(() => run({ files: { 'tools/spec_drift_allow.txt': 'not-read | mail | x | why\n' } }), /a line is {2}check \| place \| key/);
});

test('the parts: comments, defaults, hints', () => {
  assert.strictEqual(stripComments('a("x"); // jnum(o, "y", 1)\n/* "z" */b("//")'), 'a("x"); \nb("//")');
  assert.deepStrictEqual(defaultsOf('5'), ['5']);
  assert.deepStrictEqual(defaultsOf('"logs/a.db"'), ['logs/a.db']);
  assert.deepStrictEqual(defaultsOf('framing == Framing::Tcp ? 1000 : 500'), ['1000', '500']);
  assert.deepStrictEqual(defaultsOf('kAlarmFloodCount'), ['10']);
  assert.deepStrictEqual(defaultsOf('unit_'), []);
  assert.deepStrictEqual([...hintDefaults('how long (default 1000, at least 100)')], ['1000']);
  assert.deepStrictEqual([...hintDefaults('the names (default on); a name')], ['true']);
  assert.deepStrictEqual([...hintDefaults('default of the published tags')], []);
});

test('the command line: exit 0 and a short line when nothing is new', () => {
  const out = execFileSync(process.execPath, [path.join(__dirname, 'spec_drift.js')], { encoding: 'utf8' });
  assert.match(out, /^Spec drift: no new difference \(\d+ known/);
});
