# Shape widgets on ThorVG (#542) - design

Status: approach C chosen by the user (2026-12-11); `line` naming option 1 chosen (2026-12-11). Review by ChatGPT folded
in (2026-12-11); the user: old `line` keys need not be kept (no users yet).

## Intent

Industrial HMIs draw plant pictures: tanks, pipes, frames around areas, valves, arrows showing flow. Every HMI tool the
survey on #542 looked at (CODESYS, WinCC, GP-Pro EX, FactoryTalk, GT Designer3, Omron) has line, polygon, rect and
ellipse with dashes, colour by tag and visibility by tag; many also have fill level, arrows and pies. Tsukuraku has only
`line` (solid, colour from `style`) and rectangles made from styled `obj`s.

Tsukuraku's lead claim is "an AI draws the HMI". So the order is: AI first (runtime + `--check` + skill, shapes in JSON),
then people (the designer: properties and preview now, point editing on the canvas in a later stage).

The user also wants SVG pictures later. ThorVG (inside LVGL) is the base for both, so shapes are built on it and their
keys are named after SVG (`fill`, `stroke`, `stroke_width`, `stroke_dasharray`): an AI already knows these names, and
the designer previews them with the browser's own SVG.

## Goals

- A new widget `shape`: `rect` (rounded corners), `ellipse`, `polygon`; fill and stroke; dashes at any angle.
- Fill level by a tag (a tank): the fill covers the bottom part only, from `min`..`max` of the bound value.
- Fill and stroke colour by a tag (`bind` `fill` / `stroke` with `map`, like `bg_color` today); visibility by the
  existing `visible` / `hidden` binds.
- `line` gets the same SVG-named keys (`stroke`, `stroke_width`, `stroke_dasharray`) and arrow ends
  (`marker_start`, `marker_end`), and is drawn by ThorVG.
- `--check` reports wrong shape keys; the schema, generated reference, skill, README (both), manual and a changelog
  piece all cover the new keys.
- The designer knows the new keys (properties panel, preview on the canvas as SVG, bind kinds).

## Non-goals (later, separate issues)

- Pie / sector, pattern fill, gradient fill, value-driven position or rotation, pipe parts.
- Editing points on the canvas (drag, add, delete, click to place): stage 2, its own plan. This stage only keeps the
  existing text field for `points`.
- SVG pictures in `image` (`LV_USE_SVG`). The spike showed it works, but it needs its own check, designer and skill
  work, so it stays off now.
- Animating `fill` / `stroke` with `animate`. Fill level other than bottom-to-top.

## Anti-goals (a failure even if it works)

- Screens without `shape` or `line` get slower or use more memory.
- Two names for the same thing taught to the AI: the skill teaches only `stroke` / `stroke_width`.
- A shape that silently draws nothing because of a typo: `--check` must name the problem.

## Constraints

- LVGL 9.6 with ThorVG: `LV_USE_FLOAT`, `LV_USE_MATRIX`, `LV_USE_VECTOR_GRAPHIC`, `LV_USE_THORVG`,
  `LV_USE_THORVG_INTERNAL` (see `spike-thorvg`, `lv_conf.h` and `CMakeLists.txt`). ThorVG is always built in (no
  option): every target gets shapes. Cost measured in the spike: exe +0.48 MB (Windows) / +0.70 MB (aarch64), LVGL
  build +18 s (WSL -j2), CI green on all jobs.
- Speed (spike, Pi 4, 12 tanks moved every 16 ms): 2.9 ms (32 bpp) / 3.8 ms (16 bpp) per refresh vs 1.7 ms for plain
  bars. Acceptable; 16 bpp is slower because LVGL draws vectors in XRGB8888 and converts.
- Gotcha from the spike: `lv_draw_vector_dsc_create` takes the layer clip as its scissor. For the fill level, narrow the
  clip only for the fill, restore it, and create the stroke descriptor after restoring.
- LVGL SW draws dashes only on horizontal / vertical lines; that is why `line` moves to ThorVG.
- Test fixture display is 320x240; a small test over 2 s fails.
- Patent guardrails and the other repo rules in CLAUDE.md apply as usual (schema table is the source; generated files
  are not hand-edited; README.md / README.ja.md line-parallel; changelog via `changelog.d/`).

