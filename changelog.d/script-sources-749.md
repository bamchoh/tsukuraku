**Changed**

- A tag of a device can have `from` too (#749): a script's value for it is not written while a tag it is made from is not
  current (no connection, not read yet, no value, old) - the PLC keeps the last value. 0.16.0 and before wrote a value made
  from an old one after a reconnect. `--check` advises `from` for such a tag. New in Lua: `tag_ok("name")`, true while the
  tag's value is current.
