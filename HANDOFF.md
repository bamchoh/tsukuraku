# Handoff (2026-12-24)

## Now: AI drawing trials (#1013 and #1014 merged)

- Goal (user, 2026-12-23: "left to you"): measure how well a fresh AI draws with the skill, fix what repeats, measure again.
  Spec / plan: `docs/superpowers/{specs,plans}/2026-12-23-ai-draw-trials*.md`. No new widgets or drivers.
- Stages 1 and 2 done: 2 requests x 2 runs before and after the fixes; results in `tests/ai_trials/draw/README.md`. Requirements
  47 of 48 both times; the dryer screens took about half the time and fewer calls after the fixes.
- Fixed (bde5e0b0): contrast by the value of a tag, a pressed `alarm_banner` is measured, scenario `press` finds a new alarm.
- PR #1013 merged (2026-12-24): the trials, the fixes, and no macOS job in the CI (user: no plan to run on macOS). Push over SSH
  (git here has no https login; `gh` is logged in).
- PR #1014 merged (2026-12-24): sizes 64-128 px with a font file - the skill, the designer's list (M.fontSizes), "Resize the
  project", the runtime's message. Stage 3 (oven35 x 2 with that skill): both wrote 104 / 112 px directly, sharp, 12 of 12.
  The list in the open designer was not looked at (Windows).
- #1015 merged (stage 3 record + the advice): `--usability` says in one line which number tags without min / max
  would be cut and at which value. One line, not findings: per widget it was 128 finds on one demo (note in usability.cpp).
- Next: the drawing trials are at 46-48 of 48; a new kind of measure is needed before another round; for the user to decide: pictures for #813. The `bakery` demo has 26 more contrast lines (not
  fixed). Medium tests not run locally (no driver touched).
- #1016 merged: the canvas takes the line height from the project's font file (Canvas.measureLine), as TinyTTF does.
- #1017 merged: stage 4 (alarms-add, recipe10, trend8, two runs each, 70 of 72), `limits` of `trend`, the number pad's band in a low popup, skill gaps.
- #1018 merged: a scenario `press` waits for the change of the screen; goto back in the same pass (LVGL ignored it: wrong screen drawn);
  `labels.live` of `trend`; contrast no longer measured against a row out of sight.
- #1019 merged: `alarm_list` "order": "severity" (default stays newest first).
- #1020 merged: stage 5 (47 of 48); `on_click` of an `alarm_list` on a row; usability advice for a list without the severity column.
- #1021 merged: stage 6 (plant10, manual8; 46 of 48); scenarios got `login`, comparisons and `"simulation": true`, `--render` got `--user` / `--no-user`.
- #1022 merged: stage 7, finished screens changed on request (48 of 48); `--usability` names a text drawn over another text.
- #1023, #1024 merged: "Add tag" takes the type of the driver row, no text with two Japanese forms, Winsock for the port check
  (#1007), a thin slider is taken 9.4 mm wide at its knob (#998). A slider moves by its knob only since 2026-12-02 (a side effect
  of the hit test for disabled panels); kept on purpose.
