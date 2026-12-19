**Changed**

- Designer: a click on a widget of a group (made by "Group into a panel") selects the group, and a drag moves it
  whole; once the group is selected, a click selects the widget in it. A drag took one widget out of the group.
  "Ungroup" works with a widget of the group selected too. The group is marked in the file as
  `"designer": { "group": true }` (read by the designer only). A group whose widgets are all deleted or taken out
  goes (an invisible panel stayed and took the clicks); with one widget left, the widget takes its place.
