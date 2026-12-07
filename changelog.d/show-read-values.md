**Changed**

- A PLC tag shows only what was read from the PLC (issue #483). A write of a tag its device reads - a `ro` / `rw` row of
  Modbus, SLMP, FINS, S7, EtherNet/IP or a node of the OPC UA client - goes to that device and does not change the tag;
  the tag changes at the next read. Before, the tag took the written value at once and the screen showed it as the
  PLC's, also when the PLC then refused it, did not answer or kept another value. A tag the device does not read back
  (`"access": "wo"`) and a tag of the HMI (no device, an MQTT `subscribe`) show what was written, as before. What this
  changes, for every writer alike:
  - **Widgets** (switch, checkbox, checkable button, slider, arc, dropdown, roller, a text / number field, the date / time
    widget): what the person set stays until the result is known, then the widget shows the tag - at the next read, or
    at once when the write is refused, gets no answer, is dropped or does not fit. A refused or kept value does not stay
    on the screen. A slider or an arc held by the finger is not moved by the reads meanwhile; let go, it follows the
    read after the last write. System > Tags says "<tag> = <value written>" and shows the tag's value as read.
  - **`inc` / `dec` / `toggle`** count from the value read: two presses before the next read write the same value (+1,
    not +2; a toggle pressed twice toggles once). Kept so on purpose: counting from a value that was sent and not read
    would build on a value the PLC may have refused. A counter that must count every press belongs in the PLC.
  - **Scripts**: `tag.x = 5` and then `tag.x` in the same run gives the old value for such a tag. Keep what you wrote in
    a local variable (`local sp = 5; tag.sp = sp`). No shipped example relies on reading a PLC tag back in the same run.
  - **Recipes, transfers, MQTT commands, writes of OPC UA clients, `--set`, System > Tags**: the same rule. A recipe is
    checked against the values it wrote (it was the tags' values right after the write). A transfer to such a tag sends a
    new value once and not again while it waits for the read after it.
  - **Alarms and the data log** see read values only (an alarm no longer comes and goes on a value the PLC never took).
    The operation log still records every write, with the value written.
  - **The OPC UA client** reads a node back after a write it sent (as it did after a refused one): the server sends
    changes only, so a value it took without a change would otherwise not come.
  - **Removed**: the "No value" mark after a write without an answer (0.11.0, #475 / #478: `write_done(NoAnswer)` greyed a
    tag its driver reads until the next read, and kept it off for `wo` tags). The tag never showed the unsent value, so
    it keeps the value read last. With it went the special case for "wo" tags in that path (`Tag::read_by` stays for the
    badge). The held button's lasting "Not sent" sign (it ends when the tag is sent or read at the OFF), `held_feedback`,
    the heartbeat and the order of writes (the writes of one action list in the order written, a held button's OFF
    before what follows) are as before.
