**Changed**

- `./build.sh --sdl-builtin` (Linux) stops when SDL finds no Wayland on the build machine and names the packages to install.
  SDL left Wayland out without a word, and the runtime said `wayland not available` on the device. `-DHML_SDL_WAYLAND=OFF`
  for an X11-only runtime.
