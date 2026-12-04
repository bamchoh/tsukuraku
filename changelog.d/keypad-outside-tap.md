**Changed**

- Keyboard: while the on-screen keyboard (letters or number pad) is open, nothing else on the screen can be pressed. The
  rest of the screen is drawn slightly dark, and a press beside the keyboard closes it as its "Close" key does - what was
  typed is discarded (a red note says so), only "OK" writes - without reaching the widget under the finger: neither the
  press nor its release, so the tap that closes never works a "Run", a "Stop" or a button that is ON while held. Pressing
  another input field still moves the input to that field. The same in a popup (also beside its box), on the system
  settings pages and for the field a `recipe_table` opens for a value. Before, every button stayed live while the
  keyboard was open. A screen that relies on that - a "Send" or "Apply" button pressed while a value is being typed, a
  list scrolled with the keyboard open - now needs two presses, and the first one discards the value: confirm with "OK"
  on the keyboard (an `on_ready` on the field does what should follow), then press the button.
