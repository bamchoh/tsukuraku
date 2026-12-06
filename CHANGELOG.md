# Changelog

What changed from one release to the next, for the people who use Tsukuraku. The newest is on top.
The rules for the numbers are in the README ("Versions").

Each release lists, where there is something to say:
**Changed** - what behaves differently and may need a look at your projects or devices (always read this part);
**Added**; **Fixed**; **Security**.

(For contributors: a change is written into a file in changelog.d/, not here - see changelog.d/README.md.)

## Unreleased

Nothing yet: the entries wait in changelog.d/ until the release.

## 0.10.0 - 2026-12-06

The fifth quality review, run by trying rather than reading: what a running project shows, writes and keeps is right in
more of the cases that happen on a plant floor - a PLC that refuses or goes away while a button is held, an alarm whose
suppress tag has no value, numbers of more than six digits, an export of a large log (it no longer stops the HMI),
the designer's Save and recovery, and who may operate a device after a deploy. **Read "Changed" before you update**:
`--check` finds more (a device does not install a project with problems), several values are shown more exactly, and
a few refusals are new. From this version on, every change is run against the previous release on the same projects
and simulated PLCs (CI), so that what a running project does cannot change without being written here.

**Changed**

- Designer: every box (a dialog, a question, a notice) keeps the keyboard. Tab goes round the box, Enter presses the
  highlighted button - never a red one, and not Deploy, Replace or Convert -, Esc is the box's own Cancel, and no shortcut
  (F1, Ctrl+S, Ctrl+Z, Ctrl+N, Ctrl+O, Ctrl+1..8, Delete, the arrows) acts behind it. A box that comes while another is
  open goes on top; the first one comes back when it is closed. Nothing to do; if you pressed Ctrl+S while a dialog was
  open, close the dialog first.
- Designer: "Load the files" (the project was changed outside) is a red button and no longer the highlighted one; Enter
  keeps the changes made in the designer. "Discard them" in "Restore the unsaved changes?" is red as well.
- Designer: a window whose project has no file yet, and a second window on a project, keep their unsaved work in a copy
  of their own. Such a copy is not offered by a "Restore?" question any more but in the list "Unsaved work that was left
  behind", shown at start when copies exist that no open designer works with. Open the one you want as a new project.
- Designer: a failed Save and a project that cannot be opened are said in a box that stays until it is closed (they were
  messages that disappeared after a few seconds).
- Designer: a project cannot be saved into the root of a drive (`Q:\project.json`): the designer asks for a folder with a
  name there. Use a folder.
- Designer: the screen tab of the start screen is marked with an arrow (it was a dot, like the mark for "not saved"); the
  Save button shows the dot while there are unsaved changes.
- Designer: the tag that "Add tag" makes for the text of a label is a text tag (it was an int), unless the format of the
  label asks for a number (`%d`, `%.1f`).
- Designer: unsaved work is kept in files now (`%APPDATA%/hml_designer/recovery`, Linux `~/.config/hml_designer/recovery`), not
  in the browser storage of the designer. A copy an older version left is still offered once. Nothing to do.
- Designer: a screen file that is empty, missing or not valid JSON no longer stops the project from opening (not valid JSON did)
  and is no longer taken for an empty screen without a word (an empty file was). It opens as an empty screen, the designer says
  so, and Save asks before it writes over that file. Put the file back from a backup and open the project again.
- Designer: Save does not rewrite a file whose content did not change, and keeps the line ends (CR LF) and the UTF-8 mark a
  file had. A project kept in Git no longer shows every screen as changed after one Save. While a Save runs, and after one that
  was stopped, the project folder has `<file>.hmlsave` files and `.hmlsave`: leave them, the designer completes or removes them.
- Designer: the type of a tag made with "Add tag" from the problem list follows its use: a tag that an action sets to
  true / false is made a bool (it was an int).
