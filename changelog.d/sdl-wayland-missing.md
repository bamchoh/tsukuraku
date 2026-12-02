**Changed**

- `./build.sh --sdl-builtin` (Linux): when SDL finds no Wayland, the build names what pkg-config did not find (of
  `wayland-client`, `wayland-egl`, `wayland-cursor`, `egl`, `xkbcommon`, and `wayland-scanner`) and the `PKG_CONFIG_*` it looked
  with - for a cross build, where one of them is missing was not to be seen.
