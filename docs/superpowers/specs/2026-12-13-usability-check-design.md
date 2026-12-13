# Usability check: marks on the screen where it is hard to press or to read (#368) - design

Date: 2026-12-13. Status: draft, second version, for the user's review. Nothing is built yet.
Reviewed by ChatGPT and another Claude (2026-12-13): both agree with approach A and the six proposed answers; what
they asked for is folded in below and listed under "Review: what changed".

## Why

The quality reviews (ISO 25010, usability) look at the same things every time: buttons too small for a finger, buttons
too close together, a Stop next to a Start, a state shown by colour alone, grey text on grey, text that does not fit
once it is translated. Today a person finds these by looking at `--render` pictures, one screen and one language at a
time. The issue asks for a tool that shows them where the screen is made.

Tsukuraku's lead claim is "an AI draws the HMI". So the same order as the shapes (#542): the AI first (the runtime's
`--check` and the skill), then people (the designer). An AI that draws a screen should be told "this button is 36 px
high" in the same run that tells it a tag is missing - and fix it, and run the check again.

## Goals

- Six checks (the issue's list), each said in words with a number and the widget:
  1. **Small to press**: a pressable widget smaller than the limit for its kind (see "Limits").
  2. **Close together**: two pressable widgets less than 1.5 mm (8 px at 130 dpi) apart.
  3. **A dangerous action next to another**: a dangerous pressable widget less than 5 mm (24 px) from any other
     pressable widget, with no guard (a confirm, a long press).
  4. **Colour alone**: a widget whose colour follows a tag while nothing near it changes with that tag.
  5. **Low contrast**: text against what is behind it under 4.5 : 1 (3 : 1 for text of 24 px and more), the WCAG ratio.
  6. **Small or cut text**: text under 14 px (at 130 dpi); text that does not fit its widget in any language.
- `hml_runtime --check --usability <project>`: the checks on the real layout (after `align`, `flex`, percentages,
  templates), with the real fonts, for every language. Printed as advice under their own heading; they never make the
  check fail.
- The designer: a **"Check usability"** switch (View menu and the toolbar). While it is on, the canvas shows a mark on
  each widget found, with the reason on hover; the problems list gets a "Usability" group; a click goes to the widget.
- The limits are project settings (`"usability"` in project.json), with the defaults below; a widget can opt out of a
  rule.
- The skill tells the AI to run `--check --usability` after drawing, to fix what it says, and to mark dangerous
  actions itself (`"usability": { "danger": true }`).
- The demo projects are fixed until the check finds nothing (or the README says why one stays).

## Non-goals

- Fixing anything by itself (no "make it 48 px" button).
- Colour-blind simulation, keyboard / focus order, screen readers.
- Pictures: what is inside an `image` is not looked at (no contrast of text drawn in a picture).
- Contrast of shapes and lines (only text).
- Scoring a screen ("82 points"), and levels of importance (High / Medium / Low): see "Review: not taken".
- Judging meaning from an equipment model (is the running state easy to tell from the stopped one, is what an alarm
  needs visible). A later issue, once this has run on real projects.
- Safety. The check is about pressing and reading; it is not a risk assessment, and `"danger": true` is not a safety
  function or an interlock.

## Anti-goals

- Noise. A check that marks half the widgets of the demo projects is not used. Each rule must find nothing on a screen
  a careful person drew; the demo run is the test of that (see "Stages").
- Two rule sets that disagree. The runtime decides; the designer shows what the runtime says (approach A below).
- A usability finding that blocks: a deploy, a Save, the problem count of the status bar - none of them changes.
- A number made up where it cannot be measured. "Not checked: a picture behind" is said instead.

## Approaches (recommended: A; both reviewers agree)

- **A. The runtime checks, the designer shows (recommended).** The rules live once, in C++, in a pass that builds each
  screen headless as `--render` does, lays it out (`lv_obj_update_layout` on the screen before anything is read, so
  `flex`, `content` and percentages are final) and reads the boxes (`lv_obj_get_coords`) and the label widths with the
  real font for each language. The designer runs `hml_runtime --check --usability --json` on the project when the
  switch is turned on and after each Save (in the background), and draws the marks from the answer.
  - For: one rule set; exact sizes; text width with the font the device has (the browser's fonts differ); every
    language at once; the AI gets the same answer.
  - Against: the marks lag behind an edit until the next run (see "The designer: freshness").
- B. The rules twice, JS in the designer (live) and C++ in `--check`, as `model_problems.js` mirrors `--check` today.
  Live marks while dragging, but the designer does not lay out flex as LVGL does and measures text with other fonts:
  the two would disagree on exactly the cases that matter (a label that just fits). Rejected.
- C. Designer only (JS). The AI never hears of it: against the lead claim. Rejected.

## Limits: millimetres, turned into pixels by the project's dpi

A finger is measured in millimetres, not pixels: 48 px is 9.4 mm at 130 dpi and 7.4 mm on the 3.5" panel of `lcd35`
(165 dpi). So the limits are kept in mm and turned into px with `display.dpi` (default 130, the value LVGL's theme is
sized by already). At 130 dpi the defaults are the issue's numbers:

| Kind | Limit | At 130 dpi | Gloves |
|---|---|---|---|
| Button / pressable with text | 9.4 x 15.6 mm | 48 x 80 px | 56 x 96 px |
| Button with a symbol or picture only | 9.4 x 9.4 mm | 48 x 48 px | 56 x 56 px |
| `switch`, `checkbox`, `slider`, `arc`, `roller` | short side 9.4 mm | 48 px | 56 px |
| Gap between pressable widgets | 1.5 mm | 8 px | 8 px |
| Dangerous widget to another | 4.7 mm | 24 px | 24 px |
| Font | 2.7 mm | 14 px | 14 px |

- A project without `display.dpi` is checked at 130 and the heading says so once ("dpi 130 assumed - set
  display.dpi to the panel's for sizes in mm"): the numbers then are exactly today's px.
- Every message gives both: "36 px (7.0 mm at 130 dpi) high - 48 px (9.4 mm) to press".
- A `checkbox` is measured as LVGL presses it: the box and its text together.

## What each rule looks at

**Pressable** (rules 1-3): `button`, `switch`, `checkbox`, `slider`, `arc` with `adjustable`, `dropdown`, `roller`,
`textarea`, `numeric_display` / `text_display` / `password_display` with `input`, `datetime_input`, `recipe_table`
rows, and any widget with an `on_click` / `on_press` / `on_release` / `on_long_press` action or `"clickable": true`.
Not: `keyboard` (its keys are sized by the runtime), hidden widgets (`"hidden": true`; a `visible` bind counts as
shown), widgets of `"disabled": true`. The size is the pressed area: the widget's laid-out box (plus an extended click
area, if the runtime gives the widget one).

**Never shown together** (rules 2, 3): two widgets whose `visible` / `hidden` binds are on the same tag with opposite
conditions (`eq` 1 and `eq` 0, `eq` X and `ne` X, `visible` and `hidden` of the same condition) are not compared - a
Start and a Stop stacked in one place, one shown at a time, is a usual way to draw it. Binds on two different tags:
compared (whether they can be shown together is not known from the JSON).

1. **Small**: the box against the limit of its kind (table above). Text or not: a button with a `text`, a `label`
   child or a `bind` of `text` is "with text"; one with only a symbol (`LV_SYMBOL_*`, an icon font) or an `image`
   child is "symbol only".
2. **Close**: the gap between two pressable boxes on the same screen (or the same popup) under the limit. Overlapping
   boxes count as 0. A widget inside another pressable widget is not compared with its parent.
3. **Dangerous**, in this order:
   1. the widget says so: `"usability": { "danger": true }` (the AI is told to set it on what stops, resets, deletes;
      `"danger": false` takes a widget out);
   2. the action is `exit` or `restart`;
   3. a word in its text (in any language) from a list - stop, reset, delete, clear, erase, abort; 停止, リセット, 削除,
      消去; Stopp, Zurücksetzen, Löschen; 停止, 复位, 删除 (one file, per language) - and only when its action writes
      a tag (`set`, `toggle`, `inc`, `dec`, a script) or is `exit` / `restart`. A "Reset view" that only goes to a
      screen is not found.

   Found when another pressable box (not "never shown together") is closer than the limit. **Guards**: not found when
   the widget opens a popup to confirm (`popup` action), or acts on a long press only (`on_long_press` without
   `on_click` / `on_press` / `on_release`).
   Start and Stop side by side on a motor panel is common and often meant: if the demo run shows that it is found
   everywhere, the escape is decided then (for example: none when the two have clearly different colours and both
   are at least the size limit), not guessed now.
   **Emergency stop**: a widget whose text has "emergency stop" / 非常停止 / Not-Halt / 急停 gets its own advice,
   whatever is near it: "a screen button is not an emergency stop: the emergency stop is a wired switch (ISO 13850);
   call it Stop on the screen". (Open question 7.)
4. **Colour alone**: a widget with a `bind` of `bg_color` / `text_color` / `border_color` / `fill` / `stroke` /
   `image_recolor` on tag T (or a `led` bound to T), when none of these has a bind on T of `text`, `src`, `visible` /
   `hidden`: the widget itself, a widget inside it, a widget that overlaps it, and a `label` in the same parent within
   2 mm (a lamp with its state text beside it). An `alarm_banner` / `alarm_list` row is not checked (they carry text).
   What a static check cannot see, and is said in the README: a text bound to another tag that changes together with
   T (`pump_state_text` beside a lamp on `pump_run`) - found, the widget opts out with
   `"usability": { "skip": ["colour"] }`; and a text bound to T whose words do not change (a `map` to one text) - not
   found.
5. **Contrast**: for each text (label, button, display): its text colour against what is behind it, as drawn. The
   background is composed from the bottom up - the theme's screen colour, then each parent's `bg_color` blended by its
   `bg_opa`, then the widget's own - so a half-transparent panel is counted as it looks. The text's own `text_opa` is
   blended in too. Checked in the default state and in `checked` (a state the operator reads); not in `pressed` (a
   moment) and not in `disabled` (dim on purpose; WCAG leaves disabled controls out). A colour `bind` with a `map`:
   each value of the map. A gradient (`bg_grad_*`) or a picture (`bg_image`, an `image` under it) behind: "not checked:
   a gradient / a picture behind", said once per widget, no number.
6. **Text**: the font size under the limit. And, for each language of the project, the text that does not fit: wider
   than its box with a `long_mode` that does not wrap, taller than its box when it wraps. The text is the one the
   device would show: `@id` looked up in that language; for a bound value, `format` (the runtime's own formatting:
   sign, decimals, unit, the decimal mark of `locale`) applied to sample values - the tag's `min` and `max` when it
   has them, and a negative one when `min` < 0; without limits, the widest digit ("8") repeated to the length the type
   can reach in practice, capped at 6 digits before the decimals, and the message then says "assumed 6 digits - set
   the tag's min / max". Said as "cut in de: 'Zurücksetzen' needs 104 px, the button has 80".

## Settings (project.json)

```json
"usability": { "touch_mm": 9.4, "touch_text_mm": 15.6, "gap_mm": 1.5, "danger_mm": 4.7, "font_mm": 2.7,
               "contrast": 4.5, "gloves": false, "skip": ["contrast"] }
```

- `gloves: true` raises the touch limits to the gloves column unless they are set.
- `skip`: rules not wanted for this project (`small`, `close`, `danger`, `colour`, `contrast`, `text`).
- On one widget: `"usability": { "skip": ["small"] }` (a deliberate small icon), `"danger": true` / `false`.
- All keys go into `schema.js` (then `check_schema.inc`, the skill's reference, `spec_drift`), as every key.

## How it is said

`--check --usability` prints, after the problems and the advice, the findings grouped by widget (two findings on one
button are under one heading), dangerous ones first:

```
usability (6 found; dpi 165: press 61 x 101 px = 9.4 x 15.6 mm, ...):
  screens/main.json: "Stop" (button, buttons[4]):
    - 6 px (0.9 mm) from "Start" - 31 px (4.7 mm) next to an action that stops, resets or deletes
  screens/main.json: "Start" (button, buttons[3]):
    - 36 px (5.5 mm) high - 61 px (9.4 mm) to press with a finger
  screens/main.json: lamp1 (led): only its colour follows "pump_run" - add a text or a symbol that changes too
  screens/main.json: label "Temp": contrast 2.9 : 1 (#9e9e9e on #e0e0e0) - 4.5 or more
  screens/setup.json: "Zurücksetzen" (button, de): the text needs 104 px, the button has 80
```

`--json` gives a list for the designer:

```json
{ "screen": "main", "file": "screens/main.json", "path": "/children/3", "template": null, "widget": "Start",
  "rule": "small", "lang": null, "text": "...", "box": [x, y, w, h], "other": { "path": "/children/4", "box": [...] } }
```

- `box` is on the screen, in the screen's px (what the designer's canvas uses), after layout.
- `lang`: the language of a rule-6 finding (null for the others).
- `path`: where the widget is in the screen's JSON. A widget that comes from a template: `path` is the template's
  instance in the screen and `template` names the template and the widget in it; the designer goes to the instance
  and says "(in template X)".
- Not checked (a picture behind) comes as `"rule": "contrast", "checked": false`.

The words go into `i18n_ja.js` (and de / zh where the designer has them) like the problems' words.

## The designer

- **Switch**: View > "Check usability" and a toolbar button (a hand icon), off by default, remembered per project.
- **Marks**: an orange dashed box around each widget found (not red: problems are red; not blue: selection is blue;
  not the runtime's magenta "stale" mark), a small number badge at its top-left; for rules 2 and 3 a line between the
  two widgets. Hover: the reasons. The marks of the screen shown only. One colour for all rules (see "Review: not
  taken"), dangerous ones drawn first.
- **List**: the problems dialog gets a "Usability (6)" group under the advice, by widget; a click selects the widget
  and shows its screen (the existing `gotoProblem`). The status bar's problem count does not change.
- **Freshness**: a run starts when the switch is turned on, after a Save, and on "Check again". A run still going when
  the next starts is stopped (its process ended; only the newest answer is drawn). While the project has unsaved
  changes, the switch shows "not up to date" and its tooltip "as of the last Save (14:02) - Save to check again"; the
  marks are drawn lighter.
- **Without the runtime**: the designer already looks for `hml_runtime` next to itself for Preview / Run (`app.js`;
  without it those buttons say "Not available"). The switch does the same: greyed, with the same reason; nothing else
  of the designer changes. A run that fails (a crash, a timeout of 30 s) shows its message once and turns the switch
  off.

## Stages

1. **Runtime**: the pass, the six rules, the settings, `--check --usability [--json]`, doctest per rule (a small
   project per rule, found and not found - including the stacked Start / Stop, the confirm popup, the long press,
   the half-transparent panel, the template). The skill: run it, fix it, mark dangerous actions. README (en / ja),
   changelog.
2. **Demo run**: run it on every `projects/*` (lcd35 at its dpi, microgrid at 1920 x 1080 for the time it takes).
   Each finding is either fixed in the project or shows that a rule is wrong (then the rule is changed, not the
   project). This is the noise test; its result goes on #368, with the Start / Stop question above.
3. **Designer**: the switch, the marks, the group in the list, Node tests (the answer parsed and drawn), UI test
   (`ui_test.py`: switch on, a mark appears on a 36 px button, a click on the list selects it, no runtime -> greyed).
   Manual "Making screens" (en / ja).

Each stage is its own PR.

## Review: what changed (2026-12-13)

From the two reviews:

- Limits in mm with `display.dpi` (Claude); text button 48 x 80, symbol-only 48 x 48, switch / checkbox / slider by
  the short side, gloves 56 x 96 / 56 x 56 (both).
- Dangerous: the widget's own `"danger"` first, then `exit` / `restart`, then words - and words only with an action
  that writes (both). The long press as a guard (Claude). Emergency stop advice (Claude; open question 7).
- Stacked widgets never shown together are not compared (Claude).
- Colour alone: a label beside it in the same parent counts; what a static check cannot see is said (both).
- Contrast: backgrounds blended by their opacity; `disabled` and `pressed` not checked, `checked` checked; no number
  when a picture or gradient is behind (both).
- Text: how a value without `min` / `max` is sized; the runtime's own `format` (both).
- `lv_obj_update_layout` before measuring (ChatGPT). The JSON's box, language and template (both). A stale run
  stopped (Claude). The designer without the runtime (both; it already finds the runtime for Preview / Run).
- Findings grouped by widget, dangerous first (ChatGPT).

## Review: not taken

- **Levels (High / Medium / Low, ChatGPT).** A level invites "only the High ones" and a debate about each rule's
  level; and "High" reads as a safety rating, which this is not. Dangerous findings come first in the list instead.
  Can be added later if the demo run shows that people need it.
- **Relaxing Start / Stop side by side now (Claude).** Left to the demo run (stage 2): a rule guessed before seeing
  real screens is likely wrong.

## Open questions (for the user)

Both reviewers agreed with the proposed answer to 1-6.

1. **Approach A** (the runtime checks, the designer shows the last run). Proposed: A.
2. **Where `--check` prints it**: only with `--usability` (proposed; the skill always adds it) - or always, as advice?
3. **Sliders, switches, checkboxes**: their short side only (proposed).
4. **Dangerous**: the widget's `"danger"`, then `exit` / `restart`, then words with a writing action (proposed).
5. **Limits**: in mm through `display.dpi`, 48 x 80 px for text buttons and 48 x 48 px for symbol-only at 130 dpi
   (proposed).
6. **Settings**: `"usability"` in project.json and on a widget (proposed; the issue asks for it).
7. **New: emergency stop advice** - a screen button named "emergency stop" gets advice that it is not one. Add it
   (proposed), or leave it out of #368?