## Approaches considered

- A. Own drawing with LVGL triangles / lines (`lv_draw_triangle`, `lv_draw_line`): no new library, but no dashes at an
  angle, polygons need our own triangulation, and nothing towards SVG.
- B. Three separate widget types (`rect`, `ellipse`, `polygon`) on LVGL's own drawing: closest to LVGL, same limits as
  A, more types for the AI to learn.
- C. One `shape` widget on ThorVG via `lv_draw_vector`, SVG-named keys. Chosen by the user: dashes at any angle,
  anti-aliased polygons, the same base later serves SVG pictures; cost is binary size, build time and ~2x draw time.

For `line`: option 1 chosen by the user - `line` takes the SVG names too and moves to ThorVG; `style.line_color` /
`line_width` / `line_rounded` keep working for old projects. Option 2 (keep `lv_line`, add only dash and arrow keys) was
dropped because the AI would write the colour of a line and of a shape under different names.

## The keys

### `shape`

```json
{ "type": "shape", "shape": "rect", "x": 10, "y": 10, "w": 80, "h": 120,
  "rx": 8, "ry": 8,
  "fill": "#2196f3", "empty_fill": "#cfd8dc",
  "stroke": "#37474f", "stroke_width": 2, "stroke_dasharray": [6, 4],
  "min": 0, "max": 100, "value": 40,
  "bind": { "value": "tank1_level",
            "fill":  { "tag": "tank1_state", "map": { "1": "#36c98f", "2": "#f06464", "default": "#2196f3" } },
            "stroke": { "tag": "tank1_alarm", "map": { "true": "#f06464", "default": "#37474f" } },
            "visible": "tank1_used" } }
```

| Key | Meaning |
|---|---|
| `shape` | `rect` (default) / `ellipse` / `polygon` |
| `rx`, `ry` | `rect`: corner radii in px; `ry` defaults to `rx`; default 0 |
| `points` | `polygon`: `[[x,y], ...]` in the widget's own coordinates, at least 3 points; closed automatically |
| `fill` | fill colour (colour syntax as elsewhere: `#rgb`, `#rrggbb`, palette name), or `"none"` |
| `empty_fill` | colour of the part above the fill level; default none (transparent) |
| `stroke` | outline colour, or `"none"` |
| `stroke_width` | outline width in px |
| `stroke_dasharray` | dash pattern `[on, off, ...]` in px; absent = solid |
| `min`, `max`, `value` | fill level: the fill covers `(value - min) / (max - min)` of the height from the bottom, clamped to 0..1. `value` absent and not bound = full. Defaults `min` 0, `max` 100 |

The height the level counts against (my call, after the builder check): the inside of the outline. For `rect` /
`ellipse` the widget box inset by `stroke_width` (0 with no stroke), so 50 % sits half-way between the inner edges of
a thick outline. For `polygon` the bounding box of its points (not `w` / `h`), so a hopper drawn inside a larger box
still shows 50 % at its own half-way. The designer preview uses the same rule.

Defaults (my call, so a bare `{ "type": "shape" }` is visible and matches the theme): `fill` none, `stroke` the theme's
text colour, `stroke_width` 1. `rect` / `ellipse` keep the stroke inside the widget box (inset by half the width, as in
the spike); `polygon` points are taken as given (as in SVG: the stroke is centred on the outline), and the widget's
drawn area grows by half the stroke width (extra draw size) so its own box does not cut the stroke.

Drawing order (fill level): the fill and `empty_fill` are the shape's own path, so they never leave the shape (a
hopper polygon or an ellipse included); the level only narrows the clip vertically. 1. `empty_fill` with the clip
narrowed to above the level line, 2. `fill` with the clip narrowed to below it, 3. the clip restored, then the stroke
over both (never cut by the level).

Size (my call): `w` / `h` as for any widget. A `polygon` without `w` / `h` gets the bounding box of its points (from
0,0), like `line` does today.

