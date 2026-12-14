**Fixed**

- Windows: remote display (VNC), deploy and key management started on a port that another program held on one address only
  (such as 127.0.0.1); connections to that address went to the other program. They now say the port is in use and do not
  start, as on Linux (#733).
