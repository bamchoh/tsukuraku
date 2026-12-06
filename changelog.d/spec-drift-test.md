**Added**

- For contributors: a test of the keys of a project (`node tools/spec_drift.js`; CTest `spec_drift` and the CI). Every key
  the runtime reads in a section, a list, a widget or a driver must be in the table of keys (the designer's `schema.js`) and
  every key of the table must be read there; a default that a hint of the designer or the README states must be the
  runtime's. The differences known today are listed with their reasons in `tools/spec_drift_allow.txt`; a new one fails
  and says what to do.

**Fixed**

- Designer: the hint of `commit_s` said "default 5" in every log section. The runtime writes the alarms and the
  operation log every second: the hint now says 1 there, 5 for the data log, and no default for the system log (which
  does not read `commit_s`). The README's sentence about `commit_s` says the same.
