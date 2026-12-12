**Added**

- FINS driver: `"transport": "udp"` (FINS/UDP). Node addresses default to the last byte of the IP addresses, as OMRON's
  automatic address conversion expects; a late answer is let go.
