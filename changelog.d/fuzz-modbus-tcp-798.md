**Added**

- For contributors: a fuzz target for what a Modbus TCP device answers (`fuzz_modbus_tcp`: the driver itself, its rounds,
  writes, transaction ids and late answers, over a stream of the input's bytes), in the nightly workflow "Fuzz" and, over
  its seeds, in every build (#798).
