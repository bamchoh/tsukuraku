**Changed**

- **`--check` finds more, and a device does not install a project that has problems** (a deploy, a project from a USB
  memory): run `hml_runtime <project.json> --check` (or look at the designer's list of problems) on your projects before
  the next deploy. What is new is in the entries below: a key the runtime does not read, a
  `write_ranges` that is not a list, a number of a driver outside its range, a screen that is too big with its template.
  A project that runs on a device goes on running; it is the next install that is refused until the project is corrected.
- `write_ranges` is read by one function for every driver that has it (Modbus, SLMP, FINS, S7, EtherNet/IP), for
  `--check` and for `--capabilities`. An S7 driver whose `write_ranges` is not a list (a text, a number, an object) writes
  **nothing** now and says so, as the other four always did - it was taken for "no limit", everything could be written,
  and `--check` passed. Write it as a list: `"write_ranges": ["DB1.DBB0-DB1.DBB99"]`. `--capabilities` no longer counts
  the rows of a driver whose `write_ranges` names nothing valid as values the project can write.
- `--check` knows every key of project.json from one table (the designer's `schema.js`, `projectKeys` and the fields and
  columns of each driver). A key that is not in it is said in every section - it was said in some: `"acess": "ro"` on a row
  of SLMP / FINS / S7 / EtherNet/IP (the row stayed writable), `"enabld": false` on a script, `"verfy_ms"` in `recipes`,
  a misspelled setting of a driver, a key of `recipes.books`, `key_management`, `font`, `display.touch`, `simulation`, a
  series of a chart, a line of a trend, a column of a table, a zone of a meter, the `labels` of an alarm list, an alarm
  summary, a recipe table and a trend. A project that passed may get "unknown key" lines now: each names a key the
  runtime never read. `length` and `bit` in a row of a Modbus map (never read) and `status_tag` on a `sim` driver are among them.
- The numbers among a driver's settings come from one table for the drivers, System > Driver and `--check`: `port`
  1 .. 65535, `poll_ms` 10 .. 3600000, `timeout_ms`, `reconnect_ms`, `keepalive_s`, `unit_id`, `rack`, `slot`, the route
  of SLMP and FINS. A `port` outside 1 .. 65535 in project.json or project.local.json is not used any more - the driver
  takes its default port and says so (99999 was used as 34463). Other numbers outside their range are the nearest allowed
  one, as before, and are said in the log.
- System > Driver refuses a number outside what the driver takes, with the range ("Port: 1 .. 65535 (a whole number)",
  in the language of the system screens), and an address that was emptied. Nothing is saved then, and the other entries
  stay as they were typed. It said "Applied" for port 99999 and for a poll interval of -1.
- A `"pin"` in project.json that is tried first - the same digit throughout (`0000`), digits in a row (`1234`, `9876`),
  fewer than 4 digits - is said by `--check` as `advice:` and listed by the designer (the project is still installed:
  the examples of 0.9.1 and before carried such PINs). Choose another PIN; a first PIN that is changed on the device
  before the machine is used says so with `"pin_temporary": true` on that user. A PIN kept as `pin_hash` cannot be looked at and is not. The designer says so when such a PIN is
  typed. The skill (`hml-screens`) tells the AI to choose a random PIN for every project and to name it in its report.
- The widgets of a screen's `template` count with every screen that uses it - that is what is built: for the limit of
  10 000 widgets a screen (the runtime does not build such a screen), 100 000 a project, and the "slow to open" warning of
  `--check` and of the designer. A screen of 5000 widgets on a template of 6000 was built with 11 000 and passed.
- `hml_designer --help` prints what the command line takes and ends; an option the designer does not know is said and
  ends with 2. It opened the designer window in both cases.

**Added**

- Modbus, SLMP, FINS: `"default_swap_words": true` among the settings of the driver is the word order of every 32-bit row
  of its map; a row's own `swap_words` (`true` or `false`) wins. The designer has the setting on all five drivers and the
  column `swap_words` in the Modbus map now. (The designer of 0.9.1 offered "swap words" on the Modbus TCP driver as
  `"swap_words"`, which the runtime read in the rows only: that key stays without effect - see **Changed**.)
- `tools/doc_examples.py` (ctest `doc_examples`): every JSON example of README.md, README.ja.md and the skill is completed
  into a small project and run through `hml_runtime --check`.

**Fixed**

- The runtime's own tags can be named wherever a tag is. A data log group, an alarm and the `tags` of a script could not
  use `sys.alarm.active`, `sys.alarm.unacked`, `sys.screen`, `sys.recipe.*` or `sys.login.user` ("unknown tag" in the log,
  the column, the alarm or the trigger left out): those tags were made after the parts that look them up. `--check` said
  "unknown tag" for the documented `sys.comm.down`, `sys.comm.drivers`, `sys.comm.no_value`.
- A keyboard that a screen puts inside a panel: the press that closes it also worked a button of that panel (the dim
  shade lay under the whole panel). The shade lies over the panel now, with the keyboard left out.
- The alarm "No connection: <driver>" is shown in the language of the system screens as it is now - in the banner, the
  alarm list, the history, the summary and the procedure. It kept the language the runtime started in. (`sys.alarm.latest`
  and a mail still carry the text as it was made.)
- The scanner's `tag`: a scanned code is not written to a tag whose PLC is away (it is said on the screen, as for every
  other write); it was written to the tag and went out with the next connection.
- Two `hml_runtime --check` at the same time: each removed the other's scratch folder when it ended ("cannot open ...
  data.db" in the one still running).
- `build.sh` is executable in git: `./build.sh` after a clone on Linux said "Permission denied".
- README, skill, manual: the examples that did not pass `--check` as written (a Modbus map without `write_ranges`, rows of
  the EtherNet/IP example outside its `write_ranges`, a schedule with a date in the past, colour maps without `default`,
  PINs `1111` / `0000`); `lock_s` is the first lock - each further one in a row is twice as long, up to an hour; the
  manual's alarm page names the words of the demo project as such and the severities the runtime has; the Chinese
  README no longer calls 0.9.0 "the next version"; SECURITY.md says which versions get fixes.
