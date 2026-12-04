**Changed**

- A write of the HMI side (an action, a widget, a script, a schedule, a recipe, a command over MQTT or OPC UA) is sent to the
  PLC also when the tag holds that value already. Before, `set` 1 to a bit the PLC program had cleared was not sent until the
  HMI had read the 0. A script that writes the same value on every tick now sends it on every tick: write only when needed if
  that is too much for the PLC. Transfers between devices still send changes only.
- A button's `set` / `toggle` / `inc` / `dec` for a tag whose driver has no connection is refused: the tag keeps its value
  and the screen says "Not sent". Before, the tag took the new value on the HMI and nothing was sent. A project whose logic
  relied on the tag changing without the PLC should use a tag that is not mapped to a driver.
- Nothing is written to a PLC before it was read completely for the first time (a `startup` script, `--set`, a schedule that
  catches up). It was sent or not, depending on how fast the PLC answered. Write such values from a script with an `interval`
  or `tag` trigger, after the driver's `status_tag` is true.
- `on_release` of a button that is disabled, hidden or removed while it is held runs at once (only its `set`, `toggle`,
  `inc`, `dec` and `script` actions), not when the finger is lifted - and not a second time then.

**Fixed**

- Safety: a command that is ON only while a button is pressed stayed ON in the PLC when the connection failed while the
  button was held: the OFF of `on_release` was dropped like every write made without a connection. It is now kept (the
  newest value of each tag) and sent first when the connection is back; the screen shows "Release waiting to be sent"
  meanwhile. Modbus, FINS, SLMP, S7, EtherNet/IP and the OPC UA client. Every other write made without a connection is
  still dropped.
- Safety: `on_release` did not run when the held button was disabled (`bind.enabled`, `level` after a logout), hidden, its
  screen left or its popup closed, when the screens were reloaded (F5, `reload`, a deploy) or the runtime stopped (Esc,
  `exit`, a restart). It runs now, and at a stop the drivers get up to a second to send what waits.
- A write that did not reach the PLC was said in the log only. An orange badge under "No connection" now names the tag and
  why: no connection, refused by the device (a Modbus exception, an end code), no answer.
- README and the skill: the heartbeat as the recommended design for jog commands.
