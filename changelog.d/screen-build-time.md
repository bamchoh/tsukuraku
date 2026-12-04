**Fixed**

- Large screens: the time to open a screen grew with the square of the number of its widgets. A screen of 9900 labels,
  bars and LEDs took 3.4 s on a PC and 49 s on a Raspberry Pi 4 (9900 labels that are all seen: 8 s and 147 s; 4000
  numeric displays: 1.1 s and 27 s) - now 0.35 s and 1.05 s (0.38 s and 1.4 s; 0.4 s and 2.0 s). While such a screen
  runs, a frame in which 1000 labels show a new value spent 140 ms in the layout on a PC, now 2 ms. Three places in
  LVGL went through all widgets for each widget: a display event for every label that waits for a layout, the
  scrollbars of a parent for every child that gets its size, and a walk over the whole screen whenever a text area or
  a meter asks for its layout. A screen is laid out when it is built now, not at its first frame. The README has the
  table ("Checking the load") and what keeps a screen with thousands of values light.

**Changed**

- `--check` says when a screen would take a Raspberry Pi 4 more than about 2 s to open ("the screen has 5200 widgets,
  4500 of them data displays, text fields or meters: a Raspberry Pi 4 needs about 2.3 s to open it"): about 0.1 ms for
  a label, a bar, an LED or a button, 0.5 ms for a data display, a text field or a meter. The screen is built and
  works; split it, or accept the time. The limit of 10 000 widgets on a screen stays (a Raspberry Pi 4 opens 9900
  labels in 1.1 - 1.4 s).
