# Handoff (2026-12-11, later)

## Issue #491: AI-generated projects' functional consistency

- Stage 1 (connection advice in `--check` and the designer): done, #547 #548 merged.
- Stage 2 (operation scenarios, `hml_runtime project.json --test tests/x.json`): done.
  - #549 `--test` with set / wait / expect tag; PLC tags as memory (`set_write_memory` in write_tag.cpp, `ScenarioMemory` in scenario.cpp); simulation off.
  - #550 `press` (by widget `"name"`, real pointer at its centre via ScriptPointer; refused when covered / level / disabled / not shown / duplicate name), expect screen / popup / alarm.
  - #551 README section "Testing what the project does (`--test`)" (en/ja), skill section, doc_examples.py knows scenarios (SCENARIOS = 3).
- Stage 3 (equipment model): done, PR #559 merged; decisions also on issue #491. "equipment" in project.json (id, name, screens, tags;
  roles running / fault reserved, fault may be a list). Names only: the runtime does not read it. --check
  (src/check_equipment.cpp) + designer (model_connect.js equipmentFindings) give problems (no/duplicate/bad id, unknown
  tag/screen, wrong kind) and advice (tag no screen shows, screen of "screens" without running, fault no alarm watches).
  - Decided with the user: fault <-> alarm only by the alarm's "tag"; alarm.equipment is a display text (texts "@ID",
    shown in alarm_list, kept in history) and is never compared with id.
  - Decided with the user: running and other roles are "used" when a widget shows them; fault when a widget shows it
    OR an alarm's "tag" names it (a fault told by its alarm alone is fine). That is not "shown on a screen".
  - "equipment" is skipped by the stage-1 walk (it marked every string as used). Designer: tag / screen renames follow it.
- Stage 4 (skill procedure + fresh-agent trial): done, PR #561 merged. reference/whole-hmi.md (list -> user confirms
  -> make -> --check advice table + scenarios per operation / alarm / screen flow -> report), pointer in SKILL.md, README point 6
  (en/ja), trial in tests/ai_trials/whole_hmi/ (A request only, B spec; both stopped with the list before writing; all
  scenarios ok). Trial findings put into the skill (scale min/max in tag units, tank without running, __login, held
  commands, missing kanji 拌). Runtime findings: #560 (fixed, below).
- #491: all four stages done.
- #560 (the trial's three runtime findings): fixed and merged, issue closed. #562 check accepts alarm_list column
  "equipment" (one list kAlarmListColumns in alarm_view.hpp); #563 alarm_banner uses labels.more only when written, else
  "(+2)" (Labels::more shared with the list); #564 --time sets the alarms' clock too (event times via Impl::now, widgets
  via Alarms::now_ms; delays stay on the tick; fixed time, an advancing virtual clock left for later).

## Next (decided by the user, 2026-12-11)

1. Finish #526 (0.12.0 known issues Q6-1, Q6-2, Q6-3; Q6-2 may already be fixed by RMW #533 - verify first) and
   #483 (its rest: the "think again later" items, #516; #523 and #526 are named there too). Close both.
2. Then #523 (several PLC units on one network), then #542 (shape widgets; also editing `line` on the canvas).

## Pending

- Open issues checked (2026-12-11): #487 is done (0.13.0, #528 #529), closed. #65 S7 / #64 EtherNet/IP close only
  after a real PLC (their own rule). #526 Q6-2 may be fixed by RMW #533 + script read-back: not verified.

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
