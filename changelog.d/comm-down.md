**Added**

- A PLC or device that does not answer is said on every screen without the project doing anything: a red "No connection:
  <driver>" badge in the top right corner after 3 s, and the values its tags give are greyed at once, so that an old value is
  not taken for the present one. Tags `sys.comm.down` and `sys.comm.drivers`. `"comm_warning": false` leaves the badge out.
  Before, nothing on the screen changed (only the log said so) unless the project showed a `status_tag` itself.
