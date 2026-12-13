**Changed**

- `--check --usability` no longer counts two widgets that do the same when pressed (a picture and the one drawn over
  it, both going to one screen) as too close, nor a layer shown by a `visible` bind over the whole of another widget
  (a "tap anywhere to stop the demo" panel) (#368).
- BAKERY LINE demo, Live screen: the name tags are what is pressed (48 px high, 8 px apart), not the pictures of the
  machines, whose rectangles overlap - a press on the clear corner of one picture opened the machine next to it.
