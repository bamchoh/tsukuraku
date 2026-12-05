**Changed**

- Deploy: a project that gives somebody **more** on the device than the project it runs is asked about at the device, whatever
  its capability fingerprint: a new user, a higher level, another PIN or card, a lower `system_level`, a higher
  `card_max_level`, a longer `auto_logout_s` (or 0), more `max_failures`, a shorter `lock_s`, `users` removed or switched
  off, `system_access.hold` from `none` to a corner. The question lists the changes in words (never a PIN) and, with users,
  is answered by somebody who may open the system settings. What only takes away is installed as before. A deploy that
  changes a user's PIN or adds a user therefore waits for **Install** at the device once; the same PIN written as
  `pin_hash` with another salt cannot be told from another PIN and is asked about too. "Ask before a project that can do
  more" switches this question off together with the other one.
- The capability fingerprint now covers the `simulation` section and the `sim` drivers (which tags are moved, and how far):
  a device that agreed to a project with simulated values asks once more at the next deploy of it.
- `--capabilities` has a section "Who may operate the device", `--capabilities-json` a key `access` (the users with their
  level, the level of the system settings, how the login is guarded - no PIN, no card number).
- Card login: while a user has a card, codes that are nobody's card are braked - 20 at once, then one every 2 s; what the
  reader reads meanwhile waits its turn (up to 32 codes, more are dropped). A station that scans barcodes faster than that
  for long on the reader that also reads cards will see its scans arrive late: use another reader for the cards, or PINs.
- Remote viewing (VNC): 20 wrong passwords in a row no longer keep everybody out for 5 s. Viewers from other addresses are
  always let in; for a minute a wrong password gets its answer after 10 s instead of 2 s.
- `hml_runtime --check` prints `advice:` lines that are not problems (the check passes, the exit code stays 0): a PIN or a
  card number written in the clear in project.json. The designer lists these as problems of the Users tab. The demo
  projects carry `pin_hash` now (the PINs are the same).

**Security**

- A project from an accepted designer could add an administrator with a PIN it knew, lower `system_level` or raise
  `card_max_level`, and was installed without a question: none of this was part of what a device compares. It is compared
  now (see Changed), with the users the device keeps itself: a list edited on the device still replaces the project's, so a
  project cannot add a user there. Every change of who may operate the device by an install - from a designer or a USB
  memory, asked about or not - is written to the operation log and `security.log` (`access widened` / `access changed`).
- The keys that decide this, and the sections of project.json with what each means for the fingerprint, are tables in the
  source (`src/access.cpp`) that `--check` takes its known keys from and a test walks: a key added later has to be placed.
- Remote viewing: pressing Apply on System > Remote from a viewer used freed memory (the viewer's pointer was deleted
  inside its own click). The pointer is kept until LVGL is done with it.
- LVGL: an input device that was deleted stayed "the active one" when its last read had ended early (a screen fading in, the
  device switched off), and the runtime wrote into freed memory at the next "nothing more of this press". Deleting one
  forgets it (a patch applied when LVGL is downloaded: `cmake/lvgl_indev_delete.cmake`).
- Login: a name nobody has and a locked user answered at once, a wrong PIN after the slow hash. All three take the same
  work now.
- Card login: codes could be tried as cards without limit and without a trace. They are braked (see Changed), and the
  operation log and `security.log` say `card login slowed` with how many codes.
- Remote viewing: one attacker with a few addresses could keep every viewer out with wrong passwords (see Changed).
- Wrong PINs and locks that cannot be written to the device's data folder (read-only, full) are said in the log and in
  `security.log`: a restart would give new tries.

**Fixed**

- The tests run under AddressSanitizer (they stopped at the first use of a deleted input device).
- Touch filter (`display.touch`): readings at the ends of the number range - a broken panel - overflowed the arithmetic
  (undefined behaviour; the log said the readings wandered "-2 px", and with `smooth` the average was wrong where `long`
  has 32 bits: Windows, a 32 bit Raspberry Pi OS). Found by the new sanitizer job of the CI.
