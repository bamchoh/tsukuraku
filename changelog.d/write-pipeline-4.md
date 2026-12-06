**Changed**

- A script's `tag.x = v` and `--set tag=value` of a normal start write the way a screen's write goes now (issue #452):
  every check that could keep a value from the device is made before the tag changes. What is different:
  - Scripts: a number is checked as a text was. Outside the tag's `min` / `max` it is an error of the script and is not
    written (`tag.speed = 250` was written as 100 without a word, `tag.speed = "250"` was an error); so is a fraction
    for an `int` tag (`tag.count = 12.7` was written as 13; `26 / 2` is 13.0, a whole number, and is written), and
    `nan` for a bool tag is an error too. Fit the value in the script (`math.min`, `math.floor`), or catch the error with `pcall`.
    The words of a bool are taken in any case, as everywhere else (`"TRUE"`, `"On"` were errors in a script).
  - Scripts: a write the device cannot take now - no connection, its row is `"access": "ro"` (or a Modbus input, an
    SLMP bit of a word) or outside `write_ranges` - is not written and is no error: the tag keeps its value, the script
    goes on, the log says it once per tag and reason (again after a write of the tag went through) and the "Not sent"
    badge names the tag. Before, the tag showed the value although nothing was sent (Modbus said so for
    `write_ranges`; SLMP, FINS, S7 and EtherNet/IP said nothing). A script that writes a PLC tag to play the machine
    while the PLC is away (the demo's `pump`) no longer moves that tag.
  - A `startup` script and `--set` that write a PLC tag before its driver read the device since the start: as before,
    nothing is sent; now the tag keeps its value too (it showed the value until the first read), the log says
    "'plc' has not read its device since the start", and no badge is shown (it is the start, not a write that failed).
  - `--set` of a normal start refuses a tag the runtime reports (`sys.screen`, `sys.datetime`, `sys.alarm.*` ...:
    they were set and overwritten by the runtime) and a row its PLC does not write, says why in the log
    (`--set: 'x' is not written: ...`) and has a `write` line in the operation log. `--check --set` is unchanged: it
    draws a state, writes to no device, and may set any tag.
  - The operation log has no line for a script's write, written or refused, as before (the action that ran the script
    has its `script` line).
- `tests/compare` has a new scenario pinned against v0.9.1, `mb_script_writes` (a script writes a PLC tag in range,
  outside `min` / `max`, a fraction for an int, a text, a read-only row; a startup script and `--set` write PLC tags
  before the first read): the two refused numbers above are the difference, `tools/compare/expected/mb_script_writes.txt`.
