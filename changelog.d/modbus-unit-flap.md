**Fixed**

- Modbus: a unit that answered writes but not reads (a read block it does not have, a gateway answering 0x0B to reads) and
  was written all the time - the heartbeat, a script - was said "answers again" and "does not answer" every poll cycle: two
  lines of the system log a cycle (about 6 a second, alternating so the repeat folding could not fold them: the system log
  was overwritten in hours), the badge never named the unit ("line unit 2: no answer"), and writes to it passed although
  they are refused until it answers a read. A unit with rows its driver reads is marked and cleared by reads only now: said
  once, as in 0.10.0; a unit only written (`"access": "wo"` rows) is still cleared by an answered write.
