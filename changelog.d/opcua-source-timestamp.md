**Changed**

- OPC UA server: SourceTimestamp is when the value was read from the PLC (or last changed on the HMI side), not when the
  client reads. A client that wrote a node can tell that a value read back before the next PLC read is older than its write.
