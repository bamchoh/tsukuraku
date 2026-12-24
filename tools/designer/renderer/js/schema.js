// What the HML runtime understands (mirrors src/ui.cpp and src/ui_*.cpp, src/project.cpp and the drivers).
// Field types: text, number, bool, select, color, size, lines (array of strings), points, dash (array of numbers), image, json
//
// THE table of keys (issue #452, U1): besides its name and its editor (k, t, o), a key may say what it takes:
//   d         the default: what the runtime uses when the key is not there (dNote: when that depends on more)
//   min, max  the range the runtime takes; whole: a whole number; unit: of the number (ms, s ...); off: a value outside
//             the range with a meaning of its own (0 = never ...)
//   o         the values it takes ('' in a select: not written); alias: other spellings the runtime takes too - accepted
//             for ever, `--check` and the problems list name the official one; nocase: the runtime takes any case
//   list      the value is a list of such words (a text of words, or an array)
//   out       what `hml_runtime --check` and the problems list say of a value outside the range / the values:
//             'problem' (the device does not take it, or --check always refused it) or 'advice' (the runtime takes the
//             nearest, or the default: "the device uses ..."). Without `out` the key is stated, not checked.
//   ok        with out 'advice': outside ok = [lo, hi] (null: no limit) it is a problem all the same (what --check said
//             before the table had the range). A value that is no number is a problem then (and with out 'problem'),
//             unless the key is "loose": read as the runtime reads it (a text as its number) - as --check did
//   when      checked only while another key of the object has one of these values: { trigger: ['interval'] }
//   note      said after a problem ("it is taken as rw: the value is written")
//   address   (a driver) the number names the device: outside the range the driver is not started (a problem)
// The fields of the widgets, the drivers and "held_feedback" carry these in themselves; a key of projectKeys in
// `values` below. tools/skill/gen_reference.js puts them into src/check_schema.inc ("values": ONE check of range,
// whole number and values for --check, Checker::check_values) and into the skill; the designer's hints, the
// placeholders and the min / max of its number fields and its problems list (SCHEMA.valueProblems) read them here.
// tools/spec_drift.js compares the defaults with the runtime's and the README's.
'use strict';

// The numbers among the settings of the drivers, as the drivers take them (src/driver.cpp driver_number_range: a test
// compares the two - tests/test_check.cpp). address: the number names the device; the others are times and counts.
const SPEC_DRV = {
  port: d => ({ d, min: 1, max: 65535, whole: true, address: true, out: 'problem' }),
  byte: (d, max) => ({ d, min: 0, max: max === undefined ? 255 : max, whole: true, address: true, out: 'problem' }),
  poll: { d: 200, min: 10, max: 4294967295, whole: true, unit: 'ms', out: 'advice' },
  timeout: (d, min, max) => ({ d, min, max, whole: true, unit: 'ms', out: 'advice' }),
  heartbeat: { d: 1000, min: 100, max: 60000, whole: true, unit: 'ms', out: 'advice' },
  reconnect: { d: 1000, min: 100, max: 30000, whole: true, unit: 'ms', out: 'advice' },
  // a row of a map: what it may do. Checked by src/driver.cpp map_access's rules (any case; an unknown value is read only),
  // in check_driver_settings and the problems list - not by the table's check: it states the values and the default
  access: { d: 'rw', o: ['', 'rw', 'ro', 'wo'] },
};

