**Fixed**

- Designer, Drivers: "+" beside an unknown tag in a row of a driver's map made an int tag whatever the row said. The tag
  now takes the row's type: a coil, a discrete input or a bit address is a bool, a float / real dtype a float, a string
  dtype a string. The note after it says the row already connects the tag, and is shown where it does not cover the row;
  the note after "Add tag" elsewhere points to the Drivers tab (the Tags tab cannot connect a tag).
