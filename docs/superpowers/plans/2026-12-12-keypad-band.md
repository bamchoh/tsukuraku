# Keypad band Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Every on-screen keyboard of a screen carries a band (field name, a mirror of the field, ✕, a range / error
line); Close leaves the keys; a value refused at OK keeps the keyboard open; the letters get an iPhone-like ⇧.

**Architecture:** The band is one more object of the screen (`Screen::kb_band`, a sibling of the keyboard, as
`kb_echo` is today, which it replaces). It is placed against the keyboard (above it; below it when the keyboard is at
the top edge) and moves with it. Refusals at OK go through one function that writes into the band when the field's
keyboard is open. Shift state lives in `ui_input.cpp` next to `kb_value_changed`.

**Tech Stack:** C++17, LVGL 9.6, doctest (`tests/`), designer JS (`tools/designer/renderer/js/`).

**Spec:** `docs/superpowers/specs/2026-12-12-keypad-band-design.md` (mockups `.claude/mockups/kp.png`, not in git).

## Global Constraints

- One behaviour, every screen size: no second input path for small screens.
- Nothing covers the band (badge hidden, no note while the keyboard is open).
- No change to what is written or refused (`write_tag`, `Binding::range`): only where refusals are shown, and a refusal
  at OK no longer closes the keyboard.
