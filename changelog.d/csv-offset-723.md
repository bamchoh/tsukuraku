**Changed**

- Every CSV of the logs (data, alarms, operations, system) has a last column `utc_offset`: the difference of the row's local
  time from UTC, as `UTC+09:00` (#723). The hour that comes twice when summer time ends is told apart. The other columns
  are as before; a tool that reads the columns by position keeps working.
