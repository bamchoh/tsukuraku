**Changed**

- `hml_runtime` without arguments (production) finds its project in its own folder: the deployed one (`active_project`),
  `hml_runtime.json`, then the only project in `projects/`. It stopped before looking at `active_project` when the current
  folder had no `project.json`. Nothing found: it says where it looked.

**Added**

- `hml_runtime --print-config`: what `hml_runtime` alone starts with, as a `hml_runtime.json`.
- SDL on Linux: `XDG_RUNTIME_DIR` and `DISPLAY=:0` are set when missing and the session or the X server is there (a service or
  an autostart often lacks them).
