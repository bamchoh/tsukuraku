**Changed**

- A code scanned into the scanner's `tag` and a value written in System > Tags go the way a screen's write goes now
  (issue #452): the tag changes only after every check that could keep the value from the device. What is different:
  - A row that does not write the tag (`"access": "ro"`, a Modbus input, an SLMP bit of a word) and a row outside
    `write_ranges` are refused before the tag changes ("Not sent: <tag> (not writable)" / "(not in write_ranges)"; System
    > Tags also says "Not written: the driver does not write this tag." / "... not in write_ranges."). The tag showed the
    value, and SLMP, FINS, S7 and EtherNet/IP said nothing.
  - While the driver has not read its PLC yet since the connection came, nothing is written ("(no connection)"); the tag
    showed the value until the first read.
  - A scanned code the tag does not take (no number, a fraction for an `int` tag, outside the limits) is said on the
    screen too ("Not sent: <tag> (invalid value)"), not only in the system log; the operation log has one line for each
    scan written into `tag` or refused, with `***` for the values. The code itself is in no log (it may be the number of
    a badge or a card): the system log says what was wrong with it ("the value given is not a whole number" ...).
  - System > Tags: the tags the runtime reports (`sys.screen`, `sys.alarm.*`, `sys.user.*` ...) are still not written,
    now with the badge and a line in the operation log, nor the fields of the other system pages (the tag store's guard
    lets only a person typing on that page write them); the other `sys.` tags are written as from a screen (`sys.lang`,
    `sys.sound.*` ...). Every refusal is a `monitor` line in the operation log ("(not written:
    ...)"); a write to a tag of the HMI that already held the value is not logged any more.
  - `sys.health.*`, `sys.comm.*` and `sys.log.*` count as tags the runtime reports: not written by a screen, a script or
    System > Tags ("(not writable)"). They are what the device and the drivers report; System > Tags never wrote them,
    and the one rule would have let it.
