**Fixed**

- Designer: a project with held buttons (on_press / on_release, a jog) and no PLC driver with a heartbeat now gets the same
  advice as `hml_runtime --check` (give the driver a "heartbeat_tag" and let the PLC watch it). The designer said nothing
  before. The advice opens the drivers page.
