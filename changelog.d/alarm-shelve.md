**Added**

- Alarm management (ISA-18.2 / IEC 62682), part 1 of #371:
  - Suppression by design: `suppress_tag` / `suppress_condition` / `suppress_value` on an alarm keep it away while the machine
    is stopped, during a changeover and so on.
  - Shelving by the operator: holding a row of the alarm list keeps that alarm away for a time (`shelve_minutes`, a reason of
    `shelve_reasons`, `shelve_level`); it comes back by itself, and as a new alarm if its condition holds. Shelved alarms stay
    in the list in grey; "Bring back now" on a tap. `"shelvable": false` forbids it (an emergency stop). Lasts over a restart.
  - Recorded: `suppressed` (the condition held meanwhile), `shelved`, `unshelved`; the operation log has who shelved what.
    Tag `sys.alarm.shelved`; action `call alarm.shelve`. Both are in the designer (the alarm table and the alarm settings).
