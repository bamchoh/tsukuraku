#!/usr/bin/env bash
# Build the Tsukuraku runtime (hml_runtime) on Linux (Raspberry Pi native or cross-compile).
#
#   ./build.sh [sdl|fbdev|drm] [--sdl-builtin] [--no-wayland] [--cross aarch64|armhf] [--debug] [--clean] [-- <cmake args>]
#
#   sdl    desktop window, X11 or Wayland (needs: sudo apt install libsdl2-dev)
#          --sdl-builtin: SDL2 built into the runtime, for a device without libsdl2 (build needs the
#          Wayland/X11 headers: libwayland-dev libxkbcommon-dev wayland-protocols libx11-dev libxext-dev)
#          --no-wayland: X11 only (the build does not stop when there is no Wayland)
#   -- ...  the rest goes to CMake as it is (-DSOMETHING=...)
#   fbdev  Linux framebuffer + evdev, no extra packages   <- Raspberry Pi default
#   drm    DRM/KMS + evdev (needs: sudo apt install libdrm-dev)
#
# Output: build-<backend>[-<arch>]/bin/hml_runtime
set -euo pipefail
cd "$(dirname "$0")"

BACKEND=fbdev
CROSS=""
CFG=Release
CLEAN=0
SDL_BUILTIN=0
USER_ARGS=()
NO_WAYLAND=0
while [ $# -gt 0 ]; do
  case "$1" in
    sdl|fbdev|drm) BACKEND=$1 ;;
    --sdl-builtin) BACKEND=sdl; SDL_BUILTIN=1 ;;
    --cross) CROSS=$2; shift ;;
    --debug) CFG=Debug ;;
    --clean) CLEAN=1 ;;
    --no-wayland) NO_WAYLAND=1 ;;
    --) shift; USER_ARGS=("$@"); break ;;
    -h|--help) sed -n 2,15p "$0"; exit 0 ;;
    *) echo "unknown argument: $1" >&2; exit 1 ;;
  esac
  shift
done

BUILD=build-$BACKEND
EXTRA=()
if [ "$SDL_BUILTIN" = 1 ]; then BUILD=$BUILD-builtin; EXTRA+=(-DHML_FETCH_SDL=ON); fi
if [ "$NO_WAYLAND" = 1 ]; then EXTRA+=(-DHML_SDL_WAYLAND=OFF -DSDL_WAYLAND=OFF); fi
EXTRA+=("${USER_ARGS[@]+"${USER_ARGS[@]}"}")
case "$CROSS" in
  "") ;;
  aarch64) BUILD=$BUILD-aarch64; EXTRA+=(-DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-aarch64-linux-gnu.cmake) ;;
  armhf)   BUILD=$BUILD-armhf;   EXTRA+=(-DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-arm-linux-gnueabihf.cmake) ;;
  *) echo "--cross must be aarch64 or armhf" >&2; exit 1 ;;
esac

if command -v ninja >/dev/null 2>&1; then EXTRA+=(-G Ninja); fi
[ "$CLEAN" = 1 ] && rm -rf "$BUILD"

cmake -S . -B "$BUILD" -DCMAKE_BUILD_TYPE=$CFG -DHML_BACKEND=$BACKEND "${EXTRA[@]}"
cmake --build "$BUILD" -j"$(nproc)"
echo
echo "Built: $BUILD/bin/hml_runtime"
