**Changed**

- Number and text fields with `"input": true` (`numeric_display`, `text_display` ...): **only OK / Enter writes the value**.
  The focus leaving the field (a touch on anything else) wrote it too - a half-typed number went to the PLC, and that touch
  acted as well. Leaving now discards what was typed, with a red note "Not written: confirm with OK". Tell operators to
  confirm with OK; a screen whose workflow relied on "type, then press a button" needs the OK in between.
- Recipes: "written and checked" is said only for values the driver has read from the PLC after the write. With the
  connection lost in the middle of a download it was said for a recipe of which two of five values had arrived; now the
  status is "NOT checked: connection lost" with the items, and when the PLC is back it names the values that did not
  arrive. `sys.recipe.<book>.written` is set when the check has succeeded (empty while it runs and when it fails), for
  recipes of PLC tags with `verify_ms`: a screen or script that reads it right after `recipe.write` must wait for it.
  New key `not_checked` in `recipes.messages`.
- S7 and EtherNet/IP: a value that does not fit its address is not written (as Modbus, FINS and SLMP did). S7 wrote what
  was left after wrap-around (40000 into an INT arrived as -25536, 300 into a BYTE as 44), EtherNet/IP limited it to the
  range without a word. A text longer than its address (S7, FINS, SLMP, Logix STRING) is not written either - it was cut.
  The log says by how much, and the badge names the tag ("Not sent: speed (does not fit the address)"). Give such tags
  `min` / `max` so that the value cannot be entered at all.
- Alarm banner and `sys.alarm.latest`: the most severe alarm first, then an unacknowledged one, then the newest. It was
  the newest unacknowledged one whatever its severity: a warning took the place of a critical alarm.
- Text that is not a whole number is no number: `Value::parse` and everything on it (the System monitor page, recipe
  values typed or imported, MQTT payloads, `--set`) took the part it understood ("1.2.3" was 1.2, "12abc" was 12).

**Fixed**

- A switch, slider or input field of a tag whose PLC is away changed the tag on the HMI as if the PLC had it. The write
  is refused like a button's `set`: the tag keeps its value, the widget shows it again, the badge says "Not sent".
- A number field wrote 0 for "-" or "." and 1.2 for "1.2.3". Nothing is written now ("Not written: not a number"); a
  `textarea` on a number tag no longer writes 0 while "-5" is typed or when it is emptied.
- A tag whose address the PLC refuses (a Modbus exception) kept its initial value, shown as good, and its alarm waited
  for ever. Such a tag - and any tag that got no value although the driver has read everything - is greyed like an
  offline one and named in the badge ("No value: ..."), `sys.comm.no_value` counts them, and an alarm on it says
  "NOT CHECKED" in the log and in the badge (`sys.alarm.unchecked`).
- While a PLC is away, lamps made with `bind.bg_color` / `text_color` / `border_color`, `visible`, `enabled`, an
  `animate` `when` or a condition comparing with a PLC tag stayed bright on the old value: every kind of binding is
  greyed now, as texts and bars were.
- Alarm shelving: with the clock set back, a shelved alarm stayed shelved for as long as the clock went back. A shelving
  never ends later than its own length from now (also when read back after a restart); the list shows the day when
  the end is not today.
- NaN or an infinity written to a bool or int tag (0/0 in a script, a broken value from a device) became "true" / an
  arbitrary integer. It is not written; the tag keeps its value and the log says so.
