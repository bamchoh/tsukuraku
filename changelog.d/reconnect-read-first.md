**Fixed**

- A reconnect is a start now for every PLC driver, as it was said to be: after every (re)connect nothing is written before
  the driver has read its whole map again on that connection. SLMP, FINS, S7 and the OPC UA client took writes as soon as
  the connection was back, because the read of the first connection counted for every later one: a value
  another station had set while the PLC was away (D100 = 50) was never shown, and an `inc` pressed right after the
  reconnect wrote the old value plus one over it (6, 7 ... instead of 51). Same in 0.10.0 and 0.9.1. Until the read the
  write is refused as at the start ("Not sent: <tag> (no connection)", the log says "not read yet"), the heartbeat waits,
  and the values are greyed and count as without a connection (the badge "No connection" after 3 s,
  `sys.comm.lost.<driver>` = 1) - they were shown as good although they were the ones from before the connection. The
  OPC UA client reads the values of all its nodes once its subscription is made, and that read is its round. Modbus TCP /
  RTU / ASCII and EtherNet/IP say "connected" only after a round that answered and were not affected (EtherNet/IP only
  when that round was not complete) - `tools/compare` scenarios `slmp_reconnect`, `mb_reconnect`.
- The `status_tag` of a PLC driver (a project's "PLC OK" lamp) goes to 1 only once the PLC was read completely on the
  connection, with every PLC driver and after every reconnect. SLMP, FINS, S7 and the OPC UA client set it at the
  connect, while the values on the screen were still the ones from before.
