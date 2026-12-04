**Changed**

- A number field (`"input": true`, a `textarea` bound to a tag) on a whole-number (`int`) tag does not round a typed
  fraction any more: 12.7 was written as 13. Nothing is written and a red note says "Not written: whole numbers only"
  (a field with `scale` is judged in the units of the tag: 12.7 on a field that shows tenths is 127 and is written). Make
  the tag `float` where fractions are meant.
- `datetime_input` on a number tag with `min` / `max`: a date or time outside them is not written as the nearest limit
  any more. The rollers show the tag again and a red note shows the range ("Not written: out of range  06:00 - 18:00").
- The device names of Windows are no names of a project's files or folders, on any system: `con.json`, `nul.txt`,
  `aux/x.png`, `COM1`, `LPT1` (CON, PRN, AUX, NUL, COM0-9, LPT0-9, in any case of letters, whatever follows the first
  dot). Such a screen file, font, script, image or sound is not read, a project file (`.hmlproj`) that contains one is
  refused, and the designer does not save or show one. A project made on Linux with such a name: rename the file.
- Designer: a `designer.crt` / `designer.key` in `keys/` next to the program is never taken over (it was, when the
  designer had no identity yet - versions up to 0.3.1 kept it there). The designer makes its own identity in the
  settings folder; the deploy dialog and the deploy log say that the keys next to the program are not used. To go on
  with an identity of 0.3.1 or earlier, close the designer and copy the two files into `%APPDATA%\hml_designer\keys`
  yourself - else the devices ask once more whether to accept this designer.

**Security**

- Designer: whoever could write the folder of the program - or packed the zip it came in - could put a key pair into
  `keys/` there; a designer without an identity took it for its own, and the planter, who knows the private key, could
  then act as this designer towards every device that accepted it. Nothing next to the program is used any more.
- `con.json`, `nul.txt`, `aux/x.png` and the like passed the check of the names of a project's files: on Windows they
  are devices (a read of `aux` waits for a serial port, a write to `nul` is lost). Refused by the runtime, `--check`,
  the project file and the designer, with one list of names the runtime and the designer are both tested with.

**Fixed**

- `--check` and the designer's list of problems name a constant that an action cannot write as it stands: a `set`
  (also a popup's `set`, a schedule's `do`, the scanner's `on_scan`) with a value outside the tag's `min` / `max` (the
  nearest limit is written on the device) or with a fraction for an `int` tag (it is rounded).
- A project that was unloaded or loaded again while screens still waited to be built in the background left the timer
  that builds them running (two of them after a reload); a rebuild of the screens queued by a switch of the language
  ran after the project was unloaded. Both stop with the project.
- Tests: the fixture of the unit tests now fails a test that leaves something behind - an LVGL timer, a schedule, a
  driver, a loaded project, an object on the top layer. It found the timer above, a project left loaded by one test
  (a later test's "Apply" of a driver page read it again) and a queued rebuild; the workarounds in later tests are
  gone. The driver tests wait until the driver takes writes (`Runtime::wait_writable`) before the first write: "online"
  comes before the first complete read, and a write in that gap is not sent ("slmp: writes, 4E frame" failed now and
  then on a loaded machine).
