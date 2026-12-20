**Added**

- `--check` and the designer advise a tag made `"type": "float"` on a Modbus register read as a 16-bit integer (no
  `"dtype"`, or a 16-bit one, and no `"scale"`): a real number of the PLC needs `"dtype": "float"`, a value in tenths a
  `"scale"`. The default stays uint16, so a project reads as before; the designer's map table now shows it as
  "uint16 (default)".
