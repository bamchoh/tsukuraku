**Added**

- `hml_runtime project.json --test tests/x.json` runs a scenario against the project without a window (#491, stage 2):
  `set` (what the PLC gives), `wait` (ms), `expect` (a tag's value, now or `within_ms`). One line a step, exit code 1
  when a step fails. The PLCs' tags are memory: what the HMI writes is there when the driver - made from the project,
  never connected - would send it; a `ro` row, a row outside `write_ranges`, a value its address does not hold are
  refused with the driver's words. `simulation` does not run. Pressing widgets and expecting screens and alarms follow.
