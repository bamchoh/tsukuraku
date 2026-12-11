**Fixed**

- A script in an action list reads what a `set` before it in the list wrote to a PLC tag: `[set d=5, script tag.d =
  tag.d + 10, inc d]` writes 16. Before, the script read the value last read from the PLC (11 when the PLC held 0) - the
  list is now one run of "a script reads its own writes". The result of an `inc` / `dec` / `toggle` before the script is
  still known only when the PLC is read (#526 Q6-2).
