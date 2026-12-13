**Added**

- `"send_wait_ms"` for the polling PLC drivers (Modbus TCP / RTU / ASCII, SLMP, FINS, S7, EtherNet/IP): a wait after each
  answer before the next request, for a device, gateway or RS-485 converter that misses a request sent right after its
  answer. Default 0 (none, as before). The `--check` estimate of a serial round counts it (#579).