`bind`: a plain `"bind": "tag"` on a `shape` means `value` (the fill level), as for `bar`. New bind kinds `fill` and
`stroke` take a colour `map` exactly like `bg_color` (same matching rules, same `default` rule and `--check` message).
`visible`, `hidden` work as for any widget.

Common keys that keep working: `x`, `y`, `align`, `hidden`, `opa` in `style`, `level` / `level_deny`, actions (a shape
can be tapped). The shape itself is drawn only by `fill` / `stroke` / `rx`. `style` `bg_*` / `border_*` / `outline_*` /
`shadow_*` / `radius` (any state selector) still style the widget's own box, drawn behind the shape as on any widget
(the user, 2026-12-12: the runtime is right, kept). `--check` advises it on a shape, to point the AI at `fill` / `stroke` / `rx`.

### `line`

```json
{ "type": "line", "x": 20, "y": 200, "points": [[0, 0], [120, 0], [120, 60]],
  "stroke": "#607d8b", "stroke_width": 4, "stroke_dasharray": [8, 4],
  "marker_end": "arrow",
  "bind": { "stroke": { "tag": "pump_run", "map": { "true": "#36c98f", "default": "#607d8b" } } } }
```

| Key | Meaning |
|---|---|
| `points` | as today |
| `stroke`, `stroke_width`, `stroke_dasharray` | as on `shape` |
| `marker_start`, `marker_end` | `"arrow"` or `"none"` (default): a filled arrow head at the first / last point, along the first / last segment |

| `stroke_linecap` | `butt` (default) / `round` / `square` (line ends only) |
| `stroke_linejoin` | `miter` (default) / `round` / `bevel` (also on `shape`) |

- The old keys are dropped (the user, 2026-12-11: no users yet): `style.line_color`, `style.line_width`,
  `style.line_rounded` no longer draw a `line`. `--check` names them on a `line` and points to `stroke`,
  `stroke_width`, `stroke_linecap: "round"`. The demo screens that use `line` move to the new keys.
- Defaults: `stroke` the theme's text colour, `stroke_width` 2 (my call).
- Arrow size (my call): length 3 x `stroke_width`, at least 8 px; width 2.5 x `stroke_width`, at least 6 px. The line
  stops at the base of the arrow so a wide line does not stick out past the tip. The widget's drawn area grows to hold
  the arrow (extra draw size), its `x` / `y` / points do not move.
- Position and size: content size from the points, as `lv_line` does today.
- Old `lv_line` code goes away; the `line` widget is an object drawn in its draw event with `lv_draw_vector`.

### Stale and disabled look (my call, after the builder check)

A shape or line drawn by hand with `lv_draw_vector` does not get the LVGL style greying by itself, so the draw code
applies the same rule as other widgets (review 4 SAF14: a colour must not stay bright on an old value):

- A `shape` with a fill (`fill` or `empty_fill` not none) counts as a widget that fills a place: when stale it gets the
  grey veil like a filled widget (`covers()` in `src/ui_binding.cpp` learns this). A `shape` with no fill and every
  `line` get the faint look, as `lv_line` does today.
- The draw code takes the object's resolved `opa` and `recolor` (the veil) and applies them to the fill, stroke and
  arrow colours, so stale, `style_disabled` and `style.opa` look the same as on other widgets.
- Tests check it: a stale filled shape samples grey-veiled, a stale line samples faint.

### Validation (`--check`)

Problems a user sees (wording to follow the existing `--check` messages):
unknown `shape` value; `polygon` with fewer than 3 points or no `points`; `points` entries that are not `[x, y]`;
`stroke_dasharray` not an array of non-negative numbers, or all zeros; `stroke_width` negative; `min` >= `max`; unknown
`marker_start` / `marker_end` / `stroke_linecap` / `stroke_linejoin`; `style.line_color` / `line_width` /
`line_rounded` on a `line` (see above); a colour that does not parse; a shape with box styles `bg_*` / `border_*` / `outline_*` / `shadow_*` / `radius` (advice,
see above); `bind` `fill` / `stroke` without `default` (the same message as `bg_color`).

