**Added**

- `--stats` also says what the drawing costs, in a `draw:` line under each `stats:` line: frames per second, the share of the
  screen a frame draws, the biggest area drawn (where), and per frame the time of layout, drawing and handing the picture to
  the screen (flush). It tells a screen that is redrawn whole from one that is sent whole, as on a device where the main loop
  was 98% busy with 55 ms frames.
