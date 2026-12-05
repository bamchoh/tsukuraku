**Changed**

- Held buttons (`on_press` ON / `on_release` OFF): an OFF that the PLC refuses - a Modbus exception such as 06 "busy", an
  end code of SLMP / FINS, an error of S7, EtherNet/IP or OPC UA - was given up, and the PLC kept the ON. It is kept now
  and asked again after 1, 2, 4, 8 and 16 s, then every 30 s, until the PLC takes it or the tag is written anew; the badge
  says "Release waiting to be sent: <tag> (refused by the device)" all that time. A release whose address the PLC does not
  have is therefore asked every 30 s for ever, with the badge up: correct the address (or the PLC's write protection).
- Alarms: a `suppress_tag` that holds no value of the machine (its address is refused, its driver is away for 3 s or more)
  does not suppress any more - the alarm is raised and counts as "not checked". An alarm that was silently suppressed this
  way comes now: look at the suppress tag's address when an alarm appears that never did.
- Alarms: `sys.alarm.unchecked` also counts the alarms of a driver whose connection is away (it counted only tags a
  connected PLC gives no value for), the badge shows "Alarms not checked: n" for them too, and an `alarm_banner` /
  `alarm_list` with nothing else to show says "Alarms not checked: n" instead of its "No alarms" text. A project that
  compares `sys.alarm.unchecked` with 0 sees it rise while a PLC is away.
- `datetime_input` writes only what was turned. What the widget has no roller for stays as the tag has it: the seconds
  without `"seconds": true` (they were set to 0), and the time of day of a number or text tag shown with `"mode": "date"`
  (it was set to 0:00; a tag that holds a date only, or 0, still gets 0:00). A project that relied on the seconds being
  cleared: give the widget `"seconds": true`, or clear them in a script.

**Fixed**

- Held buttons: "Apply" on System > Driver threw away the OFF that was waiting for a PLC that is away (or refuses it): the
  badge went, and the PLC kept the ON after it was back. The waiting release goes to the new driver of its tag now and is
  sent first.
- Held buttons: a release was written at the reconnect also when its press had been refused for want of a connection (a 0
  for a 1 the PLC never got). Nothing is kept for such a press now.
- Alarms: with `"comm_alarm": false` and the badge folded or off, the banner and the list said "No alarms" while the PLC
  was away and nothing could be checked.
- `datetime_input`: a touch on a roller that did not turn it wrote the tag (and cut off its seconds or its time of day), and
  a turn was written to the tag while its PLC was away, where every other widget is refused. Neither writes now; the second
  is said on the screen ("Not sent: <tag> (no connection)").
