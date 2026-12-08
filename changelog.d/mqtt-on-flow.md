**Changed**

- MQTT: the driver uses the common connection flow of the PLC drivers (#483), as Modbus, SLMP, FINS, S7, EtherNet/IP and
  the OPC UA client do. Publishing, the commands that come in, retained messages, QoS 1 and the last will work as before.
  What changes:
  - a subscription the broker refuses (SUBACK 0x80) gives its tags no value: they are greyed, counted in
    `sys.comm.no_value`, and alarms on them are not checked, while the other topics go on (0.11.0 only said it in the log
    and showed the tag's old value as good). Only the tags whose device is the broker: a PLC tag that is also commanded
    over MQTT shows what its PLC reads. When a later connection is granted the topic, the tags are back;
  - on a new connection the broker counts as read once it answered the SUBSCRIBE (SUBACK) - without subscriptions, once
    it answered the CONNECT. The status tag says 1 from then (0.11.0: at the CONNACK). A broker that does not answer the
    SUBSCRIBE within `timeout_ms` (default 5000 ms) is connected again (0.11.0 waited without the subscriptions for ever);
  - the keep-alive: a PINGREQ when nothing was sent for half of `keepalive_s`, and the broker has `keepalive_s` from it
    to answer, as before. 0.11.0 counted from the last packet the broker had sent: a client that only published (QoS 0)
    for longer than `keepalive_s` gave up at its first PINGREQ;
  - the wait before connecting again doubles from `reconnect_ms` (default 1000 ms) up to 30 s as before, but starts
    again from `reconnect_ms` at every SUBACK (0.11.0: only after a connection had lasted 30 s);
  - a value to publish that waits while the broker is away is still kept (the newest of each topic) and sent when the
    connection is back: publishing is not a write to a device, so it does not take part in the flow's rule that drops
    what waited when a PLC's connection goes;
  - the log says "mqtt <host>:<port>: communication error (waiting for data: closed by the broker), reconnecting" (or
    "keep-alive: no keep-alive", "broken packet from the broker (...)" ...); "connected" is said at the SUBACK, and tries
    that do not get there are said once per episode ("cannot connect (connection refused: not authorized)", "cannot
    connect (no SUBACK within 5000 ms)" ...) with a summary at most every 10 min, as for the other drivers (0.11.0: a line
    at every try).
  Nothing to change in projects.
