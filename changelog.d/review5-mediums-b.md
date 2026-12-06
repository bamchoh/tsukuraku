**Changed**

- System > Users: a new PIN is typed twice (PIN and Again); with one entry, or two that differ, nothing is saved and the
  page says why. A PIN of a user who may open the system settings is asked about before it is saved, and the first
  change of the users on a device says, before it is saved, that the device keeps its own list from then on. Nothing
  to do in a project; whoever adds users on the device types the PIN twice now.
- The stale look (a value whose PLC is away) is lighter: the colours go 30 % towards grey (60 %), a text alone is drawn
  at 80 % (50 %), and a text that would read worse than 4.5 : 1 against the fill behind it is put right while the
  widget is stale - white on an orange, blue or red fill becomes dark text on it. A stale widget that is disabled is
  drawn solid. A project that told stale from live by how dark it was: look at its screens once with the PLC away.
- The badge ("No connection", "Not sent" ...) folds by itself after 6 seconds on the system settings and the login
  screen (the symbol in the header stays; on a project's screens it stays open as before), and a tap beside a shorter
  line goes to what is under it.
- Modbus reads items whose addresses touch in one request (up to 125 registers / 2000 bits). A device sees fewer and
  longer requests; one that takes fewer registers in a request than the protocol allows is found out and asked for
  less, and a gap in the map is never read through. Nothing to do; a map whose items are next to each other is read
  faster. A write goes out during the pause between two rounds, not only at the start of the next one.
- `datetime_input`: a number tag that is 0 holds no date (`datetime` and `date` mode). The rollers show the present
  date and time; east of Greenwich they showed 1 January 1970 and widened the years to 1970. A project that used 0 as
  "1970-01-01" on purpose: give the tag another value.
- `table`: only the rows in view are brought up to date every 250 ms; a row that scrolls into view shows its tags then.
- `--check` and the designer's list of problems count the cells of a `table` in the time a screen takes to open: a
  screen with a table at its limits (2000 x 32) is said now. It is built and works as before.

**Fixed**

- Login: "Locked. Try again in 60 s." did not count, stayed after the lock was over, and was shown only after a PIN
  and OK. The login screen says the lock as soon as the locked user is chosen, counts the real time down (a lock in a
  row is twice as long, up to an hour), shows the keys as not usable and ends by itself. "1 more try", not "1 more tries".
- System > Tags: a stale value was a grey of 3.3 : 1 (2.1 : 1 on the chosen row); now 7 : 1 (4.6 : 1).
- `table`: a table of many columns took 15 times as long to open as its cells are more (2000 x 32 texts: 5.9 s, now
  0.5 s), and a pass in which all its tags changed took 0.7 s (now 5 ms).
- Modbus: a round of reading that takes longer than `poll_ms` is said in the log, once, with the numbers.
- Designer: every page and every table was drawn again at every refresh. Only the page that is open is drawn, a table of
  more than 200 rows holds the rows in view, and the problems are counted a moment after a change instead of at every
  key. With 2010 tags a refresh takes 22 ms (628 ms), Save 0.16 s (6.4 s), the designer 440 MB (1734 MB); with 10 030
  tags a refresh takes 46 ms and the designer 496 MB (the review: 2.3 s, 6.4 GB).
- Tests: no test depends on the ones before it any more (the language of the system screens, a font file, a user on
  the login screen stayed set), nor on the time zone of the machine; the CI runs the small tests once more in a
  random order, west of Greenwich (`ctest -L random`, the seed is printed).
