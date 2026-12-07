**Changed**

- MQTT and the OPC UA server: a write from the network (a command on a subscribed topic, a write of an OPC UA client) is
  written by the screen's thread - the one that starts, stops and reloads the drivers - in the order the writes came; the
  network thread only queues it (#483). The OPC UA server answers with that result and waits for it at most 1 s: not taken
  by then (the screen held up), the answer is `BadTimeout` and the write is not done later. A write still waiting when the
  drivers stop (a reload, Driver Apply, the runtime stops) is not done (OPC UA: `BadTimeout` at once). At most 1024 wait:
  one more is dropped and counted, and the log says how many (`network writes: N dropped ...`, at most once a second);
  the OPC UA server answers it `BadTooManyOperations`.
- A network write to a field of a system settings page is refused before the page's guard is asked (it was refused by
  the guard): the guard takes the screen's thread for the person at the panel.
