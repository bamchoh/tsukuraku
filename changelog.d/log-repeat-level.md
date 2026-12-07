**Fixed**

- The console log (`hml.log` on a device): "(the line above came N more time(s))" is printed at the level of the line
  it counts. It took the level of the line that came next, so a repeated INFO line (a script that logs every second)
  followed by a warning read `[hml WARN ] (the line above came 1 more time(s))` - and the warning above it looked as if
  it had come twice (a startup script's "not written" seemed to run twice; it runs once).
