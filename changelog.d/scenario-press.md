**Added**

- `--test` scenarios press widgets and look at screens and alarms (#491): `{ "press": "<name>" }` presses the widget of
  that `"name"` at its middle, as a finger does (`"hold_ms"` keeps it down); a widget covered by a popup, of a `level`
  the user lacks, disabled or not shown is not pressed, and the step says why. `expect` takes `{ "screen": ... }`,
  `{ "popup": ... }` (`""`: none open) and `{ "alarm": ..., "active": true }` besides a tag.
