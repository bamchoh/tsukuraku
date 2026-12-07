**Fixed**

- For contributors: `hml_runtime --click` lost a click when the main loop stalled between two clicks (a compare run of
  `mb_same_name` missed the write of one button now and then): the first click went on straight into the second without
  a release, so LVGL kept the first button pressed and the second click never came. Every scripted click is now read
  pressed and then read released before the next one begins, however late the main loop runs (`src/script_pointer.cpp`).
  A real touch screen or mouse is not changed.
