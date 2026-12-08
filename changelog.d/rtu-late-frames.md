**Fixed**

- Modbus RTU / Modbus ASCII (also through a serial-to-Ethernet gateway): a unit that answered a little later than
  "timeout_ms" had its late answer taken as the answer to the next request - the value of another address (or of another
  unit) was shown, not greyed (b showed the value of d and d the value of b, for seconds at a time; up to 0.11.0 too).
  RTU and ASCII frames carry no transaction id, and the answer to a read names no address, so after a request that got
  no answer the driver now listens to the line before it sends the next one - up to "timeout_ms" after the request was
  given up, or until the late answer has come and the line is quiet - and throws away what it hears. The late unit's rows
  stay greyed ("unit 2 does not answer") until it answers in time (review Q5A-1, #483).

**Changed**

- Modbus RTU / Modbus ASCII: a unit that does not answer makes a round up to one "timeout_ms" longer than before (the
  listening above; once a round - its other rows are not asked in that round). A line with units that are switched off
  is read that much less often: if that matters, take the units that are off out of the map, or lower "timeout_ms".
