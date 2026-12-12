#!/usr/bin/env node
// UserPromptSubmit hook: when the session's context grows past a line, tell Claude to bring HANDOFF.md up to date,
// so that nothing is lost when the context is compacted automatically (the user leaves it to auto-compaction and does
// not /clear; the SessionStart hook gives HANDOFF.md back after a compaction). Warns once at each step (100k, 130k,
// 160k ... tokens), not at every prompt.
//
// The context size is taken from the usage of the last answer in the transcript. If the transcript has no usage
// (its format is not documented and may change), the size of the transcript file is used as a rough guess.
"use strict";
const fs = require("fs");
const os = require("os");
const path = require("path");

const FIRST = 100000; // tokens: the first warning
const STEP = 30000; // tokens: the next warnings

function lastUsageTokens(file) {
  // read only the end of the file: a long session's transcript can be many MB
  const size = fs.statSync(file).size;
  const len = Math.min(size, 512 * 1024);
  const buf = Buffer.alloc(len);
  const fd = fs.openSync(file, "r");
  fs.readSync(fd, buf, 0, len, size - len);
  fs.closeSync(fd);
  const lines = buf.toString("utf8").split("\n").reverse();
  for (const line of lines) {
    if (!line.includes('"usage"')) continue;
    try {
      const u = JSON.parse(line)?.message?.usage;
      if (!u) continue;
      const n =
        (u.input_tokens || 0) +
        (u.cache_read_input_tokens || 0) +
        (u.cache_creation_input_tokens || 0);
      if (n > 0) return n;
    } catch {
      /* a line cut in half at the start of the window */
    }
  }
  return Math.round(size / 8); // fallback: a rough guess from the file size
}

let input = "";
process.stdin.on("data", (d) => (input += d));
process.stdin.on("end", () => {
  try {
    const { transcript_path: file, session_id: id } = JSON.parse(input);
    if (!file || !fs.existsSync(file)) return;
    const tokens = lastUsageTokens(file);
    if (tokens < FIRST) return;
    const level = Math.floor((tokens - FIRST) / STEP);
    const state = path.join(
      os.tmpdir(),
      `tsukuraku-context-${id || "session"}`,
    );
    const warned = fs.existsSync(state)
      ? Number(fs.readFileSync(state, "utf8"))
      : -1;
    if (level <= warned) return;
    fs.writeFileSync(state, String(level));
    const k = Math.round(tokens / 1000);
    process.stdout.write(
      `[context-watch] This session's context is about ${k}k tokens: it will be compacted automatically before ` +
        `long. After answering this prompt, bring HANDOFF.md up to date (what is done, what is in progress and ` +
        `its next step), so the work goes on after the compaction. Do not suggest /clear to the user.`,
    );
  } catch {
    /* never block the prompt */
  }
});
