**Added**

- For contributors: the comparison with the previous release (`tools/compare`) has fake FINS and S7 devices
  (`fake_fins.py`, `fake_s7.py`, with the plan steps of the SLMP one) and scenarios for them (`fins_rw`, `fins_reconnect`,
  `s7_rw`, `s7_reconnect`), and scenarios for what the common connection flow (#483) will touch: a write between two
  rounds (`mb_write_between_rounds`), more writes at once than the queue keeps in order (`mb_write_storm`), a serial line
  whose units are all quiet (`rtu_all_silent`), a gateway that answers exception 0x0B (`mb_gateway_0B`), an SLMP PLC that
  stops answering (`slmp_noanswer`) or answers what cannot be taken (`slmp_broken`). The fakes have new plan steps:
  SLMP `silent` / `answer`, `broken` / `fixed`; Modbus `gw0a` / `gw0b` / `gwok`. All are the same as 0.11.0.
