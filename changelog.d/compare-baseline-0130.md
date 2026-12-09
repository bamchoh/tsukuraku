**Changed**

- For contributors: the job "Compare with the previous release" compares with 0.13.0 (`tools/compare/BASELINE`), not
  0.11.0. The lists of `tools/compare/expected/` name only what changed since 0.13.0: `inc` / `dec` / `toggle` read the
  PLC first (rmw-inc-dec-toggle), a silent unit behind a Modbus TCP gateway (unit-timeouts-tcp) and the values of the
  other units that are not old because of it (unit-old-values).
