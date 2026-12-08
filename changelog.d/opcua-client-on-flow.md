**Changed**

- OPC UA client: the driver uses the common connection flow of the PLC drivers (#483), as Modbus, SLMP, FINS, S7 and
  EtherNet/IP do. Values still come by subscription. What changes:
  - the server counts as there while its subscription answers: the client asks for a keep-alive at least every
    `timeout_ms` (maxKeepAliveCount = `timeout_ms` / `publish_ms`, rounded up) and watches it with its own timer. A server
    that hangs is seen after about `timeout_ms` as before (by default 5 s, one publishing interval and up to 0.5 s more), and now also a server that
    stops publishing but still answers reads (review 5, Q4-4) - 0.11.0 asked the server's state every `timeout_ms` / 4,
    which such a server answered, and kept showing the old values as good. A longer `publish_ms` does not make it slower
    (a `publish_ms` longer than `timeout_ms`: every `publish_ms`);
  - on a new connection the nodes count as read when every node delivered its first value with the subscription (0.11.0
    read them all with a Read of its own); a server that sends a keep-alive before that gets the rest read once. Nothing
    is written, and the status tag stays 0, until then - as before;
  - a write is sent at once, before the next delivery of the subscription, and the node is still read back after it. A
    value that does not fit the node's type is not sent and the node is read back too, so the tag shows the server's
    value again;
  - the subscription's own errors end the connection (a new one is made): a Publish answered BadSubscriptionIdInvalid /
    BadNoSubscription, or a status change of the subscription (BadTimeout: its lifetime ran out);
  - the wait before connecting again doubles from `reconnect_ms` (default 1000 ms) up to 30 s as before, but starts
    again from `reconnect_ms` only once the nodes were read on a connection (0.11.0: once it had connected);
  - the log says "opcua_client <endpoint>: communication error (keep-alive: no keep-alive), reconnecting" (or what else
    happened: "writing: sp -> 'ns=2;s=SP': no answer (BadTimeout) - the server may hold it or not", "the subscription:
    BadSecureChannelClosed" ...); "connected" is said once the nodes were read, and tries that do not get there are said
    once per episode ("cannot connect (...)", "connected, but cannot get an answer (...)") with a summary at most every
    10 min, as for the other drivers; open62541's "Received Publish Response for a non-existant subscription" lines after
    a lost connection are gone.
  Nothing to change in projects.
