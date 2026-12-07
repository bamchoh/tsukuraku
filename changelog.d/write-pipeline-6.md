**Changed**

- A value that the PLC's address does not hold is refused before the tag changes, for every writer that goes the one
  write pipeline (issue #452): a screen's widget or button, the OFF of a held button, a popup's `set`, a schedule, the
  scanner, System > Tags, a recipe, a transfer, a script, `--set`, MQTT and a write of an OPC UA client. "Does not
  hold" is what the driver itself would refuse when it sends: a number outside the row's type (70000 or -5 for a
  `u16`, 40000 for an `s16`, 300 for an S7 BYTE; after `scale` / `offset`), a text longer than the row's `length` /
  an S7 STRING / a Logix STRING (82), a number outside BCD (FINS `bcd16` / `bcd32`), a value that is no value of the
  EtherNet/IP tag's type. Each driver asks ONE function of its own for it - the one it makes the bytes it sends with -
  so the question before and the send cannot disagree. Before, the tag took the value (the screen showed it until the
  next read, a `wo` row for good) and the driver refused it afterwards.
  - The screen: "Not sent: x (does not fit the address)" as before, and the operation log has
    `(not written: does not fit the address)` instead of the value (it said the value was written).
  - System > Tags: "Not written: the value does not fit the address in the device." (de / ja / zh).
  - A recipe with such an item writes no item (`recipe 'A' not written: 'sp': 'plc' cannot write it: 70000 does not
    fit u16 (0 .. 65535)`); a transfer's state is `out of range`, said once (badge, log) and again when the source
    changes; a script gets no error (the tag keeps its value, the log says it once per tag); MQTT says it in the log
    once per topic; the OPC UA server answers `BadOutOfRange` (it was `Good`).
- `Tag::set` no longer puts a number at the tag's `min` / `max`: every writer for a person or the project is fitted by
  the pipeline first (refused; the nearest limit for a slider, an arc, `inc` / `dec`). What is left writing tags
  directly is the runtime itself - the drivers' reads, their status tags, the heartbeat, the simulation and the `sys.*`
  tags; the simulation keeps its values inside the tag's limits as before. A driver's `status_tag` that has limits
  without 0 / 1 in them now shows 0 / 1 (it showed the nearest limit).
- Modbus: a tag that changes although no one wrote it through the pipeline (read by another driver) no longer brings
  up "Not sent: x (not in write_ranges)" for a row outside `write_ranges` - the pipeline says it for writes.
- `tests/compare` has a new scenario pinned against v0.9.1, `mb_misfit` (writes that do not fit Modbus rows: an
  int32 into a `u16`, a negative into a `u16`, 40000 into an `s16`, a value the scale turns outside the word, a held
  button whose OFF does not fit): what the PLC gets is the same - neither release sends them -, the tags that showed
  the values are the difference, `tools/compare/expected/mb_misfit.txt`.

**Fixed**

- EtherNet/IP and the OPC UA client no longer call a value that does not fit "refused by the device" (#452 BUG-3).
  Nothing was sent; the OFF of a held button kept a lasting "Not sent: jog (refused by the device)" sign for it. When
  the type is known before (EtherNet/IP: the row's `dtype`, or the tag was read; the OPC UA client: once connected,
  the node's data type) it is refused before the tag changes as above. When it is known only at the send (an
  EtherNet/IP `wo` row without `dtype`, at its first write) it is "(does not fit the address)", for 10 s like the other
  drivers' - also for the OFF of a held button. The log line of EtherNet/IP reads
  `enip: writing 'x': Row: 70000 does not fit UINT (0 .. 65535) - not written`.
- S7 and FINS: a write whose value did not fit, found when it was sent, counted as sent (#452 BUG-10; S7's check could
  not be reached, FINS's for BCD could). It is "(does not fit the address)" now - and with the check moved before the
  queue it is not reached by a write of the pipeline at all.
- README: a write of an OPC UA client is not clamped to `min` / `max` (it is refused; the line still said clamped).
