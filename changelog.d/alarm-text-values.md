**Added**

- `--check` and the designer say an alarm `value` / `suppress_value` written as a text that is no number for a bool or
  number tag: `"x80"` or full-width digits are read as 0 (an alarm always raised, or never). Also `enabled` / `ack` that are
  not true or false, and advice for an alarm switched off (#720).
