**Fixed**

- Designer: the canvas did not show what the device starts with. A bar, a slider, an arc or a meter bound to a tag was
  drawn at 40 % (not at the tag's init), a numeric display showed "0.0", an unbound bar was 40 % full (the device shows
  it empty) and a lamp with no "on" was lit (the device has it off). They are drawn as the device starts now.
