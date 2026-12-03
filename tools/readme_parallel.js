#!/usr/bin/env node
// Are README.md (English, the base) and README.ja.md line-parallel? Line N of one must be the same kind of line as line N of
// the other, so that a change to one is easy to find and repeat in the other:
//   blank, heading (and its level), code fence, line inside a code block, table row (and its number of cells),
//   list item (its indent and marker), the continuation of a list item (its indent), any other text.
// The words are not compared. Prints each place where the two drift apart and exits with 1 if there is one.
//
//   node tools/readme_parallel.js [README.md README.ja.md]
'use strict';
const fs = require('fs');
const path = require('path');

const root = path.join(__dirname, '..');
const [a, b] = process.argv.length >= 4 ? process.argv.slice(2, 4)
    : [path.join(root, 'README.md'), path.join(root, 'README.ja.md')];

function cells(line) {
    // the number of cells of a table row; `|` inside backticks does not count, nor an escaped `\|`
    let n = 0, code = false;
    for (let i = 0; i < line.length; i++) {
        const c = line[i];
        if (c === '\\') { i++; continue; }
        if (c === '`') code = !code;
        else if (c === '|' && !code) n++;
    }
    return n;
}

function kinds(file) {
    const lines = fs.readFileSync(file, 'utf8').replace(/\r\n/g, '\n').split('\n');
    let fence = null;
    return lines.map((line) => {
        const f = /^(\s*)(```+|~~~+)/.exec(line);
        if (fence) {
            if (f && f[2][0] === fence[0] && f[2].length >= fence.length) { fence = null; return 'fence'; }
            return 'code';
        }
        if (f) { fence = f[2]; return 'fence'; }
        if (/^\s*$/.test(line)) return 'blank';
        let m = /^(#{1,6})\s/.exec(line);
        if (m) return 'heading ' + m[1];
        if (/^\s*\|/.test(line)) return 'table ' + cells(line);
        m = /^(\s*)([-*+]|\d+[.)])\s/.exec(line);
        if (m) return 'list ' + m[1].length + (/\d/.test(m[2]) ? ' 1.' : ' ' + m[2]);
        m = /^(\s+)\S/.exec(line);
        if (m) return 'indent ' + m[1].length;
        return 'text';
    });
}

const ka = kinds(a), kb = kinds(b);
const show = (k) => k === undefined ? '(end of file)' : k;
let bad = 0;
const n = Math.max(ka.length, kb.length);
for (let i = 0; i < n; i++) {
    if (ka[i] === kb[i]) continue;
    bad++;
    // report the start of a run of differences once, then skip to where the two agree for 3 lines again
    console.log(`line ${i + 1}: ${path.basename(a)} has ${show(ka[i])}, ${path.basename(b)} has ${show(kb[i])}`);
    let j = i + 1;
    while (j < n && !(ka[j] === kb[j] && ka[j + 1] === kb[j + 1] && ka[j + 2] === kb[j + 2])) j++;
    i = j;
    if (bad >= 50) { console.log('... (stopped after 50 places)'); break; }
}
if (ka.length !== kb.length && bad < 50) console.log(`${path.basename(a)} has ${ka.length} lines, ${path.basename(b)} ${kb.length}`);
if (bad || ka.length !== kb.length) {
    console.log(`${bad} place(s) where the READMEs are not line-parallel (line N of one should be the same kind of line as line N of the other)`);
    process.exit(1);
}
console.log(`README.md and README.ja.md are line-parallel (${ka.length} lines)`);
