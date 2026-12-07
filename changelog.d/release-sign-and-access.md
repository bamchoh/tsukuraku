**Changed**

- Held buttons (rule A): the OFF of a held button that is not sent gets the lasting "Not sent: jog (...)" sign for every
  reason now - no connection, connected but the PLC not read yet, refused, no answer, does not fit the address, not
  writable, dropped from the queue when the connection went. A release made in the window after a (re)connect, before the
  PLC was read again, was refused with a sign that went after 10 s while the PLC kept the output ON (0.10.0 sent that OFF;
  rule A sends nothing later, so the person must see it). "Does not fit" and "no connection" of a release were short signs
  before. Nothing to change in projects.
- The lasting sign also ends when the tag is read from its PLC, on the connection that is up now and after the OFF, at the
  value of the OFF (the PLC holds it - switched off by its program or another panel; only the sign goes, nothing is sent),
  and when no held button's `on_release` writes the tag any more after F5, or no driver writes it any more after "Apply"
  on System > Driver. It stayed for good before.

**Fixed**

- `"system_access": "none"` (or `false`, `null`, `[]` - anything that is not an object) opened the top left corner without
  a word. It means "no corner" now, the log warns, and `--check` names it as a problem. The device, the deploy's question
  about access and `--check` read the section with one reader.
