**Fixed**

- A held button's release (`on_release`) for a row that is never read (`"access": "wo"`) that the device refuses is not
  asked again (as in 0.9.1): asked again it switched off what another station had switched on. It is said once in the log
  and as "Not sent: <tag> (refused by the device)".
- A release kept while the connection was away is sent when the device is back only after the device was read once: if it
  holds the release's value by then (its program or another station reset it), the release is over and not sent.
- `sys.export.error`: a failed export or upload stays an error until a job of the same kind ("Upload a", "Data log fast")
  ends well; another job that goes well in the same run hid it. The status keeps naming the failure. The log no longer asks
  "(is it switched on?)" for a log whose file could not be written.
- A stale button whose text is a PLC value is drawn plainly stale: one dark grey with a light edge and white text (8.4 : 1),
  its fill too (it stayed as live and its text read 2.9 .. 3.6 : 1, dark text on the theme blue looked live). A colour that
  changes while a widget is stale (`bind.bg_color` of a local tag) makes its texts be looked at again at once (1.27 : 1).
- A driver that is not started because an address is out of range says so on the badge and on its System > Driver page
  ("Not started: unit_id 300 is out of range (0 .. 255)") instead of looking like a cable fault.
- Designer: a problem of a row far down a long table (a tag, a row of a driver's map) goes to that row; a long map on a
  driver's page draws the rows it is scrolled to, and a change in a row no longer jumps to the top of the page.

**Changed**

- Driver addresses written as a text are read as 0.9.1 read them again: `"port": "502"`, `"unit_id": "1"` as the number,
  a row `"unit_id": true` as 1 (null, a list or an object: the default) - the driver starts. `--check` advises to write
  the number. A text that is no number (`"port": "abc"`) still keeps the driver from starting. Nothing to do for a project
  that ran on 0.9.1.
- A stale button no longer shows its own colour (a bound `bg_color` either) while its value is old: it is grey until the
  device answers again.
- Designer / `--check`: the driver's own `"swap_words"` (never used) is advice to remove it - that changes nothing. "Use as
  default_swap_words" asks first: it swaps every 32-bit value of the driver after the next deploy, only for a device whose
  values have been wrong all along.
