**Changed**

- FINS: the driver uses the common connection flow of the PLC drivers (#483), as SLMP does. What changes:
  - a write is sent at once, also between two rounds of reading (it waited for the next round);
  - the wait before connecting again doubles from `reconnect_ms` (new key, default 500 ms, 100 .. 30000) up to 5 s and
    starts again only once the PLC was read on a connection - not when the TCP connection and the node address
    handshake alone came. A PLC that takes the connection and does not answer is tried less often (0.11.0: every 0.5 s);
  - the log says "fins <host:port>: communication error (reading: timeout), reconnecting" with what happened (timeout,
    connection closed, not a FINS/TCP answer, FINS/TCP error, answer to another request, a length that is not the one
    asked for) in one line, and "cannot connect (the PLC refused the connection: 21: ...)" once until a connection came
    (0.11.0 said the handshake's refusal at every try).
  The routing errors of a gateway (end codes 0101 .. 0501) stay what they were: an end code - the tags of that read
  greyed, the connection kept. Nothing to change in projects; set `reconnect_ms` to try again sooner or later.
- For contributors: the fake FINS device of `tools/compare` has the plan step `endall+XXXX` (every command answered
  with that end code), and the scenario `fins_route` uses it for a gateway's routing error.
