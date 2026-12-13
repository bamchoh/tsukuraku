**Changed**

- System > Operation log says what was done in the language of the system screens - "Screen: alarms", "Alarm: All alarms" /
  "Acknowledged" - instead of the keys of the log, and each row is one line: a long text is cut with "…", not wrapped
  (#729). The same on a `log_view` of the operation log without a `kind` column. The log and its CSV are unchanged.
