**Changed**

- MQTT: a retained message on a subscribed topic is ignored (a warning in the log, once per topic). The broker hands a retained
  message out again at every connect, so an old command was written to the PLC after every reconnect and every restart.
  What to do: publish commands without the retain flag. For a topic that holds a state to restore (a set point), write
  `"accept_retained": true` on that `subscribe` entry, or on the driver for all of them.
- OPC UA server: with `"security": "none"` clients can only read; a write is refused (`BadNotWritable`). Anybody on the network
  could change the tags, and through them the PLC. What to do: use security (the default) for clients that write; or, on a
  closed network, write `"allow_insecure_write": true` - `--check`, the designer's problem list and the list of what a project
  can do then say it. The fingerprint of a project with `"security": "none"` changes once, so a device asks once again.
- OPC UA server: a value outside the `min` / `max` of the tag is refused with `BadOutOfRange` (it was limited to the range and
  answered `Good`, so the client thought its value was taken).
- VNC: a button held by a viewer is released when nothing comes from the viewer for 3 seconds (a tablet out of WiFi range, a
  frozen viewer) or the connection ends. While a button is held the server sends a small update every second, which a viewer
  answers by asking for the next one; a viewer that never asks for updates cannot hold a button longer than 3 seconds.
- VNC: a password shorter than 6 characters written into `project.local.json` by hand is not used (as on System > Remote): only
  the device itself can connect until a longer one is set.
- Direct deploy: one accepted designer is served at a time. A second one is told "the device is busy with another designer"
  at once (it waited without a word, up to 5 minutes); a second new designer is told that the operator is being asked about another.

**Security**

- MQTT: one message of 64 KB, nested thousands of levels deep, ended the runtime (stack overflow). JSON from outside the device
  (MQTT messages, the device's own settings and recipe files, the mail queue, deploy settings, projects in an archive, the answer
  of a device to the designer) is now limited in length and in nesting before it is parsed; MQTT messages to 32 levels.
- Direct deploy: a connection that said nothing, or sent a byte now and then, kept every designer out, and a few such connections
  opened again and again did so without end. Each connection is served on its own; one that has not sent its first byte within
  3 seconds is closed, and of those that have not shown an accepted certificate only a few are kept (the oldest goes).
- Direct deploy: while the device waited for its operator it did not notice that the designer had left, and kept the next one
  out for up to 5 minutes. It notices now: the question goes away and the next designer is served.
- VNC: wrong passwords are counted per address. Five wrong passwords from anywhere kept everybody out for 30 seconds, again and
  again; now only the address they came from waits (after 20 in a row from anywhere, everybody waits 5 seconds).
- VNC: TCP keep-alive on the viewer's connection, so that a viewer that is gone without closing is noticed.
