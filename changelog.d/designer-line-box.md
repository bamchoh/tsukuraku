**Fixed**

- Designer: a line written at 0, 0 with its points where it is drawn (as AI and the demo write pipes) counted as a box
  from the corner of the screen to its points: a box select took pipes far away, grouping made a panel from the corner,
  align left sent everything to x 0, a paste at the pointer put the corner there and snapping caught the unseen edges.
  These now take the box of the points.
