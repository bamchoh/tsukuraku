**Fixed**

- OPC UA client: a gateway server's status for one node (BadNoCommunication, BadCommunicationError, BadTimeout ... - the
  device behind that node is away; Tsukuraku's own `opcua_server` answers so) was taken as a lost connection: the client
  dropped and made its session again at every write to that node - with a heartbeat at every beat -, greyed every tag and
  left a session on the server each time. It is the server's answer about that node again, as in 0.10.0: the write is
  "refused by the device", the node's value is greyed, the connection and the other nodes stay. Only a request the server
  does not answer at all is a lost connection.
- OPC UA client: each lost connection left its session on the server for 20 minutes (the session timeout the client asked
  for); Tsukuraku's `opcua_server` takes 20 sessions, so after 20 losses no client could connect until the old ones timed
  out. The client now asks for 4 x `timeout_ms`, at least 10 s: a lost session goes soon, a live one is kept by the
  client's question every `timeout_ms` / 4.