- #1025, #1026 merged: `comm_badge` too small or mostly hidden is no place (#969); clang links open62541 (#733).
- Decided by the user (2026-12-24): a slider moves by its knob only; the CSV form stays the same everywhere (no decimal comma,
  #733); no clang job in CI (#734).
- Going through the open issues that describe defects: left are small points of #1002 and #969, and of #733 the way back to
  0.8.0 and 32 bit.
- User (2026-12-24): find, fix and merge in a cycle without asking.
- Medium tests run in 2 min instead of 6.5 when split by `--source-file` into parts run side by side.
- Live runs without a window work here: `SDL_VIDEODRIVER=dummy build-sdl/bin/hml_runtime ... --click x,y,ms --shot-at ms,file`.
- The designer runs on Linux (first tried 2026-12-24; on hold, user; libwebkit2gtk-4.1-dev + libsdl2-dev installed): `cmake -S . -B build-sdl -G Ninja
  -DHML_BACKEND=sdl -DHML_DESIGNER=ON`. `ui_tests.js` injected into the page (--renderer <copy>): 173 of 185 pass; 11 need ui_test.py
  (WebView2 only), 1 fails on Linux only: "points of a line" (no handles after the click; also before this branch). Not looked at:
  Save, Deploy, Run by hand. A locked screen paints nothing (no pictures, no requestAnimationFrame).
- Local builds: `build-fbdev` (`--check`, `--render`, `--test`), `build-sdl` (window, designer).

## Before: 2026-12-11 to 12-13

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
   outside changes: on hold, #624. One local ctest small fail right after a
   full UI test run (not seen again).

4. 0.15.0 released (2026-12-12): #615 compare with v0.14.0 (no fix-made HIGH), #616 changelog, tag v0.15.0 on
   1b14e21 (draft release built: 3 packages + SHA256SUMS; Publish is the user's). ~/.claude/skills/hml-screens refreshed (old copy in .trash).
   - Flaky small test seen once on Windows CI: "write pipeline: a script and --set x every reason to refuse" 8.5 s
     (> 6 s); passed on rerun. Tell the user / issue if it recurs.

5. Left-behind check (user, 2026-12-12): shapes stage 2 etc. had no issues -> #622 (canvas point editing),
   #623 (pie, pattern fill, SVG image, ... - split when started), #624 (3-way merge, on hold). Then the user asked to
   check every closed issue (76) for left-behind items: 3 agents read job tmp closed_1..3.md (split by number);
   done (2026-12-12). Left-behind 8 -> #626-#633. Unclear 10, as the user agreed: #635 --check JSON, #636 port
   saved as 48272.0 (src/system_driver.cpp apply: atof), #637 reusable parts by equipment (on hold); mail checks added
   to #39; key width already in #434 U8; Q3-5 done (badge.cpp:116 count), Q3-8 done by code (page + restart; no
   end-to-end test); #144 designer dialog looks right (CDP shot) but ja leaves English -> #638; dropped: Sparkplug,
   R6, #364 (no real photo). #144 Install / Reject by touch on the Pi: done with the user (2026-12-12, comment on #144). The Pi now runs the repo lcd35 + the main runtime; the metro demo that ran there (no display.touch calibration, so taps landed elsewhere) is in ~/backup/lcd35-metro-20261212 on the Pi.

6. Pi showcase demo (user, 2026-12-12), done: new projects/showcase35 (480x320, ja, simulated): a plant drawn with
   the new shapes, perf screens (many fast numbers; many animated objects; sys.health), 2-3 feature screens, an auto demo
   mode that walks the screens. Runs on the Pi (CPU at most ~30 % of one core, demo seen walking the screens).
   Merged as #641. Findings filed for later: #642 (frame rate as a sys.health tag), #643 (a touch / idle-time tag),
   #644 (--check --set of sys.recipe.*.written not drawn). The range note under the keypad (user saw it on the Pi):
   fixed by #645 (show_note avoids the open keyboard). The Pi runs showcase35 + the #645 runtime (direct deploy).
   Note: after editing src/ui_internal.hpp the build reused a stale datetime_view.cpp.obj (link error): touch the .cpp.

7. Keypad band (user, 2026-12-12): done, PR #647 merged (CI green incl. ASan), deployed to the Pi (lcd35 project,
   15:46). Spec docs/superpowers/specs/2026-12-12-keypad-band-design.md, plan .../plans/2026-12-12-keypad-band.md.
   Band (name, mirror, ✕, range / red reason) on every keyboard; Close key gone, OK two rows; refused OK stays open,
   typed text selected, field's on_ready skipped (user decided both); ⇧ one-shot / double tap lock; badge hidden while
   a keyboard is open. Follow-up #646 (⏎ on a one-line field still closes on a refusal).
   Left as is (not filed, tell the user if asked): band row 2 always shown (also text fields); popup keyboard not capped
   to its parent (band may clip in a popup); red note hidden when no clear place on tiny screens; unused key:Close
   i18n lines; on_ready skip and band redraw rely on handler order (binding before action, kb_value_changed before
   on_keyboard_key). The user has not tried it on the Pi yet.

