**Fixed**

- Designer: importing a driver's map with "Also make the tags that are not in the project yet" made a tag `int` even
  when its row has a scale or offset with a fraction (0.1): the fractions were cut off. Such a tag is now a `float`.
