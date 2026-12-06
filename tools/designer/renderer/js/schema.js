// What the HML runtime understands (mirrors src/ui.cpp and src/ui_*.cpp, src/project.cpp and the drivers).
// Field types: text, number, bool, select, color, size, lines (array of strings), points, image, json
'use strict';

const SCHEMA = {
  aligns: ['', 'top_left', 'top_mid', 'top_right', 'left_mid', 'center', 'right_mid', 'bottom_left', 'bottom_mid', 'bottom_right'],
  anims: ['none', 'fade', 'slide_left', 'slide_right', 'slide_top', 'slide_bottom', 'over_left', 'over_right', 'move_left', 'move_right', 'move_top', 'move_bottom'],
  fonts: [12, 14, 16, 18, 20, 24, 28, 32, 40, 48],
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
  access: [{ k: 'level', t: 'number', hint: 'minimum user level to operate this (0 / empty = everybody). Levels are defined on the Users tab' },
           { k: 'level_deny', t: 'select', o: ['', 'disable', 'hide', 'login'], empty: 'disable', hint: 'for users below the level: disable (greyed out), hide, or login (looks normal; a touch opens the login screen)' }],
  // "held_feedback" of a held button (on_press + on_release; src/held_feedback.hpp): the PLC's "jog active", apart from
  // the tag the button writes. The designer writes the tag alone when the rest is the default.
  heldFeedback: [{ k: 'tag', t: 'tag', hint: 'the tag of the PLC that says its jog is active (not the tag the button writes): when it stays ON while nobody holds the button, an alarm (critical; needs the Alarms section). Empty: not checked' },
                 { k: 'after_ms', t: 'number', hint: 'how long it may stay ON after the button was let go, in ms (default 2000)' },
                 { k: 'enabled', t: 'bool', hint: 'off: not checked, the tag is kept (a site that jogs from another panel too)' }],
  alarmConditions: ['true', 'false', 'eq', 'ne', 'gt', 'lt', 'ge', 'le'],
  alarmSeverities: ['warning', 'critical', 'info'],
  scriptTriggers: ['manual', 'startup', 'interval', 'tag', 'screen_show', 'screen_hide'],

  // widget types: def = values written when the widget is created, props = type specific fields
  types: {
    panel:    { label: 'Panel', container: true, def: { w: 200, h: 120 }, props: [] },
    label:    { label: 'Label', def: { text: 'Label' },
                props: [{ k: 'text', t: 'text' }, { k: 'long_mode', t: 'select', o: ['', 'wrap', 'dots', 'scroll', 'circular', 'clip'] }] },
    button:   { label: 'Button', def: { text: 'Button' },
                props: [{ k: 'text', t: 'text' }, { k: 'checkable', t: 'bool' }] },
    switch:   { label: 'Switch', def: {}, props: [{ k: 'checked', t: 'bool' }] },
    checkbox: { label: 'Checkbox', def: { text: 'Check' }, props: [{ k: 'text', t: 'text' }, { k: 'checked', t: 'bool' }] },
    slider:   { label: 'Slider', def: { w: 200, min: 0, max: 100 },
                props: [{ k: 'min', t: 'number' }, { k: 'max', t: 'number' }, { k: 'value', t: 'number' }] },
    bar:      { label: 'Bar', def: { w: 200, h: 10, min: 0, max: 100 },
                props: [{ k: 'min', t: 'number' }, { k: 'max', t: 'number' }, { k: 'value', t: 'number' }] },
    arc:      { label: 'Arc', def: { w: 130, h: 130, min: 0, max: 100 },
                props: [{ k: 'min', t: 'number' }, { k: 'max', t: 'number' }, { k: 'value', t: 'number' },
                        { k: 'start_angle', t: 'number' }, { k: 'end_angle', t: 'number' }, { k: 'rotation', t: 'number' },
                        { k: 'adjustable', t: 'bool' }] },
    led:      { label: 'LED', def: { w: 26, h: 26, color: '#4caf50' }, props: [{ k: 'color', t: 'color' }, { k: 'on', t: 'bool' }] },
    dropdown: { label: 'Dropdown', def: { w: 160, options: ['Option 1', 'Option 2', 'Option 3'] },
                props: [{ k: 'options', t: 'lines' }, { k: 'selected', t: 'number' }] },
    roller:   { label: 'Roller', def: { w: 120, options: ['One', 'Two', 'Three'], visible_rows: 3 },
                props: [{ k: 'options', t: 'lines' }, { k: 'selected', t: 'number' }, { k: 'visible_rows', t: 'number' }, { k: 'infinite', t: 'bool' }] },
    textarea: { label: 'Text area', def: { w: 200, one_line: true, placeholder: 'type here' },
                props: [{ k: 'text', t: 'text' }, { k: 'placeholder', t: 'text' }, { k: 'one_line', t: 'bool' }, { k: 'password', t: 'bool' },
                        { k: 'max_length', t: 'number' }, { k: 'accepted_chars', t: 'text' }] },
    numeric_display: { label: 'Numeric display', def: { w: 120, decimals: 1 },
                props: [{ k: 'input', t: 'bool' }, { k: 'decimals', t: 'number' }, { k: 'format', t: 'text' }, { k: 'unit', t: 'text' },
                        { k: 'min', t: 'number' }, { k: 'max', t: 'number' }, { k: 'placeholder', t: 'text' }, { k: 'accepted_chars', t: 'text' }] },
    text_display: { label: 'Text display', def: { w: 160 },
                props: [{ k: 'input', t: 'bool' }, { k: 'text', t: 'text' }, { k: 'placeholder', t: 'text' }, { k: 'max_length', t: 'number' },
                        { k: 'accepted_chars', t: 'text' }, { k: 'one_line', t: 'bool' }] },
    password_display: { label: 'Password input', def: { w: 160, max_length: 8 },
                props: [{ k: 'input', t: 'bool' }, { k: 'placeholder', t: 'text' }, { k: 'max_length', t: 'number' }, { k: 'accepted_chars', t: 'text' }] },
    image:    { label: 'Image', def: {},
                props: [{ k: 'src', t: 'image' },
                        { k: 'fit', t: 'select', o: ['', 'contain', 'stretch', 'tile', 'center'], empty: '(its own size)', hint: 'how the picture fills w / h: contain (whole picture, proportions kept), stretch, tile (repeated), center. PNG only: a JPEG / BMP is shown in its own size' },
                        { k: 'zoom', t: 'number' }, { k: 'rotation', t: 'number' }] },
    chart:    { label: 'Chart', def: { w: 300, h: 160, chart_type: 'line', points: 100, min: 0, max: 100, sample_ms: 500, hdiv: 3, vdiv: 5, series: [] },
                props: [{ k: 'chart_type', t: 'select', o: ['line', 'bar', 'scatter'] }, { k: 'points', t: 'number' }, { k: 'min', t: 'number' },
                        { k: 'max', t: 'number' }, { k: 'sample_ms', t: 'number' }, { k: 'hdiv', t: 'number' }, { k: 'vdiv', t: 'number' },
                        { k: 'update_mode', t: 'select', o: ['', 'shift', 'circular'] },
                        { k: 'no_points', t: 'bool', hint: 'line chart: only the line, no dot on each value (off: a dot on each value)' }], series: true },
    spinner:  { label: 'Spinner', def: { w: 60, h: 60 }, props: [{ k: 'time', t: 'number' }, { k: 'angle', t: 'number' }] },
    keyboard: { label: 'Keyboard', def: { align: 'bottom_mid', w: '100%', h: '45%' }, props: [] },
    trend: { label: 'Trend', def: { w: '100%', h: 300, range_s: 3600 },
             props: [{ k: 'group', t: 'loggroup' }, { k: 'tags', t: 'csv' }, { k: 'range_s', t: 'number' }, { k: 'min', t: 'number' },
                     { k: 'max', t: 'number' }, { k: 'buckets', t: 'number' }, { k: 'refresh_ms', t: 'number' },
                     { k: 'legend', t: 'bool', hint: 'the names under the chart (default on); a name that does not fit next to the buttons goes on below' }] },
    bar_chart: { label: 'Bar chart', def: { w: 600, h: 260, mode: 'increase', bucket_s: 3600, bars: 12 },
             props: [{ k: 'group', t: 'loggroup' }, { k: 'tag', t: 'tag' },
                     { k: 'mode', t: 'select', o: ['increase', 'value'], hint: 'increase: what the tag grew by in each bar (a counter: production per hour); value: its last value in each bar' },
                     { k: 'bucket_s', t: 'number', hint: 'one bar = this many seconds, on the clock (3600 = whole hours)' }, { k: 'bars', t: 'number', hint: '1 .. 48, the newest on the right' },
                     { k: 'start', t: 'select', o: ['', 'now', 'day'], empty: 'now', hint: 'now: the last bars up to now; day: from midnight on' },
                     { k: 'max', t: 'number', hint: 'the top of the scale (empty: the largest bar)' }, { k: 'target', t: 'number', hint: 'a line at this value' },
                     { k: 'color', t: 'color' }, { k: 'target_color', t: 'color' }, { k: 'decimals', t: 'number' }, { k: 'show_values', t: 'bool' },
                     { k: 'label', t: 'text', hint: 'the time under each bar (strftime: %H = hour, %H:%M, %m/%d); empty: by bucket_s' }, { k: 'refresh_ms', t: 'number' }] },
    recipe_table: { label: 'Recipe table', def: { w: '100%', h: 300 }, props: [{ k: 'book', t: 'recipebook' }, { k: 'row_height', t: 'number' }] },
    line:     { label: 'Line', def: { points: [[0, 0], [120, 60]] }, props: [{ k: 'points', t: 'points' }] },
    xy_chart: { label: 'XY chart', def: { w: 300, h: 240, x_min: 0, x_max: 100, y_min: 0, y_max: 100 },
                props: [{ k: 'x_tag', t: 'tag' }, { k: 'x_min', t: 'number' }, { k: 'x_max', t: 'number' }, { k: 'y_tag', t: 'tag' }, { k: 'y_min', t: 'number' }, { k: 'y_max', t: 'number' },
                        { k: 'points', t: 'number' }, { k: 'sample_ms', t: 'number' }, { k: 'refresh_ms', t: 'number' }, { k: 'mode', t: 'select', o: ['', 'line', 'dots'], empty: 'line' }, { k: 'color', t: 'color' },
                        { k: 'hdiv', t: 'number' }, { k: 'vdiv', t: 'number' }, { k: 'decimals', t: 'number' }, { k: 'clear_tag', t: 'tag' },
                        { k: 'series', t: 'list', max: 3, hint: 'more curves on the same axes (4 in all)', fields: [{ k: 'x_tag', t: 'tag' }, { k: 'y_tag', t: 'tag' }, { k: 'color', t: 'color' }],
                          item: w => ({ x_tag: w.x_tag || '', y_tag: w.y_tag || '' }) }] },
    table: { label: 'Table', def: { w: '100%', h: 200, columns: ['Name', { title: 'Value', align: 'right' }], rows: [['A', '1'], ['B', '2']] },
             props: [{ k: 'header', t: 'bool' },
                     { k: 'columns', t: 'list', wrap: 'title', max: 32, hint: 'a title per column; width in pixels (empty: the columns share what is left)',
                       fields: [{ k: 'title', t: 'text' }, { k: 'width', t: 'number' }, { k: 'align', t: 'select', o: ['', 'left', 'center', 'right'], empty: 'left' }], item: { title: '' } },
                     { k: 'rows', t: 'cells', label: 'cells', hint: 'the cells: texts and tags' }] },
    datetime_input: { label: 'Date and time input', def: { mode: 'datetime' },
                      props: [{ k: 'mode', t: 'select', o: ['datetime', 'date', 'time'] }, { k: 'seconds', t: 'bool' }, { k: 'year_min', t: 'number' }, { k: 'year_max', t: 'number' }] },
    meter: { label: 'Meter', def: { w: 200, h: 200, min: 0, max: 100 },
             props: [{ k: 'min', t: 'number' }, { k: 'max', t: 'number' }, { k: 'value', t: 'number' }, { k: 'angle', t: 'number' }, { k: 'ticks', t: 'number' },
                     { k: 'major_every', t: 'number' }, { k: 'decimals', t: 'number' }, { k: 'unit', t: 'text' }, { k: 'show_value', t: 'bool' },
                     { k: 'needle_color', t: 'color' },
                     { k: 'zones', t: 'list', max: 8, hint: 'parts of the scale in a colour (a warning range, an alarm range)', fields: [{ k: 'from', t: 'number' }, { k: 'to', t: 'number' }, { k: 'color', t: 'color' }],
                       item: w => { const lo = Number(w.min === undefined ? 0 : w.min), hi = Number(w.max === undefined ? 100 : w.max); return { from: lo + (hi - lo) * 0.8, to: hi, color: '#e53935' }; } }] },
    log_view: { label: 'Log view', def: { w: '100%', h: 300, source: 'system' },
                props: [{ k: 'source', t: 'select', o: ['system', 'operation', 'data'] }, { k: 'group', t: 'loggroup' }, { k: 'columns', t: 'csv' },
                        { k: 'rows', t: 'number' }, { k: 'days', t: 'number' }, { k: 'min_level', t: 'select', o: ['', 'info', 'warn', 'error'], empty: 'info' },
                        { k: 'filter', t: 'bool' }, { k: 'filter_tag', t: 'tag' }, { k: 'refresh_ms', t: 'number' },
                        { k: 'labels', t: 'map', hint: 'the title of each column, and the text shown when there is no row (empty)', keys: w => SCHEMA.logColumns(w).concat(['empty']) },
                        { k: 'widths', t: 'map', vt: 'number', hint: 'the width of a column in pixels (empty: the columns share what is left)', keys: w => SCHEMA.logColumns(w) }] },
    alarm_summary: { label: 'Alarm summary', def: { w: '100%', h: 300, days: 7 },
                     props: [{ k: 'days', t: 'number' }, { k: 'sort', t: 'select', o: ['', 'count', 'time'], empty: 'count' }, { k: 'rows', t: 'number' },
                             { k: 'severity', t: 'text' }, { k: 'bars', t: 'bool' }, { k: 'refresh_ms', t: 'number' },
                             { k: 'kpis', t: 'bool', hint: 'the numbers of alarm management above the list - a day, the most in 10 min, in a flood, chattering, standing - each with its target, red when over' },
                             { k: 'labels', t: 'map', hint: 'the texts of the widget', keys: () => ['empty', 'alarm', 'count', 'time', 'day', 'week', 'month', 'all', 'by_count', 'by_time'] }] },
    alarm_list: { label: 'Alarm list', def: { w: '100%', h: 240, ack_on_tap: true },
                props: [{ k: 'mode', t: 'select', o: ['', 'current', 'history'], empty: 'current' }, { k: 'rows', t: 'number' },
                        { k: 'row_height', t: 'number' }, { k: 'columns', t: 'csv', hint: 'in this order, from: time, severity, equipment, message, state' }, { k: 'ack_on_tap', t: 'bool' },
                        { k: 'shelve_on_hold', t: 'bool', hint: 'holding a row offers to shelve the alarm (default on)' },
                        { k: 'procedure', t: 'bool', hint: 'alarms with a procedure get a mark; a tap on it opens the steps (default on)' },
                        { k: 'severity', t: 'text' }, { k: 'days', t: 'number' }] },
    alarm_banner: { label: 'Alarm banner', def: { w: '100%', h: 36 },
                props: [{ k: 'blink', t: 'bool' }, { k: 'ack_on_tap', t: 'bool' }, { k: 'procedure', t: 'bool', hint: 'alarms with a procedure get a mark; a tap on it opens the steps (default on)' }] },
  },

  // keys of the widget object that are not "props" (handled by dedicated editors)
  common: [
    { k: 'x', t: 'number' }, { k: 'y', t: 'number' }, { k: 'w', t: 'size' }, { k: 'h', t: 'size' },
    { k: 'align', t: 'select', o: null /* aligns */ },
  ],
  // Besides common / flags / flex / access, the props of its type, the style objects and the events, a widget
  // takes these keys, a screen file those of screenKeys; typeExtraKeys: what a type takes that is edited only as
  // JSON. A key that is none of them is ignored by the runtime: the designer's problems list and `hml_runtime --check`
  // (src/check_schema.inc, made from this file) say so.
  widgetKeys: ['type', 'name', 'children', 'bind', 'labels', 'checked', 'checkable', 'animate', 'held_feedback'],
  screenKeys: ['name', 'children', 'popup', 'dim', 'template', 'template_args'],
  typeExtraKeys: { alarm_list: ['colors'], alarm_banner: ['colors'] },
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
    tags: ['name', 'type', 'init', 'min', 'max', 'comment'],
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
    sound: ['output', 'device', 'gpio', 'gpio_active_low', 'gpio_chip', 'volume', 'mute', 'touch', 'alarm', 'alarm_every_s'],
    schedules: ['name', 'at', 'days', 'do', 'enabled', 'catch_up'],
    // objects inside a widget
    bind: ['tag', 'format', 'scale', 'offset', 'invert', 'map', 'part', 'two_way'],
    'chart.series': ['tag', 'color', 'scale'],
    'trend.tags': ['tag', 'color', 'label'],
    'xy_chart.series': ['x_tag', 'y_tag', 'color'],
    'table.columns': ['title', 'width', 'align'],
    'table.cell': ['tag', 'format', 'map'],
    'meter.zones': ['from', 'to', 'color'],
    // "held_feedback" of a held button (on_press + on_release): a tag, or this object (src/held_feedback.hpp)
    held_feedback: ['tag', 'after_ms', 'enabled'],
    // "labels" of a widget: the texts it shows by itself. (alarm_list / alarm_banner: also "severity.<name>", the word
    // of a severity. log_view: also the name of a column, its title - not looked at.)
    'alarm_list.labels': ['unacked', 'active', 'cleared', 'acked', 'empty', 'idle', 'all', 'more', 'raised', 'cleared_event', 'acked_event', 'shelved', 'shelved_event',
                          'unshelved_event', 'suppressed_event', 'flood', 'flood_event', 'flood_end_event', 'first_out'],
    'alarm_summary.labels': ['empty', 'alarm', 'count', 'time', 'day', 'week', 'month', 'all', 'by_count', 'by_time'],
    'recipe_table.labels': ['write', 'read', 'save_as', 'delete', 'item', 'recipe', 'current', 'ok', 'cancel', 'name', 'confirm_write', 'confirm_delete', 'confirm_read'],
    'trend.labels': ['now'],
  },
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

  bindKinds: ['text', 'value', 'checked', 'on', 'visible', 'hidden', 'enabled', 'disabled', 'bg_color', 'text_color', 'border_color', 'image_recolor', 'options', 'src'],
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
  naturalBind: { meter: 'value', datetime_input: 'value', switch: 'checked', checkbox: 'checked', button: 'checked', slider: 'value', arc: 'value', dropdown: 'value',
                 roller: 'value', bar: 'value', label: 'text', led: 'on', textarea: 'text', image: 'src', spinner: 'visible', panel: 'visible',
                 numeric_display: 'value', text_display: 'text', password_display: 'text' },
  bindOps: ['', 'eq', 'ne', 'gt', 'lt', 'ge', 'le'],

  // Ready-made widgets of the palette: a type with what one usually sets right after adding it.
  // (`goto`: the screen is filled in when it is added - another screen of the project.)
  presets: {
    btn_goto:   { label: 'Go to a screen', icon: '\u279C', base: 'button', props: { text: 'Next', on_click: { action: 'goto', screen: '' } } },
    btn_back:   { label: 'Back', icon: '\u21A9', base: 'button', props: { text: 'Back', on_click: { action: 'back' } } },
    btn_system: { label: 'System settings', icon: '\u2699', base: 'button', props: { text: 'System', on_click: { action: 'system' } } },
    btn_login:  { label: 'Login / logout', icon: '\u263A', base: 'button', props: { text: 'Login', on_click: { action: 'login' } } },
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
        { k: 'tag', t: 'tag' }, { k: 'mode', t: 'select', o: ['sine', 'triangle', 'ramp', 'square', 'random', 'counter', 'cycle', 'follow'] },
        { k: 'min', t: 'number' }, { k: 'max', t: 'number' }, { k: 'period_ms', t: 'number' }, { k: 'values', t: 'csv' },
        { k: 'when', t: 'tag', opt: true }, { k: 'target', t: 'text', opt: true }, { k: 'rate', t: 'number', opt: true }, { k: 'idle', t: 'number', opt: true }, { k: 'noise', t: 'number', opt: true }] },
    },
    modbus_tcp: {
      label: 'Modbus TCP client',
      fields: [{ k: 'host', t: 'text' }, { k: 'port', t: 'number' }, { k: 'unit_id', t: 'number' }, { k: 'poll_ms', t: 'number' },
               { k: 'timeout_ms', t: 'number' }, { k: 'status_tag', t: 'tag', hint: 'a bool tag (make it in Tags first): true while the device answers, false when it does not - show it with a lamp, or raise an alarm on it' },
               { k: 'comm_alarm', t: 'bool', hint: 'an alarm "No connection: <name>" of its own when the connection is lost for 5 s (critical; needs the Alarms section; in project.json it can be an object: severity, message, delay_ms ...)' },
               { k: 'heartbeat_tag', t: 'tag', hint: 'an int tag the HMI counts up (0, 1, 2 ... 32767, then 0) and writes to the PLC: map it to a word that is written (rw / wo, inside write_ranges). The PLC watches it and drops the jog / held outputs when it stops changing (README: Heartbeat). Empty = no heartbeat' },
               { k: 'heartbeat_ms', t: 'number', hint: 'how often the heartbeat counts up (default 1000; 100 .. 60000)' },
               { k: 'write_ranges', t: 'csv', hint: 'only these may be written, e.g. holding:100-199, coil:0-15 (empty = every coil and holding register of the map)' }, { k: 'default_swap_words', t: 'bool', hint: 'the device sends the LOW word of a 32-bit value (int32 / uint32 / float) first: every such row of the map is read and written that way (a row may say its own swap_words in project.json)' }],
      table: { key: 'map', label: 'Register map', columns: [
        { k: 'tag', t: 'tag' }, { k: 'area', t: 'select', o: ['holding', 'input', 'coil', 'discrete'] }, { k: 'addr', t: 'number', hint: 'the register number from 0 in its area (40001 = holding 0, 30001 = input 0)' },
        { k: 'dtype', t: 'select', o: ['', 'int16', 'uint16', 'int32', 'uint32', 'float', 'bool'] },
        { k: 'scale', t: 'number' }, { k: 'offset', t: 'number' }, { k: 'access', t: 'select', o: ['', 'rw', 'ro', 'wo'] },
        { k: 'unit_id', t: 'number', opt: true }, { k: 'swap_words', t: 'bool', opt: true, hint: 'the low word of this 32-bit value comes first (also when the driver does not say so)' }] },
    },
    modbus_rtu: {
      label: 'Modbus RTU client (serial)',
      fields: [{ k: 'device', t: 'text', hint: 'serial port: /dev/ttyUSB0 on the device, COM4 on Windows. Leave empty and fill in host / port to go through a serial gateway (TCP)' },
               { k: 'baud', t: 'select', o: ['', '1200', '2400', '4800', '9600', '19200', '38400', '57600', '115200'], empty: '9600' },
               { k: 'data_bits', t: 'select', o: ['', '7', '8'], empty: '8' },
               { k: 'parity', t: 'select', o: ['', 'none', 'even', 'odd'], empty: 'none' },
               { k: 'stop_bits', t: 'select', o: ['', '1', '2'], empty: '1' },
               { k: 'unit_id', t: 'number', hint: 'unit (slave) address; a row of the map may name another one' }, { k: 'poll_ms', t: 'number' },
               { k: 'timeout_ms', t: 'number', hint: 'how long to wait for an answer (default 500)' }, { k: 'status_tag', t: 'tag', hint: 'a bool tag (make it in Tags first): true while the device answers, false when it does not - show it with a lamp, or raise an alarm on it' },
               { k: 'comm_alarm', t: 'bool', hint: 'an alarm "No connection: <name>" of its own when the connection is lost for 5 s (critical; needs the Alarms section; in project.json it can be an object: severity, message, delay_ms ...)' },
               { k: 'heartbeat_tag', t: 'tag', hint: 'an int tag the HMI counts up (0, 1, 2 ... 32767, then 0) and writes to the PLC: map it to a word that is written (rw / wo, inside write_ranges). The PLC watches it and drops the jog / held outputs when it stops changing (README: Heartbeat). Empty = no heartbeat' },
               { k: 'heartbeat_ms', t: 'number', hint: 'how often the heartbeat counts up (default 1000; 100 .. 60000)' },
               { k: 'write_ranges', t: 'csv', hint: 'only these may be written, e.g. holding:100-199, coil:0-15 (empty = every coil and holding register of the map)' },
               { k: 'default_swap_words', t: 'bool', hint: 'the device sends the LOW word of a 32-bit value (int32 / uint32 / float) first: every such row of the map is read and written that way (a row may say its own swap_words in project.json)' },
               { k: 'host', t: 'text', hint: 'serial gateway: its address (only without device)' }, { k: 'port', t: 'number', hint: 'serial gateway: its TCP port' }],
      table: { key: 'map', label: 'Register map', columns: [
        { k: 'tag', t: 'tag' }, { k: 'area', t: 'select', o: ['holding', 'input', 'coil', 'discrete'] }, { k: 'addr', t: 'number', hint: 'the register number from 0 in its area (40001 = holding 0, 30001 = input 0)' },
        { k: 'dtype', t: 'select', o: ['', 'int16', 'uint16', 'int32', 'uint32', 'float', 'bool'] },
        { k: 'scale', t: 'number' }, { k: 'offset', t: 'number' }, { k: 'access', t: 'select', o: ['', 'rw', 'ro', 'wo'] },
        { k: 'unit_id', t: 'number', opt: true }, { k: 'swap_words', t: 'bool', opt: true, hint: 'the low word of this 32-bit value comes first (also when the driver does not say so)' }] },
    },
    modbus_ascii: {
      label: 'Modbus ASCII client (serial)',
      fields: [{ k: 'device', t: 'text', hint: 'serial port: /dev/ttyUSB0 on the device, COM4 on Windows. Leave empty and fill in host / port to go through a serial gateway (TCP)' },
               { k: 'baud', t: 'select', o: ['', '1200', '2400', '4800', '9600', '19200', '38400', '57600', '115200'], empty: '9600' },
               { k: 'data_bits', t: 'select', o: ['', '7', '8'], empty: '7' },
               { k: 'parity', t: 'select', o: ['', 'none', 'even', 'odd'], empty: 'even' },
               { k: 'stop_bits', t: 'select', o: ['', '1', '2'], empty: '1' },
               { k: 'unit_id', t: 'number', hint: 'unit (slave) address; a row of the map may name another one' }, { k: 'poll_ms', t: 'number' },
               { k: 'timeout_ms', t: 'number', hint: 'how long to wait for an answer (default 500)' }, { k: 'status_tag', t: 'tag', hint: 'a bool tag (make it in Tags first): true while the device answers, false when it does not - show it with a lamp, or raise an alarm on it' },
               { k: 'comm_alarm', t: 'bool', hint: 'an alarm "No connection: <name>" of its own when the connection is lost for 5 s (critical; needs the Alarms section; in project.json it can be an object: severity, message, delay_ms ...)' },
               { k: 'heartbeat_tag', t: 'tag', hint: 'an int tag the HMI counts up (0, 1, 2 ... 32767, then 0) and writes to the PLC: map it to a word that is written (rw / wo, inside write_ranges). The PLC watches it and drops the jog / held outputs when it stops changing (README: Heartbeat). Empty = no heartbeat' },
               { k: 'heartbeat_ms', t: 'number', hint: 'how often the heartbeat counts up (default 1000; 100 .. 60000)' },
               { k: 'write_ranges', t: 'csv', hint: 'only these may be written, e.g. holding:100-199, coil:0-15 (empty = every coil and holding register of the map)' },
               { k: 'default_swap_words', t: 'bool', hint: 'the device sends the LOW word of a 32-bit value (int32 / uint32 / float) first: every such row of the map is read and written that way (a row may say its own swap_words in project.json)' },
               { k: 'host', t: 'text', hint: 'serial gateway: its address (only without device)' }, { k: 'port', t: 'number', hint: 'serial gateway: its TCP port' }],
      table: { key: 'map', label: 'Register map', columns: [
        { k: 'tag', t: 'tag' }, { k: 'area', t: 'select', o: ['holding', 'input', 'coil', 'discrete'] }, { k: 'addr', t: 'number', hint: 'the register number from 0 in its area (40001 = holding 0, 30001 = input 0)' },
        { k: 'dtype', t: 'select', o: ['', 'int16', 'uint16', 'int32', 'uint32', 'float', 'bool'] },
        { k: 'scale', t: 'number' }, { k: 'offset', t: 'number' }, { k: 'access', t: 'select', o: ['', 'rw', 'ro', 'wo'] },
        { k: 'unit_id', t: 'number', opt: true }, { k: 'swap_words', t: 'bool', opt: true, hint: 'the low word of this 32-bit value comes first (also when the driver does not say so)' }] },
    },
    slmp: {
      label: 'Mitsubishi SLMP / MC protocol (MELSEC)',
      fields: [{ k: 'host', t: 'text' }, { k: 'port', t: 'number', hint: 'the SLMP port of the CPU or of the Ethernet unit (Karakuri: 5007)' },
               { k: 'frame', t: 'select', o: ['', '3e', '4e'], empty: '3e' }, { k: 'poll_ms', t: 'number' },
               { k: 'timeout_ms', t: 'number', hint: 'how long to wait for an answer (default 1000)' }, { k: 'status_tag', t: 'tag', hint: 'a bool tag (make it in Tags first): true while the device answers, false when it does not - show it with a lamp, or raise an alarm on it' },
               { k: 'comm_alarm', t: 'bool', hint: 'an alarm "No connection: <name>" of its own when the connection is lost for 5 s (critical; needs the Alarms section; in project.json it can be an object: severity, message, delay_ms ...)' },
               { k: 'heartbeat_tag', t: 'tag', hint: 'an int tag the HMI counts up (0, 1, 2 ... 32767, then 0) and writes to the PLC: map it to a word that is written (rw / wo, inside write_ranges). The PLC watches it and drops the jog / held outputs when it stops changing (README: Heartbeat). Empty = no heartbeat' },
               { k: 'heartbeat_ms', t: 'number', hint: 'how often the heartbeat counts up (default 1000; 100 .. 60000)' },
               { k: 'network', t: 'number', hint: 'route: network number (default 0 = the station itself)' },
               { k: 'pc', t: 'number', hint: 'route: PC number (default 255)' },
               { k: 'io', t: 'number', hint: 'route: request destination module I/O number (default 1023 = 0x3FF, the CPU)' },
               { k: 'station', t: 'number', hint: 'route: request destination station number (default 0)' },
               { k: 'write_ranges', t: 'csv', hint: 'only these may be written, e.g. D0-D999, M0-M99 (empty = everything except SM / SD)' },
               { k: 'allow_system_write', t: 'bool', hint: 'also write SM / SD (the CPU\'s own relays and registers)' },
               { k: 'default_swap_words', t: 'bool', hint: 'the device sends the HIGH word of a 32-bit value (int32 / uint32 / float) first: every such row of the map is read and written that way (a row may say its own swap_words in project.json)' }],
      table: { key: 'map', label: 'Device map', columns: [
        { k: 'tag', t: 'tag' }, { k: 'addr', t: 'text', placeholder: 'D100 / M0 / X1F / D10.3' },
        { k: 'dtype', t: 'select', o: ['', 'int16', 'uint16', 'int32', 'uint32', 'float', 'string'] },
        { k: 'length', t: 'number', opt: true }, { k: 'scale', t: 'number' }, { k: 'offset', t: 'number' },
        { k: 'access', t: 'select', o: ['', 'rw', 'ro', 'wo'] }, { k: 'swap_words', t: 'bool', opt: true }] },
    },
    fins: {
      label: 'OMRON FINS (FINS/TCP)',
      fields: [{ k: 'host', t: 'text' }, { k: 'port', t: 'number', hint: 'the FINS/TCP port of the CPU or of the Ethernet unit (default 9600)' },
               { k: 'poll_ms', t: 'number' }, { k: 'timeout_ms', t: 'number', hint: 'how long to wait for an answer (default 1000)' },
               { k: 'status_tag', t: 'tag', hint: 'a bool tag (make it in Tags first): true while the device answers, false when it does not - show it with a lamp, or raise an alarm on it' },
               { k: 'comm_alarm', t: 'bool', hint: 'an alarm "No connection: <name>" of its own when the connection is lost for 5 s (critical; needs the Alarms section; in project.json it can be an object: severity, message, delay_ms ...)' },
               { k: 'heartbeat_tag', t: 'tag', hint: 'an int tag the HMI counts up (0, 1, 2 ... 32767, then 0) and writes to the PLC: map it to a word that is written (rw / wo, inside write_ranges). The PLC watches it and drops the jog / held outputs when it stops changing (README: Heartbeat). Empty = no heartbeat' },
               { k: 'heartbeat_ms', t: 'number', hint: 'how often the heartbeat counts up (default 1000; 100 .. 60000)' },
               { k: 'dest_network', t: 'number', hint: 'route: destination network address (default 0 = the local network)' },
               { k: 'dest_node', t: 'number', hint: 'route: destination node address (default 0 = the PLC the connection goes to)' },
               { k: 'dest_unit', t: 'number', hint: 'route: destination unit address (default 0 = the CPU)' },
               { k: 'node', t: 'number', hint: 'our own node address (default 0 = the PLC gives us one)' },
               { k: 'write_ranges', t: 'csv', hint: 'only these may be written, e.g. D0-D999, W0-W99 (empty = everything except the Auxiliary Area)' },
               { k: 'allow_system_write', t: 'bool', hint: 'also write the Auxiliary Area (A: the CPU\'s own flags and settings)' },
               { k: 'default_swap_words', t: 'bool', hint: 'the device sends the HIGH word of a 32-bit value (int32 / uint32 / float) first: every such row of the map is read and written that way (a row may say its own swap_words in project.json)' }],
      table: { key: 'map', label: 'Device map', columns: [
        { k: 'tag', t: 'tag' }, { k: 'addr', t: 'text', placeholder: 'D100 / CIO10 / W0.00 / H5 / E0_100 / T1' },
        { k: 'dtype', t: 'select', o: ['', 'int16', 'uint16', 'int32', 'uint32', 'float', 'bcd16', 'bcd32', 'string'] },
        { k: 'length', t: 'number', opt: true }, { k: 'scale', t: 'number' }, { k: 'offset', t: 'number' },
        { k: 'access', t: 'select', o: ['', 'rw', 'ro', 'wo'] }, { k: 'swap_words', t: 'bool', opt: true }] },
    },
    s7: {
      label: 'Siemens S7 (S7comm, PUT/GET)',
      fields: [{ k: 'host', t: 'text', hint: 'S7-1200 / 1500: permit "PUT/GET communication" in the protection settings of the CPU, and turn "Optimized block access" off for the DBs that are read' },
               { k: 'port', t: 'number', hint: 'ISO-on-TCP (default 102)' },
               { k: 'rack', t: 'number', hint: 'the rack of the CPU (default 0)' },
               { k: 'slot', t: 'number', hint: 'the slot of the CPU: 1 for S7-1200 / 1500 (default), 2 for S7-300' },
               { k: 'poll_ms', t: 'number' }, { k: 'timeout_ms', t: 'number', hint: 'how long to wait for an answer (default 1000)' },
               { k: 'status_tag', t: 'tag', hint: 'a bool tag (make it in Tags first): true while the device answers, false when it does not - show it with a lamp, or raise an alarm on it' },
               { k: 'comm_alarm', t: 'bool', hint: 'an alarm "No connection: <name>" of its own when the connection is lost for 5 s (critical; needs the Alarms section; in project.json it can be an object: severity, message, delay_ms ...)' },
               { k: 'heartbeat_tag', t: 'tag', hint: 'an int tag the HMI counts up (0, 1, 2 ... 32767, then 0) and writes to the PLC: map it to a word that is written (rw / wo, inside write_ranges). The PLC watches it and drops the jog / held outputs when it stops changing (README: Heartbeat). Empty = no heartbeat' },
               { k: 'heartbeat_ms', t: 'number', hint: 'how often the heartbeat counts up (default 1000; 100 .. 60000)' },
               { k: 'write_ranges', t: 'csv', hint: 'only these bytes may be written, e.g. DB1.DBB0-DB1.DBB99, MB0-MB19, DB5 (a whole DB) (empty = everything except the inputs)' },
               { k: 'allow_system_write', t: 'bool', hint: 'also write the inputs (I: the CPU overwrites them with what the modules read)' }],
      table: { key: 'map', label: 'Device map', columns: [
        { k: 'tag', t: 'tag' }, { k: 'addr', t: 'text', placeholder: 'DB1.DBX0.0 / DB1.DBW4 / DB1.DBD6 / MW10 / I0.0 / QB0' },
        { k: 'dtype', t: 'select', o: ['', 'bool', 'uint8', 'int8', 'int16', 'uint16', 'int32', 'uint32', 'float', 'string'] },
        { k: 'length', t: 'number', opt: true }, { k: 'scale', t: 'number' }, { k: 'offset', t: 'number' },
        { k: 'access', t: 'select', o: ['', 'rw', 'ro', 'wo'] }] },
    },
    enip: {
      label: 'EtherNet/IP (Logix, Omron NJ / NX: tags by name)',
      fields: [{ k: 'host', t: 'text', hint: 'the controller, or the Ethernet module in its rack. Logix: the tags need External Access Read/Write; Omron NJ / NX: the variables must be published to the network' },
               { k: 'port', t: 'number', hint: 'EtherNet/IP (default 44818)' },
               { k: 'path', t: 'text', placeholder: '1,0', hint: 'the route to the CPU: 1,0 = the backplane, slot 0 (ControlLogix; the default when empty). none = no route: CompactLogix 5380, Micro800, Omron NJ / NX' },
               { k: 'poll_ms', t: 'number' }, { k: 'timeout_ms', t: 'number', hint: 'how long to wait for an answer (default 1000)' },
               { k: 'status_tag', t: 'tag', hint: 'a bool tag (make it in Tags first): true while the device answers, false when it does not - show it with a lamp, or raise an alarm on it' },
               { k: 'comm_alarm', t: 'bool', hint: 'an alarm "No connection: <name>" of its own when the connection is lost for 5 s (critical; needs the Alarms section; in project.json it can be an object: severity, message, delay_ms ...)' },
               { k: 'heartbeat_tag', t: 'tag', hint: 'an int tag the HMI counts up (0, 1, 2 ... 32767, then 0) and writes to the PLC: map it to a word that is written (rw / wo, inside write_ranges). The PLC watches it and drops the jog / held outputs when it stops changing (README: Heartbeat). Empty = no heartbeat' },
               { k: 'heartbeat_ms', t: 'number', hint: 'how often the heartbeat counts up (default 1000; 100 .. 60000)' },
               { k: 'write_ranges', t: 'csv', hint: 'only these tags (and what is in them) may be written, e.g. Setpoint, Recipe, HMI_* (empty = every tag of the map)' }],
      table: { key: 'map', label: 'Device map', columns: [
        { k: 'tag', t: 'tag' }, { k: 'addr', t: 'text', placeholder: 'Tank_Level / Program:Main.Count / Line.Speed / Values[3] / Flags.5' },
        { k: 'dtype', t: 'select', o: ['', 'bool', 'sint', 'int', 'dint', 'lint', 'usint', 'uint', 'udint', 'ulint', 'real', 'lreal', 'string'] },
        { k: 'scale', t: 'number' }, { k: 'offset', t: 'number' },
        { k: 'access', t: 'select', o: ['', 'rw', 'ro', 'wo'] }] },
    },
    mqtt: {
      label: 'MQTT client',
      fields: [{ k: 'host', t: 'text', hint: 'the broker' }, { k: 'port', t: 'number', hint: 'default 8883 (TLS), 1883 without TLS' },
               { k: 'tls', t: 'bool', hint: 'encrypted (TLS 1.2 / 1.3). Without it user name, password and values can be read on the network' },
               { k: 'verify', t: 'bool', hint: 'check the broker\'s certificate and host name. Without it anybody on the way can pretend to be the broker' },
               { k: 'ca_file', t: 'text', hint: 'the CA certificate of the broker (PEM), relative to project.json. On Linux the system\'s CAs when empty' },
               { k: 'cert_file', t: 'text', hint: 'client certificate (PEM), if the broker wants one' }, { k: 'key_file', t: 'text', hint: 'its private key (PEM)' },
               { k: 'client_id', t: 'text', hint: 'unique per device' }, { k: 'topic_prefix', t: 'text', hint: 'put before every topic, e.g. plant/line1/pump1/' },
               { k: 'status_topic', t: 'text', hint: '"online" (retained) while connected, "offline" as the last will' },
               { k: 'status_tag', t: 'tag', hint: 'a bool tag (make it in Tags first): true while the device answers, false when it does not - show it with a lamp, or raise an alarm on it' },
               { k: 'comm_alarm', t: 'bool', hint: 'an alarm "No connection: <name>" of its own when the connection is lost for 5 s (critical; needs the Alarms section; in project.json it can be an object: severity, message, delay_ms ...)' },
               { k: 'payload', t: 'select', o: ['', 'value', 'json'], empty: 'value', hint: 'value: 21.5 / json: {"v": 21.5, "ts": ms}' },
               { k: 'qos', t: 'select', o: ['', '0', '1'], empty: '0', hint: 'default of the published tags' },
               { k: 'retain', t: 'bool', hint: 'default of the published tags' },
               { k: 'accept_retained', t: 'bool', hint: 'take a retained message of a subscribed topic as a command too. Off (default): it is ignored - the broker hands it out again at every connect, and it would be written again each time' },
               { k: 'keepalive_s', t: 'number' }, { k: 'timeout_ms', t: 'number', hint: 'connect / handshake (default 5000)' },
               { k: 'reconnect_ms', t: 'number', hint: 'first wait before connecting again; doubles up to 30 s (default 1000)' }],
      tables: [
        { key: 'publish', detail: 'mqtt_message', label: 'Publish (tag values to the broker; { }: one JSON message of several tags - "fields", "const", "ts")', columns: [
          { k: 'tag', t: 'tag' }, { k: 'topic', t: 'text', placeholder: '(the tag name)' }, { k: 'mode', t: 'select', o: ['', 'change', 'interval'] },
          { k: 'interval_ms', t: 'number' }, { k: 'qos', t: 'select', o: ['', '0', '1'] }, { k: 'retain', t: 'bool', opt: true }], stringItems: true },
        { key: 'subscribe', detail: 'mqtt_message', label: 'Subscribe (commands: only these tags can be written; { }: the values of one JSON message - "fields")', columns: [
          { k: 'tag', t: 'tag' }, { k: 'topic', t: 'text', placeholder: '(the tag name)' }, { k: 'accept_retained', t: 'bool', opt: true }], stringItems: true },
      ],
    },
    opcua_client: {
      label: 'OPC UA client',
      fields: [{ k: 'endpoint', t: 'text', hint: 'opc.tcp://host:4840 of the server' },
               { k: 'security', t: 'select', o: ['', 'sign_encrypt', 'sign', 'none'], empty: 'sign_encrypt (default)', hint: 'none: values can be read and changed on the network' },
               { k: 'policy', t: 'text', placeholder: '(the best both have)', hint: 'e.g. Basic256Sha256, Aes128_Sha256_RsaOaep' },
               { k: 'server_cert', t: 'text', hint: 'the server\'s certificate (DER / PEM) to trust, relative to project.json; more can be put in pki/trusted/ on the device' },
               { k: 'verify', t: 'bool', hint: 'check the server\'s certificate. Without it anybody on the way can pretend to be the server' },
               { k: 'cert_file', t: 'text', hint: 'this client\'s certificate (DER). Empty: the device makes one at the first start (pki/own/opcua_client.der); the server has to trust it' },
               { k: 'key_file', t: 'text', hint: 'its private key' },
               { k: 'application_uri', t: 'text', placeholder: 'urn:hml:opcua_client', hint: 'must be the URI in the client certificate' },
               { k: 'publish_ms', t: 'number', hint: 'how often the server sends changes (default 500)' },
               { k: 'timeout_ms', t: 'number', hint: 'connect (default 5000)' },
               { k: 'reconnect_ms', t: 'number', hint: 'first wait before connecting again; doubles up to 30 s (default 1000)' },
               { k: 'status_tag', t: 'tag', hint: 'a bool tag (make it in Tags first): true while the device answers, false when it does not - show it with a lamp, or raise an alarm on it' },
               { k: 'comm_alarm', t: 'bool', hint: 'an alarm "No connection: <name>" of its own when the connection is lost for 5 s (critical; needs the Alarms section; in project.json it can be an object: severity, message, delay_ms ...)' },
               { k: 'heartbeat_tag', t: 'tag', hint: 'an int tag the HMI counts up (0, 1, 2 ... 32767, then 0) and writes to the PLC: map it to a word that is written (rw / wo, inside write_ranges). The PLC watches it and drops the jog / held outputs when it stops changing (README: Heartbeat). Empty = no heartbeat' },
               { k: 'heartbeat_ms', t: 'number', hint: 'how often the heartbeat counts up (default 1000; 100 .. 60000)' }],
      table: { key: 'map', label: 'Nodes', columns: [
        { k: 'tag', t: 'tag' }, { k: 'node', t: 'text', placeholder: 'ns=2;s=Temp / nsu=urn:...;i=5' },
        { k: 'access', t: 'select', o: ['', 'ro', 'rw'] }] },
    },
    opcua_server: {
      label: 'OPC UA server',
      fields: [{ k: 'port', t: 'number' }, { k: 'namespace', t: 'text' }, { k: 'folder', t: 'text' },
               { k: 'security', t: 'select', o: ['', 'sign_encrypt', 'sign', 'none'], empty: 'sign_encrypt (default)', hint: 'sign_encrypt: only signed and encrypted sessions; sign: signed too; none: anybody on the network can read the values (writing is refused, unless allow_insecure_write is on)' },
               { k: 'allow_insecure_write', t: 'bool', hint: 'with security "none" only: clients may change the values too. Anybody on the network can then write the tags, and through them the PLC' },
               { k: 'client_certs', t: 'csv', hint: 'the certificates (DER) of the clients it lets in, relative to project.json; more can be put in pki/trusted/ on the device. Nobody else gets in' },
               { k: 'cert_file', t: 'text', hint: 'the certificate of this server (DER). Empty: the device makes one at the first start (pki/own/opcua_server.der); the clients have to trust it' },
               { k: 'key_file', t: 'text', hint: 'its private key' },
               { k: 'application_uri', t: 'text', placeholder: 'urn:hml:runtime:server', hint: 'must be the URI in the server certificate' },
               { k: 'username', t: 'text', hint: 'a login instead of anonymous; the password is set on the device (System > Driver)' }],
      table: { key: 'tags', emptyMeansAll: true, label: 'Published tags (empty = all tags, read/write)', columns: [
        { k: 'tag', t: 'tag' }, { k: 'access', t: 'select', o: ['rw', 'ro'] }], stringItems: true },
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
