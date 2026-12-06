**Added**

- A held button (jog / inching: `on_press` and `on_release`) can name the PLC's "jog active" tag, apart from the tag it
  writes: `"held_feedback": "jog_active"`, or `{ "tag": "jog_active", "after_ms": 2000, "enabled": true }` (issue #452).
  When nobody holds the button - none of the buttons that name that tag - and the tag stays ON for `after_ms` (default
  2000), the project's alarm `held.jog_active` "jog_active is ON while nobody holds the button" (critical) is raised. It
  is checked all the time, not only after a reconnect; it clears when the tag goes OFF (holding the button again does
  not clear it); while the tag has no value it is neither raised nor cleared - from the moment its driver's connection
  goes until the device was read again after the reconnect, and while it gives none ("not checked"). The screens are read
  again at every reload (F5) and the alarms follow; a tag with a template parameter (`${...}`) is not checked (advice). `"enabled": false` switches it off for that button and keeps the tag. It needs an `alarms`
  section. `--check` and the designer's problems name an unknown tag, a widget that is no held button and a project
  without `alarms`; the designer edits it under the button's events. It tells the operator - the PLC's watchdog (a
  heartbeat) is still what stops the machine.
