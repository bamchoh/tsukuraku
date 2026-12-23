**Changed**

- `--check --usability` may list more for the same project (it is advice, the exit code stays): text on a panel whose
  `bg_color` follows a tag is measured at each value of the `map`, and an `alarm_banner` with `"ack_on_tap": true` counts as
  a widget to press (its size, its distance to a stop button).

**Fixed**

- `--check --usability`: a text and its panel that change colour with the same tag were measured with the colours of two
  different values - a dark "Waiting" on yellow was reported as dark on green.
- Scenarios (`--test`): `press` on an `alarm_banner` right after its alarm came acknowledged nothing, as the banner shows
  an alarm up to 250 ms late. The press finds the alarm now. On the device nothing changes.
