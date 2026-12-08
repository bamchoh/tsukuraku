**Added**

- Panels: `"overflow": N` (px, 1 to 1024) shows the children up to N px outside the panel, and they can be pressed there
  (a badge on a corner, a handle that sticks out); beyond N they are cut as before. Such a panel does not scroll.
  `--check` says when it is written with `"scrollable": true` (a problem) and when a child, or its `x` / `y` animation,
  reaches beyond N (advice). The designer has the field under "Widget" and shows it so on the canvas (#487).
