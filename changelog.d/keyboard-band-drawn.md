**Fixed**

- Designer: a selected screen keyboard drew its band (the field's name, the value typed, the cross, the range) inside its
  height, so the keyboard looked shorter than on the device. The band is drawn now where the device puts it: on top of the
  keys, outside the keyboard's height (below them for a keyboard at the top edge), kept inside the display, dashed because
  it is there only while a value is typed. On a 480 x 320 display a 212 px keyboard takes 276 px with its band.
