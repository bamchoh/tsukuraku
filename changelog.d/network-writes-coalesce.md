**Fixed**

- MQTT, OPC UA server: a burst of more than 1024 messages dropped the newest - a tag that was sent 0 .. 4999 in one go
  ended at 4956, not 4999. Past 1024 waiting writes only the newest value of each tag is kept now, as in the drivers'
  write queue (a new value takes the place of the one of its tag that waits; the writes still go in the order they
  came): the last command always wins. The system log says how many were merged or dropped.
