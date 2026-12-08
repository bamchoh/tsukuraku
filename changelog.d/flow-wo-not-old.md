**Fixed**

- PLC drivers: a driver that reads nothing (every row of its map "access": "wo") was said to have old values - "the
  values are old ... its tags are shown greyed", the badge and sys.comm.old 1 - when its writes kept it busy for more
  than 5 x poll_ms (at least 2 s). A driver with nothing to read has no values to grow old now; its writes are said as
  before (review Q5A-5, #483).
