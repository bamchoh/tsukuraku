**Changed**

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

**Fixed**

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
