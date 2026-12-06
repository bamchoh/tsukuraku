**Changed**

- A row of a driver's map (and of the OPC UA server's `tags`) with an `access` that is not `ro`, `rw` or `wo` - `"r0"`,
  `"read"`, `"writeonly"`, a number - is read only now (issue #452). It was taken as `rw`, and the HMI wrote the value to
  the device. The log says it once, when the driver reads its map ("unknown access "r0": read only"), and `--check` and
  the designer's list of problems name the row. Any case of the letters is still taken (`"RW"` is `rw`; advice to write it
  in small letters). **A project that relied on such a row being written: write `"rw"` (or `"wo"`).**
- `system_access.hold` with a corner the runtime does not know (`"middle"`, `"top-left"`) means no corner now: holding a
  corner does not open the system settings (issue #452). It was the top left corner - a way in that the project did not
  ask for. The log says it at the start, and `--check` and the designer say it as a problem. A button with
  `{ "action": "system" }` still opens them; write the corner (`"top_left"` ...) to keep one.

**Added**

- `--check` and the designer's list of problems give advice (issue #452) - the check still passes:
  - a project with a PLC driver (Modbus, SLMP, FINS, S7, EtherNet/IP, OPC UA client) and no `users`: without users
    anybody who holds the corner for 3 s opens the system settings;
  - `call` with `lang.set`, `user.login` or `user.logout`: use the action `language`, `login` or `logout` (the runtime
    still takes them; the designer no longer offers them in the list of functions);
  - a `textarea` bound to a tag of a PLC: use a data display with `"input": true` - a textarea writes the tag at every key.
- `--check` and the designer say a problem for `call` with an internal function - `user.key`, `user.select`,
  `user.cancel`, `system.refresh`, `system.leave`: a project cannot use them. The designer no longer offers them. The
  designer's status bar shows "no problems, N advice" when there is only advice, and its list shows the advice after the
  problems.
