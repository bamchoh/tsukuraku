**Added**

- Designer: a trend or a bar chart makes its data log group from its properties. Enter the tags and press "New log group
  for these tags": a group that records them every second is made, the data log is switched on and the widget is set to the
  group. A tag the group does not record yet is added with the same button. It took 8 to 10 steps through the Logs tab.
- Designer: the `set` of a popup action (values written to tags before the popup opens) is edited as a line per tag - the
  tag, from the list of tags, and its value - instead of only in the JSON. The value is taken as the tag takes it (true / false,
  a number, a text); a renamed tag is renamed there too, and an unknown one is in the list of problems.

**Fixed**

- Designer: a key a widget or a screen does not take (`colour`, a spelling mistake) and an unknown style property were not
  in the list of problems, although `hml_runtime --check` reported them. Both now use the same lists, made from the
  designer's schema.
- Designer: the names of fields, the hints and the section heads are 14 px (they were 12 - 13 px); the filled buttons have
  a contrast of 4.9:1 with their text (3.3:1), and the grey texts at least 4.6:1.
