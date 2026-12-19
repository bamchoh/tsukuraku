**Added**

- Modbus TCP / RTU / ASCII: `read_max` - rows whose addresses touch are read with one request of up to that many
  registers (default 1: one request per row, as before). A gap is never read. A unit that refuses, does not answer or
  answers short a longer request goes back to one row a request by itself, and the system log says so; a unit that was
  away is read with merged requests again once it answers.
