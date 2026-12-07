**Changed**

- Two drivers of one name - two of a type without `name`, or the same `name` written twice - are told apart: the second
  is `<name>#2`, the third `<name>#3` (in the order of `drivers`, switched-off ones counted too). That name is the one of
  its tags, its "No connection" alarm (`comm.<name>`), `sys.comm.lost.<name>`, the badge and its System > Driver page -
  the settings the device keeps for it in project.local.json were already kept so. The first of a name keeps it: a driver
  alone with its name keeps its alarm and its settings. Look at a project with two drivers of one name: an alarm list, a
  lamp or a script that names `sys.comm.lost.<name>` meant the first; give each driver its own `name`.
- A driver of the project that does not run - its settings cannot be used (a `modbus_rtu` without `device` or `host`, a
  System > Driver Apply with such settings) or it did not start - is shown as a lost connection with its reason ("line:
  Not started: its settings cannot be used"): its tags greyed, the alarms on them not checked (`sys.alarm.unchecked`), its
  "No connection" alarm, `sys.comm.down`, its `status_tag` 0. Before, it was left out: its tags looked good.

**Fixed**

- The second of two drivers of one name could not write its tags: "'modbus_tcp' does not write it (not writable)" - the
  write was asked of the first driver of that name (since #453; 0.10.0 and 0.9.1 sent it). One of the two going away also
  greyed the tags of both. `--check` and the designer's problem list now advise to give each driver its own `name`.
- A transfer whose source tag is read by two drivers waited only for the first of them: while the other was away the
  transfer wrote a value the display showed greyed. It waits for all of them now, and names the one that is away.
