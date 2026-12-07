**Changed**

- SLMP: the driver uses the common connection flow of the PLC drivers (#483). What changes:
  - a write is sent at once, also between two rounds of reading (it waited for the next round);
  - the wait before connecting again doubles from `reconnect_ms` (new key, default 500 ms, 100 .. 30000) up to 5 s and
    starts again only once the PLC was read on a connection - not when the TCP connection alone came. A PLC that takes
    the connection and does not answer is tried less often (0.11.0: every 0.5 s);
  - the log says "slmp <host:port>: communication error (reading: timeout), reconnecting" with what happened (timeout,
    connection closed, not an SLMP response, answer to another request, a length that is not the one asked for) and
    "cannot connect" once until a connection came.
  Nothing to change in projects; set `reconnect_ms` to try again sooner or later.
