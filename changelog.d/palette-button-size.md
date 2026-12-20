**Fixed**

- Designer: a button, switch, checkbox, slider, dropdown, text area or password input placed from the palette as it comes
  was too small to press by the usability check (`--check --usability`): a button 40 px high, "Next" 79 px wide, a
  switch 30 px. They come 48 px high now (a button 100 x 48, a switch 96 x 48), the size a finger needs at 130 dpi.
  Widgets already on a screen keep their size.
- Designer: a switch or a slider higher than it came was drawn with its small knob at the top or in the middle; the knob
  follows the height now, as on the device.
