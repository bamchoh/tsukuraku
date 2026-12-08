**Changed**

- The words say what happened while a driver is connected but has not read its device yet (#483): the badge says
  "Connected, reading: <driver>" instead of "No connection: <driver>" (a connection that went again before it was read
  stays "No connection"), the operation log says "(not written: not read yet)" instead of "(not written: no connection)",
  System > Tags says "Not written: the device has not been read yet.", and a recipe "the PLC is connected but not read
  yet (...)". A held button's OFF (or any write) that waited behind a write or read the device did not answer says
  "Not sent: <tag> (no answer)" instead of "(no connection)". Only words change: `sys.comm.down`, `sys.comm.drivers`,
  `sys.comm.lost.<driver>` and the "No connection" alarm of the driver are as before. A project or a script that
  matches these texts (the operation log, `sys.recipe.status`) needs the new words.
