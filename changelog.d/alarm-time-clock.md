**Fixed**

- `--check --time`: the times of alarms (the banner, `alarm_list`, the history) were those of the real clock, so two
  renders of a screen with an alarm differed by them. They are the time given now, as `sys.date` / `sys.time` are; the
  history's `days` counts back from it too. Delays (`delay_ms`) still run on real time.
