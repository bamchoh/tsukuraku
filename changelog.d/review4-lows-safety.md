**Changed**

- Alarms: every driver with a connection (Modbus, SLMP, FINS, S7, EtherNet/IP, MQTT, the OPC UA client) now has an alarm of
  its own, "No connection: <driver name>" (`comm.<driver name>`, critical), in every project that has `alarms`: raised after
  5 s without a connection, cleared 5 s after it is back, in the alarm list, the banner, the history, the sound and the mail
  like any alarm. Loss of communication was a badge only, which `"comm_warning": false` takes away. A project that already
  raises its own alarm from `status_tag` gets a second one: remove its own, or put `"comm_alarm": false` on the driver
  (`"comm_alarm": { "severity": ..., "message": ..., "delay_ms": ... }` changes it). Mail rules by severity will send
  it. `--check` and the designer say when neither the badge nor the alarm is there.
- System > Tags: a value outside the limits of the tag is not written any more (it was written as the nearest limit, and
  said afterwards). The same for `--set tag=value`, for a code the scanner writes into a number tag (a code that is no
  number wrote 0), and for a text field bound with `bind.text` to a number tag. Type a value inside the limits.
- Recipes: a value with a fraction for a whole-number (`int`) tag is refused when the recipe is saved, imported or written
  (12.7 was written, and saved, as 13). Correct such values in `recipes` of project.json.

**Fixed**

- Drivers: a write that was waiting in a driver's queue at the moment the connection went, or that lost its place in a
  full queue, was thrown away without a word. It is named in the orange badge now ("Not sent: <tag> (no connection)" /
  "(too many writes waiting)") and in the log, in every PLC driver. The OFF of a held button is still kept and sent first.
- System > Drivers "Apply" while a button with `on_release` is held: the release runs first and goes out through the old
  driver, as at exit and reload (the PLC kept the ON).
- FINS, SLMP, S7, EtherNet/IP and the OPC UA client: a tag whose address the PLC refuses - an end code, an item or request
  error, a CIP status, a bad status or a missing node - also after it had been read before, is greyed and counted as
  "No value" (and its alarm as "not checked"), as with Modbus. It kept its last value, shown as good.
- The widgets that read their tags themselves - `chart`, `trend`, `bar_chart`, `xy_chart`, `table`, `datetime_input`,
  `recipe_table` - are greyed while the device of one of their tags is away or gives no value, as the widgets with `bind`.
- A slider, an arc, a dropdown or a roller whose own range is wider than the limits of its tag shows the value the tag
  took (it stayed on 80 while the tag held 50).
- Remote display (VNC): a viewer that connected and said nothing kept every other viewer out for 10 s and more, again and
  again. Each new viewer's handshake runs by itself now; at most 8 wait, the oldest gives way.
- MQTT: a packet of the largest size (64 KiB) followed at once by more data ended the connection ("too much data from the
  broker").
