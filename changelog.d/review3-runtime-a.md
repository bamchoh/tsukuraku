**Changed**

- Esc ends the runtime only in a window: in full screen (a kiosk) it does nothing, in a text field it cancels the edit. A
  quit is written to the operation log.
- A `"severity": "critical"` alarm cannot be shelved unless its item says `"shelvable": true`.

**Fixed**

- Shelving with reasons took the first reason when nobody chose one: no reason is chosen at first, and the times wait for one.
