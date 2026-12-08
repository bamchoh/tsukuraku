**Changed**

- Modbus TCP, RTU and ASCII: the driver uses the common connection flow of the PLC drivers (#483), as SLMP, FINS, S7
  and EtherNet/IP do. Each mapped item is still read with a request of its own. What changes:
  - a write to a unit that does not answer (a serial line, or a unit behind a gateway that answers 0x0A / 0x0B) is sent
    all the same, and "Not sent: <tag> (no answer)" is said when it gets no answer (decided in #483). 0.11.0 refused it
    before it went out ("unit 2 does not answer"). The unit is still marked "not answering" by its reads only, and only
    an answer to a read ends that - also for a unit that is only written (`"access": "wo"`): an answered write no
    longer ends the mark (nothing marks such a unit now, as nothing reads it);
  - a serial line on which not one unit answers in a whole round counts as timed out, as the connection of the other
    drivers (decided in #483): the status tag goes to 0, the port (or the converter's TCP connection) is closed and
    opened again after `reconnect_ms`, at growing intervals up to 5 s. 0.11.0 kept the port open and asked again;
  - a unit behind a Modbus TCP gateway that answers 0x0A / 0x0B is a refusal for that unit (decided in #483): its tags
    greyed, the badge names it, the connection stays - and the status tag stays 1 also when every unit is such a one;
  - an answer to another function, and a read answered with fewer bytes than asked for, end the TCP connection (a new
    one is made) - 0.11.0 took the second for a refusal of the address. On a serial line both are a unit that did not
    answer, as a damaged frame always was;
  - a write is sent at once, also between two rounds of reading and before the next read (it waited for the next round
    or for up to 8 reads);
  - "connected" is said, and the connection counts as there, once the TCP connection (or the serial port) is open -
    before the first round was read; nothing is written and the status tag stays 0 until it was, as for the other
    drivers;
  - the wait before connecting again doubles from `reconnect_ms` (new key, default 500 ms, 100 .. 30000; for the serial
    drivers too) up to 5 s and starts again only once the PLC was read on a connection. After the serial port failed the
    driver waited 0.5 s every time;
  - the log says "modbus_tcp <host:port>: communication error (reading: timeout), reconnecting" with what happened
    (timeout, connection closed, an answer to another request / function, a frame of a wrong length, a read answered
    short; on a serial line "no unit answers" when the whole line is quiet), "cannot connect (...)" once until a
    connection came, "<type> <port>: unit 2 does not answer" / "answers again", and the line about a round of reading
    longer than `poll_ms` counts the requests and the time each ("6 request(s), about 20 ms each").
  Nothing to change in projects; set `reconnect_ms` to try again sooner or later.
