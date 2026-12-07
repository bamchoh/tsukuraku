**Changed**

- A driver's `name` is its ID (issue #483): its tags, its "No connection" alarm (`comm.<name>`, `sys.comm.lost.<name>`),
  the badge, its System > Driver page and the settings the device keeps for it in project.local.json go by it. A driver
  without `name` takes its type as its name - an old project with one driver of a type keeps working. Two drivers of one
  name - two of a type without `name`, or a name written twice, a switched-off one counted too - are a `--check` problem
  and one of the designer's problem list (0.11.0 advised it and called the second `<name>#2`); such a project is not
  installed on a device. Nothing is numbered any more: the runtime does not make `<name>#2`, and project.local.json
  keeps a driver's settings under its name. Give each driver its own `name`; a project that names `sys.comm.lost.<name>#2`
  (an alarm, a lamp) gets `--check` advice to name the drivers and use `sys.comm.lost.<that name>`. Settings a device
  kept for a second driver under `<name>#2` are not used: give that driver the name `<name>#2`, or set them again on the
  device (System > Driver).
- The designer names a driver when it makes it: its type, a second one of the type `<type>2`, `<type>3` ... (written
  into the file at once, also for a driver made by a PLC import). A Save names every driver without `name` the same way:
  the first of a type its type, a later one `<type>2`, `<type>3` (skipping a name taken) - an old project with two
  drivers of one type comes out valid when saved in the designer.
