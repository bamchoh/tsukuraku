**Changed**

- What a screen writes to a tag - a widget (a field, a slider, an arc, a list, a switch, a checkbox), a button's `set` /
  `toggle` / `inc` / `dec` (also in `on_release`), a popup's `set`, the date / time widget and the actions of a schedule or
  of the scanner's `on_scan` - goes one way now (issue #452): the tag changes only after every check that could keep the
  value from the device, and never shows a value that was not sent for one of them. What is different:
  - The `value` of a `set` (a button, a popup, a schedule) that the tag does not take is not written: outside the tag's
    `min` / `max` (it was written as the nearest limit), a fraction for an `int` tag (it was rounded), a text that is no
    number for a number tag (`"1x"` was 0). The badge says "Not sent: <tag> (invalid value)"; `--check` and the designer
    named such a constant before and now say "it is not written". The choice of a dropdown or a roller outside the tag's
    limits is refused the same way (a red note). Only a slider, an arc and `inc` / `dec` stop at the limits.
  - A row that does not write the tag - `"access": "ro"`, a Modbus input, an SLMP bit of a word - and a row outside
    `write_ranges` are refused before the tag changes, for every PLC driver: "Not sent: <tag> (not writable)" /
    "(not in write_ranges)". SLMP, FINS, S7 and EtherNet/IP said nothing and the screen showed the new value (Modbus said
    "not in write_ranges" but showed it too).
  - While the driver has not read its PLC yet since the connection came, a write is refused as while it is away ("Not
    sent: <tag> (no connection)"); the tag showed it until the first read, and nothing was said.
  - A tag the runtime reports (`sys.screen`, `sys.alarm.*`, `sys.user.*`, `sys.mail.*` ...) is not written by a widget or
    a popup's `set` either - only a button's `set` refused it ("Not sent: <tag> (not writable)").
  - The operation log has one line for each such write, written or not ("(not written: invalid value)", "(not written: no
    connection)" ...): a popup's `set` is in it now, and a write to a device also when the tag held that value already
    (it was sent). A value typed into a field that the tag does not take is in it too.
