**Fixed**

- Designer: a numeric display from the palette no longer has `decimals: 1`: an `int` tag showed "0.0". Without
  `decimals` a value is shown as its tag has it (an `int` as a whole number, a float scaled by 0.1 as 63.4).
