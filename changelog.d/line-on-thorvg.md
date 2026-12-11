**Changed**

- Line: the `line` widget is drawn by ThorVG now (#542). It takes the SVG names `stroke` (default the text colour),
  `stroke_width` (default 2), `stroke_dasharray` (dashes at any angle), `stroke_linecap` (`butt`, `round`, `square`),
  `stroke_linejoin` and `marker_start` / `marker_end` (`"arrow"`). **Move** `style.line_color`, `style.line_width` and
  `style.line_rounded` of a `line` to `stroke`, `stroke_width` and `"stroke_linecap": "round"`: the old keys draw nothing
  now, and `--check` gives one problem for them that lists `stroke`, `stroke_width` and `stroke_linecap`. `bind.stroke` colours a line by a tag. The demo projects are moved.
