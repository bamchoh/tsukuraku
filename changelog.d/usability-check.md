**Added**

- `hml_runtime --check --usability`: where the screens are hard to press or to read, on the screens as the runtime lays
  them out, in every language (#368). Six rules: a widget smaller than a finger, two too close, a Stop / Reset / Delete
  next to another widget, a state told by colour alone, low contrast, a small or cut text. The limits are millimetres
  through `display.dpi` (48 x 80 px at 130 dpi), set in `"usability"` of project.json; a widget can be marked
  `"danger": true` or leave a rule out. Advice only: the exit code does not change. The skill runs it and fixes what
  it says.