- The screen JSON `keyboard` keeps its keys (`align`, `w`, `h`); `h` is the keys' height, the band is added. No new
  project keys (so `schema.js`, `check_schema.inc`, the skill's `widgets.md` do not change).
- Words on screen go through `sys_text` (with `system_i18n_ja.inc`); reuse the existing "Not written: ..." words;
  a new word (the range line's label) gets its line in `system_i18n_ja.inc`.
- Small tests stay under 2 s (`ctest --test-dir build -L small`). Test fixture display is 320x240 unless a test makes
  its own `Display d(480, 320)`.
- Commits in English; one PR per task is not needed - one branch `keypad-band`, one PR at the end, plus a
  `changelog.d/` piece.

## Review Focus

1. A refused OK, then ✕: the field shows the tag's value again, nothing written, keyboard closed, no red note left.
2. A refused OK, then a press beside the keyboard (shade): same as ✕ (discard), and the press reaches nothing (#385).
3. A password field: the band shows `*` only, never the typed text, also in the error line (no value in "not a number").
4. A keyboard inside a panel or a popup (`keyboard_shade` special cases, SAF11): the band is pressable, the rest is not.
5. Switching fields while the keyboard is open (press on another field): the band follows the new field, red cleared,
   shift back to small letters.

Each line has its test in the task that owns it (Task 1: 4, 5; Task 3: 1, 2, 3).

---

### Task 1: The band (replaces the echo bar and the range note)

**Files:**
- Modify: `src/ui_internal.hpp` (`Screen`: `kb_echo` -> `kb_band`; Impl statics), `src/ui_input.cpp`
  (`on_textarea_event`, `place_keyboard`, `near_field`, `update_echo` -> `update_band`, `keyboard_shade`,
  `on_shade_draw`, `on_shade_hit_test`, `keyboard_discard`), `src/ui_binding.cpp:960-963` (keep `s_number_fields`: the
  band reads the range from it)
- Test: `tests/test_keypad_band.cpp` (new, small); update `tests/test_keypad_outside.cpp:537` (the range-note test
  becomes a band test)

**Interfaces:**
- Produces: `struct KbBand { lv_obj_t* obj; lv_obj_t* name; lv_obj_t* box; lv_obj_t* close; lv_obj_t* line; };`
  `Screen::KbBand* kb_band` (nullptr until first open). `static void Ui::Impl::update_band(Screen*, lv_obj_t* ta)`;
  `static void Ui::Impl::band_error(Screen*, const std::string& text)` (empty text: back to the range / nothing).
  Test hooks in `ui.hpp`: `lv_obj_t* keyboard_band(lv_obj_t* kb)` (the band's obj) and
  `std::string keyboard_band_text(lv_obj_t* kb, int part)` (0 name, 1 box, 2 line).
- Band look: row 1 `name  [box]  ✕` (✕ 44 x 36 px, box font = the field's font, right-aligned for numbers, left for
  text); row 2 the range (`Range 0.0 - 100.0` via `range_text()`), grey 12-14 px; error: box border and row 2 red
  `#C62828`, white text. Colours follow `s_kb_light`. Box shows the field's text, `*` for password, a cursor `|` at
  the field's cursor position, the selection drawn as in the field (select-all on open).
- Placement: keyboard as wide as the screen -> stays at its edge (`kb_req_align`), no move to the other edge any more;
  the band sits on the keyboard's inner side. Narrower keyboard (large display) -> `near_field` places keys + band as
  one block of height `kh + band_h`. If keys + band exceed the screen height, keys lose height (`size_keyboard`), band
  never.

- [ ] **Step 1: Write the failing tests** in `tests/test_keypad_band.cpp` (reuse `Finger`, `find_class`, `shown`,
  `note()` helpers from `test_keypad_outside.cpp` - move them to `tests/keypad_helpers.hpp`):
  - `"band: opens with the field's name, value selected, and range (480x320)"`: 480x320, a panel row `label "Temp"` +
    `numeric_display` bound to `flow` (Int, 80, limits 20..120) at y 154; keyboard `bottom_mid 100% 45%`. Tap the
    field. `CHECK(keyboard_band_text(kb,0) == "Temp")`, `CHECK(keyboard_band_text(kb,1) == "80")`,
    `CHECK(keyboard_band_text(kb,2).find("20 - 120") != npos)`, band does not overlap the keys, band + keys inside the
    screen, keyboard still at the bottom (y2 == 319), `CHECK(note_obj() == nullptr)` (no range note any more).
  - `"band: follows typing and a password field shows stars"`: type `"7"` -> box `"7"`; password text field typed
    `"ab"` -> box `"**"`.
  - `"band: a press on another field moves the band there"` (Review Focus 5): open field A, tap field B: band name /
    value are B's.
  - `"band: a keyboard in a panel - the band is pressable, the rest is not"` (Review Focus 4): reuse the SAF11 setup
    (`test_keypad_outside.cpp:431`); tap the band's ✕ -> keyboard hidden, panel's button not clicked.
  - `"band: a narrow keyboard on a large display opens next to the field with its band"`: 1280x800 display, keyboard
    `w 480`: band directly above the keys, both clear of the buttons (`keep_clear`).
- [ ] **Step 2: Run** `test.cmd -tc="band:*"` - expected FAIL (no `keyboard_band`).
- [ ] **Step 3: Implement** the band as above; delete `kb_echo`, `update_echo`, the range `show_note` in
  `on_textarea_event` and the move-to-the-other-edge branch of `place_keyboard`. ✕ sends what `keyboard_discard` does.
  The shade leaves the band clear (`on_shade_draw` / `on_shade_hit_test`, like the keyboard in a panel).
- [ ] **Step 4: Run** `test.cmd -tc="band:*"` and `test.cmd -tc="keyboard*"` - PASS (update the #645 range-note test
  to check the band's line instead; delete its note checks).
- [ ] **Step 5: Commit** `Keypad: a band with the field's name, value and range replaces the echo bar and the note`

### Task 2: Close leaves the keys; OK two rows high

**Files:**
- Modify: `src/ui_input.cpp:72-160` (maps / ctrl tables), `kb_draw`, `kb_value_changed`
- Test: `tests/test_keypad_band.cpp`; update `tests/test_ui_data_display.cpp:505-530` (they press the Close key: press
  the band's ✕ instead)

**Interfaces:**
- Consumes: Task 1's band ✕.
- Produces: number map `1 2 3 ⌫ / 4 5 6 Clear / 7 8 9 OK / +/- 0 . OK` - two keys with `s_kb_done`; `kb_draw` draws
  the row-3 OK over its own area plus the gap and row 4's OK area (one blue key), and row 4's OK draws nothing.
  Letter maps: bottom row `◀ space ▶ OK` (with accents: `äé ◀ space ▶ OK`); ctrl tables rebalanced so the bottom row
  fills the width. Remove `keyboard_close_text()` from `ui.hpp` (only tests use it;
  they press the band's ✕ through `keyboard_band`).
- [ ] **Step 1: Failing tests**: `"keys: no Close key on any layout"` (for every mode, no button text equals
  `s_kb_close`), `"keys: both OK cells confirm"` (select row-3 OK, then row-4 OK: each writes once),
  `"keys: OK is drawn as one key"` (screenshot hash or pixel check: the gap between rows 3 and 4 in the OK column is
  OK-blue).
- [ ] **Step 2: Run** - FAIL.
- [ ] **Step 3: Implement** the maps and the merged draw.
- [ ] **Step 4: Run** `test.cmd -tc="keys:*"` and the data-display tests - PASS.
- [ ] **Step 5: Commit** `Keypad: Close moves to the band; OK takes two rows of the number pad`

### Task 3: A refused OK keeps the keyboard open

**Files:**
- Modify: `src/ui_input.cpp` (`kb_value_changed`, `on_textarea_event` READY branch), `src/ui_binding.cpp:249-262,
  293-301, 336-344, 372-380`, `src/ui_internal.hpp`
- Test: `tests/test_keypad_band.cpp`; check `tests/test_security_input.cpp`, `tests/test_numbers.cpp` still pass

**Interfaces:**
- Consumes: `band_error(Screen*, text)` (Task 1).
- Produces: `bool note_refusal(lv_obj_t* field, const std::string& text)` in `ui_input.cpp` (declared in
  `ui_internal.hpp`): when `field` is the textarea of an open screen keyboard and an OK is being handled, shows `text`
  in the band, sets the OK as refused and returns true; otherwise `show_note(field, text, true, 4000)` and false.
- Order of OK (`kb_value_changed`, Done): send READY to the field first; if the OK was refused, stop (keyboard stays,
  focus stays, `MARK_TYPED` stays so the next OK writes); else send READY to the keyboard (hides it, as now). The
  field's READY branch in `on_textarea_event` must not hide the keyboard while an OK is being handled (it is hidden by
  the keyboard's READY). Enter from a hardware keyboard (READY sent to the field only) keeps today's behaviour.
- Binding refusal paths: call `note_refusal` first; reset the field to the tag (`on_tag_changed` / `apply_value`) only
  when it returned false. Late device failures (`WriteStep` other than `Value`) do not use `note_refusal`.
- The next key (any key but OK / ✕) clears the band's red (`band_error(scr, "")`).
- [ ] **Step 1: Failing tests** (press keys through the button matrix as `test_ui_data_display.cpp:509` does):
  - `"OK refused: out of range keeps the keyboard open with the typed value and a red line"`: flow 20..120, type
    `130`, OK -> `shown(kb)`, box `"130"`, line contains `"20 - 120"` and the out-of-range words, tag still 80.
  - `"OK refused: the next key clears the red; a value in range then writes and closes"`: ⌫ ⌫ ⌫ `9` `0` OK -> tag 90,
    keyboard hidden.
  - `"OK refused, then ✕: nothing written, field shows the tag, no note"` (Review Focus 1).
  - `"OK refused, then a press beside the keyboard: discarded, the press reaches nothing"` (Review Focus 2; reuse the
    Run button of `Machine`).
  - `"OK refused: not a number / whole numbers only go to the band; a password field's error has no typed text"`
    (Review Focus 3).
  - `"a device write that fails after OK is a note by the field, as before"` (a tag whose write is refused later).
- [ ] **Step 2: Run** `test.cmd -tc="OK refused*"` - FAIL.
- [ ] **Step 3: Implement** `note_refusal`, the OK order, the binding changes.
- [ ] **Step 4: Run** the new tests, then `ctest --test-dir build -L small` - PASS.
- [ ] **Step 5: Commit** `Keypad: a value refused at OK keeps the keyboard open and says why in its band`

### Task 4: ⇧ (one letter, double tap locks)

**Files:**
- Modify: `src/ui_input.cpp` (maps: `"ABC"`/`"abc"` of the letter rows and `HML_KB_ACCENTS_UP`/`HML_KB_ACCENTS` case
  keys -> one shift key text `HML_KB_SHIFT`; `kb_value_changed`; `kb_draw`), `src/recipe_view.cpp:133` (attach
  `kb_value_changed` as the screen keyboards do, `ui_widget.cpp:359-374`)
- Test: `tests/test_keypad_band.cpp`; update `tests/test_ui_data_display.cpp:830-850` (accent case keys)

**Interfaces:**
- Produces: `enum class Shift { Off, Once, Lock };` state per keyboard (user data or a map by `lv_obj_t*`), reset to
  `Off` when the keyboard opens for a field. Double tap: second ⇧ within 400 ms of the first. Rules: Off + tap -> Once
  (capitals); Once + tap within 400 ms -> Lock; Once + tap later -> Off; Lock + tap -> Off; Once + a letter typed ->
  Off (small letters again). Capitals layout = `TEXT_UPPER` (or `USER_2` on the accent layouts).
- `kb_draw`: ⇧ key drawn as an outlined up arrow (Off), white key with dark arrow (Once), same plus a 3 px underline
  (Lock). `"1#"` / `"abc"` of the symbols layout unchanged.
- Tests use an injectable clock: pass `lv_tick_get()` through `rt.advance(ms)` as other timing tests do.
- [ ] **Step 1: Failing tests**: `"shift: one tap gives one capital"` (⇧, `q`, `w` -> `"Qw"`), `"shift: double tap
  locks"` (⇧ ⇧ within 400 ms, `q w` -> `"QW"`, ⇧ -> small again), `"shift: two taps 500 ms apart are on then off"`,
  `"shift: the accent layouts follow the same rule"`, `"shift: opening another field starts in small letters"`,
  `"shift: the recipe dialog's keyboard has it too"`.
- [ ] **Step 2: Run** `test.cmd -tc="shift:*"` - FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** - PASS; `ctest --test-dir build -L small`.
- [ ] **Step 5: Commit** `Keypad: a shift key as on a phone - one capital, double tap locks`

### Task 5: The badge steps aside while a keyboard is open

**Files:**
- Modify: `src/badge.hpp` / `src/badge.cpp` (new `void badge_hold(bool hold)`: hides `s_corner` and `s_lines` while
  held, `render()` keeps them hidden; release shows what `render()` decides), `src/ui_input.cpp` (call on open / on
  every close path: READY, CANCEL, DEFOCUSED, `keyboard_discard`, screen change)
- Test: `tests/test_badge.cpp`
- [ ] **Step 1: Failing test** `"badge: hidden while a keyboard is open, back when it closes, also when a problem
  comes in meanwhile"`.
- [ ] **Step 2: Run** - FAIL. **Step 3: Implement.** **Step 4: Run** - PASS.
- [ ] **Step 5: Commit** `Badge: hidden while an on-screen keyboard is open`

### Task 6: Designer, docs, demo check

**Files:**
- Modify: `tools/designer/renderer/js/canvas_widgets.js:232` (`w_keyboard`: draw the band above the keys - name /
  box / ✕ placeholder - and the new maps: no Close, OK two rows, ⇧), README.md + README.ja.md (keyboard section, same
  lines), `docs/manual/` (en + ja pages on input fields / keyboard), `tools/skill/hml-screens/SKILL.md` if it describes
  the keyboard, `changelog.d/<new>.md`
- Test: designer UI test for the keyboard drawing if one exists (`grep -n keyboard tools/designer/test/*.js`);
  `node tools/readme_parallel.js`, `node tools/changelog.js --check`, `node tools/spec_drift.js`
- [ ] **Step 1:** designer drawing + its test; run the designer tests for the canvas.
- [ ] **Step 2:** docs and changelog; run the three node checks - all clean.
- [ ] **Step 3:** `build\bin\hml_runtime --check --render projects/showcase35`: no new problems; look at the input
  screen's render.
- [ ] **Step 4:** full `ctest --test-dir build -L small`; medium not needed (no drivers / deploy).
- [ ] **Step 5: Commit**, push, PR, CI green, merge (per the user's standing rule), deploy to the Pi for the user to
  try (`raspberry-pi-target`).
