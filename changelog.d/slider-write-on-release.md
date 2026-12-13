**Changed**

- `slider` and `arc` bound to a tag write the value the finger lets go at, once. They wrote every value on the way while
  dragged (about 20 for one drag; a tap on an arc wrote 4, 8, 12, 16 and stopped at 16): the PLC got values nobody chose.
  An arc now goes where it is touched. Keys and an encoder still write each step. `"write_on": "change"` keeps the old
  behaviour, for a dimmer or a jog that should follow the finger (#721).
