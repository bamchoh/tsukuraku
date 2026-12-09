**Fixed**

- Modbus RTU / ASCII: an answer from another unit than the one asked (the late answer of a unit to an earlier request)
  is thrown away, and the answer of the unit asked is waited for until `timeout_ms`. Before, it counted that unit as not
  answering too, and one late answer could open the whole line again - the PLC OK lamp went off for a moment and the
  values were greyed (the known issue of 0.14.0, #523).
