**Added**

- `--check`: `bind.fill` on a widget that is not a `shape`, and `bind.stroke` on one that is neither a `shape` nor a `line`,
  are problems now: the runtime takes them and draws nothing. The message names the bind that does it there
  (`bind.bg_color`, `bind.border_color`, or `bind.stroke` for a line).
