**Fixed**

- Actions: a list of actions that writes the same PLC tag twice in one press, such as `[set d = 5, inc d]`, wrote the
  value read + 1 instead of 6 - the `set` was lost (since a PLC tag shows only what was read). Within one run of a list,
  `inc`, `dec` and `toggle` count from what an earlier action of the same list wrote; the next press counts from the
  value read again, as before. As in 0.11.0.
