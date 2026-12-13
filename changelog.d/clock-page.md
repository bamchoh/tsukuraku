**Added**

- System > Date and time: the clock of the device, its time zone and whether it is synchronised; on Linux (systemd)
  Automatic (NTP) on / off and the date and time set by hand, through root's helper `hml-time` that
  `install_service.sh --sudoers` installs. A touch on the clock in the head of a system screen opens it. The changes go into the
  operation log (#181).
