**Changed**

- The tags of **every** system settings page (`sys.<page>.<key>`) are written only by a person on the system settings
  screens - not only those of Deploy, Keys, Remote, Users and Storage. **A project that wrote them no longer can**: a
  screen of its own with fields or switches bound to `sys.network.*`, `sys.driver_<name>.*`, `sys.mail.*`,
  `sys.upload.*`, `sys.display.*`, `sys.schedule.*`, `sys.monitor.*`, `sys.device.*` ..., an action `set` / `toggle` /
  `inc` / `dec` on one, a script, a schedule. The write is refused (the tag keeps its value; a line in the system log
  and the operation log), and `--check` and the designer's problem list name the actions and input widgets that would
  write one. What to do: open the page with `{ "action": "system" }` and let the person enter it there (a button with
  `system.apply` / `system.do` still works for a person's touch and uses what the page holds). Reading these tags - a
  label that shows `sys.network.ip` - is unchanged. `sys.sound.mute` and `sys.sound.volume` stay writable by a project
  (a mute button, a volume control).

**Security**

- A script (or an action, a binding of a project screen, a schedule, a transfer, a recipe, a client of the OPC UA
  server, an MQTT message) could fill the fields of the system settings pages that were left open in the last fix -
  Network, Display, the Driver pages, Mail, Uploads, Transfers, Schedule, Tags, Addresses: another PLC's address on a
  Driver page, another recipient on the Mail page, another server on the Upload page - and a person who pressed Apply
  applied the script's values. It could also write a page's status line (`sys.<page>.status`) and show "Saved." where
  nothing was. Every tag of every page is closed now, the status lines and `sys.mail.waiting` / `sys.mail.error` /
  `sys.upload.waiting` / `sys.upload.error` included, and a page added later is closed without anybody listing it; only
  the tags on a short allow-list (`sys.sound.mute`, `sys.sound.volume`) stay open. The actions of a project that run
  while a page works (a schedule, a scan) do not get the page's right to write either.
