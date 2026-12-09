**Fixed**

- For contributors: the test "flow: System > Addresses - after the writes, before the next read" crashed now and then
  (SIGSEGV, more often on a loaded machine): it looked at the event after the address request as soon as the answer was
  taken, before the fake driver's next read had begun, and read past the end of the list. It waits for that read now.
  The drivers were not at fault.
