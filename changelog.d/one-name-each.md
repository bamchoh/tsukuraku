**Changed**

- One way to simulate values: the `simulation` section. A driver of type `sim` (the same `items`) still works and always
  will, beside the section as before; `--check` advises to write its items under `simulation`, the designer no longer
  offers it among the drivers to add, and when it opens a project with one it asks once (while it runs) whether to move the
  items there - nothing is written until the project is saved. The shipped `demo` and `lcd35` projects use `simulation` now.
- The designer's Save writes a value given with another name in its official spelling (the table's names: a widget
  `obj` / `container` is written `panel`, schedule days `all` `daily`, a Modbus `area` `hr` / `ir` / `di` `holding` /
  `input` / `discrete`, a simulation `mode` `sawtooth` / `toggle` `ramp` / `square`, a driver `ethernet_ip` / `opcua`
  `enip` / `opcua_server`, and a value in another case in its own case). The runtime reads both alike; nothing else in the
  files changes. A driver without a `name` whose type is renamed gets the old type as its `name`, so its alarm "No
  connection", its `sys.comm` tags and the settings the device keeps for it stay as they are.

**Added**

- `--check` and the designer's problems list advise on a driver of another type name (`ethernet_ip`, `opcua`) and on a
  driver of type `sim`; the `mode` of a `sim` driver's items has the same other names as `simulation` (`sawtooth`,
  `toggle`, any case).
