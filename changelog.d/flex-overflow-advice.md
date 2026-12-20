**Fixed**

- Designer: a panel with `"flex": "row"` (or `"column"`) whose children are longer than the panel said "No problems",
  though the last of them were cut off by the panel. It is advice now, with what to do: `"row_wrap"` / `"column_wrap"`,
  a larger panel, or `"scrollable": true` when the panel is meant to scroll. (`--check` does not measure this.)
