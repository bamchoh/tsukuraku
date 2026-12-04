**Security**

- A file a project names is inside its folder - one rule for all of them. `font.file`, `display.splash` and the files in
  `screens` took an absolute path, `..` or the name of a share of another PC as it was written: opening a project had any
  file of the PC read, and on Windows a share name made the PC log in there with the user's account. The certificates and
  keys of MQTT and OPC UA, `ca_file` of mail and uploads and `key_management.file` follow the same rule now, and `--check`
  no longer looks outside the project for any of them.
- `system_log.export` took any path: a script could write lines of its choosing over any file the runtime may write. It
  goes where the other exports go - a `.csv` inside the project folder or on a USB drive -, a refusal is noted in
  `security.log`, and `--check` does not run it.
- CSV files: a cell that begins with `=` `+` `-` `@` (a tab, a carriage return) gets a `'` in front in every export - the
  data log (also the names of tags in its first row), the alarm log, the operation log, the system log - as the alarm
  summary and the recipes did already. A spreadsheet ran such a cell as a formula. Numbers stay numbers.
- A project file nested thousands of levels deep ended `--check`, the designer's check and the runtime (stack overflow).
  JSON files of a project are read up to 200 levels, widgets up to 64 levels of `children`; beyond that the file or the
  screen is refused with a message.
- `display.width` / `height` are whole numbers from 1 to 8192. 60000 x 60000 or 200000 ended the runtime; such a project
  is not started now, and `--check` says why. A `zoom` outside 0.25 .. 8 is taken as 1.
- `security.log`: a project could fill it (a script asking for a refused export in a loop wrote 2 MB in seconds) and push
  out what happened before. A line that comes again within a minute is counted instead of written, a field is cut at
  256 bytes, and what a project causes is limited to 10 lines an hour and 100 in a run; what was left out is counted.
  What the device itself notes (deploy, keys, users, remote viewing) is not limited by that.
- `security.log` is written also on a device that never had a key or a designer (its folder did not exist yet).

**Fixed**

- A text from a PLC, a broker or a reader that is not UTF-8 (Shift-JIS, random bytes) ended the runtime when the data log
  recorded it or MQTT published it as JSON (seen as exit code 0xC0000409 with an SLMP text tag in a data log group). The
  bytes are recorded as U+FFFD now. The same for the settings the device saves, `--capabilities` on a script file that
  is not UTF-8, and the designer showing the output of a run.
- `--check`: two logs given the same file (`data_log.path` and `operation_log.path` ...) are pointed out.

**Changed**

- Files named with an absolute path or `..` are not used any more: a font, a splash picture or a screen file outside the
  project folder, `ca_file` / `cert_file` / `key_file` / `server_cert` / `client_certs` of a driver, `ca_file` of mail and
  uploads. Copy the file into the project folder (for example `certs/`) and name it from `project.json`; `--check` lists
  each such name. A driver, the mail or an upload whose certificate is refused does not start, so that it never trusts
  another CA than the one meant. `key_management.file` outside the project falls back to `~/.ssh/authorized_keys`.
- `system_log.export` with a destination outside the project folder and USB drives is refused (as the other exports).
- Exported CSV files: texts that begin with `=` `+` `-` `@` now start with `'`. A program that reads these files back
  has to take that character off.
