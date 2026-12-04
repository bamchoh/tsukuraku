**Changed**

- Remote viewing (VNC) is opened only by what was set **on this device**: `"remote"` in a `project.local.json` that the
  device did not write itself - the file came with a project folder (a zip, a git clone) or was edited by hand - is not
  used any more. What to do: a device that had remote viewing before keeps it at the first start of this version when
  its project is in `projects/` next to the runtime and its `keys/` folder is there (a deployed device that a designer
  was accepted on, or that has a `security.log`). Anywhere else - a project folder run on a PC, a hand-written file, a
  device without that folder - set the password again at System > Remote. The log, `--check` and `--capabilities` say when such
  a file is there.
- A device that starts in full screen (the choice kept at System > Display, or `--fullscreen`) and has `users`: `F11`
  (to a window) and `Esc` (quit) work only for a user who may open the system settings (`users.system_level`). Log in
  first, or use System > Display. Without `users`, and when started in a window, nothing changes.
- `user.key` and `user.select` (the keys of the built-in login screen) are refused when a schedule, the scanner's
  `on_scan` or a button of a project screen calls them, as they already were from a script. A project that built its
  own keypad on them: open the built-in login screen with `{ "action": "login" }`.
- `max_rows` of a log (`alarms`, `data_log`, `operation_log`, `system_log`) from 1 to 999 is raised to 1000, and
  `--check` reports it. `0` (no limit) is unchanged.
- A screen with more than 10 000 widgets is not built, and `--check` reports it, as it reports a project with more than
  100 000. Nothing a person draws comes near (the "extreme" stress project has 150 on each of 60 screens).
- The designer does not take over a `known_devices.json` found in `keys/` next to the program any more (only the
  identity `designer.crt` / `designer.key`, as before): a device that was listed only there is shown with its
  fingerprint and asked about again at the next deploy.
- A `pin_hash` written by the designer or the device now reads `pbkdf2-sha256$20000$<salt>$<hash>`. The older form
  (`<salt>$<sha256>`) still logs in; a tool of your own that wrote `pin_hash` should write the new form (or `"pin"`).

**Security**

- PINs and card numbers were kept as one SHA-256 of salt and PIN: whoever got the file tried all PINs in a moment. They
  are kept with PBKDF2-HMAC-SHA256 now (20 000 rounds: about 20 ms on a PC, about 0.1 s on a Raspberry Pi 4). A user
  with a hash in the older form logs in as before; the device writes its own list (`project.local.json`) anew at that
  login, and the designer's Users tab asks for a PIN in the older form to be typed again.
- Wrong PINs in a row and a running lock were forgotten at a restart or a reload - five new tries each time. They are
  kept in the device's keys folder now (`login_locks.json`), not in the project.
- A schedule, the scanner's `on_scan` or a button of a project screen could type PINs on the login screen
  (`user.key`, `user.select`) - try them, or lock every user out. Only a person on the login screen presses its keys.
- A project folder that shipped its own `project.local.json` opened VNC on the PC or device that ran it, with its
  author's password (see Changed). `hml_runtime --capabilities`, the designer's question before a project is started
  and `--check` name such a file and what else it sets.
- On a device in full screen, `F11` and then `Esc` ended the HMI for anybody with a keyboard (see Changed).
- `"max_rows": 1` for the operation log left no trail of who did what (see Changed).
- The lines a project may cause in `security.log` were counted for each run of the runtime: a project that made it
  start again and again got them anew and could push the history out. The budget is kept next to the log now
  (`security.state`): 10 lines an hour and 100 in 30 days, however often the runtime starts.
- A `known_devices.json` put next to the designer (by whoever may write that folder, or whoever packed the zip) made
  the designer send projects to that device without asking (see Changed).
- Windows: `deploy.json` (who may send projects and runtimes to the device) and the files the device keeps about itself
  took the access rights of their folder. Only the user the runtime runs as, and the system, may read or change them
  now, as `device.key`.

**Fixed**

- `hml_runtime --check` of a project with half a million widgets took more than a minute; it says at once that there
  are too many (under a second).
- The designer hung or stopped with "Maximum call stack size exceeded" on a project file, a screen file or a library
  file nested thousands of levels deep. Such a file is refused with a message (JSON nested deeper than 200 levels,
  widgets deeper than 64 - the limits of the runtime).
- `hml_runtime project.json --capabilities` (a project named without a folder) did not read the screens' scripts.
