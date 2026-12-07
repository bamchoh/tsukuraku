**Fixed**

- `"system_access": { "hold": false }` (or `0`, `null`) opened the top left corner: a value that is not a text fell back
  to the default without a word. It means "no corner" now, and `--check` names it as a problem, like an unknown corner.
