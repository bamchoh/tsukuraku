**Fixed**

- `--check --render ... --set sys.recipe.<book>.written=...`: the value was not drawn (the recipes put the tag back when
  they started). A value given to a `sys.` tag with `--set` is now drawn.
