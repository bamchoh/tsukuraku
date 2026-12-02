**Fixed**

- SDL build (PC, Linux desktop, Wayland): with `display.zoom` other than 1 every touch landed at the wrong place (LVGL divided
  a finger's position by the zoom once more), and a touch whose event did not name the window did nothing. Both are made right
  before LVGL sees them.

**Added**

- SDL build: the log says the video driver and the touch devices SDL found; `HML_INPUT_LOG=1` logs every touch and click.
