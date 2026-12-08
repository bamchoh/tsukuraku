**Changed**

- EtherNet/IP: the driver uses the common connection flow of the PLC drivers (#483), as SLMP, FINS and S7 do. What
  changes:
  - a route that fails (the module on the way answers the Unconnected Send: no controller in that slot, a wrong
    `path`) is a refusal: the tags of that read are greyed and the connection stays, as for the routing errors of a
    FINS or Modbus gateway (decided in #483). 0.11.0 gave the connection up and connected again and again, and its status
    tag was 0 meanwhile; now it stays 1 (the device that the connection is with answers) and the tags say that they
    have no value. A write meanwhile is sent and told as refused (0.11.0: not sent, "no connection");
  - "connected" is said, and the connection counts as there, once the TCP connection and the session (RegisterSession)
    are there - before the first round reached the controller. As for the other drivers, nothing is written and the
    status tag stays 0 until the PLC was read on that connection;
  - a write is sent at once, also between two rounds of reading (it waited for the next round);
  - the wait before connecting again doubles from `reconnect_ms` (new key, default 500 ms, 100 .. 30000) up to 5 s and
    starts again only once the PLC was read on a connection - not when the TCP connection and the session alone came;
  - the log says "enip <host:port>: communication error (reading: timeout), reconnecting" with what happened (timeout,
    connection closed, invalid session handle, answer to another request / command / service, answer in another
    session, a reply that cannot be parsed) in one line, and "cannot connect (...)" once until a connection came, with
    the reason (no answer to RegisterSession, the device refused the session). The session and the route are an
    information line of their own before "connected".
  Nothing to change in projects; set `reconnect_ms` to try again sooner or later.
