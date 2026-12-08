**Fixed**

- MQTT: a broker that stops reading (hung, a full TCP window) held the driver's thread in a send for ever: no warning,
  the status tag stayed 1, and the exit or Driver Apply waited for it for ever. Now a packet that cannot be sent within
  `timeout_ms` is a lost connection (made again), and a stop ends a waiting send at once.
- MQTT: a broker that hangs while the runtime publishes at least every `keepalive_s` / 2 was never found - the values
  and the status tag stayed good. Now a PINGREQ also goes out when nothing came from the broker for `keepalive_s` / 2,
  and no answer within `keepalive_s` is a lost connection, whatever is published.
