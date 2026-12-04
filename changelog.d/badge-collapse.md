**Changed**

- The "No connection" badge (and "No value", "Alarms not checked", "Not sent", "Release waiting to be sent") can be put
  away: a tap on it folds all of it to a small ⚠ symbol in the same corner (with the number of problems when there are
  several), a tap on the symbol opens it again. It lay over the Apply button and the clock of the system settings and
  over the title of the login screen, with no way to move it. It is never gone while the problem lasts: folded, it
  opens again by itself when something new goes wrong (another driver lost, a write not sent, a connection lost again
  after it came back) and after 10 minutes - `"comm_warning_reopen_min"` in project.json changes the time (0 = only
  when something new goes wrong; the designer has the field under Project). The badge takes the tap now: a button of
  a project under the top right corner is not pressed through it any more - move such a button, or fold the badge.
- On the system settings pages and the login screen the badge has a place of its own in the header: the symbol,
  between the title and the clock (beside the title on the login screen), where it covers nothing. The text opens under
  the header with a tap on the symbol, or by itself when something new goes wrong while such a screen is shown. The
  titles of the system pages have 52 px less room for that (56 px on a display of 600 px or more).
- No double message: while an `alarm_banner` on the screen shows the "No connection" alarm of a driver, the badge does
  not say the same sentence beside it - only the symbol is shown (a tap shows the text). With another alarm in the
  banner, or on a screen without one, the badge is open as before.
- The badge is a line for each kind of problem, each as wide as its text and at most 60 % of the width of the display
  (a longer text takes a second line and is cut with "..." after that): a long text had as many lines as it needed
  before. Several drivers are "No connection: a, b (+2)";
  `sys.comm.drivers` still has all the names.
