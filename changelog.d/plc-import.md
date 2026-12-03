**Added**

- Designer: tags and their addresses from a PLC program's export - Tags > "From a PLC file …" reads an L5X of Studio 5000
  (EtherNet/IP), a PLC tag table of TIA Portal (S7) or the global labels / device comments of GX Works (SLMP). The tags to
  import are chosen from a list (what cannot be read is shown with the reason); the tags and the driver's map rows are made
  in one undo step, read only by default. `tools/karakuri_check.py plc-import` reads and writes the imported GX Works labels
  over SLMP.
