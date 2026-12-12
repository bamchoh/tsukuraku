**Added**

- `image`: an SVG file can be the `src`. It is drawn as vectors (sharp at any `zoom` and `rotation`), at the size of its
  `<svg>` tag. `--check` says when LVGL would not show it (a comment or a byte order mark before `<svg`, the tag past the
  first 512 bytes, `.SVG` in capitals). The designer's file chooser takes SVG too.
