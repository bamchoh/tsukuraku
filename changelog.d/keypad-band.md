**Changed**

- Keyboard: every on-screen keyboard has a band on its inner side with the name of the field, the value being typed and a
  ✕ that discards it; the range ("Range 20 - 120") is shown there too, no longer under the field. The Close key and the
  echo bar are gone, the number pad's OK is two rows high, and the letter keyboard's bottom row is `◀ space ▶ OK`.
  The keyboard no longer moves to the other edge to avoid the field. The band adds about 64 px (more with a large field font) to the keyboard's height.
- Keyboard: a value refused at OK (outside the range, not a number, a fraction for an `int`) keeps the keyboard open
  with the value selected (the next key replaces it), does not run the field's `on_ready` actions, and says why in red in the band. ⇧ gives one capital letter, a double tap locks capitals. The corner
  badge is hidden while a keyboard is open.
