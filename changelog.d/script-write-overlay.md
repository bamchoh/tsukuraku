**Changed**

- Scripts read their own writes for one run: `tag.x = 5` and then `tag.x` in the same run gives 5 also for a tag the PLC
  reads (0.13.0 gave the old value until the next read). The value is the one the write pipeline wrote (`true` into an
  `int` tag reads `1`), the last of several writes; a refused write (an error, no connection, not read yet) is not kept. It
  lasts for one run (with the scripts it runs on the way): the next run, and a run after an error or the time limit, read
  the tag again; a coroutine resumed in a later run sees that run's writes. It is not a transaction and does not mean the
  PLC took the value: the tag itself does not change - the screen, the alarms, the logs, the data log, MQTT and OPC UA keep
  showing what was read from the PLC until the next read. A script that wrote a PLC tag and then compared it with the old
  value in the same run now sees the new one: read it in a later run to know what the PLC holds.
