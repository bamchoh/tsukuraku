**Changed**

- A command from MQTT (a message on a subscribed topic) and a write of an OPC UA client to the server go the way a
  screen's write goes now (issue #452): every check that could keep the value from the device is made before the tag
  changes. They are outside access: nobody at the panel did it, so a refusal gets no "Not sent" badge and no line in the
  operation log (as before, neither has one) - the peer is answered instead. What is different:
  - OPC UA server: a write that is not written is answered with a Bad status that says why, and the tag keeps its value.
    It was `Good` (and the tag showed the value) when the tag's PLC was away or not read yet, when its row is
    `"access": "ro"` (a Modbus input, an SLMP bit of a word) or outside `write_ranges`, and when the tag is one the
    runtime reports (`sys.screen`, `sys.alarm.*` ...) or a field of a system page - although nothing reached the PLC:
    `BadNotWritable` for the tag and the row, `BadNoCommunication` for a PLC that is away, `BadWaitingForInitialData` for
    a PLC that is connected and not read yet. Unchanged: `BadNotWritable` for an `ro` node and for every node with
    `"security": "none"` without `allow_insecure_write`, `BadTypeMismatch` for another type, `BadOutOfRange` for a value
    outside `min` / `max`, NaN and a text over 256 bytes.
  - MQTT: such a command is refused the same way (the tag keeps its value; it showed the command until the PLC was read
    again, and the log said `mqtt: x = 7` as if it was taken). The log says it once per topic and reason
    (`mqtt: 'cmd/sp' -> sp refused: no connection to 'plc'`), again after a command of that topic went through. Such a
    command (or a client's write) could also bring up a "Not sent" badge from the PLC's driver ("no connection"; Modbus:
    "not in write_ranges"); that badge is gone. Unchanged: a value that is no number, outside `min` / `max`, over 256 bytes or not UTF-8 is
    refused and logged at every message, retained messages are ignored unless `accept_retained`, exact topics only.
- `tests/compare` has a new scenario pinned against v0.9.1, `mqtt_in_writes` (a fake broker sends commands to PLC
  tags: in range, out of range, to an `ro` row, to a PLC that is away, while the PLC is down): what the PLC gets is the
  same; the tags that showed refused commands are the difference, `tools/compare/expected/mqtt_in_writes.txt`. The fake
  broker (`tools/compare/fake_mqtt.py`) sends messages of a scenario's `broker_send`.
