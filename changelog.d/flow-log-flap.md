**Fixed**

- PLC drivers: a device that answers one round and then stops answering, again and again, wrote "connected" and
  "communication error ..., reconnecting" every 1.5 s (about 4 000 - 7 600 lines an hour, S7 and EtherNet/IP a third line
  for the PDU length / the session), and a Modbus RTU unit that answers only now and then wrote "unit N does not answer" /
  "answers again" about 13 000 times an hour (up to 0.11.0 too). Now the first losses are said as before; the fifth within
  10 minutes is said with "from now on said as a summary at most every 10 min", and from then on a line "the connection
  was lost N times in the last 10 min (the last: ...)" (for a unit: "unit N stopped answering N times ...") at most every
  10 minutes, until 10 minutes pass without a loss ("... was not lost in the last 10 min ...; each change is said again").
  At most 10 lines before the fold, then 6 an hour, for the connection and for each unit (review Q5A-4, #483).
