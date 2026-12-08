**Fixed**

- PLC drivers (SLMP, FINS, S7, EtherNet/IP, Modbus): a device that takes the TCP connection but never answers no longer
  writes "connected" and "communication error ..., reconnecting" to the system log at every try (up to ~35 000 rows a
  day, which pushed everything else out of the 100 000-row log in about 3 days). "connected" is said once the device
  was read on a connection; until then the log says "connected, but cannot get an answer (reading: timeout), trying
  again" and "cannot connect (...)" once each, then a line "still no answer - N tries in M min" at most every 10
  minutes. A connection that is lost after the device was read is still said at once ("communication error ...,
  reconnecting"), and "connected (after N failed tries)" when it answers again (#483).
