**Changed**

- S7: the driver uses the common connection flow of the PLC drivers (#483), as SLMP and FINS do. What changes:
  - the header errors 0x8500 (wrong PDU length) and 0x8404 (the function was aborted: a serious error in the CPU) give
    the connection up: the driver connects again and sets the PDU length up anew ("setup communication"), as the
    protocol needs after them. 0.11.0 took them as a refusal and went on on the same connection. Every other header
    error (0x8104 PUT/GET not permitted, 0xD241 protection level ...) and every item return code stay a refusal: the
    tags of that read greyed, the connection kept;
  - a write is sent at once, also between two rounds of reading (it waited for the next round);
  - the wait before connecting again doubles from `reconnect_ms` (new key, default 500 ms, 100 .. 30000) up to 5 s and
    starts again only once the PLC was read on a connection - not when the TCP connection, the ISO connection and the
    setup alone came. A CPU that takes the connection and does not answer is tried less often (0.11.0: every 0.5 s);
  - the log says "s7 <host:port>: communication error (reading: timeout), reconnecting" with what happened (timeout,
    connection closed, not a data packet, answer to another request, answer to another function, wrong PDU length, a
    length that is not the one asked for) in one line, and "cannot connect (...)" once until a connection came, with
    the reason (no answer to the connection request, the PLC refused the connection, setup refused). The rack, slot and
    PDU length are an information line of their own before "connected".
  Nothing to change in projects; set `reconnect_ms` to try again sooner or later.
- For contributors: the scenario `s7_hdrerr` of `tools/compare` uses the fake S7 device's `hdrerr+XXXX` plan step for a
  header error that is a refusal (8104) and one that now reconnects (8500).
