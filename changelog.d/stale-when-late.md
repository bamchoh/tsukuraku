**Changed**

- The values of a PLC driver that reads in rounds (Modbus, SLMP, FINS, S7, EtherNet/IP) are shown as old when it has
  not completed a round of reading for more than 5 x `poll_ms` (at least 2 s), or its last round took longer (#483) -
  writes that keep coming and leave no time for the reads (writes go first), or a device that answers slowly. Its tags
  are greyed like those of a driver without a connection, the alarms on them are not checked ("Alarms not checked: n",
  one line in the log), the badge says "<driver>: values old (last read N s ago)", and the new tag `sys.comm.old` counts
  the drivers. Writes still go out. It ends with the first round that is read in time again. 0.11.0 showed such values
  as good. MQTT and the OPC UA client (subscriptions with a keep-alive) are not concerned; neither is a driver that is
  connecting or waiting to connect again (its tags are greyed already).
  When the rounds themselves are slow (not the writes), the log says once how long a round takes and what to do: raise
  `poll_ms` (the limit is 5 x `poll_ms`) or read fewer rows. `--check` advises it beforehand for Modbus RTU / ASCII on
  a serial port, from the baud rate and the rows (the line's time alone).
- The comparison with the previous release (tools/compare) records a watched tag the baseline does not have as
  "(none)" instead of losing the whole line of values; `sys.comm.old` is watched in mb_write_storm, fins_reconnect,
  s7_reconnect and slmp_reconnect.
