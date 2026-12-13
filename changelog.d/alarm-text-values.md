**Added**

- `--check` and the designer say an alarm `value` / `suppress_value` written as a text for a bool or number tag: `"true"`
  (as the designer's value field wrote it) is read as the number 0 and turns the alarm round; `"x80"` or full-width digits
  are read as 0. Also `enabled` / `ack` that are not true or false, and advice for an alarm switched off (#720).
