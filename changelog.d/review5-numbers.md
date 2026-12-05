**Changed**

- A number as text is made in one place now, and is never rounded to six digits (it was `%g`): an `int` tag is a whole
  number with every digit (`1000000`, it was `1e+06` on a numeric display), a `float` the shortest text that reads back as
  the same number (`123456.7`, it was `123457`; `1234567.891`, it was `1.23457e+06`), written out in full from 0.000001 up
  to 1e21. That is what a screen shows without a `format` / `decimals`, what MQTT publishes, what a transfer puts into a
  string tag, what the alarm log, the operation log, the CSV exports (they were cut at ten digits) and the System pages
  hold. A float that a script or a `scale` computes and that is shown without a format has all its digits now
  (`33.333333333333336` where `33.3333` was shown; on a screen at most 15 significant digits, so 0.1 + 0.2 is `0.3`): give
  such a display `decimals` or a `format`. A program that reads the MQTT payloads or the CSV files gets more digits, and
  no exponent below 1e21.
- A 32 bit float read from a PLC (REAL of Modbus, S7, SLMP, FINS, EtherNet/IP; Float of OPC UA) is taken as the number
  it stands for: `20.1`, not `20.100000381469727`. The tag, the logs and MQTT hold `20.1`; written back it is the same
  float. A script that compared such a value with the long form sees the short one.
- An input field (`numeric_display` / `text_display` with `input`) that is confirmed with OK without anything typed writes
  nothing and leaves no entry in the operation log. It wrote the text it showed - the rounded value: `1234567` became
  `1234570`, and with `"decimals": 1` a tag of 0.15 became 0.1. A project that used "tap, OK" to send the shown value
  again: type the value, or use a button with `set`.
- A fraction for an `int` tag, a number outside the limits of the tag and what is not a number are refused by every writer
  of a typed or a sent text, in one check: an input field, System > Tags (`12.7` was written as 13), `--set` (the same), a
  scanned code for the scanner's `tag`, a recipe (typed or imported), MQTT, a client of the OPC UA server, a script that
  assigns a text to a number tag (`tag.n = "12.7"` is an error of the script now; `tag.n = 12.7` rounds as before), and
  a transfer from a string tag to an `int` tag (`"12.6"` is "bad value", it was written as 13 - a transfer from a float
  tag still rounds).
- System > Tags: nothing is written while the device of the tag is away - the page says "Not written: no connection to
  the device.", the badge says "Not sent", and the operation log records that it was not written (it said `tag = value`
  in green and recorded a write the PLC never got). The values of such a device are grey in the list. TRUE and FALSE
  are red, as Write is, and stand at the right of the bar.
- `popup` with `"set"`: a tag whose device is away is not written (it changed on the HMI only), as `set` is not.
- `dropdown` / `roller`: a bound value that is none of the options is shown as `? (7)` - 7 was shown as the last option,
  -1 as the first. The roller has that text as one more entry while it lasts; rolling to it writes nothing.
- A colour `map` (`bg_color`, `text_color`, `border_color`, `image_recolor`) without `default`: a value that is not in
  the map gives the widget its own colour back; it kept the colour of the value before. `--check` reports such a map on
  a number or a text tag: give it a `default` (the colour of "unknown").

**Fixed**

- `--check` said "the project has no alarms" for an `alarm_banner` / `alarm_list` with `"alarms": {}`, which is enough
  for the runtime's own "No connection" alarms.
- Opening the number pad wrote a "Deprecated" warning of LVGL to the log every time.
- The trend showed a value of a million or more at three digits (`1.23e+06`), the cells of a log view at six.
