**Added**

- Skill: a procedure for a whole HMI (a machine, a line, a specification), `reference/whole-hmi.md`. The AI first writes the
  list of what the HMI does (equipment, operations, alarms, screens, open questions) and has you confirm it before it writes
  any file; then it fills in `equipment` and `alarms`, and proves each line with `--check` and a scenario per operation,
  alarm and screen flow in `tests/` (`--test`), which stay in the project for the next change.
