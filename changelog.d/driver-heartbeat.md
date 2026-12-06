**Added**

- A heartbeat for the PLC drivers (Modbus TCP / RTU / ASCII, SLMP, FINS, S7, EtherNet/IP, the OPC UA client):
  `"heartbeat_tag": "hmi_beat"` among the settings of the driver (and `"heartbeat_ms"`, default 1000, 100 .. 60000) writes a
  number that counts 0, 1, 2 ... up to 32767 (or the tag's `max`) and then from 0 again, to the tag's address in that
  driver's map. The main loop of the HMI counts it, so a frozen screen stops it too; it is written only while the PLC is
  connected and was read once, is not in the operation log, and a refusal is said once (the log and the badge). The PLC
  drops the jog / held outputs when it stops changing - README "Heartbeat" has the ladder. The tag must be an int tag the
  driver writes (`rw` / `wo`, inside `write_ranges`) to a word, not a bit (a coil, a bit device, a BOOL never changes):
  `--check` and the designer's problem list say so otherwise, and
  `--check` advises a heartbeat for a project with held buttons (`on_press` / `on_release`) that has none. The designer
  offers both fields on the driver's page. It replaces the Lua script the README suggested before.
