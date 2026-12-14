**Changed**

- `display.width` / `height` are the size after `display.rotation` (#751): the PC window for a turned project is the panel
  as mounted, and its screens are drawn at the project's size - as in the designer and `--render`. With 90 / 270 the PC drew
  them the other way round (a 480 x 320 project at 320 x 480: what lay beyond x 320 was gone). On the device a turned panel
  whose size is not the project's is warned at the start: set `width` / `height` to its size after the rotation.
