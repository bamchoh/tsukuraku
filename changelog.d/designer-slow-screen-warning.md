**Added**

- Designer: the list of problems says, as `--check` does, when a screen would take a Raspberry Pi 4 more than about
  2 s to open ("the screen has 5200 widgets, 4500 of them data displays, text fields or meters: a Raspberry Pi 4 needs
  about 2.3 s to open it"), and when a screen has more than 10 000 widgets (the device does not build it). A click
  goes to the screen. The screen works; split it, or accept the time. The designer and the runtime count with the
  same numbers (`openCost` in `schema.js`, which `src/check_schema.inc` carries to `--check`).
