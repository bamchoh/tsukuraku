**Added**

- For contributors: the fake devices of the comparison with the previous release (`tools/compare`) have the plan steps
  `cut` / `whole`: every answer goes out cut off half way (its header says the whole length, the rest never comes, the
  connection stays). Scenarios `mb_cut`, `slmp_cut`, `fins_cut`, `s7_cut`, `enip_cut` use them, and `mb_long_short` has a
  Modbus device that answers a longer read with fewer registers (#801). All are the same as 0.16.0.
