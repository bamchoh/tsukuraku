**Fixed**

- PLC drivers: a write taken in the very instant the connection was lost could stay in the queue through every failed
  try to connect again and go out first on the next connection - before the device was read on it (a reconnect is a start:
  #452 rule A). Seen only by reading the code (a window of about 100 ns). The queue is closed now from the loss until the
  device was read again: such a write is not sent, and the screen says so as for any write that waited when the
  connection went (review Q5A-6, #483).
