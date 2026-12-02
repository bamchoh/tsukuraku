**Added**

- `./build.sh --sdl-builtin --no-wayland`: an X11-only runtime (the build stopped without Wayland since it was required);
  `build.sh` passes what follows `--` to CMake.
