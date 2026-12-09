**Changed**

- `inc` / `dec` / `toggle` of a PLC tag read the PLC first (#531): each press is one request in the driver's queue, in the
  order pressed among the other writes - when its turn comes the driver reads the address, computes from what it read (at
  the tag's `min` / `max`, as before) and writes. Three presses before the next read count three (0.13.0 wrote the same value
  three times: +1). `set 100` then `inc` writes 101; `inc` then `set 100` leaves 100; `[set 5, inc, set 7]` in one action list writes 5, 6, 7
  (a `set` after an `inc` no longer takes the place of one before it). The value read is shown as a read. A
  refused read or write stops that press with the "Not sent" badge; a timeout makes the connection again and drops the
  presses that waited - they are never sent later. A press to a unit whose latest read got no answer (Modbus RTU / ASCII,
  a gateway; also while the unit rests between reads) is refused at once with "Not sent: <tag> (no answer)" - nothing is
  read or written: on a serial line the late answer to the read that timed out was taken as the press's read, and a value
  nobody chose was written (Q7-1). A press whose own read gets no answer is handled as a round's read that got no answer:
  the unit rests between reads, so the round does not take that read's late answer as another tag's value (Q8-1). Once
  the unit answers a read, the presses go to it again. Every PLC driver: Modbus TCP / RTU / ASCII, SLMP, FINS, S7, EtherNet/IP,
  the OPC UA client. Each press now costs one read more on the line.
- `inc` / `dec` / `toggle` of a tag the PLC does not read back (`"access": "wo"`) or of an MQTT `subscribe` tag are refused
  ("Not sent: <tag> (not writable)") and are a `--check` problem: they would count from an old value. Write such a tag with
  `set`. A tag of the HMI counts from what it holds, as before.
