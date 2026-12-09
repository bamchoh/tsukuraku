**Changed**

- A held button's repeat (`on_long_press_repeat`) sends the next `inc` / `dec` / `toggle` of a PLC tag only when the one
  before is done - read and written (Q7-2, with the read-modify-write of #531): with a device that answers slowly
  (150 ms, a gateway to a serial line) a held "+" went on counting for 15 s after the release, every repeat a request of
  its own. Now at most one request is left at the release, and the value stops at about what the screen showed. Separate
  presses by a person all count, as before. (0.13.0 wrote the same value at every repeat: +1 in all.)
