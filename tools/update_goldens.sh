#!/bin/sh
# Draw every screen of projects/ again into tests/golden (#800), from the COMMITTED projects (git HEAD): a project you are
# editing does not end up in the expected pictures. Look at what changed (git diff --stat tests/golden, the pictures)
# before you commit them.
#   tools/update_goldens.sh [<hml_runtime>] [<project>...]
#   (hml_runtime: build/bin/hml_runtime(.exe) when not given; projects: all when not given)
set -e
cd "$(dirname "$0")/.."
exe=""
if [ $# -gt 0 ] && [ -f "$1" ]; then exe="$1"; shift; fi
if [ -z "$exe" ]; then
  for c in build/bin/hml_runtime.exe build/bin/hml_runtime build-sdl/bin/hml_runtime build-fbdev/bin/hml_runtime; do
    if [ -f "$c" ]; then exe="$c"; break; fi
  done
fi
[ -n "$exe" ] || { echo "update_goldens: no hml_runtime (build it, or give its path)" >&2; exit 1; }
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
git archive HEAD projects | tar -x -C "$tmp"
only=$(echo "$@" | tr ' ' ';')
cmake -DEXE="$exe" -DSRC="$tmp/projects" -DGOLD="$PWD/tests/golden" -DOUT="$tmp/out" -DUPDATE=ON -DONLY="$only" \
  -P tests/golden_render.cmake
git status --short tests/golden
