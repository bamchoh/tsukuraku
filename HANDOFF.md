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
     Spike done (2026-12-11), results on #542 (comment): all shapes, dashes at any angle, fill level and an SVG
     `image` draw right on Windows and Pi; exe +0.48 MB (Windows) / +0.70 MB (aarch64); LVGL build +18 s (WSL -j2);
     CI all green with ThorVG (draft PR #583, branch spike-thorvg - do not merge; close when the user decides).
     Pi 4, 12 tanks moved every 16 ms, mean refresh: ThorVG 2.9 ms (32 bpp) / 3.8 ms (16 bpp) vs plain bars 1.7 ms.
     Spike project + WSL script: build-thorvg/spike-project/; Pi copy ~/spike-thorvg (bamchoh).
     Gotcha: lv_draw_vector_dsc_create takes the layer clip as scissor - create the stroke dsc after restoring it.
     Decided (user, 2026-12-11): approach C; `line` takes the SVG names too and moves to ThorVG; old line keys
     (style.line_color / line_width / line_rounded) dropped (no users yet). Spec:
     docs/superpowers/specs/2026-12-11-shapes-design.md on branch spec-542-shapes (pushed, no PR yet); builder check
     and ChatGPT review folded in. Spec merged (#587). Plan: docs/superpowers/plans/2026-12-11-shapes.md (8 tasks = PRs: ThorVG on, shape, binds + stale, schema + check, line on ThorVG + demos, designer, skill + docs, Pi numbers) on branch plan-542-shapes. ChatGPT review of the plan folded in (polygon draw area covers points past w/h, miter reach 2*sw, max <= min guarded at runtime, odd dash lists as SVG, designer def vs runtime defaults explained; rejected: tests for long dash lists, thin shapes, leak loops - see the reply). Plan approved; execution: subagent-driven (user, 2026-12-11). Executing (subagent-driven). Ledger (git-ignored): .superpowers/sdd/2026-12-11-shapes/progress.md - read it first when resuming. Task 1 (ThorVG on) = PR #589 merged; exe +0.41 MB. Task 2 (shape widget) = PR #590 merged (rx is the stroke centre line radius - say so in the Task 7 docs; test helper is hmltest::color_near, since `near` is a Windows macro). Medium tests on main flaky now and then (modbus_serial:677, mqtt:663/734, s7:1709) - pre-existing, tell the user / issue. Task 3 (binds fill/stroke + stale look) = PR #592 merged (LVGL applies opa to vector draws itself; only layer->recolor is mixed). bind.fill/stroke on `line` are no-ops until Task 5: Task 5 tests must cover them on a real line, incl. stale faint. Random-order CI flake in test_write_pipeline:1128 = issue #593 (pre-existing, for the user). Task 4 (schema + --check) = PR #595 merged (new color_valid(): only #rgb/#rrggbb - #rrggbbaa now a --check problem, mention in Task 7 docs). Task 5 (line on ThorVG, arrows, old line keys -> --check problem, demos moved, gen_microgrid.py too) = PR #596 merged. demo/lcd35 divider #37474f is invisible on the dark panel (pre-existing, old render too). Task 6 (designer) = PR #598 merged. Task 7 (skill, README, manual, changelog, demo plant screen) = branch shapes-7-docs, reviewed; fresh-agent trial 1 passed (but the skill example plant.json is nearly the request), trial 2 without it running (job tmp trial7b); PR after it. Then Task 8 (Pi numbers, no PR unless a fix), then the final whole-branch review. Deferred minors for the final look: see the ledger.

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