const SCHEMA = {
  aligns: ['', 'top_left', 'top_mid', 'top_right', 'left_mid', 'center', 'right_mid', 'bottom_left', 'bottom_mid', 'bottom_right'],
  anims: ['none', 'fade', 'slide_left', 'slide_right', 'slide_top', 'slide_bottom', 'over_left', 'over_right', 'move_left', 'move_right', 'move_top', 'move_bottom'],
  fonts: [12, 14, 16, 18, 20, 24, 28, 32, 40, 48],
  // offered too when the project has a font file (M.fontSizes): the runtime draws such a font at any size of 6 to 200
  bigFonts: [64, 80, 96, 128],
  events: ['on_click', 'on_press', 'on_release', 'on_long_press', 'on_long_press_repeat', 'on_change', 'on_ready'],
  tagTypes: ['bool', 'int', 'float', 'string'],
  // project scripts (Lua, src/script.cpp): when a script runs. 'manual' = only from a script action / run()
  dataLogTriggers: ['interval', 'change', 'tag', 'manual'],
  // Displays whose size and touch correction are known. "touch" is what goes into
  // display.touch (null: the panel needs no correction).
  displayPresets: [
    { name: '3.5" LCD 480x320 (ADS7846 touch)', width: 480, height: 320, touch: { swap_axes: true, calibration: [150, 3850, 3850, 220], jitter: 12, smooth: 3, settle: 1, release: 1, lift_ms: 60, scroll_limit: 8 } },
    { name: '7" touch display 800x480', width: 800, height: 480, touch: null },
    { name: '10.1" touch display 1024x600', width: 1024, height: 600, touch: null },
    { name: 'HD 1280x720', width: 1280, height: 720, touch: null },
  ],
  // style properties that are offered right away (the others through "add property")
  commonStyle: ['bg_color', 'text_color', 'font', 'radius', 'border_width', 'border_color', 'pad'],
  // "level": N on a widget: what users below that level get
  levelDeny: ['', 'disable', 'hide', 'login'],
  // access control of a widget / a screen (needs "users" in the project)
  access: [{ k: 'level', t: 'number', d: 0, hint: 'minimum user level to operate this (0 / empty = everybody). Levels are defined on the Users tab' },
           { k: 'level_deny', t: 'select', o: ['', 'disable', 'hide', 'login'], empty: 'disable', d: 'disable', hint: 'for users below the level: disable (greyed out), hide, or login (looks normal; a touch opens the login screen)' }],
  // "held_feedback" of a held button (on_press + on_release; src/held_feedback.hpp): the PLC's "jog active", apart from
  // the tag the button writes. The designer writes the tag alone when the rest is the default.
  heldFeedback: [{ k: 'tag', t: 'tag', hint: 'the tag of the PLC that says its jog is active (not the tag the button writes): when it stays ON while nobody holds the button, an alarm (critical; needs the Alarms section). Empty: not checked' },
                 { k: 'after_ms', t: 'number', d: 2000, min: 0, max: 3600000, unit: 'ms', out: 'problem', hint: 'how long it may stay ON after the button was let go' },
                 { k: 'enabled', t: 'bool', hint: 'off: not checked, the tag is kept (a site that jogs from another panel too)' }],
  alarmConditions: ['true', 'false', 'eq', 'ne', 'gt', 'lt', 'ge', 'le'],
  alarmSeverities: ['warning', 'critical', 'info'],
  scriptTriggers: ['manual', 'startup', 'interval', 'tag', 'screen_show', 'screen_hide'],

  // widget types: def = values written when the widget is created, props = type specific fields
  types: {
    panel:    { label: 'Panel', container: true, def: { w: 200, h: 120 },
                props: [{ k: 'overflow', t: 'number', min: 1, max: 1024, off: 0, whole: true, unit: 'px', out: 'advice',
                          hint: 'shows the children up to this many px outside the panel, and they can be pressed there; beyond it they are cut. The larger, the more is drawn again. Such a panel does not scroll. Empty: cut at the edge of the panel' }] },
    label:    { label: 'Label', def: { text: 'Label' },
                props: [{ k: 'text', t: 'text' }, { k: 'long_mode', t: 'select', o: ['', 'wrap', 'dots', 'scroll', 'circular', 'clip'] }] },
    button:   { label: 'Button', def: { text: 'Button', w: 100, h: 48 },
                props: [{ k: 'text', t: 'text' }, { k: 'checkable', t: 'bool' }] },
    switch:   { label: 'Switch', def: { w: 96, h: 48 }, props: [{ k: 'checked', t: 'bool' }] },
    checkbox: { label: 'Checkbox', def: { text: 'Check' }, props: [{ k: 'text', t: 'text' }, { k: 'checked', t: 'bool' }] },
    slider:   { label: 'Slider', def: { w: 200, min: 0, max: 100 },
                props: [{ k: 'min', t: 'number', d: 0 }, { k: 'max', t: 'number', d: 100 }, { k: 'value', t: 'number', d: 0 },
                        { k: 'write_on', t: 'select', o: ['', 'release', 'change'], empty: 'release', d: 'release', hint: 'when a bound tag is written: release (default) - the value the finger lets go at, once; change - every value on the way while it is dragged (the PLC gets values nobody chose). Keys and an encoder write each step' }] },
    bar:      { label: 'Bar', def: { w: 200, h: 10, min: 0, max: 100 },
                props: [{ k: 'min', t: 'number', d: 0 }, { k: 'max', t: 'number', d: 100 }, { k: 'value', t: 'number', d: 0 }] },
    arc:      { label: 'Arc', def: { w: 130, h: 130, min: 0, max: 100 },
                props: [{ k: 'min', t: 'number', d: 0 }, { k: 'max', t: 'number', d: 100 }, { k: 'value', t: 'number', d: 0 },
                        { k: 'start_angle', t: 'number', d: 135 }, { k: 'end_angle', t: 'number', d: 45 }, { k: 'rotation', t: 'number', d: 0 },
                        { k: 'adjustable', t: 'bool' },
                        { k: 'write_on', t: 'select', o: ['', 'release', 'change'], empty: 'release', d: 'release', hint: 'when a bound tag is written: release (default) - the value the finger lets go at, once; change - every value on the way while it is dragged (the PLC gets values nobody chose). Keys and an encoder write each step' }] },
    led:      { label: 'LED', def: { w: 26, h: 26, color: '#4caf50' }, props: [{ k: 'color', t: 'color' }, { k: 'on', t: 'bool' }] },
    dropdown: { label: 'Dropdown', def: { w: 160, h: 48, options: ['Option 1', 'Option 2', 'Option 3'] },
                props: [{ k: 'options', t: 'lines' }, { k: 'selected', t: 'number' }] },
    roller:   { label: 'Roller', def: { w: 120, options: ['One', 'Two', 'Three'], visible_rows: 3 },
                props: [{ k: 'options', t: 'lines' }, { k: 'selected', t: 'number', d: 0 }, { k: 'visible_rows', t: 'number', d: 3 }, { k: 'infinite', t: 'bool' }] },
    textarea: { label: 'Text area', def: { w: 200, h: 48, one_line: true, placeholder: 'type here' },
                props: [{ k: 'text', t: 'text' }, { k: 'placeholder', t: 'text' }, { k: 'one_line', t: 'bool' }, { k: 'password', t: 'bool' },
                        { k: 'max_length', t: 'number' }, { k: 'accepted_chars', t: 'text' }] },
    numeric_display: { label: 'Numeric display', def: { w: 120 },
                props: [{ k: 'input', t: 'bool' }, { k: 'decimals', t: 'number' }, { k: 'format', t: 'text' }, { k: 'unit', t: 'text', hint: 'put right after the number as it is written: " rpm" (a space first) shows 12 rpm, "rpm" shows 12rpm' },
                        { k: 'min', t: 'number' }, { k: 'max', t: 'number' }, { k: 'placeholder', t: 'text' }, { k: 'accepted_chars', t: 'text' }] },
    text_display: { label: 'Text display', def: { w: 160 },
                props: [{ k: 'input', t: 'bool' }, { k: 'text', t: 'text' }, { k: 'placeholder', t: 'text' }, { k: 'max_length', t: 'number' },
                        { k: 'accepted_chars', t: 'text' }, { k: 'one_line', t: 'bool' }] },
    password_display: { label: 'Password input', def: { w: 160, h: 48, max_length: 8 },
                props: [{ k: 'input', t: 'bool' }, { k: 'placeholder', t: 'text' }, { k: 'max_length', t: 'number' }, { k: 'accepted_chars', t: 'text' }] },
    image:    { label: 'Image', def: {},
                props: [{ k: 'src', t: 'image' },
                        { k: 'fit', t: 'select', o: ['', 'contain', 'stretch', 'tile', 'center'], empty: '(its own size)', hint: 'how the picture fills w / h: contain (whole picture, proportions kept), stretch, tile (repeated), center. PNG only: a JPEG / BMP is shown in its own size' },
                        { k: 'zoom', t: 'number', d: 1 }, { k: 'rotation', t: 'number', d: 0 }] },
    chart:    { label: 'Chart', def: { w: 300, h: 160, chart_type: 'line', points: 100, min: 0, max: 100, sample_ms: 500, hdiv: 3, vdiv: 5, series: [] },
                props: [{ k: 'chart_type', t: 'select', o: ['line', 'bar', 'scatter'], d: 'line' }, { k: 'points', t: 'number', d: 50 }, { k: 'min', t: 'number', d: 0 },
                        { k: 'max', t: 'number', d: 100 }, { k: 'sample_ms', t: 'number', d: 500, unit: 'ms' }, { k: 'hdiv', t: 'number', d: 5 }, { k: 'vdiv', t: 'number', d: 8 },
                        { k: 'update_mode', t: 'select', o: ['', 'shift', 'circular'], d: 'shift' },
                        { k: 'no_points', t: 'bool', hint: 'line chart: only the line, no dot on each value (off: a dot on each value)' }], series: true },
    spinner:  { label: 'Spinner', def: { w: 60, h: 60 }, props: [{ k: 'time', t: 'number', d: 1000, unit: 'ms' }, { k: 'angle', t: 'number', d: 60 }] },
    keyboard: { label: 'Keyboard', def: { align: 'bottom_mid', w: '100%', h: '45%' }, props: [] },
    trend: { label: 'Trend', def: { w: '100%', h: 300, range_s: 3600 },
             props: [{ k: 'group', t: 'loggroup' },
                     // (#726: a line written as { "tag", "color", "label" } was shown as "[object Object]" in a text field and
                     // lost at the next save - now a list: a line is a tag name until its colour or name is set)
                     { k: 'tags', t: 'list', wrap: 'tag', bare: true, max: 8, hint: 'the lines, at most 8 (empty: every tag of the group); a colour and a name are optional',
                       fields: [{ k: 'tag', t: 'tag' }, { k: 'color', t: 'color' }, { k: 'label', t: 'text', hint: 'the name of the line (empty: the tag)' }], item: () => '' },
                     { k: 'limits', t: 'list', max: 8, hint: 'dashed lines across the chart at a value: the upper and the lower limit (a name is optional: else the value)',
                       fields: [{ k: 'value', t: 'number' }, { k: 'label', t: 'text' }, { k: 'color', t: 'color' }], item: () => ({ value: 0 }) },
                     { k: 'range_s', t: 'number', d: 3600, min: 60, max: 31622400, unit: 's', out: 'advice', ok: [60, null], loose: true },
                     { k: 'min', t: 'number', d: 0 }, { k: 'max', t: 'number' }, { k: 'buckets', t: 'number', d: 200 },
                     { k: 'refresh_ms', t: 'number', d: 2000, min: 250, max: 600000, unit: 'ms', hint: 'how often it reads the log again while it shows now' },
                     { k: 'legend', t: 'bool', d: true, hint: 'the names under the chart; a name that does not fit next to the buttons goes on below' }] },
    bar_chart: { label: 'Bar chart', def: { w: 600, h: 260, mode: 'increase', bucket_s: 3600, bars: 12 },
             props: [{ k: 'group', t: 'loggroup' }, { k: 'tag', t: 'tag' },
                     { k: 'mode', t: 'select', o: ['increase', 'value'], d: 'increase', out: 'problem', hint: 'increase: what the tag grew by in each bar (a counter: production per hour); value: its last value in each bar' },
                     { k: 'bucket_s', t: 'number', d: 3600, min: 60, max: 86400, unit: 's', out: 'problem', loose: true, hint: 'one bar = this many seconds, on the clock (3600 = whole hours)' },
                     { k: 'bars', t: 'number', d: 12, dNote: '12; with start "day": 24 (the whole day)', min: 1, max: 48, out: 'problem', loose: true, hint: 'the newest on the right' },
                     { k: 'start', t: 'select', o: ['', 'now', 'day'], empty: 'now', d: 'now', out: 'problem', hint: 'now: the last bars up to now; day: from midnight on' },
                     { k: 'max', t: 'number', hint: 'the top of the scale (empty: the largest bar)' }, { k: 'target', t: 'number', hint: 'a line at this value' },
                     { k: 'color', t: 'color' }, { k: 'target_color', t: 'color' }, { k: 'decimals', t: 'number', d: 0 }, { k: 'show_values', t: 'bool' },
                     { k: 'label', label: 'label (time)', t: 'text', hint: 'the time under each bar (strftime: %H = hour, %H:%M, %m/%d); empty: by bucket_s' },
                     { k: 'refresh_ms', t: 'number', d: 10000, min: 1000, max: 3600000, unit: 'ms', hint: 'how often it reads the log again' }] },
    recipe_table: { label: 'Recipe table', def: { w: '100%', h: 300 }, props: [{ k: 'book', t: 'recipebook' }, { k: 'row_height', t: 'number', d: 40 }] },
    line:     { label: 'Line', def: { points: [[0, 0], [120, 60]], stroke_width: 2 },
                props: [{ k: 'points', t: 'points' }, { k: 'stroke', t: 'color' }, { k: 'stroke_width', t: 'number', d: 2, min: 0, out: 'problem' }, { k: 'stroke_dasharray', t: 'dash' },
                        { k: 'stroke_linecap', t: 'select', o: ['butt', 'round', 'square'], d: 'butt', out: 'problem' }, { k: 'stroke_linejoin', t: 'select', o: ['miter', 'round', 'bevel'], d: 'miter', out: 'problem' },
                        { k: 'marker_start', t: 'select', o: ['none', 'arrow'], d: 'none', out: 'problem' }, { k: 'marker_end', t: 'select', o: ['none', 'arrow'], d: 'none', out: 'problem' }] },
    shape:    { label: 'Shape', def: { w: 80, h: 60, shape: 'rect', fill: '#2196f3', stroke: '#37474f', stroke_width: 2 },
                props: [{ k: 'shape', t: 'select', o: ['rect', 'ellipse', 'polygon', 'pie'], d: 'rect', out: 'problem' }, { k: 'rx', t: 'number', d: 0, min: 0 },
                        { k: 'start_angle', t: 'number', d: 270, hint: 'pie: degrees, 0 = right, clockwise' }, { k: 'end_angle', t: 'number', hint: 'pie: the same as start_angle (default) = the whole ellipse' },
                        { k: 'ry', t: 'number', min: 0 }, { k: 'points', t: 'points' }, { k: 'fill', t: 'color' }, { k: 'empty_fill', t: 'color' },
                        { k: 'stroke', t: 'color' }, { k: 'stroke_width', t: 'number', d: 1, min: 0, out: 'problem' }, { k: 'stroke_dasharray', t: 'dash' },
                        { k: 'stroke_linejoin', t: 'select', o: ['miter', 'round', 'bevel'], d: 'miter', out: 'problem' }, { k: 'min', t: 'number', d: 0 },
                        { k: 'max', t: 'number', d: 100 }, { k: 'value', t: 'number' },
                        { k: 'fill_from', t: 'select', o: ['bottom', 'top', 'left', 'right'], d: 'bottom', out: 'problem' }] },
    xy_chart: { label: 'XY chart', def: { w: 300, h: 240, x_min: 0, x_max: 100, y_min: 0, y_max: 100 },
                props: [{ k: 'x_tag', t: 'tag' }, { k: 'x_min', t: 'number' }, { k: 'x_max', t: 'number' }, { k: 'y_tag', t: 'tag' }, { k: 'y_min', t: 'number' }, { k: 'y_max', t: 'number' },
                        { k: 'points', t: 'number', d: 200, min: 2, max: 2000 }, { k: 'sample_ms', t: 'number', d: 100, unit: 'ms' },
                        { k: 'refresh_ms', t: 'number', d: 250, min: 50, max: 10000, unit: 'ms', hint: 'how often the curves are drawn again' },
                        { k: 'mode', t: 'select', o: ['', 'line', 'dots'], empty: 'line', d: 'line' }, { k: 'color', t: 'color' },
                        { k: 'hdiv', t: 'number', d: 5 }, { k: 'vdiv', t: 'number', d: 5 }, { k: 'decimals', t: 'number', d: 0 }, { k: 'clear_tag', t: 'tag' },
                        { k: 'series', t: 'list', max: 3, hint: 'more curves on the same axes (4 in all)', fields: [{ k: 'x_tag', t: 'tag' }, { k: 'y_tag', t: 'tag' }, { k: 'color', t: 'color' }],
                          item: w => ({ x_tag: w.x_tag || '', y_tag: w.y_tag || '' }) }] },
    table: { label: 'Table', def: { w: '100%', h: 200, columns: ['Name', { title: 'Value', align: 'right' }], rows: [['A', '1'], ['B', '2']] },
             props: [{ k: 'header', t: 'bool' },
                     { k: 'columns', t: 'list', wrap: 'title', max: 32, hint: 'a title per column; width in pixels (empty: the columns share what is left)',
                       fields: [{ k: 'title', t: 'text' }, { k: 'width', t: 'number' }, { k: 'align', t: 'select', o: ['', 'left', 'center', 'right'], empty: 'left' }], item: { title: '' } },
                     { k: 'rows', t: 'cells', label: 'cells', hint: 'the cells: texts and tags' }] },
    datetime_input: { label: 'Date and time input', def: { mode: 'datetime' },
                      props: [{ k: 'mode', t: 'select', o: ['datetime', 'date', 'time'], d: 'datetime' }, { k: 'seconds', t: 'bool' }, { k: 'year_min', t: 'number', d: 2020 }, { k: 'year_max', t: 'number', d: 2040 }] },
    meter: { label: 'Meter', def: { w: 200, h: 200, min: 0, max: 100 },
             props: [{ k: 'min', t: 'number', d: 0 }, { k: 'max', t: 'number', d: 100 }, { k: 'value', t: 'number', d: 0 }, { k: 'angle', t: 'number', d: 270 }, { k: 'ticks', t: 'number', d: 21 },
                     { k: 'major_every', t: 'number', d: 5 }, { k: 'decimals', t: 'number', d: 0 }, { k: 'unit', t: 'text' }, { k: 'show_value', t: 'bool' },
                     { k: 'needle_color', t: 'color' },
                     { k: 'zones', t: 'list', max: 8, hint: 'parts of the scale in a colour (a warning range, an alarm range)', fields: [{ k: 'from', t: 'number' }, { k: 'to', t: 'number' }, { k: 'color', t: 'color' }],
                       item: w => { const lo = Number(w.min === undefined ? 0 : w.min), hi = Number(w.max === undefined ? 100 : w.max); return { from: lo + (hi - lo) * 0.8, to: hi, color: '#e53935' }; } }] },
    log_view: { label: 'Log view', def: { w: '100%', h: 300, source: 'system' },
                props: [{ k: 'source', t: 'select', o: ['system', 'operation', 'data'], d: 'system' }, { k: 'group', t: 'loggroup' }, { k: 'columns', t: 'csv' },
                        { k: 'rows', t: 'number', d: 10 }, { k: 'days', t: 'number', d: 0 }, { k: 'min_level', t: 'select', o: ['', 'info', 'warn', 'error'], empty: 'info', d: 'info', out: 'problem' },
                        { k: 'filter', t: 'bool' }, { k: 'filter_tag', t: 'tag' },
                        { k: 'refresh_ms', t: 'number', d: 2000, min: 500, off: 0, unit: 'ms', hint: 'how often it reads the log again (0 = only when it is opened)' },
                        { k: 'labels', t: 'map', hint: 'the title of each column, and the text shown when there is no row (empty)', keys: w => SCHEMA.logColumns(w).concat(['empty']) },
                        { k: 'widths', t: 'map', vt: 'number', hint: 'the width of a column in pixels (empty: the columns share what is left)', keys: w => SCHEMA.logColumns(w) }] },
    alarm_summary: { label: 'Alarm summary', def: { w: '100%', h: 300, days: 7 },
                     props: [{ k: 'days', t: 'number', d: 7, min: 1, max: 3650, whole: true, out: 'advice', ok: [1, null], loose: true }, { k: 'sort', t: 'select', o: ['', 'count', 'time'], empty: 'count', d: 'count', out: 'problem' },
                             { k: 'rows', t: 'number', d: 10 }, { k: 'severity', t: 'text' }, { k: 'bars', t: 'bool' },
                             { k: 'refresh_ms', t: 'number', d: 5000, min: 1000, off: 0, unit: 'ms', hint: 'how often it reads the log again (0 = only when an alarm changes)' },
                             { k: 'kpis', t: 'bool', hint: 'the numbers of alarm management above the list - a day, the most in 10 min, in a flood, chattering, standing - each with its target, red when over' },
                             { k: 'labels', t: 'map', hint: 'the texts of the widget', keys: () => ['empty', 'alarm', 'count', 'time', 'day', 'week', 'month', 'all', 'by_count', 'by_time'] }] },
    alarm_list: { label: 'Alarm list', def: { w: '100%', h: 240, ack_on_tap: true },
                props: [{ k: 'mode', t: 'select', o: ['', 'current', 'history'], empty: 'current', d: 'current', out: 'problem' }, { k: 'rows', t: 'number', dNote: '20 (current), 50 (history)' },
                        { k: 'order', t: 'select', o: ['', 'newest', 'severity'], empty: 'newest', d: 'newest', out: 'problem', hint: 'current: the newest first, or the most severe first (a critical alarm stays on top when newer warnings come)' },
                        { k: 'row_height', t: 'number', d: 40 }, { k: 'columns', t: 'csv', hint: 'in this order, from: time, severity, equipment, message, state' }, { k: 'ack_on_tap', t: 'bool' },
                        { k: 'shelve_on_hold', t: 'bool', d: true, hint: 'holding a row offers to shelve the alarm' },
                        { k: 'procedure', t: 'bool', d: true, hint: 'alarms with a procedure get a mark; a tap on it opens the steps' },
                        { k: 'severity', t: 'text' }, { k: 'days', t: 'number', d: 0 },
                        { k: 'colors', t: 'map', vt: 'color', hint: 'the colours of the rows, to match the project (empty: the built-in ones)',
                          keys: () => ['critical', 'warning', 'info', 'text', 'cleared', 'history', 'history_text'] }] },
    alarm_banner: { label: 'Alarm banner', def: { w: '100%', h: 36 },
                props: [{ k: 'blink', t: 'bool' }, { k: 'ack_on_tap', t: 'bool' }, { k: 'procedure', t: 'bool', d: true, hint: 'alarms with a procedure get a mark; a tap on it opens the steps' },
                        { k: 'colors', t: 'map', vt: 'color', hint: 'the colours of the banner, to match the project (empty: the built-in ones)',
                          keys: () => ['critical', 'warning', 'info', 'text'] }] },
    // the place of the runtime's "No connection" / "Not sent" sign on this screen (#722): empty while all is well; the
    // sign is drawn in it and its lines open under it - not in the top right corner, over what is there
    comm_badge: { label: 'Connection status', def: { w: 56, h: 44 }, props: [] },
  },

  // keys of the widget object that are not "props" (handled by dedicated editors)
  common: [
    { k: 'x', t: 'number' }, { k: 'y', t: 'number' }, { k: 'w', t: 'size' }, { k: 'h', t: 'size' },
    { k: 'align', t: 'select', o: null /* aligns */ },
    // the point it turns and grows around (the rotation / zoom of an image, a rotation / zoom of "animate"): px from
    // its left / top, or "50%"; checked by --check and the problems list as a pivot (not by the table's range)
    { k: 'pivot_x', t: 'pivot', dNote: '50% (the centre)', hint: 'the point it turns and grows around (rotation, zoom, animation): px from the left, or 50%. Empty: the centre. An image: on the picture' },
    { k: 'pivot_y', t: 'pivot', dNote: '50% (the centre)', hint: 'the point it turns and grows around (rotation, zoom, animation): px from the top, or 50%. Empty: the centre. An image: on the picture' },
  ],
  // Besides common / flags / flex / access, the props of its type, the style objects and the events, a widget
  // takes these keys, a screen file those of screenKeys; typeExtraKeys: what a type takes that is edited only as
  // JSON. A key that is none of them is ignored by the runtime: the designer's problems list and `hml_runtime --check`
  // (src/check_schema.inc, made from this file) say so.
  // (designer: the designer's own marks - locked, hidden, group - that the runtime passes over; a group is a plain
  // panel to it. Not a problem: every group was one)
  widgetKeys: ['type', 'name', 'children', 'bind', 'labels', 'checked', 'checkable', 'animate', 'held_feedback', 'usability', 'designer'],
  screenKeys: ['name', 'children', 'popup', 'dim', 'template', 'template_args'],
  typeExtraKeys: {},
  // ---- Every key the runtime reads in project.json, place by place: THE table of `hml_runtime --check` for misspelled
  // keys (src/check_schema.inc "keys", made from this file; a key that is not here is "unknown key ... (ignored by the
  // runtime)"). A place is a section ("mail"), the rows of a list in it ("alarms.items") or an object of a widget
  // ("trend.tags"). Not here: the sections themselves (src/access.cpp project_sections), "users" and "system_access"
  // (src/access.cpp access_keys_of: what decides who may do what is one table with the install check), the widgets
  // (types / common / widgetKeys above) and the drivers (their fields and columns below, and driverKeys).
  // A key that starts with "_" is a note everywhere. When the runtime learns a key, it is added HERE (review 5, FR11:
  // "acess" on a PLC row, "enabld" on a script, "verfy_ms" in the recipes passed the check - each part had its own
  // list, or none).
  projectKeys: {
    log_db: ['enabled', 'path', 'retention_days', 'max_rows', 'max_size_mb', 'commit_s'],     // (of alarms, data_log, operation_log, system_log)
    display: ['width', 'height', 'zoom', 'rotation', 'max_fps', 'dpi', 'draw_share', 'console', 'drm', 'fbdev', 'input', 'splash', 'splash_bg', 'touch'],
    'display.touch': ['calibration', 'swap_axes', 'jitter', 'smooth', 'settle', 'release', 'lift_ms', 'scroll_limit', 'log'],
    theme: ['dark', 'primary', 'secondary', 'font'],
    font: ['file'],
    tags: ['name', 'type', 'init', 'min', 'max', 'from', 'retain', 'comment'],
    alarms: ['items', 'ack_level', 'flood_count', 'flood_minutes', 'shelve_level', 'shelve_minutes', 'shelve_reasons'],
    'alarms.items': ['name', 'tag', 'condition', 'value', 'value_tag', 'message', 'severity', 'equipment', 'ack', 'enabled', 'delay_ms', 'clear_delay_ms', 'deadband',
                     'shelvable', 'first_out', 'suppress_tag', 'suppress_condition', 'suppress_value', 'procedure'],
    'alarms.items.procedure': ['steps', 'contact'],
    'alarms.items.procedure.steps': ['text', 'image'],
    comm_alarm: ['severity', 'message', 'delay_ms', 'clear_delay_ms', 'ack', 'shelvable', 'equipment', 'first_out', 'procedure'],
    data_log: ['groups'],
    'data_log.groups': ['name', 'tags', 'interval_ms', 'trigger', 'trigger_tag', 'enabled'],
    operation_log: ['user_tag'],
    system_log: ['level'],
    recipes: ['books', 'level', 'verify_ms', 'messages', 'path'],
    'recipes.books': ['name', 'items', 'recipes'],
    'recipes.books.items': ['tag', 'label', 'unit'],
    'recipes.books.recipes': ['name', 'values'],
    'recipes.messages': ['written', 'written_checking', 'checked', 'differs', 'not_checked', 'saved', 'deleted', 'not_written', 'not_saved', 'not_deleted',
                         'no_recipe', 'unknown_book', 'bad_name', 'too_many'],
    scripts: ['name', 'trigger', 'tag', 'tags', 'interval_ms', 'screen', 'code', 'file', 'enabled'],
    simulation: ['enabled', 'items'],
    'simulation.items': ['tag', 'mode', 'min', 'max', 'period_ms', 'values', 'when', 'noise', 'target', 'rate', 'idle'],
    key_management: ['enabled', 'port', 'file'],
    screen_saver: ['after_s', 'wake_on_alarm', 'logout'],
    locale: ['date', 'decimal'],
    remote: ['enabled', 'port', 'password', 'view_only'],
    mail: ['host', 'port', 'security', 'username', 'password', 'from', 'to', 'verify', 'ca_file', 'timeout_ms', 'retry_s', 'retries', 'queue', 'alarms', 'enabled'],
    'mail.alarms': ['events', 'severities', 'min_interval_s', 'subject', 'body'],
    uploads: ['name', 'url', 'method', 'username', 'password', 'logs', 'verify', 'ca_file', 'timeout_ms', 'retry_s', 'retries', 'keep', 'enabled'],
    scanner: ['enabled', 'tag', 'on_scan', 'gap_ms', 'min_length', 'end', 'pcsc'],
    transfers: ['name', 'from', 'to', 'trigger', 'every_ms', 'scale', 'offset', 'out_of_range', 'enabled', 'when'],
    'transfers.when': ['tag', 'eq', 'ne', 'gt', 'lt', 'ge', 'le'],     // ("when" as an object: { "tag", "eq": 1 })
    sound: ['output', 'device', 'gpio', 'gpio_active_low', 'gpio_chip', 'volume', 'mute', 'touch', 'alarm', 'alarm_every_s'],
    schedules: ['name', 'at', 'days', 'do', 'enabled', 'catch_up'],
    equipment: ['id', 'name', 'screens', 'tags'],     // (names only: --check and the designer read it, the runtime does not)
    // the usability check (#368; hml_runtime --check --usability, the designer's "Check usability"): its limits in mm
    // (turned into px by display.dpi) and the rules this project leaves out; on a widget: dangerous or not, rules left out
    usability: ['touch_mm', 'touch_text_mm', 'gap_mm', 'danger_mm', 'font_mm', 'contrast', 'gloves', 'skip'],
    widget_usability: ['danger', 'skip'],
    // objects inside a widget
    bind: ['tag', 'format', 'scale', 'offset', 'invert', 'map', 'part', 'two_way'],
    'chart.series': ['tag', 'color', 'scale'],
    'trend.tags': ['tag', 'color', 'label'],
    'trend.limits': ['value', 'label', 'color'],
    'xy_chart.series': ['x_tag', 'y_tag', 'color'],
    'table.columns': ['title', 'width', 'align'],
    'table.cell': ['tag', 'format', 'map', 'text'],          // (text: shown while the tag is not there)
    'meter.zones': ['from', 'to', 'color'],
    // "held_feedback" of a held button (on_press + on_release): a tag, or this object (src/held_feedback.hpp)
    held_feedback: ['tag', 'after_ms', 'enabled'],
    // "labels" of a widget: the texts it shows by itself. (alarm_list / alarm_banner: also "severity.<name>", the word
    // of a severity. log_view: also the name of a column, its title - not looked at.)
    'alarm_list.labels': ['unacked', 'active', 'cleared', 'acked', 'empty', 'idle', 'all', 'more', 'raised', 'cleared_event', 'acked_event', 'shelved', 'shelved_event',
                          'unshelved_event', 'suppressed_event', 'flood', 'flood_event', 'flood_end_event', 'first_out'],
    'alarm_summary.labels': ['empty', 'alarm', 'count', 'time', 'day', 'week', 'month', 'all', 'by_count', 'by_time'],
    'recipe_table.labels': ['write', 'read', 'save_as', 'delete', 'item', 'recipe', 'current', 'ok', 'cancel', 'name', 'confirm_write', 'confirm_delete', 'confirm_read'],
    'trend.labels': ['now', 'live'],
  },
  // ---- What the keys of projectKeys take (see the top of this file): place -> key -> { d, min, max ... }. "log_db" is
  // what every log takes (alarms, data_log, operation_log; the system log has its own); a log's own entry goes on top.
  values: {
    log_db: { retention_days: { d: 30, min: 0, unit: 'days' }, max_size_mb: { d: 1000, min: 0, unit: 'MB' },
              commit_s: { min: 1, max: 60, whole: true, unit: 's', out: 'advice' }, enabled: { d: true } },
    alarms: { path: { d: 'logs/alarm.db' }, max_rows: { d: 100000 }, commit_s: { d: 1 },
              ack_level: { d: 0, min: 0, whole: true, out: 'advice' }, shelve_level: { dNote: 'ack_level', min: 0, whole: true, out: 'advice' },
              flood_count: { d: 10, min: 0, max: 10000, whole: true, out: 'advice' }, flood_minutes: { d: 10, min: 1, max: 1440, whole: true, unit: 'min', out: 'advice' } },
    'alarms.items': { condition: { d: 'true', o: ['true', 'false', 'eq', 'ne', 'gt', 'lt', 'ge', 'le'] }, severity: { d: 'warning' },
                      delay_ms: { d: 0, min: 0, max: 3600000, unit: 'ms', out: 'advice', ok: [0, null] },
                      clear_delay_ms: { d: 0, min: 0, max: 3600000, unit: 'ms', out: 'advice', ok: [0, null] },
                      deadband: { d: 0, min: 0, out: 'advice', ok: [0, null] }, ack: { d: true }, enabled: { d: true },
                      suppress_condition: { d: 'true', o: ['true', 'false', 'eq', 'ne', 'gt', 'lt', 'ge', 'le'] } },
    // (a driver's "No connection" alarm: critical, 5 s - src/alarm.cpp comm_alarm_items)
    comm_alarm: { severity: { dNote: 'critical' }, delay_ms: { dNote: '5000', min: 0, max: 3600000, unit: 'ms', out: 'advice', ok: [0, null] },
                  clear_delay_ms: { dNote: '5000', min: 0, max: 3600000, unit: 'ms', out: 'advice', ok: [0, null] } },
    data_log: { path: { d: 'logs/data.db' }, max_rows: { d: 1000000 }, commit_s: { d: 5 } },
    // (D3: three "interval_ms" - of a data log group, of a script, of an MQTT message - each with its own range)
    'data_log.groups': { trigger: { d: 'interval', o: ['interval', 'change', 'tag', 'manual'] },
                         interval_ms: { d: 1000, dNote: '1000 (trigger interval); 0 (change: no time between two samples)', min: 100, unit: 'ms', out: 'advice', when: { trigger: ['interval'] } },
                         enabled: { d: true } },
    operation_log: { path: { d: 'logs/operation.db' }, max_rows: { d: 100000 }, commit_s: { d: 1 } },
    system_log: { level: { d: 'info' }, path: { d: 'logs/system.db' }, max_rows: { d: 100000 }, retention_days: { d: 30, min: 0, unit: 'days' }, enabled: { d: true } },
    recipes: { level: { d: 0, min: 0, whole: true, out: 'advice' }, verify_ms: { d: 2000, min: 0, max: 60000, unit: 'ms', out: 'advice' }, path: { d: 'recipes' } },
    scripts: { trigger: { d: 'manual', o: ['manual', 'startup', 'interval', 'tag', 'screen_show', 'screen_hide'] },
               interval_ms: { d: 1000, min: 10, unit: 'ms', out: 'problem', loose: true, when: { trigger: ['interval'] } }, enabled: { d: true } },
    simulation: { enabled: { d: true } },
    'simulation.items': { mode: { d: 'sine', o: ['sine', 'triangle', 'ramp', 'square', 'random', 'counter', 'cycle', 'follow'], alias: { sawtooth: 'ramp', toggle: 'square' }, nocase: true, out: 'problem' },
                          period_ms: { d: 1000, unit: 'ms' }, noise: { d: 0 } },
    // (D4: the Keys page is on by default on a device, off on a PC - it would edit the developer's own key file)
    key_management: { enabled: { d: true, dPC: false, dNote: 'true on the device (fbdev / drm), false on a PC (SDL)' }, port: { d: 4855, min: 1, max: 65535, whole: true },
                      file: { dNote: '~/.ssh/authorized_keys' } },
    screen_saver: { after_s: { d: 0, min: 0, unit: 's', out: 'problem' }, wake_on_alarm: { d: true }, logout: { d: false } },
    usability: { touch_mm: { d: 9.4, min: 1, max: 50, unit: 'mm', out: 'advice' }, touch_text_mm: { d: 15.6, min: 1, max: 100, unit: 'mm', out: 'advice' },
                 gap_mm: { d: 1.5, min: 0, max: 50, unit: 'mm', out: 'advice' }, danger_mm: { d: 4.7, min: 0, max: 100, unit: 'mm', out: 'advice' },
                 font_mm: { d: 2.7, min: 0.5, max: 50, unit: 'mm', out: 'advice' }, contrast: { d: 4.5, min: 1, max: 21, out: 'advice' }, gloves: { d: false } },
    locale: { date: { d: 'ymd', o: ['ymd', 'dmy', 'mdy'], out: 'problem' }, decimal: { d: '.', o: ['.', ','], out: 'problem' } },
    remote: { port: { d: 5900, min: 0, max: 65535, out: 'problem' }, view_only: { d: false } },
    mail: { security: { d: 'starttls', o: ['starttls', 'tls', 'none'] }, port: { dNote: '587 (starttls), 465 (tls), 25 (none)', min: 1, max: 65535, whole: true },
            verify: { d: true }, timeout_ms: { d: 10000, min: 1000, max: 120000, whole: true, unit: 'ms', out: 'advice' },
            retry_s: { d: 60, min: 5, max: 86400, whole: true, unit: 's', out: 'advice' }, retries: { d: 5, min: 0, max: 100, whole: true, out: 'advice' },
            queue: { d: 50, min: 1, max: 500, whole: true, out: 'advice' }, enabled: { d: true } },
    'mail.alarms': { min_interval_s: { d: 60, min: 0, max: 86400, whole: true, unit: 's', out: 'advice' } },
    uploads: { method: { d: 'put', o: ['put', 'post'] }, verify: { d: true }, timeout_ms: { d: 30000, min: 1000, max: 600000, whole: true, unit: 'ms', out: 'advice' },
               retry_s: { d: 300, min: 5, max: 86400, whole: true, unit: 's', out: 'advice' }, retries: { d: 3, min: 0, max: 100, whole: true, out: 'advice' },
               keep: { d: 20, min: 1, max: 500, whole: true, out: 'advice' }, enabled: { d: true } },
    scanner: { enabled: { d: true }, end: { d: 'enter', o: ['enter', 'timeout'], out: 'problem' },
               gap_ms: { d: 50, min: 5, max: 1000, whole: true, unit: 'ms', out: 'advice', ok: [1, null] },
               min_length: { d: 3, min: 1, max: 1000, whole: true, out: 'advice', ok: [1, null] }, pcsc: { d: false } },
    transfers: { trigger: { d: 'change', o: ['change', 'cyclic'] }, every_ms: { d: 1000, min: 100, max: 86400000, unit: 'ms' }, scale: { d: 1 }, offset: { d: 0 }, out_of_range: { d: 'skip', o: ['skip', 'clamp'] }, enabled: { d: true } },
    sound: { output: { d: 'auto', o: ['auto', 'audio', 'gpio', 'none'], out: 'problem' }, device: { d: 'default' },
             gpio: { dNote: 'none', min: 0, max: 511, whole: true, out: 'problem' }, gpio_chip: { d: '/dev/gpiochip0' }, gpio_active_low: { d: false },
             volume: { d: 80, min: 0, max: 100, out: 'problem' }, mute: { d: false },
             alarm_every_s: { d: 3, min: 0, max: 3600, unit: 's', out: 'advice', ok: [0, null] } },
    schedules: { days: { o: ['daily', 'weekdays', 'weekend', 'sun', 'mon', 'tue', 'wed', 'thu', 'fri', 'sat'], alias: { all: 'daily' }, nocase: true, list: true },
                 enabled: { d: true }, catch_up: { d: false } },
    display: { zoom: { d: 1 }, rotation: { d: 0 }, max_fps: { d: 60 }, dpi: { d: 130 }, draw_share: { d: 50, unit: '%' } },
    'display.touch': { jitter: { d: 0 }, smooth: { d: 1 }, settle: { d: 0 }, release: { d: 0 }, lift_ms: { d: 0, unit: 'ms' }, scroll_limit: { d: 0 } },
    bind: { scale: { d: 1 }, offset: { d: 0 }, part: { d: 'main' } },
    'chart.series': { scale: { d: 1 } },
    'table.columns': { align: { d: 'left', o: ['', 'left', 'center', 'right'] } },
    // the shorter form of "path" (the backplane slot) - a driver's own field is in its fields
    'drv:enip': { slot: SPEC_DRV.byte(0) },
  },
  // Other names of a widget type that the runtime builds (src/ui_widget.cpp): accepted for ever, --check and the
  // problems list name the official one (D8: "obj" built a panel and --check called it unknown)
  typeAlias: { container: 'panel', obj: 'panel' },
  // Every driver: besides its `fields` and the columns of its tables (drivers, below). more: what the runtime reads and
  // the designer does not edit (a password belongs on the device - `--check` says so; "slot": the short form of "path").
  // rows: the same for the rows of a table. alias: a second name of a type (src/driver.cpp register_builtins).
  driverKeys: {
    all: ['type', 'name', 'enabled', 'comm_alarm'],
    more: { enip: ['slot'], mqtt: ['username', 'password'], opcua_server: ['password'], opcua_client: ['username', 'password'],
            modbus_tcp: ['swap_words'], modbus_rtu: ['swap_words'], modbus_ascii: ['swap_words'], slmp: ['swap_words'], fins: ['swap_words'] },
    // A setting that the designer offered once and that no runtime ever used: old key -> the one that does what it
    // promised. It stays without effect (an update must not change what a project reads and writes); the driver's
    // page shows it as "not used", with one click to move it over, and the problems list and `--check` name it.
    unused: { swap_words: 'default_swap_words' },
    rows: { 'mqtt.publish': ['fields', 'const', 'ts'], 'mqtt.subscribe': ['fields'] },
    alias: { ethernet_ip: 'enip', opcua: 'opcua_server' },
  },
  // The settings of a driver that are seldom changed (waits, request size, routing of a direct connection): the driver's
  // page folds them under "More settings", so that its map comes soon after the connection (round 6 L4). The heartbeat
  // stays in view: it is a safety setting. Only where the designer shows them: what the runtime reads is the same.
  driverFold: ['timeout_ms', 'reconnect_ms', 'send_wait_ms', 'read_max', 'default_swap_words',
    'local_port', 'network', 'pc', 'io', 'station', 'keepalive_s', 'accept_retained'],
  // How long a small device takes to open a screen, from what it holds - measured on a Raspberry Pi 4 (64 bit, Release;
  // issue 424): about widget_ms a widget (a label, a bar, an LED, a button), heavy_ms for the types of `heavy` (a text
  // area and a scale are several LVGL objects). From slow_ms on, the designer's problems list and `hml_runtime --check`
  // (src/check_schema.inc, made from this file) say so. That is not a limit: the screen is built and works.
  // max_widgets: a screen with more is not built (kMaxScreenWidgets in src/jsonutil.hpp; a test compares the two).
  // cell_ms: a cell of a `table` (the widget is one, its cells are what takes the time: a table at its limits of
  // table_rows x table_columns - kMaxRows, kMaxColumns of src/table_view.cpp - is 64 000 of them). An estimate, not
  // measured on a Raspberry Pi: 0.0066 ms a cell on a PC, times the 6 that a meter or a data display is slower there.
  openCost: { widget_ms: 0.1, heavy_ms: 0.5, slow_ms: 2000, heavy: ['numeric_display', 'text_display', 'password_display', 'textarea', 'meter'], max_widgets: 10000,
              cell_ms: 0.04, table_rows: 2000, table_columns: 32 },
  flags: [
    { k: 'hidden', t: 'bool' }, { k: 'disabled', t: 'bool' }, { k: 'clickable', t: 'bool' },
    { k: 'scrollable', t: 'bool' }, { k: 'scrollbar', t: 'select', o: ['', 'off', 'on', 'auto', 'active'] },
  ],
  // "animate" of a widget: one of these, or a list. Presets fill in the rest.
  animate: {
    props: ['opa', 'x', 'y', 'w', 'h', 'rotation', 'zoom', 'bg_color', 'text_color', 'frames'],
    presets: ['blink', 'pulse', 'spin'],
    paths: ['linear', 'ease_in', 'ease_out', 'ease_in_out', 'step'],
    keys: ['preset', 'prop', 'from', 'to', 'time', 'delay', 'playback', 'repeat', 'path', 'when', 'files'],
    templates: {
      blink: { preset: 'blink', when: '' },
      pulse: { preset: 'pulse', when: '' },
      spin: { preset: 'spin', when: '' },
      move: { prop: 'x', from: 0, to: 100, time: 1000, playback: true, path: 'ease_in_out' },
      colour: { prop: 'bg_color', to: '#c62828', time: 600, playback: true },
      frames: { prop: 'frames', files: ['assets/frame1.png', 'assets/frame2.png'], time: 600 },
    },
  },
  flex: [
    { k: 'flex', t: 'select', o: ['', 'row', 'column', 'row_wrap', 'column_wrap', 'row_reverse', 'column_reverse'] },
    { k: 'flex_main', t: 'select', o: ['', 'start', 'center', 'end', 'space_between', 'space_around', 'space_evenly'] },
    { k: 'flex_cross', t: 'select', o: ['', 'start', 'center', 'end'] },
    { k: 'flex_track', t: 'select', o: ['', 'start', 'center', 'end', 'space_between', 'space_around', 'space_evenly'] },
    { k: 'flex_grow', t: 'number' },
  ],

  styleSelectors: ['style', 'style_pressed', 'style_checked', 'style_disabled', 'style_focused', 'style_indicator',
                   'style_indicator_checked', 'style_knob', 'style_items', 'style_selected', 'style_label', 'style_scrollbar'],
  styleKeys: {
    bg_color: 'color', bg_opa: 'number', bg_grad_color: 'color', bg_grad_dir: ['hor', 'ver'],
    bg_image: 'image', bg_image_opa: 'number', bg_image_tiled: 'bool',
    border_color: 'color', border_width: 'number', border_opa: 'number', outline_width: 'number', outline_color: 'color',
    radius: 'number', shadow_width: 'number', shadow_color: 'color', shadow_opa: 'number',
    text_color: 'color', text_opa: 'number', text_align: ['left', 'center', 'right'], text_letter_space: 'number', text_line_space: 'number',
    font: 'font', pad: 'number', pad_left: 'number', pad_right: 'number', pad_top: 'number', pad_bottom: 'number',
    pad_row: 'number', pad_column: 'number', pad_gap: 'number', margin: 'number', opa: 'number',
    line_color: 'color', line_width: 'number', line_rounded: 'bool', arc_color: 'color', arc_width: 'number', arc_rounded: 'bool',
    image_recolor: 'color', width: 'size', height: 'size', max_height: 'size',
  },

  bindKinds: ['text', 'value', 'checked', 'on', 'visible', 'hidden', 'enabled', 'disabled', 'bg_color', 'text_color', 'border_color', 'image_recolor', 'fill', 'stroke', 'options', 'src', 'x', 'y', 'rotation'],
  // the property a plain "bind": "tag" means for each widget type
  // the columns a log view shows: those it names, else the usual ones of its source
  logColumns(w) {
    const asked = Array.isArray(w.columns) ? w.columns : typeof w.columns === 'string' ? w.columns.split(',').map(x => x.trim()).filter(Boolean) : [];
    if (asked.length) return asked;
    if (w.source === 'operation') return ['time', 'user', 'kind', 'target', 'old', 'new'];
    if (w.source === 'data') {
      const p = typeof M !== 'undefined' && M.st ? M.st.project : null, g = ((p && p.data_log && p.data_log.groups) || []).find(x => x.name === w.group);
      return ['time'].concat(((g && g.tags) || []).map(t => typeof t === 'string' ? t : (t && t.tag)).filter(Boolean));
    }
    return ['time', 'level', 'source', 'message'];
  },

  // ---- the table's values (see the top of this file) ------------------------------------------------------------
  SPEC_KEYS: ['d', 'dPC', 'dNote', 'min', 'max', 'whole', 'unit', 'off', 'o', 'alias', 'nocase', 'list', 'out', 'ok', 'loose', 'when', 'note', 'address'],
  // The fields of a place: 'widget' (the keys of every widget), 'widget:<type>', 'held_feedback', 'action:<name>',
  // 'drv:<type>' (a driver's settings), 'drv:<type>.<table>' (the columns of one of its tables); [] for a project place.
  fieldsOf(place) {
    const p = String(place), drv = /^drv:([a-z_0-9]+)(?:\.([a-z_]+))?$/.exec(p);
    if (p === 'widget') return this.common.concat(this.flags, this.flex, this.access);
    if (p.startsWith('widget:')) return (this.types[p.slice(7)] || { props: [] }).props;
    if (p === 'held_feedback') return this.heldFeedback;
    if (p.startsWith('action:')) return this.actions[p.slice(7)] || [];
    if (drv) {
      const d = this.drivers[this.driverKeys.alias[drv[1]] || drv[1]];
      if (!d) return [];
      if (!drv[2]) return d.fields;
      const t = (d.tables || (d.table ? [d.table] : [])).find(x => x.key === drv[2]);
      return t ? t.columns : [];
    }
    return [];
  },
  // What a place takes, key by key: { key: { d, min, max ... } } - only the keys the table says something of
  specs(place) {
    const out = {}, p = String(place), drv = /^drv:([a-z_0-9]+)$/.exec(p);
    const put = (k, src) => { const s = {}; for (const a of this.SPEC_KEYS) if (src[a] !== undefined && !(src.t === 'list' && (a === 'min' || a === 'max'))) s[a] = src[a]; if (Object.keys(s).length) out[k] = Object.assign(out[k] || {}, s); };
    if (['alarms', 'data_log', 'operation_log'].includes(p)) for (const [k, s] of Object.entries(this.values.log_db)) put(k, s);
    for (const f of this.fieldsOf(p)) put(f.k, f);
    const own = this.values[drv ? 'drv:' + (this.driverKeys.alias[drv[1]] || drv[1]) : p] || {};
    for (const [k, s] of Object.entries(own)) put(k, s);
    return out;
  },
  spec(place, key) { return this.specs(place)[key] || {}; },
  // The line the designer adds to a field's tooltip: "default 50 · 1 .. 500 ms" (tr: the translation of a word)
  specText(s, tr) {
    const t = tr || (x => x), parts = [];
    const u = s.unit ? ' ' + s.unit : '';
    if (s.dNote !== undefined) parts.push(t('default') + ' ' + s.dNote);
    else if (s.d !== undefined && s.d !== '') parts.push(t('default') + ' ' + (typeof s.d === 'boolean' ? t(s.d ? 'on' : 'off') : s.d + (typeof s.d === 'number' ? u : '')));
    // (the range in signs, the same in every language: 1 .. 500, ≥ 10, ≤ 60)
    const has = v => v !== undefined && v !== null;
    const r = has(s.min) && has(s.max) ? s.min + ' .. ' + s.max : has(s.min) ? '≥ ' + s.min : has(s.max) ? '≤ ' + s.max : '';
    if (r) parts.push(r + u + (s.whole ? ', ' + t('a whole number') : '') + (s.off !== undefined ? ' (' + t('or') + ' ' + s.off + ')' : ''));
    return parts.join(' · ');
  },
  // "1 .. 500", "10 or more", "at most 60"; '' without a range
  rangeText(s, lo, hi) {
    const a = lo === undefined ? s.min : lo, b = hi === undefined ? s.max : hi;
    const has = v => v !== undefined && v !== null;
    return has(a) && has(b) ? a + ' .. ' + b : has(a) ? a + ' or more' : has(b) ? 'at most ' + b : '';
  },
  // The value as the runtime takes it, for a value of `o` / `alias` written in another case or as an alias: the
  // official spelling, or '' (it is one already, or it is unknown)
  // (alias: true when v is another name, not another case)
  official(s, v) {
    const none = { to: '', alias: false };
    if (typeof v !== 'string' || !s.o) return none;
    const o = s.o.map(String).filter(x => x !== '');
    if (o.includes(v)) return none;
    const lo = v.toLowerCase();
    for (const [a, to] of Object.entries(s.alias || {})) if (a === v || (s.nocase && a.toLowerCase() === lo)) return { to, alias: true };
    const hit = s.nocase ? o.find(x => x.toLowerCase() === lo) : undefined;
    return hit ? { to: hit, alias: false } : none;
  },
  // ONE check of range, whole number and values: what is wrong in obj at a place of the table, as `hml_runtime --check`
  // says it (src/check.cpp Checker::check_values - the same words). [{ key, text, advice }]
  valueProblems(place, obj) {
    const out = [];
    if (!obj || typeof obj !== 'object' || Array.isArray(obj)) return out;
    const S = this.specs(place);
    const js = v => (typeof v === 'string' ? '"' + v + '"' : JSON.stringify(v));
    for (const [k, v] of Object.entries(obj)) {
      const s = S[k];
      if (!s || v === undefined) continue;
      if (s.when && !Object.entries(s.when).every(([wk, vals]) => vals.includes(typeof obj[wk] === 'string' ? obj[wk] : (S[wk] || {}).d))) continue;
      const say = (text, advice) => out.push({ key: k, text, advice: !!advice });
      if (s.o && s.min === undefined && s.max === undefined) {
        const o = s.o.map(String).filter(x => x !== '');
        const words = s.list ? (typeof v === 'string' ? v.split(/[ ,]+/).filter(Boolean) : Array.isArray(v) ? v : [v]) : [v];
        for (const w of words) {
          if (typeof w === 'string' && (o.includes(w) || (w === '' && s.o.includes('')))) continue;
          const of = this.official(s, w);
          if (of.to) { say(k + ' ' + js(w) + ': write "' + of.to + '" (' + (of.alias ? 'another name of it' : 'the same for the device') + ')', true); continue; }
          // (no text at all - a number, true: the runtime takes its default, as for a key that is not there)
          if (typeof w !== 'string' && s.out && s.d !== undefined) { say(k + ' ' + js(w) + ' is not one of ' + o.join(', ') + ' - the device uses ' + js(s.d), true); continue; }
          if (s.out === 'problem') say(k + ' ' + js(w) + ' is not one of ' + o.join(', ') + (s.note ? ' (' + s.note + ')' : ''));
          else if (s.out === 'advice') say(k + ' ' + js(w) + ' is not one of ' + o.join(', ') + (s.d !== undefined ? ' - the device uses ' + js(s.d) : ''), true);
        }
        continue;
      }
      if (!s.out || (s.min === undefined && s.max === undefined && !s.whole)) continue;
      const hard = s.ok || (s.out === 'problem' ? [s.min, s.max] : null);
      const range = this.rangeText(s) + (s.whole ? ' (a whole number)' : '');
      // A value that is no number: where --check refused it before the table (a problem range, "ok") it is a problem,
      // unless the key is "loose"; elsewhere it is read as the runtime reads it (jnum: true 1, a text as atof, anything
      // else the default) and checked as that number
      let x = v;
      if (typeof v !== 'number' || !isFinite(v)) {
        if (hard && !s.loose) { say(k + ' ' + js(v) + ' is not a number (' + range + ')'); continue; }
        if (typeof v === 'boolean') x = v ? 1 : 0;
        else if (typeof v === 'string') { const n = parseFloat(v); x = isNaN(n) ? 0 : n; }
        else { if (s.d !== undefined) say(k + ' ' + js(v) + ' is not a number - the device uses ' + js(s.d), true); continue; }
      }
      const shown = typeof v === 'number' ? String(v) : js(v);
      if (s.off !== undefined && x === s.off) continue;
      const lo = s.min === undefined ? -Infinity : s.min, hi = s.max === undefined ? Infinity : s.max;
      if (hard && ((hard[0] !== null && hard[0] !== undefined && x < hard[0]) || (hard[1] !== null && hard[1] !== undefined && x > hard[1]) || (s.out === 'problem' && s.whole && x !== Math.floor(x)))) {
        say(k + ' ' + shown + ': ' + (s.ok ? this.rangeText(s, s.ok[0], s.ok[1]) : range));
        continue;
      }
      if (x < lo || x > hi || (s.whole && x !== Math.floor(x))) {
        const near = Math.min(hi, Math.max(lo, s.whole ? Math.trunc(x) : x));
        say(k + ' ' + shown + ': ' + range + ' - the device uses ' + near, true);
      }
    }
    return out;
  },
  // The numbers among a driver's settings (and a Modbus row's "unit_id"), as `--check` says them (src/check_drivers.cpp
  // check_driver_settings, from driver_number_range): an address outside its range is a problem (the driver is not
  // started), a time or a count advice (the nearest is used); 0 or less for poll_ms / timeout_ms is a problem.
  driverNumberProblems(d) {
    const out = [];
    if (!d || typeof d !== 'object') return out;
    const S = this.specs('drv:' + d.type), nearestUsed = ['poll_ms', 'timeout_ms', 'reconnect_ms', 'publish_ms', 'keepalive_s', 'heartbeat_ms', 'send_wait_ms'];
    const has = (r, n) => Number.isFinite(n) && n >= r.min && n <= r.max && (!r.whole || n === Math.floor(n));
    const js = v => (typeof v === 'string' ? '"' + v + '"' : JSON.stringify(v));
    const one = (at, key, v, r) => {
      if (typeof v === 'number' && has(r, v)) return;
      if (r.address) {
        if (v === null || typeof v === 'object') { out.push({ at, text: key + ' ' + js(v) + ' is not a number: the default is used, as 0.9.1 did - write the number', advice: true }); return; }
        if (typeof v === 'string' && v.trim() !== '' && Number.isFinite(Number(v.trim())) && has(r, Number(v.trim()))) { out.push({ at, text: key + ' ' + js(v) + ' is a text: it is read as ' + Number(v.trim()) + ' - write it as a number', advice: true }); return; }
        if (typeof v === 'boolean' && has(r, v ? 1 : 0)) { out.push({ at, text: key + ' ' + js(v) + ' is read as ' + (v ? 1 : 0) + ', as 0.9.1 did - write the number', advice: true }); return; }
      }
      const range = key + ' ' + js(v) + ': ' + r.min + ' .. ' + r.max + (r.whole ? ' (a whole number)' : '');
      if (r.address) out.push({ at, text: range + ' - the driver is not started (a number made to fit would be another device\'s)' });
      else if ((key === 'poll_ms' || key === 'timeout_ms') && !(typeof v === 'number' && v > 0)) out.push({ at, text: key + ': more than 0 ms' });
      else out.push({ at, text: range + (typeof v === 'number' && isFinite(v) && nearestUsed.includes(key) ? ' - ' + Math.min(r.max, Math.max(r.min, r.whole ? Math.trunc(v) : v)) + ' is used' : ''), advice: true });
    };
    for (const [k, v] of Object.entries(d)) { const r = S[k]; if (r && r.min !== undefined && r.max !== undefined && r.out && (r.address || nearestUsed.includes(k) || ['qos', 'baud', 'data_bits', 'stop_bits', 'read_max'].includes(k))) one('', k, v, r); }
    const ur = S.unit_id;
    if (ur && ur.address && Array.isArray(d.map)) d.map.forEach((row, i) => { if (row && typeof row === 'object' && row.unit_id !== undefined) one('map[' + i + ']', 'unit_id', row.unit_id, ur); });
    return out;
  },
  naturalBind: { meter: 'value', datetime_input: 'value', switch: 'checked', checkbox: 'checked', button: 'checked', slider: 'value', arc: 'value', dropdown: 'value',
                 roller: 'value', bar: 'value', label: 'text', led: 'on', textarea: 'text', image: 'src', spinner: 'visible', panel: 'visible',
                 numeric_display: 'value', text_display: 'text', password_display: 'text', shape: 'value' },
  bindOps: ['', 'eq', 'ne', 'gt', 'lt', 'ge', 'le'],
  // The kinds of bind a widget acts on, as the runtime applies them (ui_binding.cpp parse_bindings / on_tag_changed):
  // "options" on a list only, "src" on an image only, ... ("+ bind" offered every kind on every widget)
  bindKindsFor(type) {
    const texts = ['label', 'button', 'checkbox', 'textarea', 'numeric_display', 'text_display', 'password_display'];
    const only = {
      text: texts,
      value: texts.concat(['slider', 'bar', 'arc', 'meter', 'shape', 'dropdown', 'roller', 'led', 'datetime_input']),
      checked: ['switch', 'checkbox', 'button', 'led'], on: ['switch', 'checkbox', 'button', 'led'],
      options: ['dropdown', 'roller'], src: ['image'], image_recolor: ['image'],
      fill: ['shape'], stroke: ['shape', 'line'],
    };
    return this.bindKinds.filter(k => !only[k] || only[k].includes(type));
  },

  // Ready-made widgets of the palette: a type with what one usually sets right after adding it.
  // (`goto`: the screen is filled in when it is added - another screen of the project, if there is one.)
  // `words`: the text of the button in the language of the project (M.presetLanguage); English for any other.
  presets: {
    btn_goto:   { label: 'Go to a screen', icon: '\u279C', base: 'button', props: { on_click: { action: 'goto', screen: '' } },
                  words: { en: 'Next', ja: '次へ', de: 'Weiter', zh: '下一页' } },
    btn_back:   { label: 'Back', icon: '\u21A9', base: 'button', props: { on_click: { action: 'back' } },
                  words: { en: 'Back', ja: '戻る', de: 'Zurück', zh: '返回' } },
    btn_system: { label: 'System settings', icon: '\u2699', base: 'button', props: { on_click: { action: 'system' } },
                  words: { en: 'System', ja: 'システム', de: 'System', zh: '系统' } },
    btn_login:  { label: 'Login / logout', icon: '\u263A', base: 'button', props: { on_click: { action: 'login' } },
                  words: { en: 'Login', ja: 'ログイン', de: 'Anmelden', zh: '登录' } },
    // (beside the bar in the palette: a bar is upright when it is higher than wide - a tank level is one - and nothing said so)
    bar_vertical: { label: 'Vertical bar', icon: '\u2759', base: 'bar', props: { w: 24, h: 150 }, after: 'bar' },
    // (a setpoint: a numeric display with "input" ticked - nobody looked for an input among the displays)
    numeric_input: { label: 'Numeric input', icon: '\u270E', base: 'numeric_display', props: { input: true, h: 48 }, after: 'numeric_display',
                     find: ['setpoint', 'entry', '\u8A2D\u5B9A\u5024', '\u5165\u529B'] },        // (+ 設定値, 入力)
  },
  // what the palette's filter looks in: the type (or ready-made one), its name as it is and in the designer's language
  // (t), and the words one may look for it by (`find`, in every language: not translated - a word alone in TEXT_JA
  // would translate that text everywhere, a recipe column "setpoint" too)
  paletteFind(id, t) {
    const p = this.presets[id], d = p || this.types[id] || {}, label = d.label || '';
    return [p ? p.base : '', id, label, t(label), ...(p && p.find || [])].join(' ').toLowerCase();
  },

  actions: {
    set:    [{ k: 'tag', t: 'tag' }, { k: 'value', t: 'text' }],
    toggle: [{ k: 'tag', t: 'tag' }],
    inc:    [{ k: 'tag', t: 'tag' }, { k: 'by', t: 'number' }],
    dec:    [{ k: 'tag', t: 'tag' }, { k: 'by', t: 'number' }],
    goto:   [{ k: 'screen', t: 'screen' }, { k: 'anim', t: 'anim' }],
    popup:  [{ k: 'screen', t: 'screen' }, { k: 'set', t: 'tagvalues', hint: 'values written to tags before the popup opens (which unit the popup is for)' }],
    close:  [{ k: 'screen', t: 'screen', empty: '(the top one)' }],
    language: [{ k: 'lang', t: 'text', hint: 'a language code of the project, or "next"' }],
    back:   [], reload: [], exit: [],
    restart: [{ k: 'what', t: 'select', o: ['', 'app', 'system'] }],
    system: [{ k: 'anim', t: 'anim' }],
    login:  [], logout: [],                        // user management: open the login screen / log out
    call:   [{ k: 'fn', t: 'text', list: 'dl-fns', hint: 'a function of the runtime (choose from the list): alarm.ack, data_log.export, recipe.write, sound.play, mail.send ... - README "call"' }, { k: 'arg', t: 'text', hint: 'what the function takes (an alarm, a group, "book,recipe" ...)' }],
    script: [{ k: 'name', t: 'script' }, { k: 'code', t: 'code' }],   // a project script by name, or inline Lua
  },

  drivers: {
    sim: {
      label: 'Simulation', fields: [],
      // what each mode reads (driver_sim.cpp): the table dims the cells a row does not use
      table: { key: 'items', label: 'Items', uses: it => ({
          sine: ['min', 'max', 'period_ms', 'noise'], triangle: ['min', 'max', 'period_ms', 'noise'], ramp: ['min', 'max', 'period_ms', 'noise'],
          random: ['min', 'max', 'period_ms', 'noise'], counter: ['min', 'max', 'period_ms'], square: ['period_ms'], cycle: ['values', 'period_ms'],
          follow: ['min', 'max', 'target', 'rate', 'idle', 'noise'] }[it.mode || 'sine'] || null), always: ['tag', 'mode', 'when'], by: 'mode', columns: [
        { k: 'tag', t: 'tag' }, { k: 'mode', t: 'select', o: ['sine', 'triangle', 'ramp', 'square', 'random', 'counter', 'cycle', 'follow'], vin: 'simulation.mode', alias: { sawtooth: 'ramp', toggle: 'square' }, nocase: true },
        { k: 'min', t: 'number' }, { k: 'max', t: 'number' }, { k: 'period_ms', t: 'number' }, { k: 'values', t: 'csv' },
        { k: 'when', t: 'tag', opt: true }, { k: 'target', t: 'text', opt: true }, { k: 'rate', t: 'number', opt: true }, { k: 'idle', t: 'number', opt: true }, { k: 'noise', t: 'number', opt: true }] },
    },
    modbus_tcp: {
      label: 'Modbus TCP client',
      fields: [{ k: 'host', t: 'text' }, { k: 'port', t: 'number', ...SPEC_DRV.port(502) }, { k: 'unit_id', t: 'number', ...SPEC_DRV.byte(1) }, { k: 'poll_ms', t: 'number', ...SPEC_DRV.poll },
               { k: 'timeout_ms', t: 'number', ...SPEC_DRV.timeout(1000, 1, 4294967295) }, { k: 'reconnect_ms', t: 'number', ...SPEC_DRV.reconnect, d: 500, hint: 'first wait before connecting again; doubles up to 5 s, back to this once the PLC was read. Units behind a gateway: also how long one that did not answer a read is left out of the rounds (doubling likewise)' },
               { k: 'status_tag', t: 'tag', hint: 'a bool tag (make it in Tags first): true while the device answers, false when it does not - show it with a lamp, or raise an alarm on it' },
               { k: 'comm_alarm', t: 'bool', hint: 'an alarm "No connection: <name>" of its own when the connection is lost for 5 s (critical; needs the Alarms section; in project.json it can be an object: severity, message, delay_ms ...)' },
               { k: 'heartbeat_tag', t: 'tag', hint: 'an int tag the HMI counts up (0, 1, 2 ... 32767, then 0) and writes to the PLC: map it to a word that is written (rw / wo, inside write_ranges). The PLC watches it and drops the jog / held outputs when it stops changing (README: Heartbeat). Empty = no heartbeat' },
               { k: 'heartbeat_ms', t: 'number', ...SPEC_DRV.heartbeat, hint: 'how often the heartbeat counts up' },
               { k: 'send_wait_ms', t: 'number', d: 0, min: 0, max: 1000, whole: true, unit: 'ms', out: 'advice', hint: 'a wait after each answer before the next request (0 = none) - for a device or an RS-485 converter that misses a request sent right after its answer' },
               { k: 'read_max', t: 'number', d: 1, min: 1, max: 125, whole: true, out: 'advice', hint: 'the most registers one read asks for (1 = one item a request, as before). More: items whose addresses touch are read together (a gap is never read) - fewer requests, faster with many items. A unit that refuses or does not answer a longer request is read item by item again (said in the system log)' },
               { k: 'write_ranges', t: 'csv', placeholder: 'e.g. holding:100-199, coil:0-15', hint: 'only these may be written, e.g. holding:100-199, coil:0-15 (empty = every coil and holding register of the map)' }, { k: 'default_swap_words', t: 'bool', hint: 'the device sends the LOW word of a 32-bit value (int32 / uint32 / float) first: every such row of the map is read and written that way (a row may say its own swap_words in project.json)' }],
      table: { key: 'map', label: 'Register map', columns: [
        { k: 'tag', t: 'tag' }, { k: 'area', t: 'select', o: ['holding', 'input', 'coil', 'discrete'], d: 'holding', alias: { hr: 'holding', ir: 'input', di: 'discrete' }, nocase: true, out: 'problem', note: 'it is taken as holding' }, { k: 'addr', t: 'number', hint: 'the register number from 0 in its area (40001 = holding 0, 30001 = input 0)' },
        { k: 'dtype', t: 'select', o: ['', 'int16', 'uint16', 'int32', 'uint32', 'float', 'bool'], empty: 'uint16 (default)' },
        { k: 'scale', t: 'number', d: 1 }, { k: 'offset', t: 'number', d: 0 }, { k: 'access', t: 'select', ...SPEC_DRV.access, dNote: 'rw; ro for an input register or a discrete input' },
        { k: 'unit_id', t: 'number', opt: true, ...SPEC_DRV.byte(1, 255), dNote: 'the unit_id of the driver' }, { k: 'swap_words', t: 'bool', opt: true, hint: 'the low word of this 32-bit value comes first (also when the driver does not say so)' }] },
    },
    modbus_rtu: {
      label: 'Modbus RTU client (serial)',
      fields: [{ k: 'device', t: 'text', hint: 'serial port: /dev/ttyUSB0 on the device, COM4 on Windows. Leave empty and fill in host / port to go through a serial gateway (TCP)' },
               { k: 'baud', t: 'select', o: ['', '1200', '2400', '4800', '9600', '19200', '38400', '57600', '115200'], empty: '9600', d: 9600, min: 50, max: 4000000, whole: true, out: 'advice' },
               { k: 'data_bits', t: 'select', o: ['', '7', '8'], empty: '8', d: 8, min: 7, max: 8, whole: true, out: 'advice' },
               { k: 'parity', t: 'select', o: ['', 'none', 'even', 'odd'], empty: 'none', d: 'none' },
               { k: 'stop_bits', t: 'select', o: ['', '1', '2'], empty: '1', d: 1, min: 1, max: 2, whole: true, out: 'advice' },
               { k: 'unit_id', t: 'number', ...SPEC_DRV.byte(1, 247), hint: 'unit (slave) address; a row of the map may name another one' }, { k: 'poll_ms', t: 'number', ...SPEC_DRV.poll },
               { k: 'timeout_ms', t: 'number', ...SPEC_DRV.timeout(500, 1, 4294967295), hint: 'how long to wait for an answer - longer than the slowest answer of the units: an answer that comes later can be taken for the answer to the next request' }, { k: 'reconnect_ms', t: 'number', ...SPEC_DRV.reconnect, d: 500, hint: 'first wait before opening the line again (the port failed, or no unit has answered its latest read); doubles up to 5 s, back to this once the line was read. Also how long a unit that did not answer a read is left out of the rounds (doubling likewise)' },
               { k: 'status_tag', t: 'tag', hint: 'a bool tag (make it in Tags first): true while the device answers, false when it does not - show it with a lamp, or raise an alarm on it' },
               { k: 'comm_alarm', t: 'bool', hint: 'an alarm "No connection: <name>" of its own when the connection is lost for 5 s (critical; needs the Alarms section; in project.json it can be an object: severity, message, delay_ms ...)' },
               { k: 'heartbeat_tag', t: 'tag', hint: 'an int tag the HMI counts up (0, 1, 2 ... 32767, then 0) and writes to the PLC: map it to a word that is written (rw / wo, inside write_ranges). The PLC watches it and drops the jog / held outputs when it stops changing (README: Heartbeat). Empty = no heartbeat' },
               { k: 'heartbeat_ms', t: 'number', ...SPEC_DRV.heartbeat, hint: 'how often the heartbeat counts up' },
               { k: 'send_wait_ms', t: 'number', d: 0, min: 0, max: 1000, whole: true, unit: 'ms', out: 'advice', hint: 'a wait after each answer before the next request (0 = none) - for a device or an RS-485 converter that misses a request sent right after its answer' },
               { k: 'read_max', t: 'number', d: 1, min: 1, max: 125, whole: true, out: 'advice', hint: 'the most registers one read asks for (1 = one item a request, as before). More: items whose addresses touch are read together (a gap is never read) - fewer requests, faster with many items. A unit that refuses or does not answer a longer request is read item by item again (said in the system log)' },
               { k: 'write_ranges', t: 'csv', placeholder: 'e.g. holding:100-199, coil:0-15', hint: 'only these may be written, e.g. holding:100-199, coil:0-15 (empty = every coil and holding register of the map)' },
               { k: 'default_swap_words', t: 'bool', hint: 'the device sends the LOW word of a 32-bit value (int32 / uint32 / float) first: every such row of the map is read and written that way (a row may say its own swap_words in project.json)' },
               { k: 'host', t: 'text', hint: 'serial gateway: its address (only without device)' }, { k: 'port', t: 'number', ...SPEC_DRV.port(502), hint: 'serial gateway: its TCP port' }],
      table: { key: 'map', label: 'Register map', columns: [
        { k: 'tag', t: 'tag' }, { k: 'area', t: 'select', o: ['holding', 'input', 'coil', 'discrete'], d: 'holding', alias: { hr: 'holding', ir: 'input', di: 'discrete' }, nocase: true, out: 'problem', note: 'it is taken as holding' }, { k: 'addr', t: 'number', hint: 'the register number from 0 in its area (40001 = holding 0, 30001 = input 0)' },
        { k: 'dtype', t: 'select', o: ['', 'int16', 'uint16', 'int32', 'uint32', 'float', 'bool'], empty: 'uint16 (default)' },
        { k: 'scale', t: 'number', d: 1 }, { k: 'offset', t: 'number', d: 0 }, { k: 'access', t: 'select', ...SPEC_DRV.access, dNote: 'rw; ro for an input register or a discrete input' },
        { k: 'unit_id', t: 'number', opt: true, ...SPEC_DRV.byte(1, 247), dNote: 'the unit_id of the driver' }, { k: 'swap_words', t: 'bool', opt: true, hint: 'the low word of this 32-bit value comes first (also when the driver does not say so)' }] },
    },
    modbus_ascii: {
      label: 'Modbus ASCII client (serial)',
      fields: [{ k: 'device', t: 'text', hint: 'serial port: /dev/ttyUSB0 on the device, COM4 on Windows. Leave empty and fill in host / port to go through a serial gateway (TCP)' },
               { k: 'baud', t: 'select', o: ['', '1200', '2400', '4800', '9600', '19200', '38400', '57600', '115200'], empty: '9600', d: 9600, min: 50, max: 4000000, whole: true, out: 'advice' },
               { k: 'data_bits', t: 'select', o: ['', '7', '8'], empty: '7', d: 7, min: 7, max: 8, whole: true, out: 'advice' },
               { k: 'parity', t: 'select', o: ['', 'none', 'even', 'odd'], empty: 'even', d: 'even' },
               { k: 'stop_bits', t: 'select', o: ['', '1', '2'], empty: '1', d: 1, min: 1, max: 2, whole: true, out: 'advice' },
               { k: 'unit_id', t: 'number', ...SPEC_DRV.byte(1, 247), hint: 'unit (slave) address; a row of the map may name another one' }, { k: 'poll_ms', t: 'number', ...SPEC_DRV.poll },
               { k: 'timeout_ms', t: 'number', ...SPEC_DRV.timeout(500, 1, 4294967295), hint: 'how long to wait for an answer - longer than the slowest answer of the units: an answer that comes later can be taken for the answer to the next request' }, { k: 'reconnect_ms', t: 'number', ...SPEC_DRV.reconnect, d: 500, hint: 'first wait before opening the line again (the port failed, or no unit has answered its latest read); doubles up to 5 s, back to this once the line was read. Also how long a unit that did not answer a read is left out of the rounds (doubling likewise)' },
               { k: 'status_tag', t: 'tag', hint: 'a bool tag (make it in Tags first): true while the device answers, false when it does not - show it with a lamp, or raise an alarm on it' },
               { k: 'comm_alarm', t: 'bool', hint: 'an alarm "No connection: <name>" of its own when the connection is lost for 5 s (critical; needs the Alarms section; in project.json it can be an object: severity, message, delay_ms ...)' },
               { k: 'heartbeat_tag', t: 'tag', hint: 'an int tag the HMI counts up (0, 1, 2 ... 32767, then 0) and writes to the PLC: map it to a word that is written (rw / wo, inside write_ranges). The PLC watches it and drops the jog / held outputs when it stops changing (README: Heartbeat). Empty = no heartbeat' },
               { k: 'heartbeat_ms', t: 'number', ...SPEC_DRV.heartbeat, hint: 'how often the heartbeat counts up' },
               { k: 'send_wait_ms', t: 'number', d: 0, min: 0, max: 1000, whole: true, unit: 'ms', out: 'advice', hint: 'a wait after each answer before the next request (0 = none) - for a device or an RS-485 converter that misses a request sent right after its answer' },
               { k: 'read_max', t: 'number', d: 1, min: 1, max: 125, whole: true, out: 'advice', hint: 'the most registers one read asks for (1 = one item a request, as before). More: items whose addresses touch are read together (a gap is never read) - fewer requests, faster with many items. A unit that refuses or does not answer a longer request is read item by item again (said in the system log)' },
               { k: 'write_ranges', t: 'csv', placeholder: 'e.g. holding:100-199, coil:0-15', hint: 'only these may be written, e.g. holding:100-199, coil:0-15 (empty = every coil and holding register of the map)' },
               { k: 'default_swap_words', t: 'bool', hint: 'the device sends the LOW word of a 32-bit value (int32 / uint32 / float) first: every such row of the map is read and written that way (a row may say its own swap_words in project.json)' },
               { k: 'host', t: 'text', hint: 'serial gateway: its address (only without device)' }, { k: 'port', t: 'number', ...SPEC_DRV.port(502), hint: 'serial gateway: its TCP port' }],
      table: { key: 'map', label: 'Register map', columns: [
        { k: 'tag', t: 'tag' }, { k: 'area', t: 'select', o: ['holding', 'input', 'coil', 'discrete'], d: 'holding', alias: { hr: 'holding', ir: 'input', di: 'discrete' }, nocase: true, out: 'problem', note: 'it is taken as holding' }, { k: 'addr', t: 'number', hint: 'the register number from 0 in its area (40001 = holding 0, 30001 = input 0)' },
        { k: 'dtype', t: 'select', o: ['', 'int16', 'uint16', 'int32', 'uint32', 'float', 'bool'], empty: 'uint16 (default)' },
        { k: 'scale', t: 'number', d: 1 }, { k: 'offset', t: 'number', d: 0 }, { k: 'access', t: 'select', ...SPEC_DRV.access, dNote: 'rw; ro for an input register or a discrete input' },
        { k: 'unit_id', t: 'number', opt: true, ...SPEC_DRV.byte(1, 247), dNote: 'the unit_id of the driver' }, { k: 'swap_words', t: 'bool', opt: true, hint: 'the low word of this 32-bit value comes first (also when the driver does not say so)' }] },
    },
    slmp: {
      label: 'Mitsubishi SLMP / MC protocol (MELSEC)',
      fields: [{ k: 'host', t: 'text' }, { k: 'port', t: 'number', ...SPEC_DRV.port(5007), hint: 'the SLMP port of the CPU or of the Ethernet unit (Karakuri: 5007)' },
               { k: 'frame', t: 'select', o: ['', '3e', '4e'], empty: '3e', d: '3e' },
               { k: 'transport', t: 'select', o: ['', 'tcp', 'udp'], empty: 'tcp', d: 'tcp', out: 'problem', hint: 'how the PLC is reached: TCP, or UDP (set the same in the PLC\'s settings of the SLMP port)' },
               { k: 'local_port', t: 'number', opt: true, min: 1, max: 65535, whole: true, address: true, out: 'problem', hint: 'UDP: this side\'s port, fixed (empty = any). For a PLC whose connection names the HMI\'s port; use frame 4e with it' },
               { k: 'poll_ms', t: 'number', ...SPEC_DRV.poll },
               { k: 'timeout_ms', t: 'number', ...SPEC_DRV.timeout(1000, 50, 60000), hint: 'how long to wait for an answer' },
               { k: 'reconnect_ms', t: 'number', ...SPEC_DRV.reconnect, d: 500, hint: 'first wait before connecting again; doubles up to 5 s, back to this once the PLC was read' },
               { k: 'status_tag', t: 'tag', hint: 'a bool tag (make it in Tags first): true while the device answers, false when it does not - show it with a lamp, or raise an alarm on it' },
               { k: 'comm_alarm', t: 'bool', hint: 'an alarm "No connection: <name>" of its own when the connection is lost for 5 s (critical; needs the Alarms section; in project.json it can be an object: severity, message, delay_ms ...)' },
               { k: 'heartbeat_tag', t: 'tag', hint: 'an int tag the HMI counts up (0, 1, 2 ... 32767, then 0) and writes to the PLC: map it to a word that is written (rw / wo, inside write_ranges). The PLC watches it and drops the jog / held outputs when it stops changing (README: Heartbeat). Empty = no heartbeat' },
               { k: 'heartbeat_ms', t: 'number', ...SPEC_DRV.heartbeat, hint: 'how often the heartbeat counts up' },
               { k: 'send_wait_ms', t: 'number', d: 0, min: 0, max: 1000, whole: true, unit: 'ms', out: 'advice', hint: 'a wait after each answer before the next request (0 = none) - for a device or an RS-485 converter that misses a request sent right after its answer' },
               { k: 'network', t: 'number', ...SPEC_DRV.byte(0), hint: 'route: network number (0 = the station itself)' },
               { k: 'pc', t: 'number', ...SPEC_DRV.byte(255), hint: 'route: PC number' },
               { k: 'io', t: 'number', ...SPEC_DRV.byte(1023, 65535), hint: 'route: request destination module I/O number (1023 = 0x3FF, the CPU)' },
               { k: 'station', t: 'number', ...SPEC_DRV.byte(0), hint: 'route: request destination station number' },
               { k: 'write_ranges', t: 'csv', placeholder: 'e.g. D0-D999, M0-M99', hint: 'only these may be written, e.g. D0-D999, M0-M99 (empty = everything except SM / SD)' },
               { k: 'allow_system_write', t: 'bool', hint: 'also write SM / SD (the CPU\'s own relays and registers)' },
               { k: 'default_swap_words', t: 'bool', hint: 'the device sends the HIGH word of a 32-bit value (int32 / uint32 / float) first: every such row of the map is read and written that way (a row may say its own swap_words in project.json)' }],
      table: { key: 'map', label: 'Device map', columns: [
        { k: 'tag', t: 'tag' }, { k: 'addr', t: 'text', placeholder: 'D100 / M0 / X1F / D10.3' },
        { k: 'dtype', t: 'select', o: ['', 'int16', 'uint16', 'int32', 'uint32', 'float', 'string'] },
        { k: 'length', t: 'number', opt: true, d: 16 }, { k: 'scale', t: 'number', d: 1 }, { k: 'offset', t: 'number', d: 0 },
        { k: 'access', t: 'select', ...SPEC_DRV.access }, { k: 'swap_words', t: 'bool', opt: true }] },
    },
    fins: {
      label: 'OMRON FINS (FINS/TCP, FINS/UDP)',
      fields: [{ k: 'host', t: 'text' }, { k: 'port', t: 'number', ...SPEC_DRV.port(9600), hint: 'the FINS port of the CPU or of the Ethernet unit' },
               { k: 'transport', t: 'select', o: ['', 'tcp', 'udp'], empty: 'tcp', d: 'tcp', out: 'problem', hint: 'FINS/TCP, or FINS/UDP (node addresses: the last byte of the IP addresses unless node / dest_node say them)' },
               { k: 'local_port', t: 'number', opt: true, min: 1, max: 65535, whole: true, address: true, out: 'problem', hint: 'FINS/UDP: this side\'s port, fixed (empty = any). For a PLC that answers one port only' },
               { k: 'poll_ms', t: 'number', ...SPEC_DRV.poll }, { k: 'timeout_ms', t: 'number', ...SPEC_DRV.timeout(1000, 50, 60000), hint: 'how long to wait for an answer' },
               { k: 'reconnect_ms', t: 'number', ...SPEC_DRV.reconnect, d: 500, hint: 'first wait before connecting again; doubles up to 5 s, back to this once the PLC was read' },
               { k: 'status_tag', t: 'tag', hint: 'a bool tag (make it in Tags first): true while the device answers, false when it does not - show it with a lamp, or raise an alarm on it' },
               { k: 'comm_alarm', t: 'bool', hint: 'an alarm "No connection: <name>" of its own when the connection is lost for 5 s (critical; needs the Alarms section; in project.json it can be an object: severity, message, delay_ms ...)' },
               { k: 'heartbeat_tag', t: 'tag', hint: 'an int tag the HMI counts up (0, 1, 2 ... 32767, then 0) and writes to the PLC: map it to a word that is written (rw / wo, inside write_ranges). The PLC watches it and drops the jog / held outputs when it stops changing (README: Heartbeat). Empty = no heartbeat' },
               { k: 'heartbeat_ms', t: 'number', ...SPEC_DRV.heartbeat, hint: 'how often the heartbeat counts up' },
               { k: 'send_wait_ms', t: 'number', d: 0, min: 0, max: 1000, whole: true, unit: 'ms', out: 'advice', hint: 'a wait after each answer before the next request (0 = none) - for a device or an RS-485 converter that misses a request sent right after its answer' },
               { k: 'dest_network', t: 'number', ...SPEC_DRV.byte(0), hint: 'route: destination network address (0 = the local network)' },
               { k: 'dest_node', t: 'number', ...SPEC_DRV.byte(0), hint: 'route: destination node address (0 = the PLC the connection goes to)' },
               { k: 'dest_unit', t: 'number', ...SPEC_DRV.byte(0), hint: 'route: destination unit address (0 = the CPU)' },
               { k: 'node', t: 'number', ...SPEC_DRV.byte(0, 254), hint: 'our own node address (0 = the PLC gives us one)' },
               { k: 'write_ranges', t: 'csv', placeholder: 'e.g. D0-D999, W0-W99', hint: 'only these may be written, e.g. D0-D999, W0-W99 (empty = everything except the Auxiliary Area)' },
               { k: 'allow_system_write', t: 'bool', hint: 'also write the Auxiliary Area (A: the CPU\'s own flags and settings)' },
               { k: 'default_swap_words', t: 'bool', hint: 'the device sends the HIGH word of a 32-bit value (int32 / uint32 / float) first: every such row of the map is read and written that way (a row may say its own swap_words in project.json)' }],
      table: { key: 'map', label: 'Device map', columns: [
        { k: 'tag', t: 'tag' }, { k: 'addr', t: 'text', placeholder: 'D100 / CIO10 / W0.00 / H5 / E0_100 / T1' },
        { k: 'dtype', t: 'select', o: ['', 'int16', 'uint16', 'int32', 'uint32', 'float', 'bcd16', 'bcd32', 'string'] },
        { k: 'length', t: 'number', opt: true, d: 16 }, { k: 'scale', t: 'number', d: 1 }, { k: 'offset', t: 'number', d: 0 },
        { k: 'access', t: 'select', ...SPEC_DRV.access }, { k: 'swap_words', t: 'bool', opt: true }] },
    },
    s7: {
      label: 'Siemens S7 (S7comm, PUT/GET)',
      fields: [{ k: 'host', t: 'text', hint: 'S7-1200 / 1500: permit "PUT/GET communication" in the protection settings of the CPU, and turn "Optimized block access" off for the DBs that are read' },
               { k: 'port', t: 'number', ...SPEC_DRV.port(102), hint: 'ISO-on-TCP' },
               { k: 'rack', t: 'number', ...SPEC_DRV.byte(0, 7), hint: 'the rack of the CPU' },
               { k: 'slot', t: 'number', ...SPEC_DRV.byte(1, 31), hint: 'the slot of the CPU: 1 for S7-1200 / 1500, 2 for S7-300' },
               { k: 'poll_ms', t: 'number', ...SPEC_DRV.poll }, { k: 'timeout_ms', t: 'number', ...SPEC_DRV.timeout(1000, 50, 60000), hint: 'how long to wait for an answer' },
               { k: 'reconnect_ms', t: 'number', ...SPEC_DRV.reconnect, d: 500, hint: 'first wait before connecting again; doubles up to 5 s, back to this once the PLC was read' },
               { k: 'status_tag', t: 'tag', hint: 'a bool tag (make it in Tags first): true while the device answers, false when it does not - show it with a lamp, or raise an alarm on it' },
               { k: 'comm_alarm', t: 'bool', hint: 'an alarm "No connection: <name>" of its own when the connection is lost for 5 s (critical; needs the Alarms section; in project.json it can be an object: severity, message, delay_ms ...)' },
               { k: 'heartbeat_tag', t: 'tag', hint: 'an int tag the HMI counts up (0, 1, 2 ... 32767, then 0) and writes to the PLC: map it to a word that is written (rw / wo, inside write_ranges). The PLC watches it and drops the jog / held outputs when it stops changing (README: Heartbeat). Empty = no heartbeat' },
               { k: 'heartbeat_ms', t: 'number', ...SPEC_DRV.heartbeat, hint: 'how often the heartbeat counts up' },
               { k: 'send_wait_ms', t: 'number', d: 0, min: 0, max: 1000, whole: true, unit: 'ms', out: 'advice', hint: 'a wait after each answer before the next request (0 = none) - for a device or an RS-485 converter that misses a request sent right after its answer' },
               { k: 'write_ranges', t: 'csv', placeholder: 'e.g. DB1.DBB0-DB1.DBB99, MB0-MB19, DB5', hint: 'only these bytes may be written, e.g. DB1.DBB0-DB1.DBB99, MB0-MB19, DB5 (a whole DB) (empty = everything except the inputs)' },
               { k: 'allow_system_write', t: 'bool', hint: 'also write the inputs (I: the CPU overwrites them with what the modules read)' }],
      table: { key: 'map', label: 'Device map', columns: [
        { k: 'tag', t: 'tag' }, { k: 'addr', t: 'text', placeholder: 'DB1.DBX0.0 / DB1.DBW4 / DB1.DBD6 / MW10 / I0.0 / QB0' },
        { k: 'dtype', t: 'select', o: ['', 'bool', 'uint8', 'int8', 'int16', 'uint16', 'int32', 'uint32', 'float', 'string'] },
        { k: 'length', t: 'number', opt: true, d: 16 }, { k: 'scale', t: 'number', d: 1 }, { k: 'offset', t: 'number', d: 0 },
        { k: 'access', t: 'select', ...SPEC_DRV.access }] },
    },
    enip: {
      label: 'EtherNet/IP (Logix, Omron NJ / NX: tags by name)',
      fields: [{ k: 'host', t: 'text', hint: 'the controller, or the Ethernet module in its rack. Logix: the tags need External Access Read/Write; Omron NJ / NX: the variables must be published to the network' },
               { k: 'port', t: 'number', ...SPEC_DRV.port(44818), hint: 'EtherNet/IP' },
               { k: 'path', t: 'text', placeholder: '1,0', hint: 'the route to the CPU: 1,0 = the backplane, slot 0 (ControlLogix; the default when empty). none = no route: CompactLogix 5380, Micro800, Omron NJ / NX' },
               { k: 'poll_ms', t: 'number', ...SPEC_DRV.poll }, { k: 'timeout_ms', t: 'number', ...SPEC_DRV.timeout(1000, 50, 60000), hint: 'how long to wait for an answer' },
               { k: 'reconnect_ms', t: 'number', ...SPEC_DRV.reconnect, d: 500, hint: 'first wait before connecting again; doubles up to 5 s, back to this once the PLC was read' },
               { k: 'status_tag', t: 'tag', hint: 'a bool tag (make it in Tags first): true while the device answers, false when it does not - show it with a lamp, or raise an alarm on it' },
               { k: 'comm_alarm', t: 'bool', hint: 'an alarm "No connection: <name>" of its own when the connection is lost for 5 s (critical; needs the Alarms section; in project.json it can be an object: severity, message, delay_ms ...)' },
               { k: 'heartbeat_tag', t: 'tag', hint: 'an int tag the HMI counts up (0, 1, 2 ... 32767, then 0) and writes to the PLC: map it to a word that is written (rw / wo, inside write_ranges). The PLC watches it and drops the jog / held outputs when it stops changing (README: Heartbeat). Empty = no heartbeat' },
               { k: 'heartbeat_ms', t: 'number', ...SPEC_DRV.heartbeat, hint: 'how often the heartbeat counts up' },
               { k: 'send_wait_ms', t: 'number', d: 0, min: 0, max: 1000, whole: true, unit: 'ms', out: 'advice', hint: 'a wait after each answer before the next request (0 = none) - for a device or an RS-485 converter that misses a request sent right after its answer' },
               { k: 'write_ranges', t: 'csv', placeholder: 'e.g. Setpoint, Recipe, HMI_*', hint: 'only these tags (and what is in them) may be written, e.g. Setpoint, Recipe, HMI_* (empty = every tag of the map)' }],
      table: { key: 'map', label: 'Device map', columns: [
        { k: 'tag', t: 'tag' }, { k: 'addr', t: 'text', placeholder: 'Tank_Level / Program:Main.Count / Line.Speed / Values[3] / Flags.5' },
        { k: 'dtype', t: 'select', o: ['', 'bool', 'sint', 'int', 'dint', 'lint', 'usint', 'uint', 'udint', 'ulint', 'real', 'lreal', 'string'] },
        { k: 'scale', t: 'number', d: 1 }, { k: 'offset', t: 'number', d: 0 },
        { k: 'access', t: 'select', ...SPEC_DRV.access }] },
    },
    mqtt: {
      label: 'MQTT client',
      fields: [{ k: 'host', t: 'text', hint: 'the broker' }, { k: 'port', t: 'number', ...SPEC_DRV.port(8883), dNote: '8883 (TLS), 1883 without TLS', hint: 'the port of the broker' },
               { k: 'tls', t: 'bool', hint: 'encrypted (TLS 1.2 / 1.3). Without it user name, password and values can be read on the network' },
               { k: 'verify', t: 'bool', hint: 'check the broker\'s certificate and host name. Without it anybody on the way can pretend to be the broker' },
               { k: 'ca_file', t: 'text', hint: 'the CA certificate of the broker (PEM), relative to project.json. On Linux the system\'s CAs when empty' },
               { k: 'cert_file', t: 'text', hint: 'client certificate (PEM), if the broker wants one' }, { k: 'key_file', t: 'text', hint: 'its private key (PEM)' },
               { k: 'client_id', t: 'text', hint: 'unique per device' }, { k: 'topic_prefix', t: 'text', hint: 'put before every topic, e.g. plant/line1/pump1/' },
               { k: 'status_topic', t: 'text', hint: '"online" (retained) while connected, "offline" as the last will' },
               { k: 'status_tag', t: 'tag', hint: 'a bool tag (make it in Tags first): true while the device answers, false when it does not - show it with a lamp, or raise an alarm on it' },
               { k: 'comm_alarm', t: 'bool', hint: 'an alarm "No connection: <name>" of its own when the connection is lost for 5 s (critical; needs the Alarms section; in project.json it can be an object: severity, message, delay_ms ...)' },
               { k: 'payload', t: 'select', o: ['', 'value', 'json'], empty: 'value', d: 'value', hint: 'value: 21.5 / json: {"v": 21.5, "ts": ms}' },
               { k: 'qos', t: 'select', o: ['', '0', '1'], empty: '0', d: 0, min: 0, max: 1, whole: true, out: 'advice', hint: 'what the published tags use when their row does not say' },
               { k: 'retain', t: 'bool', hint: 'what the published tags use when their row does not say' },
               { k: 'accept_retained', t: 'bool', hint: 'take a retained message of a subscribed topic as a command too. Off (default): it is ignored - the broker hands it out again at every connect, and it would be written again each time' },
               { k: 'keepalive_s', t: 'number', d: 30, min: 5, max: 3600, whole: true, unit: 's', out: 'advice' }, { k: 'timeout_ms', t: 'number', ...SPEC_DRV.timeout(5000, 200, 60000), hint: 'connect / handshake' },
               { k: 'reconnect_ms', t: 'number', ...SPEC_DRV.reconnect, hint: 'first wait before connecting again; doubles up to 30 s, back to this once the broker answered the SUBSCRIBE' }],
      tables: [
        { key: 'publish', detail: 'mqtt_message', label: 'Publish (tag values to the broker; { }: one JSON message of several tags - "fields", "const", "ts")', columns: [
          { k: 'tag', t: 'tag' }, { k: 'topic', t: 'text', placeholder: '(the tag name)' }, { k: 'mode', t: 'select', o: ['', 'change', 'interval'], d: 'change' },
          { k: 'interval_ms', t: 'number', d: 1000, min: 100, max: 86400000, unit: 'ms', out: 'advice' }, { k: 'qos', t: 'select', o: ['', '0', '1'], dNote: 'qos of the driver', min: 0, max: 1, whole: true, out: 'advice' }, { k: 'retain', t: 'bool', opt: true }], stringItems: true },
        { key: 'subscribe', detail: 'mqtt_message', label: 'Subscribe (commands: only these tags can be written; { }: the values of one JSON message - "fields")', columns: [
          { k: 'tag', t: 'tag' }, { k: 'topic', t: 'text', placeholder: '(the tag name)' }, { k: 'accept_retained', t: 'bool', opt: true }], stringItems: true },
      ],
    },
    opcua_client: {
      label: 'OPC UA client',
      fields: [{ k: 'endpoint', t: 'text', hint: 'opc.tcp://host:4840 of the server' },
               { k: 'security', t: 'select', o: ['', 'sign_encrypt', 'sign', 'none'], empty: 'sign_encrypt (default)', d: 'sign_encrypt', hint: 'none: values can be read and changed on the network' },
               { k: 'policy', t: 'text', placeholder: '(the best both have)', hint: 'e.g. Basic256Sha256, Aes128_Sha256_RsaOaep' },
               { k: 'server_cert', t: 'text', hint: 'the server\'s certificate (DER / PEM) to trust, relative to project.json; more can be put in pki/trusted/ on the device' },
               { k: 'verify', t: 'bool', hint: 'check the server\'s certificate. Without it anybody on the way can pretend to be the server' },
               { k: 'cert_file', t: 'text', hint: 'this client\'s certificate (DER). Empty: the device makes one at the first start (pki/own/opcua_client.der); the server has to trust it' },
               { k: 'key_file', t: 'text', hint: 'its private key' },
               { k: 'application_uri', t: 'text', placeholder: 'urn:hml:opcua_client', hint: 'must be the URI in the client certificate' },
               { k: 'publish_ms', t: 'number', d: 500, min: 50, max: 60000, whole: true, unit: 'ms', out: 'advice', hint: 'how often the server sends changes' },
               { k: 'timeout_ms', t: 'number', ...SPEC_DRV.timeout(5000, 500, 60000), hint: 'connect' },
               { k: 'reconnect_ms', t: 'number', ...SPEC_DRV.reconnect, hint: 'first wait before connecting again; doubles up to 30 s' },
               { k: 'status_tag', t: 'tag', hint: 'a bool tag (make it in Tags first): true while the device answers, false when it does not - show it with a lamp, or raise an alarm on it' },
               { k: 'comm_alarm', t: 'bool', hint: 'an alarm "No connection: <name>" of its own when the connection is lost for 5 s (critical; needs the Alarms section; in project.json it can be an object: severity, message, delay_ms ...)' },
               { k: 'heartbeat_tag', t: 'tag', hint: 'an int tag the HMI counts up (0, 1, 2 ... 32767, then 0) and writes to the PLC: map it to a word that is written (rw / wo, inside write_ranges). The PLC watches it and drops the jog / held outputs when it stops changing (README: Heartbeat). Empty = no heartbeat' },
               { k: 'heartbeat_ms', t: 'number', ...SPEC_DRV.heartbeat, hint: 'how often the heartbeat counts up' }],
      table: { key: 'map', label: 'Nodes', columns: [
        { k: 'tag', t: 'tag' }, { k: 'node', t: 'text', placeholder: 'ns=2;s=Temp / nsu=urn:...;i=5' },
        { k: 'access', t: 'select', o: ['', 'ro', 'rw'], d: 'ro' }] },
    },
    opcua_server: {
      label: 'OPC UA server',
      fields: [{ k: 'port', t: 'number', ...SPEC_DRV.port(4840) }, { k: 'namespace', t: 'text' }, { k: 'folder', t: 'text' },
               { k: 'security', t: 'select', o: ['', 'sign_encrypt', 'sign', 'none'], empty: 'sign_encrypt (default)', d: 'sign_encrypt', out: 'problem', hint: 'sign_encrypt: only signed and encrypted sessions; sign: signed too; none: anybody on the network can read the values (writing is refused, unless allow_insecure_write is on)' },
               { k: 'allow_insecure_write', t: 'bool', hint: 'with security "none" only: clients may change the values too. Anybody on the network can then write the tags, and through them the PLC' },
               { k: 'client_certs', t: 'csv', hint: 'the certificates (DER) of the clients it lets in, relative to project.json; more can be put in pki/trusted/ on the device. Nobody else gets in' },
               { k: 'cert_file', t: 'text', hint: 'the certificate of this server (DER). Empty: the device makes one at the first start (pki/own/opcua_server.der); the clients have to trust it' },
               { k: 'key_file', t: 'text', hint: 'its private key' },
               { k: 'application_uri', t: 'text', placeholder: 'urn:hml:runtime:server', hint: 'must be the URI in the server certificate' },
               { k: 'username', t: 'text', hint: 'a login instead of anonymous; the password is set on the device (System > Driver)' }],
      table: { key: 'tags', emptyMeansAll: true, label: 'Published tags (empty = all tags, read/write)', columns: [
        { k: 'tag', t: 'tag' }, { k: 'access', t: 'select', o: ['rw', 'ro'], d: 'rw' }], stringItems: true },
    },
  },
  driverDefaults: {
    sim: { type: 'sim', items: [] },
    modbus_tcp: { type: 'modbus_tcp', enabled: true, host: '127.0.0.1', port: 502, unit_id: 1, poll_ms: 200, timeout_ms: 1000, map: [] },
    modbus_rtu: { type: 'modbus_rtu', enabled: true, device: '/dev/ttyUSB0', baud: 9600, parity: 'none', unit_id: 1, poll_ms: 200, timeout_ms: 500, map: [] },
    modbus_ascii: { type: 'modbus_ascii', enabled: true, device: '/dev/ttyUSB0', baud: 9600, data_bits: 7, parity: 'even', unit_id: 1, poll_ms: 200, timeout_ms: 500, map: [] },
    opcua_server: { type: 'opcua_server', port: 4840, namespace: 'urn:hml:runtime', folder: 'Tsukuraku' },
    slmp: { type: 'slmp', enabled: true, host: '192.168.3.39', port: 5007, frame: '3e', poll_ms: 200, timeout_ms: 1000, map: [] },
    fins: { type: 'fins', enabled: true, host: '192.168.250.1', port: 9600, poll_ms: 200, timeout_ms: 1000, map: [] },
    s7: { type: 's7', enabled: true, host: '192.168.0.1', port: 102, rack: 0, slot: 1, poll_ms: 200, timeout_ms: 1000, map: [] },
    enip: { type: 'enip', enabled: true, host: '192.168.1.10', port: 44818, path: '1,0', poll_ms: 200, timeout_ms: 1000, map: [] },
    opcua_client: { type: 'opcua_client', enabled: true, endpoint: 'opc.tcp://192.168.0.20:4840', server_cert: 'certs/server.der', status_tag: '', map: [] },
    mqtt: { type: 'mqtt', enabled: true, host: 'broker.example.com', port: 8883, tls: true, ca_file: 'certs/ca.pem', client_id: 'hml-1', topic_prefix: 'hml/',
            status_topic: 'status', publish: [], subscribe: [] },
  },
};
