**Added**

- Alarm management, part 2 of #371:
  - Alarm flood: more than `flood_count` alarms (default 10; 0 = off) within `flood_minutes` (default 10). The alarm list shows
    a red line and puts the most severe and the oldest first; the banner too; mail goes once when the flood starts and once
    when it is over instead of for every alarm; recorded as `flood` / `flood_end`; tag `sys.alarm.flood`.
  - First-out: alarms with the same `first_out` group mark the first one raised (`1ST`): the cause, not what followed it.

**Changed**

- A project that raises more than 10 alarms within 10 minutes now has alarm floods: the list order and the mail change while
  one lasts (see above). `"flood_count": 0` in `alarms` keeps the old behaviour.
