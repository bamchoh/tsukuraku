**Changed**

- Two drivers of one name where the first is switched off (`"enabled": false`): the one that runs is `<name>#2` (switched-off
  entries count, so that switching one off moves no other name, and the settings the device keeps for each one in
  project.local.json stay with it - they were kept under `<name>#2` already). Up to 0.10.0 the running one was `<name>`:
  `sys.comm.lost.<name>` and its "No connection" alarm `comm.<name>` are now `sys.comm.lost.<name>#2` / `comm.<name>#2`. An
  alarm, a binding or a script on the old tag must name the new one (or give each driver its own `name`); `--check` says so
  for such a project, naming both tags.

**Fixed**

- Modbus: a unit with only write-only rows (`"access": "wo"`) that did not answer one write - a timeout on an RTU / ASCII
  line, a gateway answering 0x0A / 0x0B - refused every later write ("unit 2 does not answer") until a restart or Driver
  Apply, also after it answered again: nothing reads such a unit, so nothing brought it back (the OFF of a held jog whose ON
  got a late answer was refused too). Only a read marks a unit as not answering now, and any answer - to a write too - ends
  it; a write without an answer is said for itself ("Not sent: cmd (no answer)") as in 0.10.0.
- A write-only tag whose write got no answer stayed "No value" for good, its alarms not checked, also after later writes
  were answered. Only a tag that its driver reads has no value after a write without an answer; a tag it only writes keeps
  the value written (its sign is "Not sent: <tag> (no answer)"), and a tag another driver reads is not touched.
- A write refused - also the OFF of a held button, whose sign stays - because the PLC was connected but not read yet on that
  connection said "(no connection)" while the PLC's lamp was on. It says "(not read yet)" now (Japanese, German, Chinese
  too).
- `tools/compare`: scenario `rtu_wo_unit` - a unit only written goes silent at 2.5 s and answers again at 4 s; every press
  after that reaches it.
