**Added**

- A tag of the HMI can name the tags it is made from: `"from": ["flow"]` (a script's result, `tag.flow_total = tag.flow * 60`).
  It is greyed while one of them is, and its alarms are not checked then. `--check` and the designer advise it for a tag a
  script writes after reading a device's tag (#718).

**Fixed**

- An alarm on a tag a script computed from a value the PLC had not given yet was raised from the initial values at every
  start. It now waits for the PLC's values, as an alarm on a PLC's tag does (#718).
