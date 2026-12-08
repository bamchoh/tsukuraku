**Changed**

- A driver's `name` is its ID (issue #483): its tags, its "No connection" alarm (`comm.<name>`, `sys.comm.lost.<name>`),
  the badge, its System > Driver page and the settings the device keeps for it in project.local.json go by it. A driver
  without `name` takes its type as its name - an old project with one driver of a type keeps working. Two drivers of one
  name - two of a type without `name`, or a name written twice, a switched-off one counted too - are a `--check` problem
  and one of the designer's problem list (0.11.0 advised it and called the second `<name>#2`); such a project is not
  installed on a device. Give each driver its own `name`; a project that names `sys.comm.lost.<name>#2` (an alarm, a
  lamp) while no driver has that name gets `--check` advice to name the drivers.
- Such a project of 0.11.0 that still runs on an updated device: the second driver of a name is not started - its tags
  are greyed, their alarms not checked and their writes refused, and the badge says `Not started: modbus_tcp - two
  drivers named 'modbus_tcp': open the project in the designer and save it` (it keeps the name 0.11.0 gave it,
  `modbus_tcp#2`, so its tags never take the first driver as their device). A key of project.local.json is applied to
  one driver, the first of the name; a key that matches no driver (`modbus_tcp#2`) is said in the log, kept, not used.
- The designer names a driver when it makes it: its type, a second one of the type `<type>2`, `<type>3` ... (written
  into the file at once, also for a driver made by a PLC import). A Save gives every driver without `name`, and every
  driver of a name an earlier one has, the name 0.11.0 ran it under: its type, then `<name>#2`, `<name>#3` in the order
  of the file (a switched-off one counted, a name taken skipped). An old project comes out valid, and the settings the
  device kept (`modbus_tcp#2`), `sys.comm.lost.modbus_tcp#2` and the "No connection" alarm stay with the same driver.
- `--check` looks at the `heartbeat_tag` of a switched-off driver too (whether the driver writes it), as the designer
  does and as every other check of a driver's settings does: System > Driver switches it on.
