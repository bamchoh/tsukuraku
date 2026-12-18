**Fixed**

- Designer: a colour field takes only what the device can draw: "#rrggbb", "#rgb" or a palette name (red, blue_grey,
  ...), and "none" for a shape's fill and stroke. Anything else (navy, #12, rgb(255,0,0)) is refused with a note. It
  was kept without a word, and the device drew its own colour. Such colours already in a project are listed as
  problems.