- Held buttons (`on_press` ON / `on_release` OFF): an OFF that the PLC refuses - a Modbus exception such as 06 "busy", an
  end code of SLMP / FINS, an error of S7, EtherNet/IP or OPC UA - was given up, and the PLC kept the ON. It is kept now
  and asked again after 1, 2, 4, 8 and 16 s, then every 30 s, until the PLC takes it or the tag is written anew; the badge
  says "Release waiting to be sent: <tag> (refused by the device)" all that time. A release whose address the PLC does not
  have is therefore asked every 30 s for ever, with the badge up: correct the address (or the PLC's write protection).
- Alarms: a `suppress_tag` that holds no value of the machine (its address is refused, its driver is away for 3 s or more)
  does not suppress any more - the alarm is raised and counts as "not checked". An alarm that was silently suppressed this
  way comes now: look at the suppress tag's address when an alarm appears that never did.
- Alarms: `sys.alarm.unchecked` also counts the alarms of a driver whose connection is away (it counted only tags a
  connected PLC gives no value for), the badge shows "Alarms not checked: n" for them too, and an `alarm_banner` /
  `alarm_list` with nothing else to show says "Alarms not checked: n" instead of its "No alarms" text. A project that
  compares `sys.alarm.unchecked` with 0 sees it rise while a PLC is away.
- `datetime_input` writes only what was turned. What the widget has no roller for stays as the tag has it: the seconds
  without `"seconds": true` (they were set to 0), and the time of day of a number or text tag shown with `"mode": "date"`
  (it was set to 0:00; a tag that holds a date only, or 0, still gets 0:00). A project that relied on the seconds being
  cleared: give the widget `"seconds": true`, or clear them in a script.
- Exports run beside the screens (quality review 5, #434): `data_log.export`, `alarm_log.export`, `operation_log.export`,
  `system_log.export`, `alarm.export_summary`, the files of `upload.run` and the backup to a USB memory are written by a
  thread of their own. The action returns at once and the file is there a moment later - a script or a schedule that
  used the file right after the call has to wait for `sys.export.busy` to be 0 (new tags: `sys.export.busy`,
  `sys.export.status`, `sys.export.error`). `upload.run` puts a file in line when it is written, so `sys.upload.waiting`
  rises a moment after the call. While a file is written it is named `<name>.part`.
- A `string` tag holds 4096 bytes (UTF-8) at most, whoever writes it - a script, a driver, an initial value. A longer text
  is cut at a whole character and that is said once per tag in the log. A project that kept longer texts in a tag has to
  split them.
- Modbus: an address the unit refuses is said once per item in the log (`reading 'tag' (unit 1, holding:2000): the unit
  refuses: illegal data address (2)`), and once more when it can be read again - not as `exception fc=... code=...` at
  every poll. Who searched the log for `exception fc=` searches for `the unit refuses` now.
- `hml.log` on a device is 10 MB at most: at that size its content moves to `hml.log.1` (replacing the one before) and
  the file starts again.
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
- System > Users: a new PIN is typed twice (PIN and Again); with one entry, or two that differ, nothing is saved and the
  page says why. A PIN of a user who may open the system settings is asked about before it is saved, and the first
  change of the users on a device says, before it is saved, that the device keeps its own list from then on. Nothing
  to do in a project; whoever adds users on the device types the PIN twice now.
- The stale look (a value whose PLC is away) is lighter: the colours go 30 % towards grey (60 %), a text alone is drawn
  at 80 % (50 %), and a text that would read worse than 4.5 : 1 against the fill behind it is put right while the
  widget is stale - white on an orange, blue or red fill becomes dark text on it. A stale widget that is disabled is
  drawn solid. A project that told stale from live by how dark it was: look at its screens once with the PLC away.
- The badge ("No connection", "Not sent" ...) folds by itself after 6 seconds on the system settings and the login
  screen (the symbol in the header stays; on a project's screens it stays open as before), and a tap beside a shorter
  line goes to what is under it.
- `datetime_input`: a number tag that is 0 holds no date (`datetime` and `date` mode). The rollers show the present
  date and time; east of Greenwich they showed 1 January 1970 and widened the years to 1970. A project that used 0 as
  "1970-01-01" on purpose: give the tag another value.
- `table`: only the rows in view are brought up to date every 250 ms; a row that scrolls into view shows its tags then.
- `--check` and the designer's list of problems count the cells of a `table` in the time a screen takes to open: a
  screen with a table at its limits (2000 x 32) is said now. It is built and works as before.
- A number as text is made in one place now, and is never rounded to six digits (it was `%g`): an `int` tag is a whole
  number with every digit (`1000000`, it was `1e+06` on a numeric display), a `float` the shortest text that reads back as
  the same number (`123456.7`, it was `123457`; `1234567.891`, it was `1.23457e+06`), written out in full from 0.000001 up
  to 1e21. That is what a screen shows without a `format` / `decimals`, what MQTT publishes, what a transfer puts into a
  string tag, what the alarm log, the operation log, the CSV exports (they were cut at ten digits) and the System pages
  hold. A float that a script or a `scale` computes and that is shown without a format has all its digits now
  (`33.333333333333336` where `33.3333` was shown; on a screen at most 15 significant digits, so 0.1 + 0.2 is `0.3`): give
  such a display `decimals` or a `format`. A program that reads the MQTT payloads or the CSV files gets more digits, and
  no exponent below 1e21.
- A 32 bit float read from a PLC (REAL of Modbus, S7, SLMP, FINS, EtherNet/IP; Float of OPC UA) is taken as the number
  it stands for: `20.1`, not `20.100000381469727`. The tag, the logs and MQTT hold `20.1`; written back it is the same
  float. A script that compared such a value with the long form sees the short one.
- An input field (`numeric_display` / `text_display` with `input`) that is confirmed with OK without anything typed writes
  nothing and leaves no entry in the operation log. It wrote the text it showed - the rounded value: `1234567` became
  `1234570`, and with `"decimals": 1` a tag of 0.15 became 0.1. A project that used "tap, OK" to send the shown value
  again: type the value, or use a button with `set`.
- A fraction for an `int` tag, a number outside the limits of the tag and what is not a number are refused by every writer
  of a typed or a sent text, in one check: an input field, System > Tags (`12.7` was written as 13), `--set` (the same), a
  scanned code for the scanner's `tag`, a recipe (typed or imported), MQTT, a client of the OPC UA server, a script that
  assigns a text to a number tag (`tag.n = "12.7"` is an error of the script now; `tag.n = 12.7` rounds as before), and
  a transfer from a string tag to an `int` tag (`"12.6"` is "bad value", it was written as 13 - a transfer from a float
  tag still rounds).
- System > Tags: nothing is written while the device of the tag is away - the page says "Not written: no connection to
  the device.", the badge says "Not sent", and the operation log records that it was not written (it said `tag = value`
  in green and recorded a write the PLC never got). The values of such a device are grey in the list. TRUE and FALSE
  are red, as Write is, and stand at the right of the bar.
- `popup` with `"set"`: a tag whose device is away is not written (it changed on the HMI only), as `set` is not.
- `dropdown` / `roller`: a bound value that is none of the options is shown as `? (7)` - 7 was shown as the last option,
  -1 as the first. The roller has that text as one more entry while it lasts; rolling to it writes nothing.
- A colour `map` (`bg_color`, `text_color`, `border_color`, `image_recolor`) without `default`: a value that is not in
  the map gives the widget its own colour back; it kept the colour of the value before. `--check` reports such a map on
  a number or a text tag: give it a `default` (the colour of "unknown").
- Modbus, SLMP, FINS: `"swap_words"` among the settings of a **driver** is not used, as it never was (the designer of
  0.9.1 offered it on the Modbus TCP driver; the runtime read `swap_words` in the rows of the map only). A project that
  has it reads and writes exactly as before. The runtime's log at the start and `--check` (as advice) name it. If every
  32-bit value of the device really has the other word order, use the new `"default_swap_words": true` - in the designer:
  the driver's page shows the old setting as "not used (it never was)" with one click to move it over.
- Drivers: an **address** among the settings that is outside its range - `port`, Modbus `unit_id` (also in a row of the
  map), S7 `rack` / `slot`, EtherNet/IP `slot`, the SLMP and FINS network / station / node numbers - is never made to fit
  any more (0.9.1 cut it to its bits: unit 300 talked to unit 44, port 99999 to port 34463). The driver is not started and
  is shown as a lost connection ("No connection" badge and alarm, its values greyed, its status tag false); the log says
  why, and `--check` reports it as a problem. Correct the number. Modbus TCP takes `unit_id` 0 .. 255 (255 is the usual
  unit of a device addressed by its IP alone), a serial line 0 .. 247.
- Drivers: a **time** outside its range (`poll_ms` below 10, a `timeout_ms`, `keepalive_s`, `reconnect_ms`, `publish_ms`
  beyond its limits) is brought to the nearest allowed value, as every release did - now said in the log at the start and
  as advice of `--check` (not a problem: such a project is still installed). Modbus takes any `timeout_ms` from 1 ms and
  every driver any `poll_ms` from 10 ms, as before.
- Held buttons: the OFF of a held button that the PLC refused is no longer asked for ever regardless of what the PLC
  holds. It ends as soon as the tag is read from the PLC at the value the release wants (by a read made after the
  refusal) - the PLC program reset the bit, another station did - and what changes the bit after that is not undone. No
  release is kept for a press that the PLC did not get (the ON was refused, dropped with the connection, did not fit the
  address, was refused on the screen): it is written once. A row that is written and never read (`"access": "wo"`) is
  asked for as long as it is refused, as before.
- Uploads: the files of one upload are one job - written one after the other and put in line together. If one of them
  cannot be written the whole run fails (`sys.export.error`, the log) and none of its files is sent; before, the others
  were sent without it. A log that the project does not record is still left out with a warning.
- Exports: a job that is not started - the same file is being written already, or 32 jobs are waiting - sets
  `sys.export.error` and says so in `sys.export.status`; it was a line in the log only.
- A whole number beyond 9007199254740992 (2^53) that cannot be held as it is written (`--set big=9007199254740993`, typed
  into a field of an int tag) is refused with the reason; the nearest number was written without a word.
- Deploy: a project that gives somebody **more** on the device than the project it runs is asked about at the device, whatever
  its capability fingerprint: a new user, a higher level, another PIN or card, a lower `system_level`, a higher
  `card_max_level`, a longer `auto_logout_s` (or 0), more `max_failures`, a shorter `lock_s`, `users` removed or switched
  off, `system_access.hold` from `none` to a corner. The question lists the changes in words (never a PIN) and, with users,
  is answered by somebody who may open the system settings. What only takes away is installed as before. A deploy that
  changes a user's PIN or adds a user therefore waits for **Install** at the device once; the same PIN written as
  `pin_hash` with another salt cannot be told from another PIN and is asked about too. "Ask before a project that can do
  more" switches this question off together with the other one.
- The capability fingerprint now covers the `simulation` section and the `sim` drivers (which tags are moved, and how far):
  a device that agreed to a project with simulated values asks once more at the next deploy of it.
- `--capabilities` has a section "Who may operate the device", `--capabilities-json` a key `access` (the users with their
  level, the level of the system settings, how the login is guarded - no PIN, no card number).
- Card login: while a user has a card, codes that are nobody's card are braked - 20 at once, then one every 2 s; what the
  reader reads meanwhile waits its turn (up to 32 codes, more are dropped). A station that scans barcodes faster than that
  for long on the reader that also reads cards will see its scans arrive late: use another reader for the cards, or PINs.
- Remote viewing (VNC): 20 wrong passwords in a row no longer keep everybody out for 5 s. Viewers from other addresses are
  always let in; for a minute a wrong password gets its answer after 10 s instead of 2 s.
- `hml_runtime --check` prints `advice:` lines that are not problems (the check passes, the exit code stays 0): a PIN or a
  card number written in the clear in project.json. The designer lists these as problems of the Users tab. The demo
  projects carry `pin_hash` now (the PINs are the same).
- Driver addresses written as a text are read as 0.9.1 read them again: `"port": "502"`, `"unit_id": "1"` as the number,
  a row `"unit_id": true` as 1 (null, a list or an object: the default) - the driver starts. `--check` advises to write
  the number. A text that is no number (`"port": "abc"`) still keeps the driver from starting. Nothing to do for a project
  that ran on 0.9.1.
- A stale button no longer shows its own colour (a bound `bg_color` either) while its value is old: it is grey until the
  device answers again.
- Designer / `--check`: the driver's own `"swap_words"` (never used) is advice to remove it - that changes nothing. "Use as
  default_swap_words" asks first: it swaps every 32-bit value of the driver after the next deploy, only for a device whose
  values have been wrong all along.

**Added**

- For contributors: the CI compares what a running project does with the previous release (job "Compare with the previous
  release"). The projects of `tests/compare/` (Modbus TCP reads of every data type, units, writes from buttons, held
  buttons across a disconnect and a refusal, a refused address, a device that ignores long requests, an alarm with a
  `suppress_tag`, a data log export, SLMP) run on the release named in `tools/compare/BASELINE` and on the new build
  against fake devices that write down every request; a difference fails the job unless
  `tools/compare/expected/<scenario>.txt` names the changelog entry that says it. See README, "Comparison with the
  previous release".
- Modbus, SLMP, FINS: `"default_swap_words": true` among the settings of the driver is the word order of every 32-bit row
  of its map; a row's own `swap_words` (`true` or `false`) wins. The designer has the setting on all five drivers and the
  column `swap_words` in the Modbus map now. (The designer of 0.9.1 offered "swap words" on the Modbus TCP driver as
  `"swap_words"`, which the runtime read in the rows only: that key stays without effect - see **Changed**.)
- `tools/doc_examples.py` (ctest `doc_examples`): every JSON example of README.md, README.ja.md and the skill is completed
  into a small project and run through `hml_runtime --check`.

**Security**

- A project from an accepted designer could add an administrator with a PIN it knew, lower `system_level` or raise
  `card_max_level`, and was installed without a question: none of this was part of what a device compares. It is compared
  now (see Changed), with the users the device keeps itself: a list edited on the device still replaces the project's, so a
  project cannot add a user there. Every change of who may operate the device by an install - from a designer or a USB
  memory, asked about or not - is written to the operation log and `security.log` (`access widened` / `access changed`).
- The keys that decide this, and the sections of project.json with what each means for the fingerprint, are tables in the
  source (`src/access.cpp`) that `--check` takes its known keys from and a test walks: a key added later has to be placed.
- Remote viewing: pressing Apply on System > Remote from a viewer used freed memory (the viewer's pointer was deleted
  inside its own click). The pointer is kept until LVGL is done with it.
- LVGL: an input device that was deleted stayed "the active one" when its last read had ended early (a screen fading in, the
  device switched off), and the runtime wrote into freed memory at the next "nothing more of this press". Deleting one
  forgets it (a patch applied when LVGL is downloaded: `cmake/lvgl_indev_delete.cmake`).
- Login: a name nobody has and a locked user answered at once, a wrong PIN after the slow hash. All three take the same
  work now.
- Card login: codes could be tried as cards without limit and without a trace. They are braked (see Changed), and the
  operation log and `security.log` say `card login slowed` with how many codes.
- Remote viewing: one attacker with a few addresses could keep every viewer out with wrong passwords (see Changed).
- Wrong PINs and locks that cannot be written to the device's data folder (read-only, full) are said in the log and in
  `security.log`: a restart would give new tries.

**Fixed**

- `sys.export.status` says how the newest export or upload went. After an export that failed, the next one of another
  kind that went well was shown as the old failure ("Operation log: failed ..."). The failure that still stands is
  named after it (`(not written before: Operation log)`), and `sys.export.error` stays 1 until that kind goes well.
- Drivers: a held button whose tag is written to a write-only command row (`"access": "wo"`, e.g. coil 100) and read from
  another row for feedback (e.g. discrete input 100) - the usual command + feedback pair. When the button was released while
  the connection was away, the OFF was not sent when it came back if the feedback read OFF (the PLC had stopped the drive on
  the lost link): the command coil stayed ON. A kept release is now judged "held by the device already" only by a read of
  the address it is written to (same area, address, bit, unit, type, scale and offset), and only for a tag that is read
  nowhere else. A tag that is never read there, or is also read at another address (a feedback row beside a `"wo"` or
  `rw` command row), gets its release sent when the connection is back, as in 0.9.1, and a release the device refuses
  is not kept but said once, as for any write-only row (#434 Y10).
- Designer: while a field that takes its text when it is left was being typed into (the Lua of an event, a tag's initial
  value, tag / list / long text fields), the close button closed the window without asking and the text was gone with its
  copy; Ctrl+O and Ctrl+N skipped the question, and Ctrl+S said "saved" but wrote the old value. Every command that reads
  the project - Save, Save As, Preview, Run, Deploy, What changed, New, Open, Open recent, the close button, the look at
  files changed outside - now takes the field first (#434 D-U1).
- Designer: a Save of several files of which one was held by another program for more than about two seconds (a virus
  scanner, an editor, a sync tool) was taken for "changed by another program" a moment later, and the highlighted answer
  "Load the files" threw the work away for good. The designer now knows that its own Save is half done: it says so in a
  box with "Try again", offers nothing to load, keeps the work and its copy, and the next Save writes the project as it
  is then (#434 D-U2).
- Designer: a key pressed at the box that is shown when a project is opened (F1 and Esc, or Tab and Enter) switched the
  copies of unsaved work off for the rest of the session. A Save question no longer takes the place of the Deploy dialog
  while the deploy goes on with nothing on the screen: the question is on top, and nothing is sent before it is answered
  (#434 D-U3, D-U7).
- Designer: Esc on "Restore?" for a copy left by 0.9.0 or older deleted the copy. "Discard the changes" (New, Open, Open
  recent) took effect before the next step: after Esc in "New project" or Cancel in the Open dialog the changes were still
  on the canvas, not marked, without a copy. They are discarded when the next project is open (#434 D-U4, D-U5).
- Designer: two windows without a saved project shared one copy of unsaved work, and the copy of a second window on a
  project was never offered again. Copies of projects that were moved, renamed or deleted could not be reached and were
  never removed (#434 D-U6, D-U10).
- Designer: saving to the root of a drive wrote the project into the folder the designer was started from. After a first
  Save that failed (a path too long, a folder that cannot be written) Save never asked for a place again (#434 D-U8).
- Designer: without the WebView2 runtime the designer ended at once without a word, and when WebView2 did not answer it
  stayed for ever with a window nobody could see. It says what is missing and what to do in a message box (Japanese or
  English) and ends with exit code 1. Started with a project that cannot be opened, it says so in a box that stays and
  shows an empty project (a click on the palette threw an error) (#434 D-U9).
- Designer: images of a project in a folder with `#` in its name were not drawn. When the page was busy for more than
  1.5 seconds the close button closed without asking; the designer asks now. The reason of a failed Save is given in
  Japanese when the designer is, and a path that is too long is called that. After Save, Undo, Redo the "not saved" mark
  stayed. A copy of unsaved work that cannot be written is said (#434, low findings).
- Designer: a screen written in place in `"screens"` of project.json - a form the README gives - was dropped by the next Save,
  without a word. It is a screen of the designer now, edited like the others and saved back in place; entries of `"screens"`
  that are neither a file nor a screen are kept too (#434 FR2).
- Designer: a crash, a kill or a power cut during Save could leave project.json or a screen file empty or cut. Every file the
  designer writes (project, screens, the project file `.hmlproj`, settings, the copy of unsaved work, records) is written
  beside the old one and takes its place in one step. The files of one Save are a set: a Save that was stopped is completed
  or dropped as a whole when the project is opened next, and the designer says which (#434 FR3).
- Designer: the copy of unsaved work was put off by every change, so somebody who worked without a pause of 1.5 s had none. It
  is written a second after a change and every 3 seconds while changes go on (#434 FR4).
- Designer: what is being typed was not in the copy of unsaved work - Lua code typed for minutes, or any field that takes its
  text when it is left. It is now, and comes back into its field when the copy is restored (#434 FR5).
- Designer: the question about unsaved work showed a date only. It names the project file and the project; a copy that was
  made on other files than the ones at that path (saved again since, another project there) is not put over them but can be
  opened as a new project; Esc on the question keeps the copy for the next time (it threw it away); a damaged copy is not
  put into the designer (#434 FR13, FR22).
- Designer: Save wrote over a file that another program had changed a moment before (the designer looked every 3 seconds
  only). It looks at the files when it saves, and asks (#434 FR13).
- Designer: a project opened in two designer windows: the second one says so (#434 FR22).
- Designer: a whole number of more than about 15 digits in a project file is read rounded and written rounded by a Save
  (9007199254740993 becomes ...992). That is as before, but the designer names these numbers when the project is opened
  (#434 FR22).
- Designer: a very large number typed into the division lines of a chart (`hdiv`, `vdiv`) made the designer stand still. The
  canvas draws at most 255, as the runtime does.
- Held buttons: "Apply" on System > Driver threw away the OFF that was waiting for a PLC that is away (or refuses it): the
  badge went, and the PLC kept the ON after it was back. The waiting release goes to the new driver of its tag now and is
  sent first.
- Held buttons: a release was written at the reconnect also when its press had been refused for want of a connection (a 0
  for a 1 the PLC never got). Nothing is kept for such a press now.
- Alarms: with `"comm_alarm": false` and the badge folded or off, the banner and the list said "No alarms" while the PLC
  was away and nothing could be checked.
- `datetime_input`: a touch on a roller that did not turn it wrote the tag (and cut off its seconds or its time of day), and
  a turn was written to the tag while its PLC was away, where every other widget is refused. Neither writes now; the second
  is said on the screen ("Not sent: <tag> (no connection)").
- A CSV export of the data log from a screen, and the nightly `upload.run`, froze the HMI: a data log at its default
  size (a million rows) for 15 s with 1.2 GB of memory, 120 000 rows of 300 tags for 145 s with 6.9 GB - nothing was
  drawn, no touch, no alarm, no script, no write to a PLC meanwhile. The rows are read one by one from a snapshot of the
  database and written as they come: the longest pass of the main loop during the export is a few milliseconds, the memory
  stays where it was. A stop of the runtime while a file is written leaves no half file (#434 PCP1).
- A log with much to remove at the start (`max_rows` lowered, a device that was off for longer than `retention_days`:
  37 s before the first screen for 11 million rows) is trimmed while the HMI runs, a few thousand rows at a time; the
  hourly trimming does not hold the database for its whole length either (#434 P7).
- A log database damaged inside was not noticed: an export said "0 rows exported" and ended with 0. A read that fails is
  an error now (the log, `sys.export.status`, exit code 5 of `--export-*`), the file is checked after every start beside
  the HMI and set aside as `<name>.db.damaged-<time>` like one that is no database at all, and a new one records (#434 FR8).
- A PLC that refused mapped addresses filled the log (145 MB a day in `hml.log`, which had no upper bound) and pushed
  everything else out of the system log in 83 minutes (#434 FR7).
- An alarm that nobody had acknowledged was gone after a restart when more than 16 `suppressed` rows followed its raise
  (its condition came and went while the machine was stopped); a shelving was forgotten the same way. The state is
  restored from the rows that decide it, however many follow (#434 FR6).
- Many alarms changing in one pass stalled the HMI: 4000 alarms on one trip bit for a second, 10 000 for six, at every
  raise and every clear. The alarms are counted once per pass (4000: 31 ms, 10 000: 87 ms) (#434 PCP2).
- A long text without a space froze the HMI when a label showed it (30 000 characters 0.6 s, 100 000 6 s, 300 000 a
  minute): LVGL walked the rest of the word for every line. It stops at the letter that does not fit (#434 FR9).
- Schedules: a `catch_up` schedule whose last run was written while the clock was ahead caught nothing up until the
  clock had passed that time. A last run that is still to come is counted from now (#434 FR20).
- README: `examples/plc_check` of a release is a folder of four projects (one for each PLC driver), not a project (#434 PCP9).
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
- Login: "Locked. Try again in 60 s." did not count, stayed after the lock was over, and was shown only after a PIN
  and OK. The login screen says the lock as soon as the locked user is chosen, counts the real time down (a lock in a
  row is twice as long, up to an hour), shows the keys as not usable and ends by itself. "1 more try", not "1 more tries".
- System > Tags: a stale value was a grey of 3.3 : 1 (2.1 : 1 on the chosen row); now 7 : 1 (4.6 : 1).
- `table`: a table of many columns took 15 times as long to open as its cells are more (2000 x 32 texts: 5.9 s, now
  0.5 s), and a pass in which all its tags changed took 0.7 s (now 5 ms).
- Modbus: a round of reading that takes longer than `poll_ms` is said in the log, once, with the numbers.
- Designer: every page and every table was drawn again at every refresh. Only the page that is open is drawn, a table of
  more than 200 rows holds the rows in view, and the problems are counted a moment after a change instead of at every
  key. With 2010 tags a refresh takes 22 ms (628 ms), Save 0.16 s (6.4 s), the designer 440 MB (1734 MB); with 10 030
  tags a refresh takes 46 ms and the designer 496 MB (the review: 2.3 s, 6.4 GB).
- Tests: no test depends on the ones before it any more (the language of the system screens, a font file, a user on
  the login screen stayed set), nor on the time zone of the machine; the CI runs the small tests once more in a
  random order, west of Greenwich (`ctest -L random`, the seed is printed).
- `--check` said "the project has no alarms" for an `alarm_banner` / `alarm_list` with `"alarms": {}`, which is enough
  for the runtime's own "No connection" alarms.
- Opening the number pad wrote a "Deprecated" warning of LVGL to the log every time.
- The trend showed a value of a million or more at three digits (`1.23e+06`), the cells of a log view at six.
- `upload.run` of an upload with more than 33 logs lost the files after the 33rd (the alarm, operation and system logs
  of an upload that lists them last) without any sign.
- "Acknowledge all" with thousands of unacknowledged alarms held the HMI still (2.1 s at 10 000 alarms): the alarms
  are walked once and counted once now.
- Modbus: `"swap_words": true` in a row of a 16-bit type read 0; a 16-bit row has no word order.
- An export that was cut off by a power failure left its `.part` file for ever: the ones the runtime named itself
  (`data-<group>-...`, `alarm-log-...`, `alarm-summary-...`, `operation-log-...`, `system-log-...`) are removed at the next start.
- A damaged log file was never set aside on Windows while exports kept coming: an export does not open a file that waits
  to be set aside.
- A stop of the runtime waited for an export inside one long step of the database, and for the alarm summary.
- The tests run under AddressSanitizer (they stopped at the first use of a deleted input device).
- Touch filter (`display.touch`): readings at the ends of the number range - a broken panel - overflowed the arithmetic
  (undefined behaviour; the log said the readings wandered "-2 px", and with `smooth` the average was wrong where `long`
  has 32 bits: Windows, a 32 bit Raspberry Pi OS). Found by the new sanitizer job of the CI.
- A held button's release (`on_release`) for a row that is never read (`"access": "wo"`) that the device refuses is not
  asked again (as in 0.9.1): asked again it switched off what another station had switched on. It is said once in the log
  and as "Not sent: <tag> (refused by the device)".
- A release kept while the connection was away is sent when the device is back only after the device was read once: if it
  holds the release's value by then (its program or another station reset it), the release is over and not sent.
- `sys.export.error`: a failed export or upload stays an error until a job of the same kind ("Upload a", "Data log fast")
  ends well; another job that goes well in the same run hid it. The status keeps naming the failure. The log no longer asks
  "(is it switched on?)" for a log whose file could not be written.
- A stale button whose text is a PLC value is drawn plainly stale: one dark grey with a light edge and white text (8.4 : 1),
  its fill too (it stayed as live and its text read 2.9 .. 3.6 : 1, dark text on the theme blue looked live). A colour that
  changes while a widget is stale (`bind.bg_color` of a local tag) makes its texts be looked at again at once (1.27 : 1).
- A driver that is not started because an address is out of range says so on the badge and on its System > Driver page
  ("Not started: unit_id 300 is out of range (0 .. 255)") instead of looking like a cable fault.
- Designer: a problem of a row far down a long table (a tag, a row of a driver's map) goes to that row; a long map on a
  driver's page draws the rows it is scrolled to, and a change in a row no longer jumps to the top of the page.

## 0.9.1 - 2026-12-05

**If you run 0.9.0 with a `textarea` bound to a tag of a PLC, take this version**: 0.9.0 ended the HMI when the connection
to that PLC was away.

**Fixed**

- **The HMI ended (stack overflow) on a screen with a `textarea` bound to a tag when the connection to the tag's PLC was
  away** - new in 0.9.0. A `textarea` with a `level` and a bind ended it for a user below the level, also in `--check`
  (0.8.0 too). Showing the tag in the field was taken for an entry, which was refused, which showed the tag again.
- Safety: a `textarea` bound to a number tag of a PLC wrote the text it showed back to the PLC, by itself: 1234.5678
  became 1234.57 (or what the `format` left of it), again at every read. Showing a value writes nothing now.

## 0.9.0 - 2026-12-05

What the fourth quality review found, on security and safety first: a project, a script or a network peer reaches less of
the device, a write that did not reach the PLC is said on the screen, a held button is released when its connection or its
screen goes, and nothing is shown as a current value that is not. The "No connection" badge can be put away, the keyboard
closes with a press beside it, and a screen of 10 000 widgets opens in about a second on a Raspberry Pi 4.
**Read "Changed": several defaults are stricter.**

**Changed**

- The "No connection" badge (and "No value", "Alarms not checked", "Not sent", "Release waiting to be sent") can be put
  away: a tap on it folds all of it to a small ⚠ symbol in the same corner (with the number of problems when there are
  several), a tap on the symbol opens it again. It lay over the Apply button and the clock of the system settings and
  over the title of the login screen, with no way to move it. It is never gone while the problem lasts: folded, it
  opens again by itself when something new goes wrong (another driver lost, a write not sent, a connection lost again
  after it came back) and after 10 minutes - `"comm_warning_reopen_min"` in project.json changes the time (0 = only
  when something new goes wrong; the designer has the field under Project). The badge takes the tap now: a button of
  a project under the top right corner is not pressed through it any more - move such a button, or fold the badge.
- On the system settings pages and the login screen the badge has a place of its own in the header: the symbol,
  between the title and the clock (beside the title on the login screen), where it covers nothing. The text opens under
  the header with a tap on the symbol, or by itself when something new goes wrong while such a screen is shown. The
  titles of the system pages have 52 px less room for that (56 px on a display of 600 px or more).
- No double message: while an `alarm_banner` on the screen shows the "No connection" alarm of a driver, the badge does
  not say the same sentence beside it - only the symbol is shown (a tap shows the text). With another alarm in the
  banner, or on a screen without one, the badge is open as before.
- The badge is a line for each kind of problem, each as wide as its text and at most 60 % of the width of the display
  (a longer text takes a second line and is cut with "..." after that): a long text had as many lines as it needed
  before. Several drivers are "No connection: a, b (+2)";
  `sys.comm.drivers` still has all the names.
- The tags of **every** system settings page (`sys.<page>.<key>`) are written only by a person on the system settings
  screens - not only those of Deploy, Keys, Remote, Users and Storage. **A project that wrote them no longer can**: a
  screen of its own with fields or switches bound to `sys.network.*`, `sys.driver_<name>.*`, `sys.mail.*`,
  `sys.upload.*`, `sys.display.*`, `sys.schedule.*`, `sys.monitor.*`, `sys.device.*` ..., an action `set` / `toggle` /
  `inc` / `dec` on one, a script, a schedule. The write is refused (the tag keeps its value; a line in the system log
  and the operation log), and `--check` and the designer's problem list name the actions and input widgets that would
  write one. What to do: open the page with `{ "action": "system" }` and let the person enter it there (a button with
  `system.apply` / `system.do` still works for a person's touch and uses what the page holds). Reading these tags - a
  label that shows `sys.network.ip` - is unchanged. `sys.sound.mute` and `sys.sound.volume` stay writable by a project
  (a mute button, a volume control).
- Keyboard: while the on-screen keyboard (letters or number pad) is open, nothing else on the screen can be pressed. The
  rest of the screen is drawn slightly dark, and a press beside the keyboard closes it as its "Close" key does - what was
  typed is discarded (a red note says so), only "OK" writes - without reaching the widget under the finger: neither the
  press nor its release, so the tap that closes never works a "Run", a "Stop" or a button that is ON while held. Pressing
  another input field still moves the input to that field. The same in a popup (also beside its box), on the system
  settings pages and for the field a `recipe_table` opens for a value. Before, every button stayed live while the
  keyboard was open. A screen that relies on that - a "Send" or "Apply" button pressed while a value is being typed, a
  list scrolled with the keyboard open - now needs two presses, and the first one discards the value: confirm with "OK"
  on the keyboard (an `on_ready` on the field does what should follow), then press the button.
- `tools/designer/test/shot.ps1` is removed: it copied the desktop, which can show other windows. Check the designer through CDP
  (`tools/designer/test/cdp.py`) and device screens with `hml_runtime --check --render`.
- Alarm flood: the alarm management numbers (the "in a flood" share of `alarm_summary`) count a 10-minute stretch with
  `flood_count` alarms or more, as the runtime does (they counted only more than `flood_count`). README and the designer's
  hint say the same now.
- `--capabilities` counts only the values a driver really writes: Modbus input registers and discrete inputs and SLMP bits
  of a word are not "can write" any more. The fingerprint of such a project changes once, so a device asks once again.
- Raspberry Pi: the boot splash (`hml-splash.service`) runs as the user of the service, not as root: it starts the runtime,
  a file a deploy can replace. `hml.log` is opened by the user (systemd opened it as root, in a folder the user can write),
  and the password-free `sudo` covers the two `nmcli` commands of System > Network only, not `nmcli` with any arguments.
  Run `sudo ./tools/rpi/install_service.sh` again in the runtime's folder: it renews the service, and the boot splash and
  the sudoers file where they are installed. Until then a device keeps what it has.
- A write of the HMI side (an action, a widget, a script, a schedule, a recipe, a command over MQTT or OPC UA) is sent to the
  PLC also when the tag holds that value already. Before, `set` 1 to a bit the PLC program had cleared was not sent until the
  HMI had read the 0. A script that writes the same value on every tick now sends it on every tick: write only when needed if
  that is too much for the PLC. Transfers between devices still send changes only.
- A button's `set` / `toggle` / `inc` / `dec` for a tag whose driver has no connection is refused: the tag keeps its value
  and the screen says "Not sent". Before, the tag took the new value on the HMI and nothing was sent. A project whose logic
  relied on the tag changing without the PLC should use a tag that is not mapped to a driver.
- Nothing is written to a PLC before it was read completely for the first time (a `startup` script, `--set`, a schedule that
  catches up). It was sent or not, depending on how fast the PLC answered. Write such values from a script with an `interval`
  or `tag` trigger, after the driver's `status_tag` is true.
- `on_release` of a button that is disabled, hidden or removed while it is held runs at once (only its `set`, `toggle`,
  `inc`, `dec` and `script` actions), not when the finger is lifted - and not a second time then.
- A number field (`"input": true`, a `textarea` bound to a tag) on a whole-number (`int`) tag does not round a typed
  fraction any more: 12.7 was written as 13. Nothing is written and a red note says "Not written: whole numbers only"
  (a field with `scale` is judged in the units of the tag: 12.7 on a field that shows tenths is 127 and is written). Make
  the tag `float` where fractions are meant.
- `datetime_input` on a number tag with `min` / `max`: a date or time outside them is not written as the nearest limit
  any more. The rollers show the tag again and a red note shows the range ("Not written: out of range  06:00 - 18:00").
- The device names of Windows are no names of a project's files or folders, on any system: `con.json`, `nul.txt`,
  `aux/x.png`, `COM1`, `LPT1` (CON, PRN, AUX, NUL, COM0-9, LPT0-9, in any case of letters, whatever follows the first
  dot). Such a screen file, font, script, image or sound is not read, a project file (`.hmlproj`) that contains one is
  refused, and the designer does not save or show one. A project made on Linux with such a name: rename the file.
- Designer: a `designer.crt` / `designer.key` in `keys/` next to the program is never taken over (it was, when the
  designer had no identity yet - versions up to 0.3.1 kept it there). The designer makes its own identity in the
  settings folder; the deploy dialog and the deploy log say that the keys next to the program are not used. To go on
  with an identity of 0.3.1 or earlier, close the designer and copy the two files into `%APPDATA%\hml_designer\keys`
  yourself - else the devices ask once more whether to accept this designer.
- Remote viewing (VNC) is opened only by what was set **on this device**: `"remote"` in a `project.local.json` that the
  device did not write itself - the file came with a project folder (a zip, a git clone) or was edited by hand - is not
  used any more. What to do: a device that had remote viewing before keeps it at the first start of this version when
  its project is in `projects/` next to the runtime and its `keys/` folder is there (a deployed device that a designer
  was accepted on, or that has a `security.log`). Anywhere else - a project folder run on a PC, a hand-written file, a
  device without that folder - set the password again at System > Remote. The log, `--check` and `--capabilities` say when such
  a file is there.
- A device that starts in full screen (the choice kept at System > Display, or `--fullscreen`) and has `users`: `F11`
  (to a window) and `Esc` (quit) work only for a user who may open the system settings (`users.system_level`). Log in
  first, or use System > Display. Without `users`, and when started in a window, nothing changes.
- `user.key` and `user.select` (the keys of the built-in login screen) are refused when a schedule, the scanner's
  `on_scan` or a button of a project screen calls them, as they already were from a script. A project that built its
  own keypad on them: open the built-in login screen with `{ "action": "login" }`.
- `max_rows` of a log (`alarms`, `data_log`, `operation_log`, `system_log`) from 1 to 999 is raised to 1000, and
  `--check` reports it. `0` (no limit) is unchanged.
- A screen with more than 10 000 widgets is not built, and `--check` reports it, as it reports a project with more than
  100 000. Nothing a person draws comes near (the "extreme" stress project has 150 on each of 60 screens).
- The designer does not take over a `known_devices.json` found in `keys/` next to the program any more (only the
  identity `designer.crt` / `designer.key`, as before): a device that was listed only there is shown with its
  fingerprint and asked about again at the next deploy.
- A `pin_hash` written by the designer or the device now reads `pbkdf2-sha256$20000$<salt>$<hash>`. The older form
  (`<salt>$<sha256>`) still logs in; a tool of your own that wrote `pin_hash` should write the new form (or `"pin"`).
- Raspberry Pi: the password-free `sudo` of the runtime's user no longer names `nmcli`. System > Network > Apply asks a small
  program of root's, `/usr/local/sbin/hml-net` (`tools/rpi/hml-net`), which takes exactly the connection, the method, the
  address, the gateway and the DNS servers, checks each and runs the two `nmcli` commands itself. The rule on `nmcli` let any
  further setting follow the DNS servers (`... ipv4.dns 192.168.0.1 connection.autoconnect no`), and `nmcli connection up
  <name> ifname ...`. **Update the runtime and run `sudo ./tools/rpi/install_service.sh` again in the runtime's folder, both**:
  it installs the helper and the new rule (and removes `/etc/sudoers.d/hml-reboot` of older versions). A new runtime with the
  rule of before still applies the network; a runtime of before with the new rule does not (it says to run the script).
- Alarms: every driver with a connection (Modbus, SLMP, FINS, S7, EtherNet/IP, MQTT, the OPC UA client) now has an alarm of
  its own, "No connection: <driver name>" (`comm.<driver name>`, critical), in every project that has `alarms`: raised after
  5 s without a connection, cleared 5 s after it is back, in the alarm list, the banner, the history, the sound and the mail
  like any alarm. Loss of communication was a badge only, which `"comm_warning": false` takes away. A project that already
  raises its own alarm from `status_tag` gets a second one: remove its own, or put `"comm_alarm": false` on the driver
  (`"comm_alarm": { "severity": ..., "message": ..., "delay_ms": ... }` changes it). Mail rules by severity will send
  it. `--check` and the designer say when neither the badge nor the alarm is there.
- System > Tags: a value outside the limits of the tag is not written any more (it was written as the nearest limit, and
  said afterwards). The same for `--set tag=value`, for a code the scanner writes into a number tag (a code that is no
  number wrote 0), and for a text field bound with `bind.text` to a number tag. Type a value inside the limits.
- Recipes: a value with a fraction for a whole-number (`int`) tag is refused when the recipe is saved, imported or written
  (12.7 was written, and saved, as 13). Correct such values in `recipes` of project.json.
- MQTT: a retained message on a subscribed topic is ignored (a warning in the log, once per topic). The broker hands a retained
  message out again at every connect, so an old command was written to the PLC after every reconnect and every restart.
  What to do: publish commands without the retain flag. For a topic that holds a state to restore (a set point), write
  `"accept_retained": true` on that `subscribe` entry, or on the driver for all of them.
- OPC UA server: with `"security": "none"` clients can only read; a write is refused (`BadNotWritable`). Anybody on the network
  could change the tags, and through them the PLC. What to do: use security (the default) for clients that write; or, on a
  closed network, write `"allow_insecure_write": true` - `--check`, the designer's problem list and the list of what a project
  can do then say it. The fingerprint of a project with `"security": "none"` changes once, so a device asks once again.
- OPC UA server: a value outside the `min` / `max` of the tag is refused with `BadOutOfRange` (it was limited to the range and
  answered `Good`, so the client thought its value was taken).
- VNC: a button held by a viewer is released when nothing comes from the viewer for 3 seconds (a tablet out of WiFi range, a
  frozen viewer) or the connection ends. While a button is held the server sends a small update every second, which a viewer
  answers by asking for the next one; a viewer that never asks for updates cannot hold a button longer than 3 seconds.
- VNC: a password shorter than 6 characters written into `project.local.json` by hand is not used (as on System > Remote): only
  the device itself can connect until a longer one is set.
- Direct deploy: one accepted designer is served at a time. A second one is told "the device is busy with another designer"
  at once (it waited without a word, up to 5 minutes); a second new designer is told that the operator is being asked about another.
- Files named with an absolute path or `..` are not used any more: a font, a splash picture or a screen file outside the
  project folder, `ca_file` / `cert_file` / `key_file` / `server_cert` / `client_certs` of a driver, `ca_file` of mail and
  uploads. Copy the file into the project folder (for example `certs/`) and name it from `project.json`; `--check` lists
  each such name. A driver, the mail or an upload whose certificate is refused does not start, so that it never trusts
  another CA than the one meant. `key_management.file` outside the project falls back to `~/.ssh/authorized_keys`.
- `system_log.export` with a destination outside the project folder and USB drives is refused (as the other exports).
- Exported CSV files: texts that begin with `=` `+` `-` `@` now start with `'`. A program that reads these files back
  has to take that character off.
- The fingerprint of what a project can do (`--capabilities`, the question on the device when a project arrives) covers
  more: every script an action carries (a button, a schedule's `do`, the scanner's `on_scan`, also written `"Script"`),
  and all the settings of what writes, sends, listens or runs by itself (every driver with its unit, topics and node ids,
  schedules, transfers, mail, uploads, remote viewing, the limits of the tags a driver speaks of). **A project that has
  any of these gets a new fingerprint once: a device asks once again when it arrives, and the designer asks once again
  whether you trust it.** From then on a change of a poll time, a topic or a limit asks again too.
- Modbus honours `write_ranges` (`["holding:100-199", "coil:0-15"]`), as SLMP, FINS, S7 and EtherNet/IP do: with it, only
  those registers and coils are written, by a tag or from the Addresses page; a list without a valid range allows
  nothing; a write of a tag outside them is said on the screen ("Not sent: <tag> (not in write_ranges)"). It was accepted and ignored before - **a project that has `write_ranges` on a Modbus driver in another form
  writes nothing now until it is written this way.** `--check` and the designer's problem list say "no write_ranges" for
  a Modbus driver with coils or holding registers that are not `ro`: add the ranges (the demo projects have them now).
- Scripts: `setmetatable` refuses a metatable with `__gc` (finalizers ran where the time limit could not stop them), and
  `string.find` / `match` / `gmatch` / `gsub` take a text of up to 1 MB and a pattern of up to 1024 bytes. A script that
  used a longer text has to cut it into pieces.
- A script file whose name Windows would take for another one (`"s.lua."`, `"s.lua "`, an 8.3 name like `"SCRIPT~1.LUA"`)
  is not run: write the real name.
- Number and text fields with `"input": true` (`numeric_display`, `text_display` ...): **only OK / Enter writes the value**.
  The focus leaving the field (a touch on anything else) wrote it too - a half-typed number went to the PLC, and that touch
  acted as well. Leaving now discards what was typed, with a red note "Not written: confirm with OK". Tell operators to
  confirm with OK; a screen whose workflow relied on "type, then press a button" needs the OK in between.
- Recipes: "written and checked" is said only for values the driver has read from the PLC after the write. With the
  connection lost in the middle of a download it was said for a recipe of which two of five values had arrived; now the
  status is "NOT checked: connection lost" with the items, and when the PLC is back it names the values that did not
  arrive. `sys.recipe.<book>.written` is set when the check has succeeded (empty while it runs and when it fails), for
  recipes of PLC tags with `verify_ms`: a screen or script that reads it right after `recipe.write` must wait for it.
  New key `not_checked` in `recipes.messages`.
- S7 and EtherNet/IP: a value that does not fit its address is not written (as Modbus, FINS and SLMP did). S7 wrote what
  was left after wrap-around (40000 into an INT arrived as -25536, 300 into a BYTE as 44), EtherNet/IP limited it to the
  range without a word. A text longer than its address (S7, FINS, SLMP, Logix STRING) is not written either - it was cut.
  The log says by how much, and the badge names the tag ("Not sent: speed (does not fit the address)"). Give such tags
  `min` / `max` so that the value cannot be entered at all.
- Alarm banner and `sys.alarm.latest`: the most severe alarm first, then an unacknowledged one, then the newest. It was
  the newest unacknowledged one whatever its severity: a warning took the place of a critical alarm.
- Text that is not a whole number is no number: `Value::parse` and everything on it (the System monitor page, recipe
  values typed or imported, MQTT payloads, `--set`) took the part it understood ("1.2.3" was 1.2, "12abc" was 12).
- `--check` says when a screen would take a Raspberry Pi 4 more than about 2 s to open ("the screen has 5200 widgets,
  4500 of them data displays, text fields or meters: a Raspberry Pi 4 needs about 2.3 s to open it"): about 0.1 ms for
  a label, a bar, an LED or a button, 0.5 ms for a data display, a text field or a meter. The screen is built and
  works; split it, or accept the time. The limit of 10 000 widgets on a screen stays (a Raspberry Pi 4 opens 9900
  labels in 1.1 - 1.4 s).

**Added**

- Designer: the list of problems says, as `--check` does, when a screen would take a Raspberry Pi 4 more than about
  2 s to open ("the screen has 5200 widgets, 4500 of them data displays, text fields or meters: a Raspberry Pi 4 needs
  about 2.3 s to open it"), and when a screen has more than 10 000 widgets (the device does not build it). A click
  goes to the screen. The screen works; split it, or accept the time. The designer and the runtime count with the
  same numbers (`openCost` in `schema.js`, which `src/check_schema.inc` carries to `--check`).
- Designer: a trend or a bar chart makes its data log group from its properties. Enter the tags and press "New log group
  for these tags": a group that records them every second is made, the data log is switched on and the widget is set to the
  group. A tag the group does not record yet is added with the same button. It took 8 to 10 steps through the Logs tab.
- Designer: the `set` of a popup action (values written to tags before the popup opens) is edited as a line per tag - the
  tag, from the list of tags, and its value - instead of only in the JSON. The value is taken as the tag takes it (true / false,
  a number, a text); a renamed tag is renamed there too, and an unknown one is in the list of problems.
- Skill: the device's health tags (`sys.health.*`), `display.max_fps` / `display.draw_share` for a screen that is heavy to draw,
  and `--check --time` to render with a fixed clock.
- Tests: suites for every quality characteristic of ISO/IEC 25010, also compatibility, maintainability, portability and safety
  (`hml_tests -ts=safety`). README (en / ja) is checked to stay line-parallel (`tools/readme_parallel.js`, CI).
- The runtime window remembers where it was moved to (project.local.json `"window": { "x", "y" }`) and opens there again,
  on a display that is there. Full screen goes to the display the window is on: move the window to the other monitor and
  press F11 (kept as well).

**Security**

- A script (or an action, a binding of a project screen, a schedule, a transfer, a recipe, a client of the OPC UA
  server, an MQTT message) could fill the fields of the system settings pages that were left open in the last fix -
  Network, Display, the Driver pages, Mail, Uploads, Transfers, Schedule, Tags, Addresses: another PLC's address on a
  Driver page, another recipient on the Mail page, another server on the Upload page - and a person who pressed Apply
  applied the script's values. It could also write a page's status line (`sys.<page>.status`) and show "Saved." where
  nothing was. Every tag of every page is closed now, the status lines and `sys.mail.waiting` / `sys.mail.error` /
  `sys.upload.waiting` / `sys.upload.error` included, and a page added later is closed without anybody listing it; only
  the tags on a short allow-list (`sys.sound.mute`, `sys.sound.volume`) stay open. The actions of a project that run
  while a page works (a schedule, a scan) do not get the page's right to write either.
- Designer: the window stays on the designer's own page. A web page that got into the window - through a link, or a file
  dropped where the designer takes no drop - could use the designer's functions: write files, start programs, deploy. A
  navigation to any other document is cancelled now, no second window opens, a drop outside the canvas and the tree does
  nothing, the page loads and runs nothing but its own files (a Content-Security-Policy), and the functions answer the
  designer's page only.
- Designer: a picture (`src`, `bg_image`) with `..`, a drive or a share in its path is not loaded on the canvas - as on the
  device, where it was never shown. A project from somebody else could make the designer read any picture of the PC, or ask
  a share for one.
- Designer: "What changed" hides a password, PIN or token also where it sits inside a setting of a driver, a tag or an alarm,
  not only at the top of it.
- Designer: the folder on the target of a deploy over SSH takes no `..`; the command line of the programs the designer starts
  (the runtime, ssh, git) is quoted as Windows reads it back, also for a folder whose name ends with `\`.
- Build: every source the build downloads (LVGL, SDL, Lua, SQLite, miniz, Mbed TLS, open62541, nlohmann/json, webview, the
  WebView2 headers, doctest) is checked against its SHA-256. The GitHub Actions of the workflows are named by their commit;
  the workflows have read-only rights, and the release is signed in a job of its own that runs GitHub's own actions only.
- Packages: `licenses/` has the licences of the fonts compiled into LVGL (Montserrat, Font Awesome) and the notices of what
  open62541 brings along.
- Designer: whoever could write the folder of the program - or packed the zip it came in - could put a key pair into
  `keys/` there; a designer without an identity took it for its own, and the planter, who knows the private key, could
  then act as this designer towards every device that accepted it. Nothing next to the program is used any more.
- `con.json`, `nul.txt`, `aux/x.png` and the like passed the check of the names of a project's files: on Windows they
  are devices (a read of `aux` waits for a serial port, a write to `nul` is lost). Refused by the runtime, `--check`,
  the project file and the designer, with one list of names the runtime and the designer are both tested with.
- PINs and card numbers were kept as one SHA-256 of salt and PIN: whoever got the file tried all PINs in a moment. They
  are kept with PBKDF2-HMAC-SHA256 now (20 000 rounds: about 20 ms on a PC, about 0.1 s on a Raspberry Pi 4). A user
  with a hash in the older form logs in as before; the device writes its own list (`project.local.json`) anew at that
  login, and the designer's Users tab asks for a PIN in the older form to be typed again.
- Wrong PINs in a row and a running lock were forgotten at a restart or a reload - five new tries each time. They are
  kept in the device's keys folder now (`login_locks.json`), not in the project.
- A schedule, the scanner's `on_scan` or a button of a project screen could type PINs on the login screen
  (`user.key`, `user.select`) - try them, or lock every user out. Only a person on the login screen presses its keys.
- A project folder that shipped its own `project.local.json` opened VNC on the PC or device that ran it, with its
  author's password (see Changed). `hml_runtime --capabilities`, the designer's question before a project is started
  and `--check` name such a file and what else it sets.
- On a device in full screen, `F11` and then `Esc` ended the HMI for anybody with a keyboard (see Changed).
- `"max_rows": 1` for the operation log left no trail of who did what (see Changed).
- The lines a project may cause in `security.log` were counted for each run of the runtime: a project that made it
  start again and again got them anew and could push the history out. The budget is kept next to the log now
  (`security.state`): 10 lines an hour and 100 in 30 days, however often the runtime starts.
- A `known_devices.json` put next to the designer (by whoever may write that folder, or whoever packed the zip) made
  the designer send projects to that device without asking (see Changed).
- Windows: `deploy.json` (who may send projects and runtimes to the device) and the files the device keeps about itself
  took the access rights of their folder. Only the user the runtime runs as, and the system, may read or change them
  now, as `device.key`.
- A runtime sent over SSH from the designer ("send runtime") was put in place with one `mv`: one built for another kind of
  device, or a damaged one, left the device without a runtime that starts. It is started once on the target (`--help`) before
  anything is changed - a runtime that does not start changes nothing, not even the project -, the one in use stays as
  `hml_runtime.prev`, and the new one is on trial (`hml_runtime.trial`): on a Raspberry Pi with the service, a runtime that
  does not start 3 times is replaced by the one before again. The same as a direct deploy does, with the same files.
- MQTT: one message of 64 KB, nested thousands of levels deep, ended the runtime (stack overflow). JSON from outside the device
  (MQTT messages, the device's own settings and recipe files, the mail queue, deploy settings, projects in an archive, the answer
  of a device to the designer) is now limited in length and in nesting before it is parsed; MQTT messages to 32 levels.
- Direct deploy: a connection that said nothing, or sent a byte now and then, kept every designer out, and a few such connections
  opened again and again did so without end. Each connection is served on its own; one that has not sent its first byte within
  3 seconds is closed, and of those that have not shown an accepted certificate only a few are kept (the oldest goes).
- Direct deploy: while the device waited for its operator it did not notice that the designer had left, and kept the next one
  out for up to 5 minutes. It notices now: the question goes away and the next designer is served.
- VNC: wrong passwords are counted per address. Five wrong passwords from anywhere kept everybody out for 30 seconds, again and
  again; now only the address they came from waits (after 20 in a row from anywhere, everybody waits 5 seconds).
- VNC: TCP keep-alive on the viewer's connection, so that a viewer that is gone without closing is noticed.
- A file a project names is inside its folder - one rule for all of them. `font.file`, `display.splash` and the files in
  `screens` took an absolute path, `..` or the name of a share of another PC as it was written: opening a project had any
  file of the PC read, and on Windows a share name made the PC log in there with the user's account. The certificates and
  keys of MQTT and OPC UA, `ca_file` of mail and uploads and `key_management.file` follow the same rule now, and `--check`
  no longer looks outside the project for any of them.
- `system_log.export` took any path: a script could write lines of its choosing over any file the runtime may write. It
  goes where the other exports go - a `.csv` inside the project folder or on a USB drive -, a refusal is noted in
  `security.log`, and `--check` does not run it.
- CSV files: a cell that begins with `=` `+` `-` `@` (a tab, a carriage return) gets a `'` in front in every export - the
  data log (also the names of tags in its first row), the alarm log, the operation log, the system log - as the alarm
  summary and the recipes did already. A spreadsheet ran such a cell as a formula. Numbers stay numbers.
- A project file nested thousands of levels deep ended `--check`, the designer's check and the runtime (stack overflow).
  JSON files of a project are read up to 200 levels, widgets up to 64 levels of `children`; beyond that the file or the
  screen is refused with a message.
- `display.width` / `height` are whole numbers from 1 to 8192. 60000 x 60000 or 200000 ended the runtime; such a project
  is not started now, and `--check` says why. A `zoom` outside 0.25 .. 8 is taken as 1.
- `security.log`: a project could fill it (a script asking for a refused export in a loop wrote 2 MB in seconds) and push
  out what happened before. A line that comes again within a minute is counted instead of written, a field is cut at
  256 bytes, and what a project causes is limited to 10 lines an hour and 100 in a run; what was left out is counted.
  What the device itself notes (deploy, keys, users, remote viewing) is not limited by that.
- `security.log` is written also on a device that never had a key or a designer (its folder did not exist yet).
- The fields of the system settings pages Deploy, Keys, Remote, Users and Storage (`sys.remote.password`,
  `sys.users.pin` ...) could be written by a script (or an action, a binding, a schedule, a transfer, a recipe, a client
  of the OPC UA server, an MQTT message); a person who then pressed Apply on the page applied them - remote viewing open
  with a password the script chose. They are written only by typing on the page itself now; every other write is
  refused and noted in the system log and the operation log.
- A script could freeze the HMI: it caught the time limit with `pcall` or a coroutine and went on, or kept the processor
  inside `string.find` with a pattern that backtracks, `table.move` over 1e15 elements, a `__gc` or `__close` handler
  with an endless loop. The time limit cannot be caught any more and reaches those places.
- A script cannot press the keys of the login screen (`call('user.key', ...)`, `user.select`): it could try PINs or lock
  a user out.
- `--capabilities` missed what the runtime runs under another spelling or in another place: an action written
  `"Script"`, the code of a schedule, what a scan does, a driver type in capitals (`"OPCUA_SERVER"`, `"MQTT"`) - such a
  project was installed without the question. The list and `--check` find actions as the runtime does.
- `hml_runtime <file>.hmlproj --capabilities` unpacked the project file into its working folder (over what Run uses).
  It reads a copy that is thrown away; a test proves that asking starts no script and no driver and writes nothing.

**Fixed**

- Designer: a key a widget or a screen does not take (`colour`, a spelling mistake) and an unknown style property were not
  in the list of problems, although `hml_runtime --check` reported them. Both now use the same lists, made from the
  designer's schema.
- Designer: the names of fields, the hints and the section heads are 14 px (they were 12 - 13 px); the filled buttons have
  a contrast of 4.9:1 with their text (3.3:1), and the grey texts at least 4.6:1.
- Login screen: Back and Logout are 48 px high with 14 px text on a 480x320 display (they were 40 px and 12 px). On a wide
  display the screen is a column in the middle, as wide as the system pages, instead of stretching across the display.
- System > Driver: the settings have names ("Poll interval (ms)", "Connection status tag") instead of the keys of
  project.json, in English, Japanese, German and Chinese.
- A log list (`log_view`, System > Operation log / System log) for a log the project does not record says so in a plain
  sentence in the language of the system screens. It was an English sentence with keys of project.json.
- Alarm dialogs (shelving, procedure): the grey buttons (Cancel, Close, Back) are a dark grey with white text, 7:1
  instead of 2.7:1.
- Alarm procedure: on a large display the dialog is at most 3:4 of its width high, and a procedure of text alone is only
  as high as its longest step (at 1920x1080 it was 960x1064 with the lower 60 % empty).
- Japanese and Chinese text no longer starts a line with "。", "、", "」" or a small kana, nor ends one with "「" (line
  breaking rules, kinsoku). This holds for every label: procedures, alarm texts, system pages.
- System pages on 480x320: the rows of the on-screen keyboard are 48 px high (were 43 px). The keys of a row of twelve stay
  about 35 px wide: the gaps between them are narrower now.
- Wording on the system pages: "600 s" (was "600s") and "600 秒" in Japanese, "1 key" / "3 keys" (was "0 key(s)"), the same
  for designers and users, and the transfer states start with a capital and are translated ("Source offline", "OK").
- `tools/karakuri_check.py` without arguments: it looked for the OPC UA server's old folder `HML`, failed on the warning about
  slow frames, and a check that stopped took the remaining checks with it. Each check is now run and reported, with a summary.
- README.ja.md: the list about the corner of the system settings was cut in two by the paragraphs on light / dark and language
  (in the English README too); the unit test table lists the new test files.
- A project larger than the screen opened with `--window` had its title bar off the screen: the window is made smaller
  (proportions kept) to fit the free area of the display.
- Windows: a double click on hml_runtime.exe left a black console beside the HMI, and with no project the explanation
  vanished at once. Started alone, the runtime lets the console go and says what stops the start in a message box
  (in the language of Windows). From a terminal, a script or the designer nothing changes.
- "a frame takes 25 ms to draw" appeared at every start on a still screen: the first frames are not measured and the
  warning needs frames that keep coming slow.
- With `"alarms": { "enabled": false }` the log said "not recorded" and then "recording to alarm.db"; it says one thing now.
- The OPC UA client certificate is named Tsukuraku (it was HML); README says Objects/Tsukuraku.
- Safety: a command that is ON only while a button is pressed stayed ON in the PLC when the connection failed while the
  button was held: the OFF of `on_release` was dropped like every write made without a connection. It is now kept (the
  newest value of each tag) and sent first when the connection is back; the screen shows "Release waiting to be sent"
  meanwhile. Modbus, FINS, SLMP, S7, EtherNet/IP and the OPC UA client. Every other write made without a connection is
  still dropped.
- Safety: `on_release` did not run when the held button was disabled (`bind.enabled`, `level` after a logout), hidden, its
  screen left or its popup closed, when the screens were reloaded (F5, `reload`, a deploy) or the runtime stopped (Esc,
  `exit`, a restart). It runs now, and at a stop the drivers get up to a second to send what waits.
- A write that did not reach the PLC was said in the log only. An orange badge under "No connection" now names the tag and
  why: no connection, refused by the device (a Modbus exception, an end code), no answer.
- README and the skill: the heartbeat as the recommended design for jog commands.
- `--check` and the designer's list of problems name a constant that an action cannot write as it stands: a `set`
  (also a popup's `set`, a schedule's `do`, the scanner's `on_scan`) with a value outside the tag's `min` / `max` (the
  nearest limit is written on the device) or with a fraction for an `int` tag (it is rounded).
- A project that was unloaded or loaded again while screens still waited to be built in the background left the timer
  that builds them running (two of them after a reload); a rebuild of the screens queued by a switch of the language
  ran after the project was unloaded. Both stop with the project.
- Tests: the fixture of the unit tests now fails a test that leaves something behind - an LVGL timer, a schedule, a
  driver, a loaded project, an object on the top layer. It found the timer above, a project left loaded by one test
  (a later test's "Apply" of a driver page read it again) and a queued rebuild; the workarounds in later tests are
  gone. The driver tests wait until the driver takes writes (`Runtime::wait_writable`) before the first write: "online"
  comes before the first complete read, and a write in that gap is not sent ("slmp: writes, 4E frame" failed now and
  then on a loaded machine).
- `hml_runtime --check` of a project with half a million widgets took more than a minute; it says at once that there
  are too many (under a second).
- The designer hung or stopped with "Maximum call stack size exceeded" on a project file, a screen file or a library
  file nested thousands of levels deep. Such a file is refused with a message (JSON nested deeper than 200 levels,
  widgets deeper than 64 - the limits of the runtime).
- `hml_runtime project.json --capabilities` (a project named without a folder) did not read the screens' scripts.
- README.zh-CN.md (the overview in Simplified Chinese) says what changed for a project since 0.8.0.
- Drivers: a write that was waiting in a driver's queue at the moment the connection went, or that lost its place in a
  full queue, was thrown away without a word. It is named in the orange badge now ("Not sent: <tag> (no connection)" /
  "(too many writes waiting)") and in the log, in every PLC driver. The OFF of a held button is still kept and sent first.
- System > Drivers "Apply" while a button with `on_release` is held: the release runs first and goes out through the old
  driver, as at exit and reload (the PLC kept the ON).
- FINS, SLMP, S7, EtherNet/IP and the OPC UA client: a tag whose address the PLC refuses - an end code, an item or request
  error, a CIP status, a bad status or a missing node - also after it had been read before, is greyed and counted as
  "No value" (and its alarm as "not checked"), as with Modbus. It kept its last value, shown as good.
- The widgets that read their tags themselves - `chart`, `trend`, `bar_chart`, `xy_chart`, `table`, `datetime_input`,
  `recipe_table` - are greyed while the device of one of their tags is away or gives no value, as the widgets with `bind`.
- A slider, an arc, a dropdown or a roller whose own range is wider than the limits of its tag shows the value the tag
  took (it stayed on 80 while the tag held 50).
- Remote display (VNC): a viewer that connected and said nothing kept every other viewer out for 10 s and more, again and
  again. Each new viewer's handshake runs by itself now; at most 8 wait, the oldest gives way.
- MQTT: a packet of the largest size (64 KiB) followed at once by more data ended the connection ("too much data from the
  broker").
- A text from a PLC, a broker or a reader that is not UTF-8 (Shift-JIS, random bytes) ended the runtime when the data log
  recorded it or MQTT published it as JSON (seen as exit code 0xC0000409 with an SLMP text tag in a data log group). The
  bytes are recorded as U+FFFD now. The same for the settings the device saves, `--capabilities` on a script file that
  is not UTF-8, and the designer showing the output of a run.
- `--check`: two logs given the same file (`data_log.path` and `operation_log.path` ...) are pointed out.
- A switch, slider or input field of a tag whose PLC is away changed the tag on the HMI as if the PLC had it. The write
  is refused like a button's `set`: the tag keeps its value, the widget shows it again, the badge says "Not sent".
- A number field wrote 0 for "-" or "." and 1.2 for "1.2.3". Nothing is written now ("Not written: not a number"); a
  `textarea` on a number tag no longer writes 0 while "-5" is typed or when it is emptied.
- A tag whose address the PLC refuses (a Modbus exception) kept its initial value, shown as good, and its alarm waited
  for ever. Such a tag - and any tag that got no value although the driver has read everything - is greyed like an
  offline one and named in the badge ("No value: ..."), `sys.comm.no_value` counts them, and an alarm on it says
  "NOT CHECKED" in the log and in the badge (`sys.alarm.unchecked`).
- While a PLC is away, lamps made with `bind.bg_color` / `text_color` / `border_color`, `visible`, `enabled`, an
  `animate` `when` or a condition comparing with a PLC tag stayed bright on the old value: every kind of binding is
  greyed now, as texts and bars were.
- Alarm shelving: with the clock set back, a shelved alarm stayed shelved for as long as the clock went back. A shelving
  never ends later than its own length from now (also when read back after a restart); the list shows the day when
  the end is not today.
- NaN or an infinity written to a bool or int tag (0/0 in a script, a broken value from a device) became "true" / an
  arbitrary integer. It is not written; the tag keeps its value and the log says so.
- Large screens: the time to open a screen grew with the square of the number of its widgets. A screen of 9900 labels,
  bars and LEDs took 3.4 s on a PC and 49 s on a Raspberry Pi 4 (9900 labels that are all seen: 8 s and 147 s; 4000
  numeric displays: 1.1 s and 27 s) - now 0.35 s and 1.05 s (0.38 s and 1.4 s; 0.4 s and 2.0 s). While such a screen
  runs, a frame in which 1000 labels show a new value spent 140 ms in the layout on a PC, now 2 ms. Three places in
  LVGL went through all widgets for each widget: a display event for every label that waits for a layout, the
  scrollbars of a parent for every child that gets its size, and a walk over the whole screen whenever a text area or
  a meter asks for its layout. A screen is laid out when it is built now, not at its first frame. The README has the
  table ("Checking the load") and what keeps a screen with thousands of values light.
- Values of a device that is away: a greyed widget was translucent, so a widget placed under it showed through - a "HIGH"
  lamp shown over a "NORMAL" one read as both while the PLC was away. A greyed widget with a background or a picture is
  as solid as before now, its colours go towards grey; a text or lines alone are drawn faint as well.
- Styles: `bg_opa`, `opa` and the other opacities above 100 (255 written for "solid") wrapped around and gave a
  translucent widget. They are limited to 0 - 100 now.

## 0.8.0 - 2026-12-04

The HMI says when a PLC does not answer, a project can be taken from a device and compared before a deploy, alarm floods,
first-out, shelving and procedures, tags from a PLC export, screens from a photo, a keyboard that opens next to the field, and
what the third quality review found.

**Changed**

- A project that raises more than 10 alarms within 10 minutes now has alarm floods: the list order and the mail change while
  one lasts (see "Added"). `"flood_count": 0` in `alarms` keeps the old behaviour.
- Designer: animations are set in cards instead of JSON. Choose what moves (blink, pulse, spin, fade, move, width / height,
  turn, grow, a color, pictures one after the other) and only its settings are shown, with their units; "Moves while" is a tag
  and a comparison as in a bind. Problems are shown under the cards; the JSON is still there, closed.
- Designer: the window's close button asks when the project has changes that are not saved: save and close, close without
  saving, or cancel.
- Designer: questions are asked in the designer's own box with buttons that say what they do ("Restore" / "Discard them",
  "Delete" / "Keep it" ...) instead of the browser's "this page says" box with OK / Cancel, which did not fit the questions.
- Designer: the condition of a data transfer is a form (a tag, a comparison, "invert"), as the condition of an animation.
- Designer: an MQTT publish / subscribe row as one JSON message of several tags is set in a dialog (the `{ }` button of the
  row): the places in the message and their tags, fixed values and the place of the time. Problems list a place that does not
  start with `/`, a message without a topic and one without tags.
- A screen that is heavy to draw no longer takes the whole main loop. The runtime measures each frame and draws less often
  when drawing would take more than half of the time (`display.draw_share`, 50 by default; `display.max_fps`, 60 by default),
  so that touches, tags and scripts keep their time. A 1080p screen with many moving things that took 57 ms a frame on a
  small device kept the main loop 98% busy at 17 frames/s; it is now drawn about 9 times a second. Light screens do not
  change. When frames stay limited for 5 s, the system log says so. Both settings are in the designer, Project > Display.
- Nothing is drawn while the screen saver has the screen dark (it drew everything behind the black layer before); turning the
  screen on draws it as it is then.
- A keyboard narrower than the screen (a large display, or the number pad on 800x480) opens next to the field being edited -
  to its right, else its left, else below or above it - instead of at the bottom edge far from the field. It never opens over
  a button, a switch, another field, anything with an action or the alarms; where every place would cover one it stays at the
  edge where the screen put it, as does a keyboard as wide as the screen.
- The on-screen keyboard is never larger than a finger needs: at most 1000 x 340 for the letters and 480 x 320 for the number
  pad (at 130 dpi; more on a display with a higher `dpi`), centred where it is aligned. On a 1920x1080 display "100%" x "45%"
  made a number pad 1920 px wide. A smaller size asked for is kept; on an 800x480 display the number pad is now 480 px wide
  instead of the whole width. The designer draws the keyboard with the same limit.
- `hml_runtime` without arguments (production) finds its project in its own folder: the deployed one (`active_project`),
  `hml_runtime.json`, then the only project in `projects/`. It stopped before looking at `active_project` when the current
  folder had no `project.json`. Nothing found: it says where it looked.
- The old name "HML" is gone from what people see: the designer's open / save dialogs ("Tsukuraku project"), the screen
  shown when no screen loads, the default mail subject and VNC desktop name ("Tsukuraku"), the demo projects' titles and texts,
  and the Raspberry Pi service's description. The file format (`.hmlproj`) and the program names stay (the OPC UA
  server's folder: below).
- OPC UA server: the default folder under `Objects/` is `Tsukuraku` (was `HML`); the demo projects use it too. A client that
  looked for `Objects/HML` needs the new name, or `"folder": "HML"` in the project.
- Esc ends the runtime only in a window: in full screen (a kiosk) it does nothing, in a text field it cancels the edit. A
  quit is written to the operation log.
- A `"severity": "critical"` alarm cannot be shelved unless its item says `"shelvable": true`.
- `./build.sh --sdl-builtin` (Linux) stops when SDL finds no Wayland on the build machine and names the packages to install.
  SDL left Wayland out without a word, and the runtime said `wayland not available` on the device. `-DHML_SDL_WAYLAND=OFF`
  for an X11-only runtime.
- `./build.sh --sdl-builtin` (Linux): when SDL finds no Wayland, the build names what pkg-config did not find (of
  `wayland-client`, `wayland-egl`, `wayland-cursor`, `egl`, `xkbcommon`, and `wayland-scanner`) and the `PKG_CONFIG_*` it looked
  with - for a cross build, where one of them is missing was not to be seen.

**Added**

- Skill: a screen from a photo of the HMI in use today, a screenshot or a sketch on paper (`reference/from-photo.md`): what
  to read from the picture, what to ask instead of guessing (addresses, what a button does), another screen size, empty
  placeholders for the screens the navigation names, and comparing the render with the picture. Tried with fresh AIs on a
  clean screenshot, a tilted photo with a reflection and a hand sketch (`tests/ai_trials/from_photo/`).
- Alarm management, part 2 of #371:
  - Alarm flood: more than `flood_count` alarms (default 10; 0 = off) within `flood_minutes` (default 10). The alarm list shows
    a red line and puts the most severe and the oldest first; the banner too; mail goes once when the flood starts and once
    when it is over instead of for every alarm; recorded as `flood` / `flood_end`; tag `sys.alarm.flood`.
  - First-out: alarms with the same `first_out` group mark the first one raised (`1ST`): the cause, not what followed it.
- Alarm management, part 3 of #371: `"kpis": true` on the alarm summary shows the numbers of alarm management for the span
  chosen, each with its target (ISA-18.2 / EEMUA 191) and red when over it - alarms a day (144), the most in 10 minutes (10),
  the share of time in floods (under 1 %), chattering alarms (0) and standing alarms (5). Messages (`"ack": false`) are not
  counted. In the designer: "Alarm summary" > kpis.
- Alarms: a procedure per alarm - `"procedure": { "steps": [ { "text", "image" } ], "contact" }` - what the operator can do
  before calling maintenance. `alarm_list` and `alarm_banner` show a "Procedure" button on such alarms; it opens the steps one
  page at a time (text and picture, the contact on every page, Back / Next / Done; it fits 480x320). Opening and finishing are
  written to the operation log. Action `alarm.procedure`. `--check` finds missing pictures and texts. In the designer: the
  Procedure button of a row of the alarm table. The demo's "temperature high" alarm has one.
- Alarm management (ISA-18.2 / IEC 62682), part 1 of #371:
  - Suppression by design: `suppress_tag` / `suppress_condition` / `suppress_value` on an alarm keep it away while the machine
    is stopped, during a changeover and so on.
  - Shelving by the operator: holding a row of the alarm list keeps that alarm away for a time (`shelve_minutes`, a reason of
    `shelve_reasons`, `shelve_level`); it comes back by itself, and as a new alarm if its condition holds. Shelved alarms stay
    in the list in grey; "Bring back now" on a tap. `"shelvable": false` forbids it (an emergency stop). Lasts over a restart.
  - Recorded: `suppressed` (the condition held meanwhile), `shelved`, `unshelved`; the operation log has who shelved what.
    Tag `sys.alarm.shelved`; action `call alarm.shelve`. Both are in the designer (the alarm table and the alarm settings).
- `./build.sh --sdl-builtin --no-wayland`: an X11-only runtime (the build stopped without Wayland since it was required);
  `build.sh` passes what follows `--` to CMake.
- Logging in with a card (a card reader that types, `scanner`): a card logs its user in, also on the login screen. Cards are
  registered on the device (System > Users > Register card / Remove card) or written as `"card"` in the user list; only a
  salted hash is kept. A card alone logs in up to `users.card_max_level` (default: one below `system_level`) - the system
  settings still ask for the PIN. A card's number is never handed on as a scan.
- A PLC or device that does not answer is said on every screen without the project doing anything: a red "No connection:
  <driver>" badge in the top right corner after 3 s, and the values its tags give are greyed at once, so that an old value is
  not taken for the present one. Tags `sys.comm.down` and `sys.comm.drivers`. `"comm_warning": false` leaves the badge out.
  Before, nothing on the screen changed (only the log said so) unless the project showed a `status_tag` itself.
- Designer: what changed, before a deploy - the deploy dialog's "What changed …" (and ⋯ > "Compare versions") shows the
  project against what the target runs now, the last Git commit or another project file: the screens that
  changed before / after with the places that differ marked, the other changes (tags, alarms, drivers, scripts, users without
  their PINs ...) as a list, and "Save record …" writes it all into one HTML page with the date, the target and an "approved
  by" line.
- Runtime: `--check --time "YYYY-MM-DD HH:MM:SS"` - the clock tags show that time, so that two renders can be compared.
- Deploy: "What changed …" compares with what the target runs now. Direct asks the runtime for its project (new request
  `GET` of the deploy protocol: only from a designer the device has accepted; logs, the device's own settings and certificates
  are left out; recorded in the security log). Over SSH it is packed on the target and copied. A runtime older than 0.8 cannot
  give its project: send the runtime along once, or compare with the last Git commit or another project file.
- `sys.health.*` tags, every 5 s: uptime, CPU and memory of the runtime, free disk of the project, CPU temperature (Linux),
  how busy the main loop is. Shown on a screen or sent on by the MQTT driver / OPC UA server like any tag.
- A manual (Japanese first): a site on GitHub Pages, https://bamchoh.github.io/tsukuraku/, built from `docs/manual` with
  MkDocs. One part for those who make screens in the designer (start, screens, tags and drivers, alarms / trends / logs, AI,
  deploy), one for those at the device (screens and login, alarms, system settings, USB memory, when something is wrong). The
  pictures are made again with `python -I tools/manual/shots.py`: the runtime draws the device screens, and the designer's own
  page is taken through its debugging port - never the desktop, and the addresses and folders of the PC become examples.
- `hml_runtime --print-config`: what `hml_runtime` alone starts with, as a `hml_runtime.json`.
- SDL on Linux: `XDG_RUNTIME_DIR` and `DISPLAY=:0` are set when missing and the session or the X server is there (a service or
  an autostart often lacks them).
- IC card readers through PC/SC (Sony PaSoRi RC-S380, ACS ACR122U ...): `"scanner": { "pcsc": true }` (designer: Project tab >
  Barcode / card reader). The number of a card put on a reader logs its user in, or is a scan. Windows: winscard; Linux:
  pcsc-lite, loaded when the runtime starts (`pcscd`, `libpcsclite1` on the device).
- Designer: "From a PLC file …" also reads PLCopen XML (CODESYS and others) into an OPC UA client: global variable lists and
  program variables, struct members, enums and array elements; the node id is made from a pattern
  (`ns=4;s=|var|<device>.Application.{path}`). `tools/karakuri_check.py plc-import-opcua` reads and writes them over OPC UA.
- Designer: tags and their addresses from a PLC program's export - Tags > "From a PLC file …" reads an L5X of Studio 5000
  (EtherNet/IP), a PLC tag table of TIA Portal (S7) or the global labels / device comments of GX Works (SLMP). The tags to
  import are chosen from a list (what cannot be read is shown with the reason); the tags and the driver's map rows are made
  in one undo step, read only by default. `tools/karakuri_check.py plc-import` reads and writes the imported GX Works labels
  over SLMP.
- `hml_runtime.json` next to the runtime (or `$HML_CONFIG`): `./hml_runtime` alone starts with the project and options written
  there, and its `env` sets environment variables (`SDL_VIDEODRIVER`, `DISPLAY`, `HML_INPUT_LOG` ...) before anything starts.
  The command line and variables that are set already win; a deployed project still comes first.
- Barcode and card readers that type like a keyboard (`scanner` in project.json; designer: Project tab > Barcode / card
  reader): a code typed fast and ended by Enter is read wherever the focus is, into `sys.scan.code` (and a tag of the
  project), `sys.scan.count` counts the scans, and `on_scan` runs actions. On Linux the keys of the keyboard are read by the
  runtime (US layout, shift for capitals). `--check` checks the section.
- SDL build: when no window can be made (`wayland not available`), the log says why as far as it can be told: the video
  drivers the runtime was built with, whether the Wayland socket is there and may be used (and where one is), and which of
  the libraries SDL loads for Wayland the device does not have.
- SDL build: the log says the video driver and the touch devices SDL found; `HML_INPUT_LOG=1` logs every touch and click.
- System settings: Operation log and System log pages (under Service), when the project records them - the logs newest first,
  a page at a time, the system log with a level filter. Read only.
- `--stats` also says what the drawing costs, in a `draw:` line under each `stats:` line: frames per second, the share of the
  screen a frame draws, the biggest area drawn (where), and per frame the time of layout, drawing and handing the picture to
  the screen (flush). It tells a screen that is redrawn whole from one that is sent whole, as on a device where the main loop
  was 98% busy with 55 ms frames.
- Linux: `./build.sh --sdl-builtin` builds the runtime with SDL2 inside, for a Wayland (or X11) desktop on a device where no
  libsdl2 can be installed. README: how to run on Wayland (`SDL_VIDEODRIVER=wayland`).
- Runtime on a PC (Windows, a Linux desktop): full screen - System > Display > "Show as" (Window / Full screen) or `F11`. The
  project keeps its size and is scaled to the screen with its proportions kept; clicks and touches land where they are seen.
  The choice is kept for the project on that PC (`project.local.json`, `"window": { "fullscreen": true }`);
  `--fullscreen` / `--window` on the command line win over it.
- System settings: the choices of a list are shown in the language of the system screens.
- `tools/rpi/hmlcpu.sh`: how busy a device is, for one without `top` (plain `sh`, reads `/proc`): the whole machine (user,
  system, interrupts), `hml_runtime` and each of its threads, and the busiest kernel threads over a few seconds
  (`sh hmlcpu.sh 5`). The README says how to read it together with `--stats`.
- README and NOTICE: a trademark notice. The device and protocol names (EtherNet/IP, S7, FINS, SLMP, Modbus, OPC UA, VNC,
  Raspberry Pi ...) belong to their owners; Tsukuraku is not affiliated with or certified by them and claims no conformance.

**Security**

- A project could make the runtime overwrite any file it may write (the exports of the logs and recipes, `recipes.path`)
  and read any file (`recipe.import`): the device's keys, its runtime, its settings. A destination is now a `.csv` inside the
  project folder or on a USB drive; anything else is refused and noted in `security.log`. `recipes.path` must be a folder
  inside the project.
- `--check` (and so the designer's "What changed", which renders another project) ran the project's scripts with their
  exports, mail and uploads: they are not run there any more.
- Packing a project on Windows left `Project.Local.json`, `PKI/` and `Logs/` in when written in other letters: excluded in any case.
- Reading a PLC file stops at 100,000 tags: a small crafted L5X (arrays in arrays) made the designer run out of memory.
- "What changed" and its record showed a user's card number: hidden like the PIN.
- The driver type `"opcua"` (another name of the OPC UA server) was left out of what a project can do (`--capabilities`, the
  question before running another project): its open port is listed now.

**Fixed**

- Designer: the text the AI button gives (and the skill's description) named the product "HML (LVGL HMI)"; it says Tsukuraku.
- `--check` said nothing about a misspelled key at the top of project.json and in `display`, `theme`, `tags`, `alarms`,
  `data_log` (and its groups), `users` (and its list), `operation_log` and `system_log` (`flood_cout`, `mni` ...), nor
  about a tag `type` it does not know (taken as float): it does now.
- Designer: the right button no longer opens the browser's menu (back, reload, save as, print ...). A widget still has the
  designer's own menu, and a text field keeps cut / copy / paste.
- Designer (Windows): no small window for half a second at the start - the window comes up maximized at once, and is
  restored to the middle of the screen.
- Designer: looking at an OPC UA server driver wrote `"tags": []` into the project - saved, the server published no tag at
  all. A table that is not there stays away until a row is added; removing the last published row means all tags again.
- Designer: Esc on "Changes that were not saved were found" threw the unsaved work away; it now decides nothing (asked again).
- Designer: F5 / Ctrl+R reloaded the designer's page (the undo history gone), Ctrl+P printed it, Alt+Left went back: these keys
  do nothing now.
- Designer: a "100%" wide widget put from the palette stood 340 px out of the screen, and the keyboard lost its bottom
  alignment: such a widget starts at the left edge, one its defaults align keeps that.
- Designer: a PLCopen node id pattern without `{path}` / `{name}` gave every tag the same node: refused. The pattern is kept on
  the PC. Importing a PLC file again keeps the access chosen by hand for each row.
- Designer: Japanese texts for what was left in English (PLC file errors, "What changed", what a project can do before it is
  run - also on the device when a deploy asks, the touch / OPC UA server / bar chart hints, the F1 list ...).
- Designer: a driver with rows and a user are deleted only after a question; a removed table row says Ctrl+Z brings it back.
  A row or a tile that opens something on a click is reached with Tab and pressed with Enter.
- Designer: the "call" action offers the runtime's functions; `--check` knew `alarm.procedure` as no function.
- Designer: a procedure step left empty by Esc, a procedure without steps and a recipe table without a book are in the
  problem list; Esc no longer closes the deploy dialog while it is busy.
- Shelving with reasons took the first reason when nobody chose one: no reason is chosen at first, and the times wait for one.
- A number typed out of the range of a field (its `min` / `max`, the tag's limits) was written as the nearest limit without
  a word: it is not written, and a red note says the range. The range is shown above the field while it is edited.
- A damaged `logs/system.db` stopped the system log for good: it is set aside and a new one is started, as the other logs do.
- A script that never ends was cut every time and run again, and the screen nearly stood still: after 3 timeouts in a row it
  is stopped until the project is loaded again (the system log says so).
- The same log line again and again (a failing script) filled `hml.log`: repeats are counted and said in one line.
- The log page's paging buttons and level choice are 48 px high (were 40).
- An alarm with a procedure on a narrow banner or list: the procedure button shows only its symbol and a narrow banner
  leaves out the time, so the message can be read; a long message in the list is one line instead of two half ones.
- The deploy asks again when a project writes to other addresses, or its `write_ranges` / `allow_system_write` change (the
  fingerprint covers them; a project that writes to a device is asked about once more after this update).
- `--check` and the designer's problem list name a PLC driver that writes without `write_ranges`, and `allow_system_write`.
- SDL build (PC, Linux desktop, Wayland): with `display.zoom` other than 1 every touch landed at the wrong place (LVGL divided
  a finger's position by the zoom once more), and a touch whose event did not name the window did nothing. Both are made right
  before LVGL sees them.
- System > Storage (Linux): an internal eMMC (or NVMe / SATA disk) mounted under `/mnt` or `/media` was listed as a USB
  memory, and an unmounted partition of it - or of the system's own SD card, which says HOTPLUG - was mounted by the runtime
  as one. Now only USB devices and cards in a slot are, never the disk the system runs from (`lsblk`'s TRAN and the parent
  disk); without `lsblk` the folders are listed as before.
- A project that was unloaded kept being asked to rebuild its screens when the language was switched (in the runtime's
  own tests, a later screen was rebuilt under them).

## 0.7.0 - 2026-12-02

Everything that is pressed is at least 48 px high, also in the 480x320 samples, and what remained of the two quality reviews.

**Changed**

- Alarms on a tag that no driver reads (a script's, a schedule's) wait 1.5 s after the start for the project's first value
  before they are raised on the initial value: they were raised and cleared at once on every start, an unacknowledged pair.
- The 480x320 samples: everything that is pressed is at least 48 px high now, as the README promises (were 26 to 36 px).
  `lcd35`: a tab bar of 48 px at the bottom, with who is logged in at its right end (a touch logs in; it was a small text
  in the title bar); the title bar is thinner. The Widgets screen has a second page (`widgets2`: Jog, lamps and things that
  move), reached with "More >". Recipe rows are 48 px high, so the table scrolls to show all five items. `factory35`:
  the run switch is 48 px high, and the name tags over the machines are not pressed any more - the machine under a tag
  opens its details, as before. A project copied from these samples keeps its own layout.
- The buttons inside the trend (range, scroll, Now), the alarm history (page back and forth) and the recipe table (Write, Read,
  Save as, Del) are 48 px high (were 40), as everything else that is pressed. The plot of a trend is 8 px lower for it.

**Fixed**

- System > About and its tile in the menu say when a log cannot be written, in short: the file's name and the reason in words
  (the disk is full, read-only ...), "and 2 more" - it was a long path and SQLite's English. On a Raspberry Pi whose service
  is older than its runtime (updated by deploy), System > Deploy and the system log say that a runtime that does not start is
  not put back, and to run `install_service.sh` again.
- `--check --render __system_transfers` said "no transfers" for a project that has some: it says they are listed while the
  project runs. The line over the keyboard (when it hides the field) names the field being typed into.
- Designer: the hints of the logs speak of buttons and actions instead of command lines.
- The runtime no longer prints LVGL's "Deprecated: use the dedicated lv_obj_set_<flag>() setters" warnings at every start.

## 0.6.0 - 2026-12-02

A second quality review along ISO/IEC 25010 (issue #294), of 0.5.0 and what changed in it. Read "Changed" before you update
a device.

**Changed**

- Raspberry Pi: run `sudo ./tools/rpi/install_service.sh` again after the update (without a project it keeps the one the
  service runs). Only then does the service put the runtime before back when a new one does not start.
- Alarms and the operation log are written to the file every second again (0.5.0: every 5 s); the data log keeps 5 s.
- TCP drivers on Windows wait at least 2.5 s for a connection, so that a wrong port is told apart from no answer.
- System settings from a project: the Storage page acts only on a touch on its own screen, like Deploy, Keys, Remote and Users.
  The other pages that change settings (network, mail, uploads, drivers ...) act for a person's touch - also a button of a project
  screen - but no longer for a script on a timer, a schedule or the start of the project. The tag pages (monitor, device) stay open.

**Security**

- A project's script could install a project from a USB memory (Storage: install, then yes) with nobody at the device - which also
  marked it approved for deploys - or write a backup with the device's passwords to it. (quality review, round 2)

**Fixed**

- Designer: `max_height` is drawn on the canvas as on the device (the box was drawn at full height), and its row says it works for
  a widget whose height is "content". (quality review, round 2)
- Alarms and the operation log are written every second again unless `commit_s` says otherwise (0.5.0 waited 5 s for them too:
  a kill lost the last alarms and acknowledgements); the data log keeps 5 s. Rows that could not be written until a stop are said
  to be lost (the last message said they were kept). The `max_rows` limit of the data log no longer sorts every group at every
  start and every hour (1.2 s and 13 MB on a Raspberry Pi): only a group over its limit. (quality review, round 2)
- Designer, Deploy without SSH: the note that the device runs another version (or kept its own settings) was a line in the log
  under a green "Deployed."; it is the result now, in yellow. It said "older than 0.4.1", a version that was never released.
  In Japanese, the device's answers (a damaged file, busy installing ...), the destination line, the methods and the steps at
  the device ("System > Deploy > Add a designer") are translated. (quality review, round 2)
- System settings: the rows and buttons of Tags, Schedule, Transfers and Storage, and the users of the login, were 30 to 44 px
  high, below the 48 px the README promises; they are 48 px now (the lists scroll). The PIN keys of the login at 480x320 stay at
  about 42 px, and the README says so. (quality review, round 2)
- System > Schedule and Transfers on a 480x320 display: a long name wrapped and the row cut both lines in half ("..." was
  asked for, but works only for a label of a fixed height). One line each now, the next time in full; a tap on a transfer shows
  it whole above the list. (quality review, round 2)
- The device's `security.log` now also keeps designers that are not accepted and tried to connect (the first try of each), and a
  project installed from a USB memory, going back to the project before, and a backup with the device's passwords. (quality
  review, round 2)
- A power cut while a project was installed, after the device's own files (users and settings, logs, pki) had been moved aside
  and before the swap, left the device without them - and the next install removed them. They are moved back at the next start.
  (quality review, round 2)
- Windows: a TCP driver to a wrong port said "no answer - check the address, the cable, and that the PLC is on" (Windows reports
  "refused" only after about 2 s). It waits for a connection at least 2.5 s on Windows and says "refused - check the port".
  (quality review, round 2)
- System settings in Japanese, German and Chinese: the messages of the Network page (a static IP without an address, no network
  device, nmcli failed ...) and the reasons a runtime from a designer was not installed were English. (quality review, round 2)
- Designer, Uploads: "Send every night" added a schedule again on every press, and one that named each upload - renamed, it
  silently sent nothing. It adds one `upload.run` for all uploads (with `catch_up`), once, and says so. A schedule naming an
  upload that does not exist is a problem. "Add tag" in the list of problems picks the type from all uses of the tag (text for
  a text field, bool for a switch), once per tag. English left in Japanese: the font hint of a new project, the actions reload,
  exit and language; the weekday field says "empty = every day". (quality review, round 2)
- Designer: the alarm table struck out `clear_delay_ms` and `deadband` as ignored where they work; a line under it explains the
  three. The list of problems finds what `--check` finds in alarms (a delay or deadband below 0) and schedules (set / toggle /
  inc / dec without a tag, goto without a screen - it said "undefined"). In Japanese, names in messages (a screen "Alarm list")
  were translated; only the reasons after "Deploy failed:" and the like are now. The problems of schedules, uploads and the bar
  chart are in Japanese. (quality review, round 2)
- Raspberry Pi, `tools/rpi/install_service.sh`: run again without a project (as 0.5.0 asked after the update), it could switch the
  device to the lcd35 demo; it keeps the project of the installed service now. A folder with a space or a sign in its name made a
  unit that did not start, and the script said it worked; it refuses such a folder now. The start limit of `hml.service` was in a
  section where systemd ignores it. `apply_lcd.sh` was not executable in the package. (quality review, round 2)
- A data log that could not be opened showed "Logs: recorded" on System > About: the problem was cleared as soon as it was noted.
- `system_log.path` could point outside the project (an absolute path, `..`): like the other logs, only a `.db` file inside the
  project is used now, else `logs/system.db`. The README said the system log is written every `commit_s` seconds: it is every
  second. (quality review, round 2)
- Alarms: a value that is not a number from a PLC (NaN, a broken sensor) cleared an active "high" alarm and never raised a "low"
  one. The alarm keeps its state now until a number comes, and the console names the tag. (quality review, round 2)
- Alarms with "record" switched off in the designer (`"alarms": { "enabled": false }`) were not watched at all: no banner, no
  mail, and `--check` said nothing. They are watched and shown now; only the history is not recorded. (quality review, round 2)
- The tag `sys.log.error` (0.5.0) stayed 0 on a normal start: the timer that sets it was made before LVGL ran. It is 1 now
  while a log cannot be written or opened. (quality review, round 2)
- Deploy without SSH with the runtime sent along: the designer said "send the runtime along" (the device is older, or its
  version differs) although it had just sent it - the version came from the runtime that ran before. It says which version the
  device ran before the new runtime now.

## 0.5.0 - 2026-12-01

A quality review along ISO/IEC 25010 (issue #261): what was hard to use, unclear, unreliable or unsafe on the device and in the
designer. Read "Changed" before you update a device.

**Changed**

- Raspberry Pi: run `tools/rpi/install_service.sh` again after the update. The new service puts the runtime before back when a
  runtime sent by a designer does not start 3 times in its first minute (`hml_runtime.trial`, `hml_runtime.prev`).
- Deploy without SSH: the designer and the device tell each other their versions. A designer of 0.5 still reaches devices of 0.4
  (it greets them the old way) and says to send the runtime along; keep the designer and the devices at the same version.
- TCP drivers (Modbus TCP, FINS, SLMP, S7, EtherNet/IP) give up connecting after their `timeout_ms` (at least 1 s), not after
  the 20 s or more of the system. A PLC on a slow network may need a larger `timeout_ms`.
- SLMP keeps the newest writes when its queue is full, as the other drivers (it dropped them).
- Logs are written to the file every 5 s (`commit_s`, 1 to 60), not every second: a data log of 5 tags wrote about 1.4 GB a day
  to a Raspberry Pi's SD card (now about a third). A power cut loses what was not written yet - up to `commit_s` seconds. (quality review)

**Added**

- Style `max_height`: a widget whose height is `"content"` grows up to it and scrolls beyond it. In the designer and in `--check`.
- Alarms: `delay_ms` (raised only when the condition has held that long), `clear_delay_ms` and `deadband` (a comparison clears only
  that far back over the limit): a signal wavering around its limit raised 14 alarms to acknowledge in 30 s. `--check` names an
  alarm's unknown keys. In the designer's alarm table too. (quality review)

**Security**

- What changes who may change the device - designers accepted or removed, runtimes, local settings removed, SSH keys (which were
  not recorded at all), remote viewing, users and PINs, refusals of the project - was kept only in the project's operation log,
  which a project can leave out. The device keeps it in `security.log` in its keys folder too. (quality review)
- The designer's key, taken over to `%APPDATA%\hml_designer\keys` in 0.4.0, was copied: the old `designer.key` stayed next to the
  program where every user of the PC could read it, and a `known_devices.json` there was merged on every start. They are moved
  now, once. On Windows a private key (designer, device) can be read by its owner and SYSTEM only. A USB backup says that it
  holds the device's passwords and PINs. (quality review)
- Deploy without SSH: one connection that sent a byte now and then held the only serving thread for hours (deploying was blocked
  for everybody): the handshake and the greeting must be done within 10 + 5 s. The operator's question named the sender by what it
  called itself in that connection ("Official Update Server"): an accepted designer is named as it was accepted, with the start of
  its fingerprint, and what it calls itself now only beside it. A log database `path` could point anywhere the runtime may write
  (absolute, `..`): only a `.db` file inside the project now. (quality review)
- A project's script, button or schedule could press the device's own security buttons through `system.do` - Install a runtime
  a designer had sent, Accept any designer, Allow the runtime - within a fraction of a second, without anybody at the device
  (quality review). Deploy, Keys, Remote and Users now act only on a touch on their own system screen; a project screen named
  `__...` (which could stand in for them) is skipped. The "can do more" fingerprint now includes the code of the scripts: a
  project whose script does something else is asked about again (projects with scripts are asked about once more after the update).

**Fixed**

- Designer in Japanese: the title ("(unsaved)"), the status bar ("screen", the widget type) and the hint of an empty Scripts tab
  were English. (quality review)
- Modbus TCP, FINS, SLMP, S7, EtherNet/IP: connecting to an address where nothing answers waited about 20 s on Windows (minutes
  on Linux), and the runtime could not stop meanwhile (21 s to stop instead of 3). A connection is given up after the driver's
  `timeout_ms` (at least 1 s). (quality review)
- System settings: a long question (a project that arrived, on a 480x320 display) pushed its buttons off the screen; its text
  scrolls now and the buttons stay. (quality review)
- Recipe table: the question before writing, reading or deleting showed Cancel and OK in the same colour; Cancel is grey now,
  and both are 48 px high (were 40). The lcd35 sample shows "Login" in its title bar while nobody is logged in (the place to
  tap was empty). (quality review)
- Designer: an unknown tag in the list of problems has a button that adds it (a bool when it shows or hides something). A trend or
  bar chart without a data log group says to choose one and where groups are made (it said `no data log group ""`). In Japanese,
  a tag named like a word of the designer (`running`) was translated in messages; names stay as they are now. The README calls
  the Modbus data types as the designer does (`uint16` `int16` ..., the short names still work). (quality review)
- SLMP: with its write queue full (a long time without a connection, or thousands of tags written at once) it dropped the newest
  write. Like the other drivers, the oldest gives its place now, and the console says once that writes are waiting. Driver logs
  name the page System > Addresses (it was System > Device). (quality review)
- A log that cannot even be opened (the runtime installed into a folder it cannot write) is said on System > About and in
  `sys.log.error` too, not only in the console. (quality review)
- A runtime sent by a designer that did not start on the device stayed there, and the service restarted it until it gave up.
  It is on trial now for its first minute: on a Raspberry Pi the service puts the runtime before back after 3 starts that did not
  last (run `tools/rpi/install_service.sh` again to get it). On Linux the device no longer has a moment without a runtime while it
  is replaced. (quality review)
- Designer: what a schedule does ("do") was typed as JSON. It is edited like the actions of a button now, one card per action,
  and Schedules and Transfers show each item as a small form (they were squeezed into one line of the narrow column). A new
  schedule or action writes `true` only into a bool tag (it wrote `true` into a float tag). Uploads: a button adds a schedule that
  sends them every night, in place of a hint with the JSON of the action. (quality review)
- A log that could not be written (a full disk, an SD card gone read-only) said so once in the console and nowhere else. System >
  About shows which file and why, and the tag `sys.log.error` is 1 while it lasts. (quality review)
- Designer in Japanese: the reasons of a failed deploy, open or save stayed English ("Deploy failed: nobody accepted this
  designer at the device in time"). They are translated now, with what to do at the device. (quality review)
- Deploy without SSH: a designer and a device of different versions did not know it (a newer project ran on an older runtime with
  parts left out). The device says its version now and the designer shows it, and says to send the runtime along when they
  differ or the device is older than 0.4.1 (devices of 0.4.0 are still reached). The designer said "0.1" as its own version:
  it is the release's now. (quality review)
- System > Remote: the switch showed ON while the state said "Off (the project does not use it)", and Remove the password
  answered as if one had been removed when none was set. The switch shows off then, Apply says where it is switched on (the
  designer), and Remove says that no password is set. (quality review)
- System > Network: Apply changed the address at once with only "not empty" checked - a typing mistake made the device
  unreachable. The address (a.b.c.d/8..30, not the network or broadcast address), the gateway (in that network) and DNS are
  checked, and a change is applied only when Apply is pressed a second time (the page says what will happen). (quality review)
- System settings: Back on a page with Apply threw away what was typed and not applied, without a word. With changes not applied
  it says so once and stays; pressed again, it leaves. (quality review)
- Login at 480x320: the PIN keys, the users and Back / Logout were 30 to 34 px high (about 5 mm on a 3.5 inch screen). The user
  and the PIN share a line there now, and the keys are about 42 px, the users 42 px, the buttons 40 px. (quality review)
- Designer: with 2000 tags every edit froze the designer for about 2 s (the tag suggestions were built again each time): now about
  0.3 s; they are built again only when the tags change. (quality review)
- Recipes: a damaged recipe file on the device was silently replaced by the project's recipes on the screen, and the next save
  wrote over it. It is kept as `<book>.json.damaged-<time>` and `sys.recipe.status` says so. (quality review)
- System settings: Runtime and Remove (Deploy), Delete (Keys, Users) and Save (Schedule) were grey until a row of the list was
  tapped, with nothing saying so - at 480x320 the list is below the fold. They can be pressed now and say what to do first; the line
  over each list says it too. (quality review)
- Designer: Preview and Run were grey with no lasting reason when `hml_runtime` is not next to the designer (their tooltips say it
  now); the status tag of a driver and the Modbus address had no explanation; map rows without a tag or address, and alarms or
  data log groups without a name, showed "no problems" while the runtime skipped them. (quality review)
- The system screens in Japanese, German and Chinese still showed English where a text has names or numbers in it: the questions
  of Deploy (a runtime or project that arrived, a new designer, Remove, allowing the runtime), Keys and Storage, and messages
  such as "mail is switched off", "Delete the user ...?", "The password needs at least 6 characters.", "0 to 86400 seconds",
  "all run". They are translated piece by piece now. (quality review)
- A log write that failed (the file busy, full, an SD card read-only for a while) threw the rows away, and the message said
  "not an error": the rows wait in memory now and are written when it works again (said in the log). `max_size_mb` took the
  oldest rows of all groups - a busy group took a quiet one's history - and cut the data log's minute summary: now the group
  with the most rows gives way, and the summary is not cut by the size of the samples. (quality review)
- A PLC that was never reached (a wrong address, a PLC that is off) left only "disconnected" in the log, as information: it is a
  warning now, with what to check (no answer / refused / no route). The login message was cut at 480x320 (a misspelt `long_mode`);
  the Sound tile had the wrong icon; the widget names cut off in the designer's palette show whole when pointed at. (quality review)
- Installing a folder project (Deploy, USB) wrote the new files into the live folder: a power cut halfway left a project that did
  not load, and a runtime that ended at start without its system screens. The new project is now put together beside it and the
  folders swap places by renames; a cut between the renames is finished (or undone) at the next start. (quality review)
- Recipes: Write with the PLC away put the values into the tags - the recipe table showed them as "Current" - and the driver
  dropped them. Write is refused now while a tag's driver has no connection (nothing is written), and the recipe table shows
  why over the recipe's name (a project screen may not show `sys.recipe.status`); also for Read, Save as and Delete. (quality review)
- Raspberry Pi: `tools/rpi/hml.service`, `hml-splash.service` and `hml.sudoers` named the developer's own account, folder and
  project, so a service installed as the README said did not start on anybody else's Pi. They are templates now, filled in by
  `sudo ./tools/rpi/install_service.sh [project.json] [--splash] [--sudoers]` for the user who runs it and the runtime's folder;
  the README shows that one way (it also showed a second, different unit). (quality review)
- Docs and texts that sent a beginner the wrong way (quality review): the quickstart told to switch on Receive projects *and* Add a
  designer - the second tap switched adding off again and the deploy was refused; the Japanese Deploy dialog and README.ja named the
  device's buttons in English (Receive projects, Accept ...) where the Japanese device shows プロジェクトを受け取る, 承認 ...; the Deploy
  button said "over SSH"; the quickstart had no word about the Pi's desktop and a link to the skill that did not work in the package;
  plc-testing named a Logs page that does not exist; README named an action `set_language` (it is `{ "action": "language" }`) and
  said the system screens are always dark (a light theme makes them light).
- System settings: a button of a page with Apply (Send a test mail, Send now ...) threw away what was typed and not applied,
  without a word, and ran with the old settings. What was typed stays, and the page says it is not applied yet. (quality review)
- Windows: a project in a folder with Japanese (any non-ASCII) letters ended the runtime at start (also Run / Preview from the designer
  and `--check`): the runtime now uses UTF-8 for its command line and file names. (quality review)
- A damaged `project.local.json` was read as empty and written back a few seconds later with one section: the device's users and
  PINs, driver addresses and passwords were gone. It is now kept as `project.local.json.damaged-<time>` first (and said in the log);
  the users and the driver page write it all-or-nothing, as the others did.
- A damaged `logs/alarm.db` switched the alarms off (the screen said "no alarms" while one was active). A damaged log database is
  set aside and a new one started; alarms are watched also when their history cannot be recorded.
- With the PLC away at the start, an alarm that was active was recorded "cleared" after 10 s and one true on the tag's initial value
  was "raised". Alarms on tags a PLC driver reads now wait for its first value.

## 0.4.0 - 2026-12-01

Deploying without SSH takes fewer steps: a runtime is confirmed on the device when it arrives, the designer stays the same designer
when it is unpacked again, and the first designer is accepted with one switch. The Deploy dialog shows only what a first deploy needs.

**Changed**

- Deploy without SSH, simpler: a runtime from a designer that was not allowed beforehand is no longer refused - the device shows it
  (who sent it, its size) and the operator presses Install or Reject; nothing of it runs before that. Runtime / Allow on System > Deploy
  stays for devices nobody stands at (no question). The designer's identity is kept per user of the PC (`%APPDATA%\hml_designer\keys`),
  so a designer unpacked again or a newer version need not be accepted again (the keys next to the program are taken over once).
  Switching on Receive projects on a device that has accepted no designer switches on Add a designer too.
- Designer, Deploy: the dialog shows the target's address and, for Direct, the two steps on the target's screen; what else can be done
  (send the runtime, remove the local settings ...) is under **Options**, how the target is reached (method, port, SSH user and key)
  under **Connection**. A section opens by itself when it is in use.

**Fixed**

- Designer, Deploy (Direct): ticking local settings took "This designer" / "The target" (the two fingerprints) out of the dialog.

## 0.3.1 - 2026-11-30

Deploying without SSH (Direct) is the default and can now also remove the settings made on the device. The Deploy dialog explains
how to send a runtime. Projects and devices of 0.3.0 work unchanged.

**Added**

- Deploy, Direct: **local settings** can be ticked as over SSH - the device removes its own `project.local.json` of the project with
  the install, and asks its operator first (unless "Ask before ..." is off). An older runtime ignores it; the designer says so.
- Designer, Deploy: **Direct** (no SSH) is the default method; the method is remembered for each project only.
- Designer, Deploy > send runtime: says which file to send (the `hml_runtime` of the release package for the target, of the same version),
  warns when it is a build of the source tree ("dev"), and for Direct gives the steps on the target (System > Deploy: scroll to the
  designers, tap this one, Runtime, Allow - the button is grey until a designer is chosen), also when the target refused. The target's
  refusal says the same; README (en / ja).

## 0.3.0 - 2026-11-30

Two bug hunts through the parts that were used little: drivers, the system settings, the designer's canvas and `--check`.
Drivers no longer send what was written while the connection was away - read **Changed**. The designer can now set the VNC
server, the mail of alarms, the system settings screens and more that needed project.json before.

**Changed**

- **Drivers** (bug hunt 2): a write made while the connection is away is no longer kept and sent when it comes back (Modbus, SLMP, FINS,
  S7, EtherNet/IP; a button press arrived 13 s late, old setpoints in order) - the log says so once, the value comes back from the device.
  A value that does not fit the register (u16 70000, s16 40000) is not written (it wrapped around). Modbus TCP is online only once the
  device answers, and reconnects with backoff (a device that took the connection and said nothing kept the status tag true). `poll_ms` is
  10 ms at least. A driver password is never put in a tag on the device page (any script or MQTT publish could read it). `--check`
  reports unknown driver types, ports, poll / timeout of 0, unit_id, a password in project.json, a non-bool status_tag, unknown Modbus
  row keys ("address"), unknown access / area values, writes to input registers, and a tag written by two drivers.
- Drivers (bug hunt 2, the rest): MQTT takes a single value only when the whole text is a decimal number ("42abc", "0x10", "3,14" and 12.7 for
  an int tag are refused) and backs off when a session breaks at once (a retained message too large was asked for every second). The OPC UA
  client shows the server's value again after a refused write. Modbus sends a write between the reads (it waited for the whole round). A
  driver without a host does not try to connect (the stop waited 10 s). The OPC UA server refuses NaN / inf and texts over 256 bytes, and
  takes 20 clients at most (on Windows the 62nd hung and kept new ones out).
- Tag names are letters, digits and `_`: no dot (a dot is for the runtime's `sys.` tags, and a script cannot write `tag.a.b`). The designer
  refuses one, `--check` reports one, the runtime still loads one with a warning.
- Data log: `max_rows` is for each group (a busy group pushed the history of a quiet one out). The data log and the alarm log note when
  the runtime starts and stops: a bar chart draws no bar for the time it was off (not 0) and does not put what came meanwhile on the next
  bar; the alarm statistics do not count the time it was off as active.

**Security**

- On Windows a deployed project could write over the device's own `project.local.json` (its users, PINs and
  remote settings) and its `logs/` / `pki/` with another case of letters or a dot / space at the end (`Project.Local.json`, `project.local.json.`);
  such names are refused or kept out, also 8.3 short names, and a project file may unpack to 1 GB / 20000 files at most. A user who may
  open the system settings could raise themselves above their level and change or remove users above it: refused. Each PIN lock in a row
  is twice as long (up to an hour). A VNC viewer that stopped reading held the runtime's stop and the restart after a deploy: cut after 5 s.

**Added**

- Runtime (bug hunt 2, on the Pi): the Network page's labels in Japanese, German and Chinese; Modbus warns about an unknown `status_tag`
  (the device page refuses one: a typed " gv" left the PLC lamp dark); system pages open at their top; the schedule rows of a small screen
  stay on one line; a rejected designer and a failed install are in the operation log; the tests build for ARM.
- Designer (bug hunt 2, the canvas): a new screen could take another screen's file (after a rename, or "MAIN" next to "main" on
  Windows) and one of them was lost on save; a small selected widget was resized instead of moved (its handles covered it); changing,
  removing, adding or moving an action was not undone; align / distribute / snap were off for widgets placed by align (centre ...);
  a widget clicked in from the palette landed outside a popup's box; a button's children were not drawn and a button bound only by a
  colour read "Label"; a locked widget could be resized and nudged; try values left out the template's tags; duplicates of widgets
  without x / y lay on the original; selecting a chart wrote "series": []; fonts were saved as text; in / out of a panel from the
  tree made the widget jump; a paste into a flex panel kept x / y.
- Designer: settings that could be set only in project.json: **System settings screens** (their language, the corner held to open them and
  how long), **Mail** (which alarms are mailed: events, severities, interval, subject, body; timeout, sending again, the queue),
  **Uploads** (certificate check, CA file, timeout, sending again, files kept; each upload is now a small form), a schedule's
  **catch_up**, and a chart's **no_points**.
- Designer: **Project > Remote display (VNC)** turns the VNC server on, with the port and view only (it could be set only in project.json).
- Designer: a user's level the list no longer has shows as such; driver / script summaries and the font hint in Japanese; the font problem
  opens the Project tab; a tag's type change converts its init. `--capabilities`: an action said once, the days of a schedule, no transfers
  or scripts that never run, no MQTT wildcard topics.
- `--check` (bug hunt) also finds: two conditions in one binding, formats with two conversions / %n / %c / a huge width, a popup larger than
  the display, `close` of a screen that is not a popup, a `set` value that does not fit the tag, an unknown `call` fn or data log group,
  out-of-range options of trends, bar charts, alarm lists / summaries and log views, alarms with an unknown or value-less condition,
  recipe values that are not items, twice, not numbers or outside the tag's range, a script interval under 10 ms, a screen_show of no screen,
  a script file outside the project, screen_saver mistakes, simulation items that cannot work, a past once-only schedule, an empty `do`,
  MQTT on 1883 with TLS on, missing glyphs in tables, and an `@ID` given through `template_args` that is not in `texts`.
- Runtime (bug hunt): `os.date` with a conversion C does not have (`%Q`) ended the whole runtime, and `--check` with it - now an error of
  the script; `os.date("!...")` / `"*t"`, `os.time{...}` and `os.difftime` as in Lua. A disabled panel was drawn dimmed with its widgets, yet
  they could be pressed - now they cannot. `scale` / `offset` apply to text bindings. A restart no longer clears and raises again an alarm
  that was active and acknowledged (it waits for the tag's first value, 10 s at most). A bar chart / long trend no longer freezes after a
  restart within a minute. `chart_type: "scatter"` draws dots. The simulation counter counts on from a reset. `--capabilities` names
  simulated values. A script cannot write what the runtime reports (`sys.screen`, `sys.alarm.*` ...) nor put a word, `nan` or `inf` into a
  number tag. A script file outside the project is not run. A schedule due in the second the runtime starts is no longer lost.
- Designer (bug hunt): the Recipes tab showed items written as { tag, label, unit } as "[object Object]" and would have overwritten them;
  a tag rename missed simulation items, bar charts, sim driver conditions and those recipe items; opening the Simulation pane added an empty
  "simulation" (the runtime then said SIMULATION); a screen rename missed popup / close and schedule actions, took a name in use and did not
  clean it; tags with a quoted comma did not import back; a word typed as an int init was saved as null; a leading apostrophe was lost in
  CSV; a table import dropped what a row has beyond its columns (an alarm's delay, an MQTT row's fields); renaming a data log group left
  its trends, bar charts, log views, calls and uploads behind; a thin panel and "%%" in a table looked wrong on the canvas; the toolbar went
  past a 1024 px window; resizing kept the theme font; the Project tab added an empty "touch"; deleting a text in use asked nothing.
- Runtime: an empty "simulation" (no items) is not "simulated values" (sys.sim.active stays 0).
- Runtime: a table, chart, trend, XY chart, bar chart, log view, alarm list or summary, or recipe table in a popup was never updated (it waited for "its screen" to be shown, and a popup is not one); they follow while the popup is open.
- Demo: AURORA MICROGRID grew an AUTO story (a day in 3 minutes, storm, night, the REPORT screen), touch details, three languages, rain and sound.
- Demo: `projects/microgrid` (AURORA MICROGRID) - turbines, power flowing as sparks, battery, grid frequency, NIGHT and STORM; written by `tools/gen_microgrid.py`.
- Designer: a small picture of each screen in the screen list; the row buttons show on the row pointed at, names are no longer cut by them.
- Designer: a screen map - the screens and the goto / popup buttons between them, screens nothing reaches, buttons to a missing screen.
- Designer: "Try values" - give the screen's tags values and the canvas follows (visible, colours, texts, numbers, bars, lamps, enabled); not saved.
  Colour bindings (`bg_color` / `text_color` / `border_color` with a `map`) are drawn with the initial values too.
- Designer: several selected widgets are edited at once - size, flags, access, style, and their settings when of one type (one undo).
- Designer: a grid (toolbar, 5 - 20 px, kept per PC) drawn on the canvas; moving, resizing and adding snap to it (Alt: not).
- Designer: X and Y, width and height share a line each in the properties (the style section is less far down).
- Designer: "Import / export …" on every table with rows - a driver's map, alarms, ... - to copy it into a spreadsheet or paste it from
  one (tabs or commas, columns named in any order); the tags it names that are missing can be made from `dtype`.
- Designer: a widget dropped onto a panel goes into it, dragged out of it goes back to the screen, where it is seen (the panel is
  lit while dragging; Alt: only move). Before, it only lay on top of the panel and stayed behind when the panel moved.
- Designer: a number field with something that is not a number (the browser calls it empty) cleared the value - a widget's X
  jumped to 0; it is left as it was, with a note. A negative width or height is not taken either.
- Designer: after "+ Add a tag" the new tag's name is selected, ready to be typed over; after "+ Add" a driver, its first field
  (the address of the device). The "+" of the screen tabs makes a new screen (it only opened one there was); the screens without a tab
  are in the list beside it.
- Designer: a double-click on a label, button or check box edits its text on the canvas (Enter keeps, Esc leaves, one undo step).
- Designer: the borders of the side panels can be dragged (kept on this PC, double-click = default); a fitted screen fits again when
  the room changes; in a narrow window the toolbar stays one row and the centre tabs fit.
- Designer: in a narrow window (a laptop) the side panels are narrower and the palette is one column, so the canvas keeps its room (at
  1024 px the demo was shown at 30 %, now 55 %); a click on a problem scrolls its widget into view.
- Designer: the on-screen keyboard is faint on the canvas and lets the mouse through, unless it is selected (on the device it shows only
  while text is typed; it hid half of a screen here); the alarm list and banner previews show the text of an `"@ID"`, not the ID.
- Designer: resize handles on all corners and sides, on a layer above the screen and the same size at any zoom (a panel's rounded,
  clipped edge cut the one handle there was mostly away); a widget from the palette goes into the middle of the view instead of the top
  left corner; Ctrl + / - / 0 zoom the canvas while a screen is edited; the edge of the screen is a solid line.
- Designer: the screen sits in the middle of the view, with room around it for what reaches outside; Ctrl + mouse wheel over the canvas
  zooms the canvas around the pointer (not the whole window); "Fit" includes what is outside.
- Designer: a widget that reaches outside the screen stays visible on the canvas, dimmed, and can be grabbed (it disappeared behind the
  edge before); the problem list names it, because the device cuts it off and lets the screen scroll.
- Designer: "Convert to a light theme…" / "to a dark theme…" (Project tab > Theme) - every colour written on the screens turned over in
  lightness with its hue kept, accents kept, dark text added to buttons whose background became light (#187).
- The names of the user levels can be `"@ID"` of `texts` and follow the language shown (`sys.user.level_name`, the login and Users screens).
- `recipes.messages`: the texts of `sys.recipe.status` in the project's language, or as `"@ID"` of `texts`. `--check` names an unknown key and
  an `"@ID"` that is not in `texts`, here and in the level names.

**Fixed**

- `--check` called a `goto` to a page of the system settings (`"__system"`, `"__system_driver_plc"`) an unknown screen; the test
  projects of 0.2.1 showed it. A driver's page is checked against the drivers of the project.

## 0.2.1 - 2026-11-29

The programs are the same as in 0.2.0. What comes with them changed: test projects for trying the drivers with a real PLC, and
smaller packages.

**Added**

- `docs/plc-testing.md` and `projects/plc_check/` (s7, enip, slmp, fins): how to try a driver with a real PLC safely - a test project per
  driver that only reads, except in a test area the tester creates - and an issue form to report it. Made with `tools/gen_plc_check.py`.
  The address of the PLC is set on the screen (button "Set the PLC address"); until then the project connects to nothing.

**Changed**

- The packages leave out the demo videos of the READMEs (7.8 MB): 0.2.0 was twice the size of 0.1.1 because of them.

## 0.2.0 - 2026-11-29

For China and North America: Simplified Chinese on the device, and a driver for EtherNet/IP (Rockwell Logix, Omron NJ / NX).
The alarm list gets an equipment column and the project's colours.

**Changed**

- `trend`: a legend that does not fit next to the buttons now goes on a row of its own, so the chart above it is about 30 px lower
  where that happens. `"legend": false` keeps the old height (and shows no legend).
- `alarm_list`: the columns line up from row to row (each is as wide as its widest cell), so the message column may start a little
  further right than before.

**Added**

- **Simplified Chinese** for the system settings screens, the login screen and the keyboard's keys (`"system_language": "zh"`, or a
  project whose language is `zh`). The translation has not been read by a native speaker yet.
- A font for Simplified Chinese comes with the designer (Noto Sans SC, the hanzi of GB 2312, 1.7 MB).
- `README.zh-CN.md`: an overview in Simplified Chinese (also in the packages), with the video in Chinese.
- `trend`: a name for each line in the legend (`"tags": [{ "tag": "p", "label": "Pressure" }]`), and `"legend": false`.
- Alarms (#130): `equipment` of an alarm and an `equipment` column in `alarm_list`; `colors` of `alarm_list` / `alarm_banner` (per severity,
  the text, the cleared and the history rows); `labels` `"severity.<name>"` translates the severity words. The columns of the list line up.
- Driver **`enip`** (EtherNet/IP, CIP explicit messages): tags of a Rockwell ControlLogix / CompactLogix or an Omron NJ / NX by
  name, as in Studio 5000 (`Tank_Level`, `Program:Main.Count`, `Line.Speed`, `Values[3]`, a bit `Flags.5`). The type is the PLC's:
  BOOL, SINT .. LINT, USINT .. ULINT, REAL, LREAL, the STRING of Logix (and, read only, the strings of Omron); many tags in one
  Multiple Service Packet, the route to the CPU (`"path": "1,0"`, or none), `write_ranges` by tag name, the Addresses page.
  **Tested against a fake PLC and against cpppo's simulator; not yet against a real controller.**
- `projects/bottling`: a screen an AI made from one request, with the picture and notes of every round (`renders/`), and the video of it
  at the top of the README.

**Fixed**

- `trend`: a legend that did not fit next to the buttons was cut off (at the documented smallest width of 400, even a short tag name). It goes on a
  row of its own now.
- `chart`: `min`, `max` and the values were drawn as whole numbers - 3.2 on a 0 to 6 axis was drawn at 3. Decimals are drawn as they are now.
- The tests on Linux: a write to a socket the other end had closed ended the test program (SIGPIPE). The runtime was not affected
  (it ignores SIGPIPE); its TCP link now also sends without it.

## 0.1.1 - 2026-11-28

For users in Europe: a driver for Siemens S7, German on the device, accented letters, and dates and numbers written the local way.
One fix that matters for safety (first item).

**Security**

- **FINS and SLMP: a `"write_ranges"` without a valid range let every write through.** `write_ranges` limits what the HMI may write
  to the PLC. With a list that named no valid range - a typing mistake in every entry, or an empty list - the log said "nothing can
  be written", and everything was written. Now such a list allows nothing, as it says. If you use `write_ranges`, run
  `hml_runtime <project.json> --check` and look at the log once: a project that relied on the mistake stops writing.

**Changed**

- See above: a project whose `write_ranges` has no valid entry no longer writes to the PLC.
- The "Apply" button in the head of the system screens is as wide as its word; "Refresh" on the USB page is a sign.

**Added**

- Driver **`s7`**: Siemens S7-300 / 400 / 1200 / 1500 over S7comm (ISO-on-TCP, port 102). Addresses as in TIA Portal
  (`DB1.DBW4`, `M0.0`, `IW2`, `QB0`; the German `E` / `A` too), bool / 8 / 16 / 32-bit integers / float / STRING, `write_ranges`,
  the Addresses page. S7-1200 / 1500 need "PUT/GET communication" permitted in the CPU.
  **Checked against a simulated PLC and against the Snap7 server, not yet against a real Siemens PLC.**
- **German** for the system settings screens, the login screen and the keys of the on-screen keyboard (`"system_language": "de"`, or
  a project whose language is `de`), with a font that has ä ö ü ß. The translation has not been read by a native speaker yet.
- The on-screen keyboard has a key "äé" for the letters with accents of Western Europe (ä ö ü ß é è ñ ç å ø …, capitals, €), when
  the font of the project has them.
- `"locale": { "date": "dmy" | "mdy", "decimal": "," }` in `project.json`: how dates and decimal numbers are written on the
  screen and typed (28.11.2026, 12,5). What is stored and exported keeps one form. In the designer: Project tab > "Dates and numbers".
- Every package of a release has an attestation of where it was built (`gh attestation verify <file> --repo bamchoh/tsukuraku`).
- The Windows programs carry their product name and version (Properties > Details).
- `CHANGELOG.md` and `docs/` (the quick start) are in the packages.

**Known limits**

- As 0.1.0: the programs are not signed; no driver for EtherNet/IP.
- With `locale`: the rollers of `datetime_input` stay in the order year, month, day; there is no 12-hour clock.
- The keyboard cannot type the letters of Central and Eastern Europe, Cyrillic or Greek.

## 0.1.0 - 2026-11-28

The first public version. Tsukuraku is work in progress (0.x): it works, and it still changes.

**What it is**

- **Designer** (Windows): screens, tags, drivers, scripts, logs, users, recipes and texts of a project; preview and run with the
  real runtime; a problem list; deploy to a device.
- **Runtime**: Windows, Linux x64 and Raspberry Pi (aarch64, framebuffer). The same project runs on all of them.
- **An AI makes the screens**: a project is text, the runtime checks it (`--check`) and draws it to a picture (`--render`), and the
  skill (`skills/hml-screens`, English) tells an assistant how. The designer's **AI** button hands it over.
- **Drivers**: Modbus TCP / RTU / ASCII, SLMP (Mitsubishi MELSEC), FINS (OMRON), OPC UA client and server, MQTT; a simulation.
- **Widgets**: labels, buttons, switches, sliders, meters, charts (trend, bar, XY), tables, alarm list and summary, recipe table,
  log view, date and time input, images, popups, templates, animations.
- **On the device**: alarms, data log, operation log, system log (SQLite, CSV export), recipes, schedules, sound, mail, log upload,
  data transfer between PLCs, Lua scripts, users with levels and PINs, several languages, a screen saver, remote view (VNC).
- **System settings on the device** (hold the top left corner): network, display, users, drivers, tags, addresses of a PLC,
  deploy, update from a USB memory. In English or Japanese, dark or light after the project.
- **Deploy**: over SSH, or directly over TLS with fingerprints on both sides and a question on the device's screen
  (also for a new runtime). `--capabilities` says what a project may do before it is run.
- **Fonts** for Japanese and for the languages of Europe come with the designer.

**Security**

Three problems were found in a review and fixed before this first release; no released version has them. They are published as
advisories for those who built from source before 2026-11-26 (commit 62296eb):

- The designer read and wrote files outside the project through paths in `screens` of a project made by somebody else.
- A project could open remote access (VNC) to the device on the network with a password known to its author.
- A Lua script could use up the memory of the device.

**Known limits**

- The programs are not signed: Windows warns when the designer is started for the first time.
- The system screens and the designer are in English and Japanese only.
- No drivers yet for Siemens S7 and EtherNet/IP.
