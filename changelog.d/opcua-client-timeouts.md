**Fixed**

- OPC UA client: a server that stopped answering while its TCP connection stayed open (a server that hangs, a link that
  swallows the answers) was not noticed - the values were shown as good, `status_tag` stayed 1 and `sys.comm.down` 0 for
  13 s and more. The client now asks the server's state every `timeout_ms` / 4 (0.1 to 1 s); a question, read or write
  without an answer within `timeout_ms` is a lost connection: the values go grey, `status_tag` goes to 0, the badge comes
  after the grace time, and the session is made again after `reconnect_ms` - the nodes are read before anything is written.
- OPC UA client: a write that got no answer (BadTimeout, BadSecureChannelClosed, a closed session ...) was taken as a
  refusal of the server: the tag kept showing the value that was not sent, and a write the server had received was said to
  be "refused by the device". It is now "no answer" - the tag has no value until it is read again - and the connection is
  made again. Only a Bad status of the server about the value or the node (BadNotWritable, BadTypeMismatch,
  BadOutOfRange, BadUserAccessDenied ...) is a refusal.
- OPC UA client: a server that took the TCP connection and closed it at once was connected to about 230 times a second,
  whatever `reconnect_ms` said. Each try now ends there, and the next one comes after `reconnect_ms` (doubling up to 30 s).
