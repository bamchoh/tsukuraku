**Changed**

- The OFF of a held button (`on_release`, jog / inching) is no longer kept for a reconnect (issue #452, rule A). When the
  connection is lost - also by a timeout that closes it - what was in progress is dropped: an OFF that could not be sent
  is shown ("Not sent: jog (no connection)") and is not sent when the connection is back. A reconnect is like a start:
  nothing is written before the PLC was read, what is read is the truth, and the HMI never sends anything by itself later.
  An OFF the PLC refuses (busy, an exception, an end code) or does not answer while connected is shown at once and stays
  ("Not sent: jog (refused by the device)") until a write of that tag is sent; it is not asked again - the operator
  decides and presses again. 0.9.1 and 0.10.0 sent the kept OFF first at the reconnect (0.10.0 also asked a refused one
  again after 1, 2, 4 ... 30 s, and handed a waiting one to the drivers started by System > Driver "Apply"); the
  "Release waiting to be sent" badge is gone. Unchanged: while connected the OFF is sent at once when the button is let
  go, disabled, hidden, deleted, its screen left, the screens reloaded or the runtime stopped, before what is written
  after it. **A project that relied on the OFF being sent after a reconnect must have the PLC drop held outputs itself:
  a communication watchdog in the PLC program - a heartbeat that the HMI changes all the time, and the PLC resets the
  jog bits when it stops changing** (README, "Commands that are ON only while a button is pressed").
