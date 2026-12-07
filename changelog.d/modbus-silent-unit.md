**Fixed**

- Modbus RTU / ASCII with several units on one line: when one unit stopped answering while the others did, its tags kept
  their last values shown as good ones, alarms on them stayed active and counted as checked, and a write to one of them
  ("inc b") changed the tag on the screen although it never reached the unit - the only sign was "Not sent: b (no answer)"
  for 10 s. Until the unit answers a read again, its tags have no value now (greyed, "No value", alarms on them not
  checked, `sys.comm.no_value`), a write to one of them is refused before the tag changes ("Not sent: b (no answer)"), and
  the badge names the unit ("line unit 2: no answer"). The same for Modbus TCP through a gateway to several units, for a
  unit the gateway says does not answer (exception 0x0A / 0x0B; it was taken for a refused address).
- Every PLC driver: a write that got no answer left the tag showing the value that was not sent. A tag the driver reads has
  no value now (greyed, "No value") until it is read again; a tag only written (`"access": "wo"`) keeps it.
- A command from MQTT or a write of an OPC UA client that came while the drivers were stopped (a reload, System > Driver
  Apply) could look at a driver already deleted, and was then taken as written without reaching the PLC (seen in the
  tests as a race). The driver it asks is held until the check is done.
- `tools/compare`: `fake_modbus.py --framing rtu` (a Modbus RTU line through TCP) and the plan steps `silent+<unit>` /
  `answer+<unit>`; scenario `rtu_silent_unit`. Its differences from 0.9.1 are the fix above: `b` no longer shows 10 (never
  sent) after "inc b" to the silent unit, and `sys.alarm.unchecked` / `sys.comm.no_value` are 1 while the unit is silent.
