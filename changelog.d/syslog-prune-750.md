**Fixed**

- The system log deletes its old rows beside the HMI, a part at a time, not before the first screen (#750): after
  `max_rows` was made smaller on a large log, the start waited for the delete (2.9 M rows: 3 s on a PC).
