**Added**

- `hml_runtime.json` next to the runtime (or `$HML_CONFIG`): `./hml_runtime` alone starts with the project and options written
  there, and its `env` sets environment variables (`SDL_VIDEODRIVER`, `DISPLAY`, `HML_INPUT_LOG` ...) before anything starts.
  The command line and variables that are set already win; a deployed project still comes first.
