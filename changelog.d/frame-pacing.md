**Changed**

- A screen that is heavy to draw no longer takes the whole main loop. The runtime measures each frame and draws less often
  when drawing would take more than half of the time (`display.draw_share`, 50 by default; `display.max_fps`, 60 by default),
  so that touches, tags and scripts keep their time. A 1080p screen with many moving things that took 57 ms a frame on a
  small device kept the main loop 98% busy at 17 frames/s; it is now drawn about 9 times a second. Light screens do not
  change. When frames stay limited for 5 s, the system log says so. Both settings are in the designer, Project > Display.
- Nothing is drawn while the screen saver has the screen dark (it drew everything behind the black layer before); turning the
  screen on draws it as it is then.