8. OK cut off on the Pi (user, 2026-12-12): the number pad's two-row OK lost its lower half. Cause: only the upper
   cell drew the key; the display draws in 40-line bands and the button matrix skips a key outside the band. Fix: both
   cells draw the whole key from the matrix's cell areas (PR #649, test renders through the flush in bands). Deployed to
   the Pi (lcd35). Next tasks from the user's Pi try: #650 unit in the band's box (looks like it must be typed),
   #651 done (user chose B): empty number field at OK stays open, band says "Not written: no value"; cause was Clear
   sending no VALUE_CHANGED on a field with accepted chars (not marked typed). PR #654 merged, on the Pi.
   #652 (caret left in the field after the keyboard closed): PR #656 - the field loses LV_STATE_FOCUSED when the
   keyboard closes, gets it back when it opens the keyboard again (the theme draws the caret only when focused).
   #650 (unit in the band's box): PR #657 - the box has the number, the unit is a label right of the box (the field
   keeps "80 L/min"). #656 merged. #657 also fixes a test leak (Project::load left the keyboard light; the
   fixture's reset_globals now puts it back) that broke "shift: the key shows its state" in a random order.
   Flaky (not ours): Linux small run failed once - keys page port 46022 in use by a parallel test -> issue #658.
   #657 merged and deployed to the Pi (lcd35, 18:15; checked by tap.py + fb0: box "40", "%" beside it, no caret
   after the close). WSL hung on build.sh -j: cmake --build build-fbdev-aarch64 -j2 in the background works (> 10 min).
   Next: the user tries it on the Pi.

9. 2026-12-12 evening ("続けて"): #658 PR #660 (every-page settings tests take a free key offer port, probed with
   KeyService from a random base). #646 PR #661 (⏎ of a one-line field goes the OK way in kb_value_changed; test with
   an input text_display: a plain textarea writes at every key, so it never reaches the OK path). Remote page port
   46021 in kEveryPage is fixed too: not seen failing, left. Both merged (CI green); #661 not on the Pi yet.

10. 2026-12-12 night ("続けて", small open issues): #636 PR #663 merged (System > Driver Apply keeps whole numbers
   as integers: project wrote an integer or driver_number_range says whole). #638 PR #664 merged (ja for "runs by
   itself": intervals, startup / tag, days, writes / calls / runs a script; same patterns in system_i18n.cpp and
   i18n_ja.js, tests in both). #633 PR #665 (demo / lcd35 Widgets line #37474f -> #78909c): Linux fbdev medium failed
   once in enip (test_driver_enip.cpp:1741 "refused said once"), unrelated; noted on #585, passed on rerun; merged.
   Not on the Pi: #661 #663 #664 #665 (user: no need to deploy them, 2026-12-12).

11. Hooks (user, 2026-12-12): long sessions go to auto-compaction, no /clear (PR #667: context-watch asks for HANDOFF
   only; .claude/hooks/handoff.js gives HANDOFF.md back after a compaction). ~/.claude/CLAUDE.md: answer in Japanese.

