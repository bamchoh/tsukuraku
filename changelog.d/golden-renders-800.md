**Added**

- For contributors: every screen of the projects in `projects/` is drawn by `hml_runtime --check --render` and compared,
  pixel for pixel, with its picture in `tests/golden/` (test `hml_runtime_golden`). A difference leaves a picture with
  the changed pixels in magenta (a CI artifact); `tools/update_goldens.sh` draws the pictures again (#800).
