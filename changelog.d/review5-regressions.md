**Changed**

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

**Fixed**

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
