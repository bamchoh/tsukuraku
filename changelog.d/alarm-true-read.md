**Fixed**

- An alarm whose `value` was the text `"true"` (as the designer's value field wrote it) on a bool tag was turned round: raised
  when the tag was false, missed when it was true. `"true"` / `"on"` / `"yes"` are now 1 and `"false"` / `"off"` / `"no"` 0, also
  for `suppress_value` (#720).
