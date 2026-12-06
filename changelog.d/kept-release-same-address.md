**Fixed**

- Drivers: a held button whose tag is written to a write-only command row (`"access": "wo"`, e.g. coil 100) and read from
  another row for feedback (e.g. discrete input 100) - the usual command + feedback pair. When the button was released while
  the connection was away, the OFF was not sent when it came back if the feedback read OFF (the PLC had stopped the drive on
  the lost link): the command coil stayed ON. A kept release is now judged "held by the device already" only by a read of
  the address it is written to (same area, address, bit, unit, type, scale and offset), and only for a tag that is read
  nowhere else. A tag that is never read there, or is also read at another address (a feedback row beside a `"wo"` or
  `rw` command row), gets its release sent when the connection is back, as in 0.9.1, and a release the device refuses
  is not kept but said once, as for any write-only row (#434 Y10).
