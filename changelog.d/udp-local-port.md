**Added**

- SLMP and FINS over UDP: `"local_port"` fixes this side's UDP port, for a PLC whose connection names the HMI's port (a
  QJ71E71 "Open Setting" with a destination port). A new socket keeps the port; what waits on it is thrown away before each
  request. `--check` and the designer advise `"frame": "4e"` with it for SLMP (#715).
