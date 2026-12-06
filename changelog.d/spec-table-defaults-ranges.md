**Changed**

- `hml_runtime --check` says more, from one table of the keys of a project (the designer's `schema.js`): what each key
  takes - its default, its range and whether it is a whole number, its unit, its values and the other names the runtime
  takes for them. A device does not install a project with problems, so what is new is advice wherever the device takes
  the value; run `--check` once and look at the advice:
  - A number of which the runtime takes the nearest is advice that names it ("mail: queue 1000: 1 .. 500 (a whole
    number) - the device uses 500"): `commit_s` of the logs (1 .. 60), the `mail` and `uploads` numbers (`timeout_ms`,
    `retry_s`, `retries`, `queue`, `keep`, `alarms.min_interval_s`), `recipes.verify_ms` (0 .. 60000) and `level`,
    `scanner.gap_ms` (5 .. 1000) and `min_length`, `ack_level` / `shelve_level` / `flood_count` / `flood_minutes` of
    the alarms, an alarm delay above an hour, the `interval_ms` of a data log group (100 at least with trigger
    "interval") and of a published MQTT row (100 .. 86 400 000) and its `qos`, a trend's `range_s` above 366 days, an
    alarm summary's `days` above 3650, `sound.alarm_every_s` above 3600. The runtime still decides its own limits:
    nothing it does has changed.
  - Another name or another case of a value that the runtime takes too is advice that names the official one: a Modbus
    row's `"area": "hr"` / `"ir"` / `"di"` and any case (`"hr"` was a problem: "not holding, input ..."), a row's
    `"access"` in any case (`"RO"` was a problem, and the row was counted as one that writes), a widget `"type": "obj"`
    or `"container"` (a panel; `"obj"` was an unknown type, a problem), a simulated `"mode": "sawtooth"` / `"toggle"` and
    any case, a schedule's `"days": "all"` and any case, an OPC UA client row's `"access": "wo"`. They stay accepted.
  - A word where the table has values (`locale.date`, `scanner.end`, `sound.output`, a widget's `mode` ...) that is no
    text at all (`"date": 5`) is advice: the runtime takes the default, as for a key that is not there (for
    `scanner.end` this was a problem).
  - Problems are what they were (the words are the table's now: "bars 100: 1 .. 48"). New is only a value that is no
    text and no number where `--check` already refused a number outside the range and read only a number:
    `screen_saver.after_s`, an alarm's `delay_ms` / `clear_delay_ms` / `deadband`, `remote.port`, `sound.volume` /
    `gpio` / `alarm_every_s`, `held_feedback.after_ms`, a driver's `comm_alarm.delay_ms` (`"after_s": "60"` was refused
    before as well; `null` or a list is now refused too - the runtime takes its default there without a word).
- The designer's problems list says the same, in the same words: the numbers of the drivers (ports, units, racks and
  slots, routes, times: the designer checked none of them), the ranges and the values of the sections, the widgets and
  the rows of the drivers. The hint of a field shows its default and range from the table ("default 50 · 1 .. 500"),
  the empty field shows the default, and a number field's arrows stay inside the range. The system log page no longer
  offers `commit_s` and `max_size_mb` (the system log reads neither; `--check` still takes them).
- The skill has `reference/settings.md`: the default and the range of every key of project.json outside the screens and
  the drivers (with `key_management.enabled`: on a device true, on a PC false); `widgets.md` and `drivers.md` give them
  for the widgets and the drivers.

**Fixed**

- Hints of the designer that told a default or a range the runtime does not have, or none at all: every widget's
  `refresh_ms` (trend 2000 from 250, bar chart 10 000 from 1000, XY chart 250 from 50, log view 2000 from 500 or 0,
  alarm summary 5000 from 1000 or 0 - one name, five defaults), the three `interval_ms` (a script 10 at least, a data
  log group 100 at least, an MQTT row 100 .. 86 400 000), the numbers of the drivers, and the numbers the runtime
  takes the nearest of (`commit_s`, the mail and upload numbers, `verify_ms`, `gap_ms`).
- A table cell `{ "tag": ..., "text": ... }` (the text is shown while the tag is not there) was "unknown key text".
