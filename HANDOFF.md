# Handoff (2026-12-11)

## Issue #491: AI-generated projects' functional consistency

- Stage 1 (connection advice in `--check` and the designer): done, #547 #548 merged.
- Stage 2 (operation scenarios, `hml_runtime project.json --test tests/x.json`): done.
  - #549 `--test` with set / wait / expect tag; PLC tags as memory (`set_write_memory` in write_tag.cpp, `ScenarioMemory` in scenario.cpp); simulation off.
  - #550 `press` (by widget `"name"`, real pointer at its centre via ScriptPointer; refused when covered / level / disabled / not shown / duplicate name), expect screen / popup / alarm.
  - #551 README section "Testing what the project does (`--test`)" (en/ja), skill section, doc_examples.py knows scenarios (SCENARIOS = 3).
- Next: stage 3 (equipment model) needs discussion with the user first; stage 4 = skill procedure + fresh-agent trial.

## Pending

- After the next release: refresh `~/.claude/skills/hml-screens` from `tools/skill/hml-screens` (move the old copy to `.trash`).
- Designer UI CI test "unsaved work ... (review 5 FR13)" is flaky: filed as #552 (an "outside change" box comes up instead).
- 中黒 (user said go, file by file): i18n_ja.js done, PR #553 merged. README.ja.md done, PR #554 merged (3 left inside code blocks on purpose). Rules used: 、 for a plain list; と / や / か when the list sits in a sentence that already uses 、; 拡大・縮小 -> 拡大縮小; widget 日付・時刻の入力 -> 日付と時刻の入力. docs/manual/ja + mkdocs.yml done, PR #555 merged. system_i18n_ja.inc + skill SKILL.md done, PR #556 merged; docs/manual/index.md PR #557 merged: all done.

## Notes

- Worktree: `D:\dev\lvgl-hml\.claude\worktrees\agent-a38d416ddfbfd811a` (branch scenario-docs, merged).
- `hml_runtime_scenario` ctest is not labelled small (CI builds only hml_tests before small tests).
- Test fixture display is 320x240: keep widgets of test projects inside it.
