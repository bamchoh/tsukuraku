**Fixed**

- Designer: a widget in a panel with a layout (flex) had no handles to resize it when selected, and a drag from its edge
  selected its neighbours instead. It has the handles at the right, the bottom and the bottom-right corner now; they change
  w / h only (the layout places it). A side whose size `flex_grow` sets has no handle.
