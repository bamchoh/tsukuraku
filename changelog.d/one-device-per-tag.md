**Changed**

- One tag, one device (issue #483): a tag is in the table of one driver, once - one row of one PLC driver's `map`
  (Modbus, SLMP, FINS, S7, EtherNet/IP, the OPC UA client) or one MQTT `subscribe`. A tag read by two drivers, read by
  one and written by another, both an MQTT `subscribe` and a PLC row, or in two rows of one table is a `--check` problem
  and one of the designer's problem list ("tag "x" is also in drivers[0] (A): map[2] - one tag, one device"; "is
  already in map[0] (one tag, one row)"); switched-off drivers count too, since System > Driver switches them on. A
  project with such a problem is not installed on a device. An MQTT `publish` of a PLC tag and the OPC UA server stay
  fine: they pass the tag on. Before, "also written by" was said for two drivers that write a tag only, and two rows of
  one map only by `--check`.
  To rewrite such a project, give each device its own tag and copy the value between them:
  - read from PLC A, written to PLC B (`"access": "ro"` in A, `"wo"` in B): a tag `a_level` in A's map, a tag
    `b_level` in B's map, and `"transfers": [ { "name": "level", "from": "a_level", "to": "b_level" } ]` - the transfer
    writes B only while both are connected and read, as a screen does;
  - a command from MQTT to a PLC (`subscribe` of a tag that is in a PLC's map): subscribe a tag of its own (`cmd_sp`)
    and `{ "name": "sp", "from": "cmd_sp", "to": "sp" }` - a value the PLC cannot take now is not written (System >
    Transfers says why);
  - read from two PLCs: two tags, and a script that chooses (`tag.level = tag.plc1_ok and tag.level1 or tag.level2`);
  - two rows of one map: a tag for each address.
  The runtime follows the same rule: a tag has one driver (`Tag::Device`) instead of a driver a write goes to and a list
  of drivers that feed its value. In a project that has two anyway (run on a PC, without installing), the first PLC row
  in the order of `drivers` is the device, else the first `subscribe`: its value is greyed and its alarms are not
  checked while that driver is away - the other driver's connection no longer counts (0.11.0 greyed a tag read by one
  PLC and written by another while the one that read it was away; now while the first in `drivers` is). A transfer
  from a tag waits for that one driver (0.11.0 waited for every driver that read it), and a recipe is checked against
  it.
