**Fixed**

- System > Addresses: a read or a write of an address was served only in a round of reading, never in the wait between
  two rounds. With a long poll_ms (10 s or more) the page gave up ("Not written: the driver did not answer.") and the
  write reached the device later all the same. A request now ends the wait between rounds and is served at once - after
  the writes that wait, before the next read, as in a round (review Q5A-7, #483; replaces #520).
