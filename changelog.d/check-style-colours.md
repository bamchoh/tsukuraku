**Fixed**

- `--check`: a colour the runtime cannot read in a style (`style.bg_color: "lightblue"`, `style_pressed.text_color: "#12"`)
  or in a widget (`needle_color`) was not said, and the device drew a colour of its own. It is a problem now, as in the
  designer.
