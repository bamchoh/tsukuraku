**Changed**

- Modbus TCP with several units behind a gateway (#523): a unit that does not answer a read within `timeout_ms` is that
  unit's problem, as on a serial line - its tags are greyed ("No value", alarms on them not checked), the badge names it
  ("plc unit 2: no answer"), it is asked again in the next round, and the other units are read on over the same
  connection. 0.13.0 closed the connection and made it anew at every such timeout: `status_tag` went off, every tag of
  the driver was greyed, and the units after the silent one in the map were never read. A write to the silent unit is
  sent and told "Not sent: <tag> (no answer)" without making the connection anew. A device addressed directly (one unit)
  behaves as before: its timeout makes the connection anew.
- One rule for when a line or a connection is made anew, for Modbus TCP, RTU and ASCII: when no unit has answered its
  latest read (an exception answer, also a gateway's 0x0A / 0x0B, counts as an answer; a unit not asked yet does not). With
  one unit that is its timeout. It replaces "a whole round in which no unit answers" of a serial line: a line with one unit
  is opened again at its first timeout (the rest of the round is not asked first), and "unit 1 does not answer" is no
  longer said before the reconnect line. Making it anew is a start: no unit is kept as "not answering".
- Modbus TCP: an answer that comes after `timeout_ms` (it carries the transaction id of the request that was given up)
  is dropped, and the driver goes on waiting for the answer to the request on the wire. The ids of the last 16 requests that
  timed out are remembered until the connection is made anew. An answer with an id that was never given up, a broken
  header or a frame of a wrong length still makes the connection anew, and so does a frame cut short by the timeout
  (0.13.0: "timeout"; now "a frame cut short"). Modbus RTU / ASCII have no transaction id: a unit that answers later than
  `timeout_ms` needs a longer `timeout_ms` (README).
