# Handoff (2026-12-11, evening)

## Done this session (2026-12-11)

- #491 (AI-generated projects' functional consistency): all four stages done and closed; decisions are on the issue.
- #526 closed: Q6-2 fixed by #571 (an action list is one run of a script's read-your-writes: ScriptEngine::begin_list /
  end_list / note_write; an inc before the script is not seen). Q6-1 fixed by #572 (network writes, full: merge by tag,
  else the oldest write of a tag waiting twice gives its place, else the new write is refused - never pushes out another
  tag's write; the user's idea + ChatGPT's review). Q6-3: closed without a fix (user).

## Next (decided by the user, 2026-12-11)

1. #483 closed (2026-12-11): #516 merged; "read the tag once right after a write" dropped by the user (the issue is
   about fewer rules; the widget shows the set value, the PLC value comes with the next round).
2. #523 closed (2026-12-11): items 1-6 done (#535 #536 #537, #545); the send wait split off as #579 (an issue for
   later, no decision yet), status tags per unit not added.
3. #542 closed, #593 fixed (#604), shapes review minors done (2026-12-12): #605 check advice (box styles on a shape),
   #606 docs, #607 designer (miter 4, short-line arrows, level numbers as the runtime), #608 runtime (stroke helper,
   disabled line test), #609 spec (box styles on a shape draw the widget's box: kept, user). Then (user: do the rest):
   #612 redraw tests (no bug), #611 designer points read as runtime atof, #613 fixes #610 (3 s checkOutside cut in after
   Save's Cancel; test stubs it). 611-613 merged (2026-12-12, CI green; #610 closed). After Save's "changed outside" Cancel the 3 s check
   asked again: fixed by #614 (App.declined; next Save still asks; any further change asked). File-level 3-way merge of
   outside changes (AI edits while the designer is open): on hold (user, 2026-12-12), no issue yet. One local ctest small fail right after a
   full UI test run (not seen again).

4. Next (user said go on, 2026-12-12): release 0.15.0 (v0.14.0 + 152 commits, 20 changelog pieces; shapes #542 is
   the headline). Per the release rule: re-check the changes since v0.14.0 against the last release on a fake PLC,
   fix only fix-made HIGH, then release; afterwards refresh ~/.claude/skills/hml-screens.
   - #615 merged (compare with v0.14.0: only intended changes and once-a-second flakes on both sides; no fix-made
     HIGH; compare job green twice).
   - Release PR (branch release-0.15.0): CHANGELOG 0.15.0 + summary, README.zh-CN.md list. After merge: tag v0.15.0
     on main and push (release.yml builds), then refresh ~/.claude/skills/hml-screens.
   - Flaky small test seen once on Windows CI: "write pipeline: a script and --set x every reason to refuse" 8.5 s
     (> 6 s); passed on rerun. Tell the user / issue if it recurs.

## Pending

- Open issues checked (2026-12-11): #487 is done (0.13.0, #528 #529), closed. #65 S7 / #64 EtherNet/IP close only
  after a real PLC (their own rule).

- After the next release: refresh `~/.claude/skills/hml-screens` from `tools/skill/hml-screens` (move the old copy to `.trash`).
- #552 (flaky UI test "unsaved work ... (review 5 FR13)"): cause found - the 3 s App.checkOutside fell between the test's
  host.writeFiles and App.open and rightly asked "changed outside"; forcing it there fails every time. Test now stubs
  App.checkOutside (PR #566, merged). #408 (dialog open in the library test) left open: no record of which dialog yet.
- #531 was already done (#533 #539 #540 #543, in v0.14.0): closed. #491 closed.
- 中黒 (user said go, file by file): i18n_ja.js done, PR #553 merged. README.ja.md done, PR #554 merged (3 left inside code blocks on purpose). Rules used: 、 for a plain list; と / や / か when the list sits in a sentence that already uses 、; 拡大・縮小 -> 拡大縮小; widget 日付・時刻の入力 -> 日付と時刻の入力. docs/manual/ja + mkdocs.yml done, PR #555 merged. system_i18n_ja.inc + skill SKILL.md done, PR #556 merged; docs/manual/index.md PR #557 merged: all done.

## Notes

- Worktree: `D:\dev\lvgl-hml\.claude\worktrees\agent-a38d416ddfbfd811a` (branch scenario-docs, merged).
- `hml_runtime_scenario` ctest is not labelled small (CI builds only hml_tests before small tests).
- Test fixture display is 320x240: keep widgets of test projects inside it.
- CLAUDE.md, HANDOFF.md and .claude/hooks/context-watch.js are in the repo (#558). The two Japanese writing skills are git-ignored local copies (gist without a licence). metro's local edits were thrown away; projects/metro/my-hmi.hmlproj moved to D:\dev\.trash.
- Merging is mine, no asking (user, again 2026-12-11). Run `gh pr merge N --merge --delete-branch` as a command of its own:
  chained with && it misses the allow rule and the auto-mode check refuses it. settings.local.json also has an autoMode.allow line.
