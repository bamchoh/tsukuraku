# Usability check: marks on the screen where it is hard to press or to read (#368) - design

Date: 2026-12-13. Status: draft for the user's review. Nothing is built yet.

## Why

The quality reviews (ISO 25010, usability) look at the same things every time: buttons too small for a finger, buttons
too close together, a Stop next to a Start, a state shown by colour alone, grey text on grey, text that does not fit
once it is translated. Today a person finds these by looking at `--render` pictures, one screen and one language at a
time. The issue asks for a tool that shows them where the screen is made.

Tsukuraku's lead claim is "an AI draws the HMI". So the same order as the shapes (#542): the AI first (the runtime's
`--check` and the skill), then people (the designer). An AI that draws a screen should be told "this button is 36 px
high" in the same run that tells it a tag is missing.

## Goals

- Six checks (the issue's list), each said in words with a number and the widget:
  1. **Small to press**: a pressable widget under 48 px high or 80 px wide (56 / 96 with gloves).
  2. **Close together**: two pressable widgets less than 8 px apart.
  3. **A dangerous action next to another**: a pressable widget that stops, resets, deletes, exits or restarts, less
     than 24 px from any other pressable widget.
  4. **Colour alone**: a widget whose colour follows a tag while nothing else on it (or on a label inside it) changes
     with that tag.
  5. **Low contrast**: text against what is behind it under 4.5 : 1 (3 : 1 for text of 24 px and more), the WCAG ratio.
  6. **Small or cut text**: text under 14 px; text that is wider than its widget in any language of the project.
- `hml_runtime --check --usability <project>`: the checks on the real layout (after `align`, `flex`, percentages,
  templates), with the real fonts, for every language. Printed as advice under their own heading; they never make the
  check fail.
- The designer: a **"Check usability"** switch (View menu and the toolbar). While it is on, the canvas shows a mark on
  each widget found, with the reason on hover; the problems list gets a "Usability" group; a click goes to the widget.
- The limits are project settings (`"usability"` in project.json), with the defaults above.
- The skill tells the AI to run `--check --usability` after drawing and to fix what it says.
- The demo projects are fixed until the check finds nothing (or the README says why one stays).

## Non-goals

- Fixing anything by itself (no "make it 48 px" button).
- Colour-blind simulation, keyboard / focus order, screen readers.
- Pictures: what is inside an `image` is not looked at (no contrast of text drawn in a picture).
- Contrast of shapes and lines (only text).
- Scoring a screen ("82 points"). A list of places, each with its reason.

## Anti-goals

- Noise. A check that marks half the widgets of the demo projects is not used. Each rule must find nothing on a screen
  a careful person drew; the demo run is the test of that (see "Stages").
- Two rule sets that disagree. The runtime decides; the designer shows what the runtime says (approach A below).
- A usability finding that blocks: a deploy, a Save, the problem count of the status bar - none of them changes.

## Approaches (recommended: A)

- **A. The runtime checks, the designer shows (recommended).** The rules live once, in C++, in a pass that builds each
  screen headless as `--render` does and reads the laid-out boxes (`lv_obj_get_coords`) and the label widths with the
  real font for each language. The designer runs `hml_runtime --check --usability --json` on the project when the switch
  is turned on and after each Save (in the background, a second or two), and draws the marks from the answer.
  - For: one rule set; exact sizes (flex, `content`, percentages, templates); text width with the font the device has
    (the browser's fonts differ); every language at once.
  - Against: the marks lag behind an edit until the next run (the switch shows "as of 14:02, Save to check again"); the
    designer needs the runtime next to it (in `build/bin` it is; how the designer finds it when installed is to be
  checked in stage 3).
- B. The rules twice, JS in the designer (live) and C++ in `--check`, as `model_problems.js` mirrors `--check` today.
  Live marks while dragging. But the designer does not lay out flex as LVGL does and measures text with other fonts:
  the two would disagree on exactly the cases that matter (a label that just fits). Rejected unless A's lag turns out
  to be a real problem.
- C. Designer only (JS). The AI never hears of it: against the lead claim. Rejected.

A middle way kept for later: the two geometry rules that need no layout (1 and 2 on fixed `x/y/w/h`) could also be
drawn live in JS while dragging, and replaced by the runtime's answer at the next run. Not in the first stages.

## What each rule looks at

**Pressable** (rules 1-3): `button`, `switch`, `checkbox`, `slider`, `arc` with `adjustable`, `dropdown`, `roller`,
`textarea`, `numeric_display` / `text_display` / `password_display` with `input`, `datetime_input`, `recipe_table`
rows, and any widget with an `on_click` / `on_press` / `on_release` / `on_long_press` action or `"clickable": true`.
Not: `keyboard` (its keys are sized by the runtime), hidden widgets (`"hidden": true`; a `visible` bind counts as
shown), widgets of `"disabled": true`. The size is the pressed area: the widget's laid-out box (plus an extended click
area, if the runtime gives the widget one).

1. **Small**: the box's height < `touch_min` (48) or its width < `touch_min_w` (80). A `switch`, `checkbox`, `slider`
   and `arc` are checked on their short side only against `touch_min` (a slider is long and thin on purpose; see
   "Open questions" 3).
2. **Close**: the gap between two pressable boxes on the same screen (or the same popup) < `gap_min` (8). Overlapping
   boxes count as 0. A widget inside another pressable widget is not compared with its parent.
3. **Dangerous**: the action is `exit`, `restart`, or a `set` / `toggle` whose widget text (in any language) matches a
   word list (stop, reset, delete, clear, erase, emergency, abort; 停止, リセット, 削除, 消去, 非常; Stopp, Zurücksetzen,
   Löschen; 停止, 复位, 删除 - the list lives in one file, per language), or a widget the project marks itself
   `"usability": { "danger": true }`. Found when another pressable box is closer than `danger_gap` (24). A dangerous
   widget that opens a popup to confirm (`popup` action) is not found: the confirm is the guard.
4. **Colour alone**: a widget with a `bind` of `bg_color` / `text_color` / `border_color` / `fill` / `stroke` /
   `image_recolor` on tag T (or a `led` bound to T), and no bind on T of `text`, `src`, `visible` / `hidden` on it or on
   a widget inside it or a `label` that overlaps it. An `alarm_banner` / `alarm_list` row is not checked (they carry
   text). Said once per widget.
5. **Contrast**: for each label (and text of a button, a display): its text colour against the first opaque
   background under it (its own `bg_color` with `bg_opa`, then the parents', then the screen, then the theme), as
   drawn, also for each value of a colour bind's `map`. Ratio by WCAG 2.x relative luminance. Gradients and pictures
   behind the text: not checked (said once as "not checked: a picture behind").
6. **Text**: the font size < `font_min` (14). And, for each language of the project, the label's text (after `@id`
   lookup, with the longest value a `format` can give: the `min` / `max` of the tag) wider than its box when
   `long_mode` is `wrap`-less, or taller than its box when it wraps; said as "cut in de: 'Zurücksetzen' needs 104 px,
   the button has 80".

## Settings (project.json)

```json
"usability": { "touch_min": 48, "touch_min_w": 80, "gap_min": 8, "danger_gap": 24, "font_min": 14,
               "contrast_min": 4.5, "gloves": false, "skip": ["contrast"] }
```

- `gloves: true` raises `touch_min` / `touch_min_w` to 56 / 96 unless they are set.
- `skip`: rules not wanted for this project (`small`, `close`, `danger`, `colour`, `contrast`, `text`).
- On one widget: `"usability": { "skip": ["small"] }` (a deliberate small icon), `"danger": true`.
- All keys go into `schema.js` (then `check_schema.inc`, the skill's reference, `spec_drift`), as every key.

## How it is said

`--check --usability` prints, after the problems and the advice:

```
usability (6 found; limits: press 48 x 80 px, gap 8, danger 24, font 14, contrast 4.5):
  screens/main.json: buttons[3] "Start" (button): 36 px high - 48 to press with a finger
  screens/main.json: "Stop" (button): 6 px from "Start" - 24 next to a dangerous action
  screens/main.json: lamp1 (led): only its colour follows "pump_run" - add a text or a symbol that changes too
  screens/main.json: label "Temp" (label): contrast 2.9 : 1 (#9e9e9e on #e0e0e0) - 4.5 or more
  screens/setup.json: "Zurücksetzen" (button, de): the text needs 104 px, the button has 80
```

`--json` gives the same as a list of `{ screen, path, widget, rule, text, box, other }` for the designer. The words go
into `i18n_ja.js` (and de / zh where the designer has them) like the problems' words.

## The designer

- **Switch**: View > "Check usability" and a toolbar button (a hand icon), off by default, remembered per project.
- **Marks**: an orange dashed box around each widget found (not red: problems are red; not blue: selection is blue),
  a small number badge at its top-left; for rule 2 / 3 a line between the two widgets. Hover: the reason. The marks of
  the screen shown only.
- **List**: the problems dialog gets a "Usability (6)" group under the advice; a click selects the widget and shows
  its screen (the existing `gotoProblem`). The status bar count does not change.
- **Freshness**: the run starts when the switch is turned on, after a Save, and on "Check again". While the project
  has unsaved changes the switch's tooltip says "as of the last Save" and the marks are drawn lighter.

## Stages

1. **Runtime**: the pass, the six rules, the settings, `--check --usability [--json]`, doctest per rule (a small
   project per rule, found and not found). The skill: run it, fix it. README (en / ja), changelog.
2. **Demo run**: run it on every `projects/*`. Each finding is either fixed in the project or shows that a rule is
   wrong (then the rule is changed, not the project). This is the noise test; its result goes on #368.
3. **Designer**: the switch, the marks, the group in the list, Node tests (the answer parsed and drawn), UI test
   (`ui_test.py`: switch on, a mark appears on a 36 px button, a click on the list selects it). Manual "Making
   screens" (en / ja).

Each stage is its own PR.

## Open questions (for the user)

1. **Approach A** (the runtime checks, the designer shows the last run) - or B (live marks, rules twice)?
2. **Where `--check` prints it**: only with `--usability` (proposed: no new noise for an existing project) - or always,
   as advice?
3. **Sliders, switches, checkboxes**: their short side only (proposed), or the knob's / box's size (LVGL draws a
   checkbox's box at the font's height, 20 px or so: every checkbox would be found)?
4. **The word list of rule 3**: words in the text (proposed, plus `"danger": true` to add one) - or only actions
   (`exit`, `restart`) and the mark? Words give false finds ("Reset view").
5. **The 48 x 80 default**: 80 px wide is the issue's number; many good HMIs have square 48 x 48 icon buttons.
   Proposed: 80 only for buttons with text, 48 for buttons with a symbol only.
6. **Settings**: `"usability"` in project.json (the issue asks for it). Confirming, as a new setting.
