**Changed**

- Alarms on a tag that no driver reads (a script's, a schedule's) wait 1.5 s after the start for the project's first value
  before they are raised on the initial value: they were raised and cleared at once on every start, an unacknowledged pair.

**Fixed**

- System > About and its tile in the menu say when a log cannot be written, in short: the file's name and the reason in words
  (the disk is full, read-only ...), "and 2 more" - it was a long path and SQLite's English. On a Raspberry Pi whose service
  is older than its runtime (updated by deploy), System > Deploy and the system log say that a runtime that does not start is
  not put back, and to run `install_service.sh` again.
- `--check --render __system_transfers` said "no transfers" for a project that has some: it says they are listed while the
  project runs. The line over the keyboard (when it hides the field) names the field being typed into.
- Designer: the hints of the logs speak of buttons and actions instead of command lines.
