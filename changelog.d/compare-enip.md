**Added**

- For contributors: the comparison with the previous release (`tools/compare`) has a fake EtherNet/IP controller
  (`fake_enip.py`: RegisterSession, Read Tag / Write Tag / Read Modify Write, the Multiple Service Packet, the
  Unconnected Send through a route; the plan steps of the other fakes and `route+fail`, `encap+XXXX` (an encapsulation
  status such as 0064, invalid session), `nomsp` (no Multiple Service Packet)) and scenarios for it: `enip_rw`,
  `enip_reconnect`, `enip_route`. They are the same as 0.11.0 except what "a PLC tag shows only what was read" changed.
