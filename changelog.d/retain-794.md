**Added**

- A tag of the HMI marked `"retain": true` keeps its value over a restart and a power cut: a setpoint typed on the screen, a
  counter the HMI keeps, the product chosen last. The values are in `logs/retain.json` (a deploy keeps it), written at most
  every 5 s while they change and when the runtime ends. A tag whose type changed, or whose value is outside its `min` /
  `max` now, starts from `init`. `--check` and the designer say `retain` on a tag of a device; the designer's tag list has
  a column for it (#794).
