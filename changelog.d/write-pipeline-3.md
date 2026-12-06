**Changed**

- Writing a recipe and a data transfer go the way a screen's write goes now (issue #452): every check that could keep a
  value from the device is made before a tag changes. What is different:
  - A recipe with one item that would not be written now writes no item. Before, only the values (type, `min` / `max`)
    and the connection were checked first: an item on a row its PLC does not write (`"access": "ro"`, a Modbus input, an
    SLMP bit of a word) or outside `write_ranges` was put into the tag and dropped by the driver, the other items reached
    the PLC, and the check after the write reported the difference ("the PLC holds other values") - the PLC held a mix.
    Now `sys.recipe.status` says "recipe 'A' not written: 'temp_sp': 'plc' does not write it (not in write_ranges)" and
    nothing is written. The same for a tag the runtime reports (`sys.screen`, `sys.alarm.*` ...) or a field of a system
    page in `items` ("... it is reported by the runtime"), which were written (or dropped by the tag store's guard while
    the recipe said "written").
  - A recipe is not written either while a PLC of its items is connected but not read yet since ("the PLC is not
    connected (...)", as without a connection); its values went into the tags and the driver dropped them.
  - The operation log keeps one `recipe` line per recipe written and none for a recipe that is not written, as before.
  - A transfer to a destination that its driver does not write (a read-only mapping, outside `write_ranges`) is not
    written: the state is `destination: not writable` (System > Transfers: "Destination: not writable", de / ja / zh),
    the log says why and the "Not sent" badge names the tag - once, and again when the source changes, not at every
    period of a `cyclic` one. Before, the destination tag showed the value although nothing was sent (Modbus showed the
    badge at each write, SLMP, FINS, S7 and EtherNet/IP said nothing), and the transfer counted it as written.
  - While the destination's driver is connected but has not read its device yet, a transfer waits ("destination:
    reading"), as after a reconnection; the tag took the value and the driver dropped it.
- `tests/compare` has two new scenarios, pinned against v0.9.1: `mb_recipe` (a recipe with an item outside
  `write_ranges`: the difference above, `tools/compare/expected/mb_recipe.txt`) and `mb_transfer` (a transfer within a
  PLC and one to a PLC that is away: the same as v0.9.1).
