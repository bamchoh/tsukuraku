#!/usr/bin/env node
// The changelog in pieces: every pull request adds one file to changelog.d/ instead of editing CHANGELOG.md, so that
// pull requests do not conflict there (each one did: merged one after the other, every merge meant a new CI run).
// At a release the pieces become the section of that version in CHANGELOG.md, and are removed.
//
//   node tools/changelog.js --check              the pieces are written as they should be (CI)
//   node tools/changelog.js --show               what the next release's section would be
//   node tools/changelog.js 0.7.0 [2026-12-24]   put it into CHANGELOG.md as 0.7.0 (date: today) and remove the pieces
//
// A piece (changelog.d/<anything>.md, README.md excepted): one or more headings - **Changed**, **Added**, **Security**,
// **Fixed** - each followed by entries "- ..." (continued on lines that start with two spaces), as in CHANGELOG.md.
'use strict';
const fs = require('fs');
const path = require('path');

const ROOT = path.join(__dirname, '..');
const DIR = path.join(ROOT, 'changelog.d');
const LOG = path.join(ROOT, 'CHANGELOG.md');
const ORDER = ['Changed', 'Added', 'Security', 'Fixed'];     // (as the releases before: what needs a look first)

function pieces() {
  if (!fs.existsSync(DIR)) return [];
  return fs.readdirSync(DIR).filter(f => f.endsWith('.md') && f.toLowerCase() !== 'readme.md').sort().map(f => ({ file: f, text: fs.readFileSync(path.join(DIR, f), 'utf8') }));
}

// { Changed: [entry, ...], ... } and the problems found
function parse(list) {
  const out = Object.fromEntries(ORDER.map(k => [k, []])), problems = [];
  for (const { file, text } of list) {
    let section = null, entry = null, any = false;
    const close = () => { if (entry) { out[section].push(entry.join('\n')); entry = null; any = true; } };
    text.replace(/\r\n/g, '\n').split('\n').forEach((line, i) => {
      const where = file + ':' + (i + 1);
      const h = /^\*\*([A-Za-z]+)\*\*\s*$/.exec(line);
      if (h) {
        close();
        if (!ORDER.includes(h[1])) problems.push(where + ': "' + h[1] + '" is no heading (' + ORDER.map(k => '**' + k + '**').join(', ') + ')');
        section = ORDER.includes(h[1]) ? h[1] : null;
        return;
      }
      if (line.trim() === '') return;
      if (line.startsWith('- ')) {
        close();
        if (!section) { problems.push(where + ': an entry before a heading (**Fixed** ...)'); return; }
        entry = [line.trimEnd()];
        return;
      }
      if (line.startsWith('  ') && entry) { entry.push(line.trimEnd()); return; }
      problems.push(where + ': not an entry ("- ...") nor its continuation (two spaces first)');
    });
    close();
    if (!any) problems.push(file + ': no entry');
  }
  return { sections: out, problems };
}

function section(sections) {
  return ORDER.filter(k => sections[k].length).map(k => '**' + k + '**\n\n' + sections[k].join('\n') + '\n').join('\n');
}

function main(args) {
  const list = pieces(), { sections, problems } = parse(list);
  if (problems.length) { for (const p of problems) console.error('changelog.d/' + p); return 1; }
  if (args[0] === '--check') { console.log(list.length + ' piece(s) in changelog.d/, all well formed'); return 0; }
  if (args[0] === '--show') { process.stdout.write(list.length ? section(sections) : '(no pieces in changelog.d/)\n'); return 0; }
  const version = args[0], date = args[1] || localDate();
  if (!/^\d+\.\d+\.\d+(-[0-9A-Za-z.]+)?$/.test(version || '')) { console.error('usage: node tools/changelog.js --check | --show | <version> [date]'); return 2; }
  if (!list.length) { console.error('no pieces in changelog.d/: nothing to release'); return 1; }
  const text = fs.readFileSync(LOG, 'utf8');
  const nl = text.includes('\r\n') ? '\r\n' : '\n';
  const t = text.replace(/\r\n/g, '\n');
  const start = t.indexOf('## Unreleased\n');
  if (start < 0) { console.error('CHANGELOG.md has no "## Unreleased"'); return 1; }
  const next = t.indexOf('\n## ', start + 1), end = next < 0 ? t.length : next + 1;
  // (a line written under "Unreleased" by hand - the summary of the release - goes on top of its section)
  const intro = t.slice(start + '## Unreleased\n'.length, end).split('\n').filter(l => l.trim() && !/^Nothing yet/.test(l)).join('\n');
  if (/^\*\*/m.test(intro)) { console.error('CHANGELOG.md: entries under "## Unreleased" - they belong in changelog.d/'); return 1; }
  const body = '## Unreleased\n\nNothing yet: the entries wait in changelog.d/ until the release.\n\n## ' + version + ' - ' + date + '\n\n'
    + (intro ? intro + '\n\n' : '') + section(sections) + '\n';
  fs.writeFileSync(LOG, (t.slice(0, start) + body + t.slice(end)).replace(/\n/g, nl));
  for (const { file } of list) fs.unlinkSync(path.join(DIR, file));
  console.log('CHANGELOG.md: ' + version + ' with ' + list.length + ' piece(s); changelog.d/ emptied');
  return 0;
}

if (require.main === module) process.exit(main(process.argv.slice(2)));
module.exports = { parse, section };

// today where the release is made (toISOString is UTC: a release in the morning in Japan got the day before)
function localDate() {
  const d = new Date(), p = (n) => String(n).padStart(2, '0');
  return d.getFullYear() + '-' + p(d.getMonth() + 1) + '-' + p(d.getDate());
}
