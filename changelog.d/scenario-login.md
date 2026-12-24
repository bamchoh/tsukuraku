**Added**

- Scenarios (`--test`): `{ "login": "<user>" }` logs a user of the project in without the PIN (`""`: nobody), so that what is
  behind a `level` can be tested.
- Scenarios: `expect` compares a number with `gt`, `ge`, `lt`, `le`, `ne`, and the line says the value - for what moves (a jog, a level).
- Scenarios: `"simulation": true` beside `"steps"` runs the project's `simulation` while the steps run.
- `--check --render`: `--user <name>` and `--no-user` draw the pictures as that user sees them, or nobody who is logged in.
