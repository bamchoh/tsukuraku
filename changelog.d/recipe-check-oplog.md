**Added**

- The check after a recipe write (checked, the values the PLC holds otherwise, not checked) is also kept in the operation
  log, so a recipe the PLC took only in part can be found afterwards. The README says that a refused item leaves a mix of
  recipes and nothing is written back (#724).
