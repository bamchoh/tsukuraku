**Changed**

- The fingerprint of what a project can do (`--capabilities`, the question on the device when a project arrives) covers
  more: every script an action carries (a button, a schedule's `do`, the scanner's `on_scan`, also written `"Script"`),
  and all the settings of what writes, sends, listens or runs by itself (every driver with its unit, topics and node ids,
  schedules, transfers, mail, uploads, remote viewing, the limits of the tags a driver speaks of). **A project that has
  any of these gets a new fingerprint once: a device asks once again when it arrives, and the designer asks once again
  whether you trust it.** From then on a change of a poll time, a topic or a limit asks again too.
- Modbus honours `write_ranges` (`["holding:100-199", "coil:0-15"]`), as SLMP, FINS, S7 and EtherNet/IP do: with it, only
  those registers and coils are written, by a tag or from the Addresses page; a list without a valid range allows
  nothing; a write of a tag outside them is said on the screen ("Not sent: <tag> (not in write_ranges)"). It was accepted and ignored before - **a project that has `write_ranges` on a Modbus driver in another form
  writes nothing now until it is written this way.** `--check` and the designer's problem list say "no write_ranges" for
  a Modbus driver with coils or holding registers that are not `ro`: add the ranges (the demo projects have them now).
- Scripts: `setmetatable` refuses a metatable with `__gc` (finalizers ran where the time limit could not stop them), and
  `string.find` / `match` / `gmatch` / `gsub` take a text of up to 1 MB and a pattern of up to 1024 bytes. A script that
  used a longer text has to cut it into pieces.
- A script file whose name Windows would take for another one (`"s.lua."`, `"s.lua "`, an 8.3 name like `"SCRIPT~1.LUA"`)
  is not run: write the real name.

**Security**

- The fields of the system settings pages Deploy, Keys, Remote, Users and Storage (`sys.remote.password`,
  `sys.users.pin` ...) could be written by a script (or an action, a binding, a schedule, a transfer, a recipe, a client
  of the OPC UA server, an MQTT message); a person who then pressed Apply on the page applied them - remote viewing open
  with a password the script chose. They are written only by typing on the page itself now; every other write is
  refused and noted in the system log and the operation log.
- A script could freeze the HMI: it caught the time limit with `pcall` or a coroutine and went on, or kept the processor
  inside `string.find` with a pattern that backtracks, `table.move` over 1e15 elements, a `__gc` or `__close` handler
  with an endless loop. The time limit cannot be caught any more and reaches those places.
- A script cannot press the keys of the login screen (`call('user.key', ...)`, `user.select`): it could try PINs or lock
  a user out.
- `--capabilities` missed what the runtime runs under another spelling or in another place: an action written
  `"Script"`, the code of a schedule, what a scan does, a driver type in capitals (`"OPCUA_SERVER"`, `"MQTT"`) - such a
  project was installed without the question. The list and `--check` find actions as the runtime does.
- `hml_runtime <file>.hmlproj --capabilities` unpacked the project file into its working folder (over what Run uses).
  It reads a copy that is thrown away; a test proves that asking starts no script and no driver and writes nothing.
