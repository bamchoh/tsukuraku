**Fixed**

- Designer: looking at an OPC UA server driver wrote `"tags": []` into the project - saved, the server published no tag at
  all. A table that is not there stays away until a row is added; removing the last published row means all tags again.
- Designer: Esc on "Changes that were not saved were found" threw the unsaved work away; it now decides nothing (asked again).
- Designer: F5 / Ctrl+R reloaded the designer's page (the undo history gone), Ctrl+P printed it, Alt+Left went back: these keys
  do nothing now.
- Designer: a "100%" wide widget put from the palette stood 340 px out of the screen, and the keyboard lost its bottom
  alignment: such a widget starts at the left edge, one its defaults align keeps that.
- Designer: a PLCopen node id pattern without `{path}` / `{name}` gave every tag the same node: refused. The pattern is kept on
  the PC. Importing a PLC file again keeps the access chosen by hand for each row.
- Designer: Japanese texts for what was left in English (PLC file errors, "What changed", what a project can do before it is
  run - also on the device when a deploy asks, the touch / OPC UA server / bar chart hints, the F1 list ...).
- Designer: a driver with rows and a user are deleted only after a question; a removed table row says Ctrl+Z brings it back.
  A row or a tile that opens something on a click is reached with Tab and pressed with Enter.
- Designer: the "call" action offers the runtime's functions; `--check` knew `alarm.procedure` as no function.
- Designer: a procedure step left empty by Esc, a procedure without steps and a recipe table without a book are in the
  problem list; Esc no longer closes the deploy dialog while it is busy.
