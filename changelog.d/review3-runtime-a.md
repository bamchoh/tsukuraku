**Changed**

- Esc ends the runtime only in a window: in full screen (a kiosk) it does nothing, in a text field it cancels the edit. A
  quit is written to the operation log.
- A `"severity": "critical"` alarm cannot be shelved unless its item says `"shelvable": true`.

**Fixed**

- Shelving with reasons took the first reason when nobody chose one: no reason is chosen at first, and the times wait for one.
- A number typed out of the range of a field (its `min` / `max`, the tag's limits) was written as the nearest limit without
  a word: it is not written, and a red note says the range. The range is shown above the field while it is edited.
- A damaged `logs/system.db` stopped the system log for good: it is set aside and a new one is started, as the other logs do.
- A script that never ends was cut every time and run again, and the screen nearly stood still: after 3 timeouts in a row it
  is stopped until the project is loaded again (the system log says so).
- The same log line again and again (a failing script) filled `hml.log`: repeats are counted and said in one line.
- The log page's paging buttons and level choice are 48 px high (were 40).
- An alarm with a procedure on a narrow banner or list: the procedure button shows only its symbol and a narrow banner
  leaves out the time, so the message can be read; a long message in the list is one line instead of two half ones.
- The deploy asks again when a project writes to other addresses, or its `write_ranges` / `allow_system_write` change (the
  fingerprint covers them; a project that writes to a device is asked about once more after this update).
- `--check` and the designer's problem list name a PLC driver that writes without `write_ranges`, and `allow_system_write`.
