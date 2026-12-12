#!/usr/bin/env node
// SessionStart hook: give Claude HANDOFF.md at the start of a session, after /clear and after a compaction (the user
// leaves long sessions to auto-compaction, so the notes must come back each time).
"use strict";
const fs = require("fs");
const path = require("path");

let input = "";
process.stdin.on("data", (d) => (input += d));
process.stdin.on("end", () => {
  try {
    let source = "";
    try {
      source = JSON.parse(input).source || "";
    } catch {
      /* no input: as at a start */
    }
    const file = path.join(process.env.CLAUDE_PROJECT_DIR || ".", "HANDOFF.md");
    if (!fs.existsSync(file)) return;
    const head =
      source === "compact"
        ? "# HANDOFF.md (read again after the compaction: go on with the task in progress, checking it against these notes)"
        : "# HANDOFF.md (work notes from the last session)";
    process.stdout.write(head + "\n\n" + fs.readFileSync(file, "utf8"));
  } catch {
    /* never block the session */
  }
});
