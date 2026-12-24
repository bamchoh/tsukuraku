#!/usr/bin/env node
// The designer's texts against its Japanese tables: a text the code shows (I18N.t / I18N.f, toast, section, label,
// title, placeholder, hint) that has no Japanese is shown in English to a Japanese user. Merges of the round-5
// fixes lost such entries three times, unseen until a review.
//
//   node tools/i18n_check.js           list the texts without Japanese
//   node tools/i18n_check.js --check   fail on one that is not in tools/i18n_allow.txt (the ones left in English
//                                      on purpose, or not translated yet); also on a line there that is no longer
//                                      needed, so the list does not rot; and on a text with two Japanese forms
//   node tools/i18n_check.js --write   write tools/i18n_allow.txt from what is missing now
//
// A text is "translated" when I18N.t or I18N.label in Japanese gives something else (whole texts, patterns, keys).
// Texts without two letters in a row (symbols, numbers) are left out.
'use strict';
const fs = require('fs'), path = require('path'), vm = require('vm');

const ROOT = path.join(__dirname, '..');
const JS = path.join(ROOT, 'tools', 'designer', 'renderer', 'js');
const ALLOW = path.join(__dirname, 'i18n_allow.txt');

// where a text is shown translated: I18N.t('...') / I18N.f('...'), and the helpers that call I18N.t on what they get
const KINDS = [
  /I18N\.[tf]\(\s*'((?:[^'\\]|\\.)*)'/g,
  /\btoast\(\s*'((?:[^'\\]|\\.)*)'/g,
  /\bsection\(\s*'((?:[^'\\]|\\.)*)'/g,
  /\blabel: '((?:[^'\\]|\\.)*)'/g,
  /\btitle: '((?:[^'\\]|\\.)*)'/g,
  /\bplaceholder: '((?:[^'\\]|\\.)*)'/g,
  /\bhint: '((?:[^'\\]|\\.)*)'/g,
];

function loadI18n() {
  const ctx = vm.createContext({ console, navigator: { language: 'ja' } });
  for (const f of ['i18n.js', 'i18n_ja.js']) vm.runInContext(fs.readFileSync(path.join(JS, f), 'utf8'), ctx, { filename: f });
  vm.runInContext("I18N.lang = 'ja'", ctx);
  const I = vm.runInContext('I18N', ctx);
  return { t: s => I.t(s), label: s => I.label(s) };
}

// the literal as the program has it ('it\'s' -> it's, '\n' -> a new line)
const unquote = s => s.replace(/\\(.)/g, (m, c) => (c === 'n' ? '\n' : c === 't' ? '\t' : c));
// one line of the allow file for a text (new lines written as \n)
// (and a text that starts with # behind a \, not taken for a comment)
const line = s => s.replace(/\\/g, '\\\\').replace(/\n/g, '\\n').replace(/^#/, '\\#');

function missing() {
  const I = loadI18n(), out = new Map();
  for (const f of fs.readdirSync(JS).filter(f => f.endsWith('.js') && !/^i18n/.test(f)).sort()) {
    const src = fs.readFileSync(path.join(JS, f), 'utf8');
    for (const re of KINDS) {
      re.lastIndex = 0;
      let m;
      while ((m = re.exec(src))) {
        const s = unquote(m[1]);
        if (!/[A-Za-z]{2}/.test(s) || I.t(s) !== s || I.label(s) !== s) continue;
        if (!out.has(s)) out.set(s, f + ':' + (src.slice(0, m.index).split('\n').length));
      }
    }
  }
  return out;
}

// The texts that have two different Japanese forms in the tables: the later one wins for both places, unseen (the button
// that takes a screen name said what the one for a misspelled tag says, #1002). -> [[text, first, second]]
function doubles(src) {
  const seen = new Map(), out = [];
  for (const m of src.matchAll(/(?:^|[,{])\s*'((?:[^'\\\n]|\\.)*)'\s*:\s*'((?:[^'\\\n]|\\.)*)'/gm)) {
    if (seen.has(m[1]) && seen.get(m[1]) !== m[2]) out.push([m[1], seen.get(m[1]), m[2]]);
    seen.set(m[1], m[2]);
  }
  return out;
}

function readAllow() {
  if (!fs.existsSync(ALLOW)) return new Set();
  return new Set(fs.readFileSync(ALLOW, 'utf8').split(/\r?\n/).filter(l => l && !l.startsWith('#')));
}

function main(argv) {
  const miss = missing();
  if (argv.includes('--write')) {
    const head = '# Texts of the designer without Japanese, known (tools/i18n_check.js). One text per line, new lines as \\n.\n' +
      '# Left in English on purpose (examples, paths, names of keys), or not translated yet. A new text needs its\n' +
      '# Japanese in i18n_ja.js, not a line here.\n';
    fs.writeFileSync(ALLOW, head + [...miss.keys()].map(line).sort().join('\n') + '\n');
    console.log('wrote ' + path.relative(ROOT, ALLOW) + ' (' + miss.size + ' texts)');
    return 0;
  }
  if (!argv.includes('--check')) {
    for (const [s, at] of miss) console.log(at + '  ' + line(s));
    console.log(miss.size + ' text(s) without Japanese');
    return 0;
  }
  const allow = readAllow(), now = new Set([...miss.keys()].map(line));
  const fresh = [...miss].filter(([s]) => !allow.has(line(s)));
  const stale = [...allow].filter(l => !now.has(l));
  for (const [s, at] of fresh) console.log('no Japanese: ' + at + '  ' + line(s));
  for (const l of stale) console.log('no longer needed in tools/i18n_allow.txt: ' + l);
  if (fresh.length) console.log('\nAdd the Japanese to tools/designer/renderer/js/i18n_ja.js (TEXT_JA, or KEYS_JA for a key).');
  if (stale.length) console.log('\nTake those lines out of tools/i18n_allow.txt.');
  const twice = doubles(fs.readFileSync(path.join(JS, 'i18n_ja.js'), 'utf8'));
  for (const [s, a, b] of twice) console.log('two Japanese forms (the later wins): ' + s + '  ' + a + ' / ' + b);
  if (twice.length) console.log('\nKeep one, or give the two places different English texts.');
  if (fresh.length || stale.length || twice.length) return 1;
  console.log('i18n: every text has its Japanese (' + allow.size + ' known without, in tools/i18n_allow.txt).');
  return 0;
}

if (require.main === module) process.exitCode = main(process.argv.slice(2));
module.exports = { missing, doubles, line, unquote };
