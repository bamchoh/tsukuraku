**Changed**

- Modbus RTU / ASCII, and Modbus TCP with several units behind a gateway (#523): a unit that does not answer a read is
  asked less often, so that the other units are read at their pace. After its timeout the rounds leave it out for
  `reconnect_ms`, then twice as long after each further timeout, up to 5 seconds; a read it answers (an exception answer,
  also a gateway's 0x0A / 0x0B, too) brings it back to every round. 0.13.0 asked it in every round, and every round waited
  `timeout_ms` for it. It stays greyed and named in the badge as before. A write to it is not held back: it goes out at
  once, its "no answer" is said as before, nothing is queued or sent again, and a write it answers does not end the rest
  (reads decide). The line / connection is still made anew when no unit has answered its latest read (a resting unit
  counts as not answering), and making it anew clears the rests. One unit (a device addressed directly) is as before:
  its timeout makes the line / connection anew. No new setting: `reconnect_ms` is used.