12. "Issues by priority" (user, 2026-12-12): bugs first. #630 PR #669 merged (capabilities fingerprint taken from
   official_spellings(project): src/check.cpp, the same rewrite as the designer's Save, from check_schema.inc; projects
   with aliases are asked once more after the update). #644 PR #670 merged (--check --set of sys.* after start_logs;
   test tests/check_set_sys.cmake with --time fixed - the clock made pictures differ).
   #635 PR #672 merged (user chose it): `--check --json` (ok, problems, items: level / source / file / where / text /
   line, rendered; same exit code; test tests/check_json.cmake; README both, skill). `--test` in JSON not done.
   --test --json: issue #674 (later, user agreed). User (2026-12-12): "do the high-priority issues one after
   another, ask when unclear". #585: MQTT "too large" cause found (two breaks before read done = one episode, said
   once); test waits for online = 1, PR #675 merged. s7:1709, modbus_serial:815, enip:1741 not looked at.
   #642: sys.health.fps (display events, as render_stats), PR #676 (CI running; merge when green).
   #643: user chose "sys.idle_s" (int s without input, clock-tag poll 250 ms); PR #678 (CI running; merge when green).
   #632: left open at low priority (user; comment on the issue).
   #408 closed (not seen since 12-04; the same kind as the checkOutside dialogs fixed by #566 #613 #614).
   #585 rest (60 failed CI logs): s7:1709 fixed by PR #680 (wait for the next read); mqtt:837 already fixed
   (730bcd0); modbus 1682/1683 were WIP branches; enip:1741 (route subcase, 2x on main) not reproduced in 40 local
   runs - noted on #585 (next time: print `said` on failure).
   #676 (fps), #678 (idle_s), #680 (s7 test) merged (CI green).
   #618 (user: answer within 14 days, fix as soon as possible, no deadline): SECURITY.md, PR #683.
   #617 (user: own script): tools/sbom.js (CycloneDX 1.5 from FetchContent, --check against NOTICE; NOTICE got the
   WebView2 version), release.yml sbom job (no signing rights) attested + in SHA256SUMS, CI check; PR #684.
   #683 and #684 merged. release.yml run by hand (run 48974721705, workflow_dispatch: no release) to see the sbom job
   and the attestation of the .cdx.json work - check its result.
   User chose #622 and #623 (2026-12-12): all done and merged, issues closed. #622 points editing (#692; click-to-draw
   -> #694). From #623: #687 `fill_from` (#693), #688 `"shape": "pie"` (#695), #689 bind `x`/`y`/`rotation` (#697),
   #690 SVG in image (#698; Pi 4 timing on the issue: 21 icons ~7-18 ms per full redraw). #623 keeps the rest
   (pattern / gradient fill, pipe parts, fill / stroke animation).
   2026-12-13 (user: "694, 620; 619 later; list the others"): #694 click-to-draw merged (#703). #620 "do now" merged
   (#704): network viewers only via VeNCrypt X509Vnc (device cert = Direct deploy identity, pin-sha256 on System > Remote),
   plain VNC only from 127.0.0.1; not yet tried with TigerVNC itself (dialogs on the desktop: ask the user). #620 stays
   open for the long-term monitoring/screen split. New from the user: #701 designer opens behind Explorer, #702 left /
   centre tabs layout (proposal on the issue, decide with the user). #619 later (user).
   2026-12-13 later (user: "#63 later; do 701, 574, 627, 626; decide 702"): all merged and closed - #706 designer to the
   front (show_maximized no SW_HIDE + AttachThreadInput), #707 OPC UA SourceTimestamp = time of the value (Tag::get(int64_t*)),
   #708 SLMP transport udp (UdpStream in modbus_link), #710 FINS/UDP (node = IP last byte), #709 Project settings a centre
   page (Ctrl+9; left column only with the canvas). #620 closed, its long-term rest -> #711. Later (user): #619, #632, #63.
   0.16.0 (2026-12-13, user: release): #716 compare with v0.15.0 (52 scenarios same), changelog + zh-CN note, tag v0.16.0.
   Issues opened: #713 OPC UA status codes for untrusted values, #715 SLMP/FINS UDP local_port (README note #714 done).
   Note: the user runs build\bin\hml_runtime.exe at times (D:/Downloads/usecases): the runtime link fails then;
   build only hml_tests (job tmp bt.cmd: vcvars + cmake --build build --target hml_tests). Do not kill it.

## Pending

- Open issues checked (2026-12-11): #487 is done (0.13.0, #528 #529), closed. #65 S7 / #64 EtherNet/IP close only
  after a real PLC (their own rule).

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
