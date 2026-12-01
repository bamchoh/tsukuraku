// Tests of tools/changelog.js (the changelog in pieces). Run with:  node --test tools/changelog.test.js
'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const { parse, section } = require('./changelog.js');

test('changelog pieces: entries go under their headings, in the order of the releases', () => {
  const { sections, problems } = parse([
    { file: 'a.md', text: '**Fixed**\n\n- one\n  goes on\n' },
    { file: 'b.md', text: '**Changed**\r\n\r\n- two\r\n\r\n**Fixed**\r\n\r\n- three\r\n' },
  ]);
  assert.deepEqual(problems, []);
  assert.deepEqual(sections.Fixed, ['- one\n  goes on', '- three']);
  assert.deepEqual(sections.Changed, ['- two']);
  assert.equal(section(sections), '**Changed**\n\n- two\n\n**Fixed**\n\n- one\n  goes on\n- three\n');
});

test('changelog pieces: what is not written as it should be is named with its line', () => {
  const p = text => parse([{ file: 'x.md', text }]).problems;
  assert.match(p('- no heading\n')[0], /x\.md:1: an entry before a heading/);
  assert.match(p('**Fixes**\n- a\n')[0], /x\.md:1: "Fixes" is no heading/);
  assert.match(p('**Fixed**\n\nsome text\n')[0], /x\.md:3: not an entry/);
  assert.match(p('**Fixed**\n')[0], /x\.md: no entry/);
});
