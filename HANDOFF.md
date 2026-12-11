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
3. Now: #542 (shape widgets; also editing `line` on the canvas) - designing (brainstorming), nothing built.
   - User (2026-12-11): AI first (runtime + skill: JSON shapes), then people in the designer (points on the canvas).
     Scope agreed (user, 2026-12-11): `shape` = rect (rounded) / ellipse / polygon; dashed lines (line + shapes); fill
     level by a tag (tank); arrow ends on `line`. Later: pie, value-driven position / rotation (separate issue), pipe
     parts, pattern fill. Survey: CODESYS / WinCC / GP-Pro EX / FT / GT3 / Omron (core = line, polygon, rect, ellipse,
     dash, colour + visibility by tag; extras = fill level, pie, arrows).
   - Approaches shown: A own drawing (lv_draw_triangle), B three types, C ThorVG. Then the user: SVG support is wanted
     later - build this as its base? Found: LVGL lv_svg needs LV_USE_VECTOR_GRAPHIC + ThorVG (LV_USE_THORVG_INTERNAL,
     2.3 MB of C++ source); lv_draw_sw_vector takes XRGB8888 (converts). LVGL SW dashes only horizontal / vertical
     lines. hml_runtime.exe is 10.5 MB now. Proposed: C on ThorVG (lv_draw_vector), keys named after SVG
     (fill, stroke, stroke_dasharray...), after a throwaway spike: size, build time, Pi 4 speed (lcd35), CI builds.
     Waiting for the user's yes to the spike.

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
