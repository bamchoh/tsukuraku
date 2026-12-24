**Fixed**

- Screens: a screen that sent the user on as it opened (a `screen_show` script with `goto_screen` back to the screen they came
  from) stayed on the display, while the runtime took the other screen for the current one. The display follows now.
- `--test`: a `press` right after a change of the screen pressed what was there before the change, or nothing. It waits now
  until the new screen is there; a `wait` before it is no longer needed.
- `--check --usability`: a text was compared with a row of a list that is scrolled out of sight behind it ("contrast 2.2 : 1").
  What a container cuts off does not count now.

**Added**

- Trend: "(live)" after the period is in the language of the project (Japanese, German, Chinese), and `labels.live` sets the
  word; `""` shows none.