Unknown values (checked in `README.md`, `bind`): as for `bg_color` today, a value with no key in `map` and no `default`
gives the widget's own colour again (`fill` / `stroke` of the JSON), not the colour of the value before; `--check`
asks for a `default` but does not refuse the project. A lost connection is not shown by the map at all: it is the
stale look below.

## Where the work lands

- Build: `CMakeLists.txt`, `lv_conf.h` as on `spike-thorvg` but always on (drop the `HML_THORVG` option and
  `LV_USE_SVG`). The spike's `HML_SPIKE_RGB565` is not carried over unless the builder wants it for tests (then name it
  properly and document it in the test notes).
- Runtime: a new `src/shape_view.cpp/.hpp` (shape and the ThorVG line drawing share the path / stroke / dash / arrow
  code), wired from `src/ui_widget.cpp`; bind kinds `fill` / `stroke` and the `value` default for `shape` where binds
  are applied. The spike's `src/shape_spike.cpp` is a starting point, not to be copied as is.
- Check: `--check` rules; `tools/designer/renderer/js/schema.js` entries for `shape` and the new `line` keys and bind
  kinds; then `node tools/skill/gen_reference.js` regenerates `src/check_schema.inc` and the skill reference;
  `node tools/spec_drift.js` clean.
- Designer: a `line` shows `stroke` / `stroke_width` / `stroke_dasharray` / caps / joins / markers in its own fields;
  the style panel does not offer `line_color` / `line_width` / `line_rounded` for `line` or `shape`.
- Designer: property fields (select, colour, number, a dash field, `points` as today), bind kinds `fill` / `stroke`,
  preview in `canvas_widgets.js` as an SVG element (`rect` with `rx`/`ry`, `ellipse`, `polygon`, `polyline` with
  `stroke-dasharray` and arrow markers; fill level as a clipped copy of the fill), tree icon. A `shape` entry in the
  widget palette.
- Skill (`tools/skill/hml-screens`): SKILL.md guidance with a tank and a flow line with an arrow; teach `stroke` only.
  An example project screen. A fresh-agent trial before any "the AI can draw it" claim.
- Docs: README.md and README.ja.md (widget list, a short shape section, `line` keys, bind kinds) in parallel; manual
  pages (en, ja); one `changelog.d/` piece.
- Demo: a plant-picture screen in a demo project (tanks with levels, pipes with dashed / arrowed lines) so the feature
  is seen; `lcd35` keeps working on the Pi.

## Verification

- Unit tests (small, doctest): key parsing and defaults; `--check` messages; a rendered fixture screen sampled at
  chosen pixels (fill inside, empty above the level, stroke on the edge, dash gaps along a diagonal, arrow tip).
- The demo screens that use `line` (`projects/demo/screens/widgets.json`, `projects/lcd35/screens/widgets2.json`,
  `projects/microgrid/screens/grid.json`), moved to the new keys, are looked at with `--render` (Windows and the Pi,
  16 bpp): the lines sit where they did.
- Designer: preview of each shape and line option compared with the runtime `--render` (via CDP, no desktop shots).
- Performance on the Pi (16 bpp, lcd35): the spike's 12-tank screen stays near the spike's numbers; a heavier screen
  (about 100 shapes and lines, 30 of them changing every 16 ms) is measured and the result written on #542 (a limit
  for the skill if it is slow). A screen with no shape or line: refresh time and memory (RSS after start) are the same
  as on the last release, so ThorVG costs nothing where it is not used (binary size is the only cost there).
- CI green on all jobs.

## Stage 2 (next plan, after this one)

Editing points on the canvas for `line` and `polygon` (drag a point, add, delete, click to place). Duplicate, z-order
and the separate fill / stroke fields already exist in the designer or come with this stage.

## Left to the builder

- Internal structure of the shape / line drawing code, how binds reach it, how tests sample pixels.
- Exact `--check` wording (following existing messages), field order in the designer panel, palette icon.
- Splitting the work into PRs (one behaviour per PR, per the user's rule): e.g. build switch, `shape`, `line` on ThorVG,
  designer, skill and docs.
