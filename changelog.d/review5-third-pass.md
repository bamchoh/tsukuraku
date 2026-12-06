**Fixed**

- Modbus: a device that gives no answer to a request longer than it takes, or closes the connection on it, or a slow line
  where the answer of a block takes longer than `timeout_ms`, was never connected again since neighbours are read in one
  request (the HMI reconnected for ever, every value greyed). A block of several items that fails in any way is read item by
  item at once; one the unit did not answer (or closed the connection on) while it answers its items one by one is read item
  by item for the rest of the run, as 0.9.1 read every item, and the connection stays. RTU / ASCII the same.
- Modbus: a passing refusal (exception 6 "busy" once) or a PLC that refuses every address for a while (program mode) no
  longer cuts the blocks for good: an address refused by itself joins its block again once it is read, a block is halved
  only for a definite answer (exception 1 / 2 / 3, a short or wrong answer) or a passing one three rounds in a row.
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
- Modbus: a unit that did not answer (or closed the connection on) a block is read item by item for the rest of the run;
  the log says it once ("a request for 20 registers from holding:0 got no answer ..."). Lower `poll_ms` or fewer rows if
  the rounds get long; nothing else to do.
- A stale button no longer shows its own colour (a bound `bg_color` either) while its value is old: it is grey until the
  device answers again.
- Designer / `--check`: the driver's own `"swap_words"` (never used) is advice to remove it - that changes nothing. "Use as
  default_swap_words" asks first: it swaps every 32-bit value of the driver after the next deploy, only for a device whose
  values have been wrong all along.
