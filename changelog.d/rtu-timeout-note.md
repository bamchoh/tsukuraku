**Fixed**

- Manual and designer, Modbus RTU / ASCII: `timeout_ms` says now that it has to be longer than the slowest answer of the
  units - an answer that comes later can be taken for the answer to the next request (RTU and ASCII frames carry no
  transaction id). It was said only at the end of a long paragraph.
