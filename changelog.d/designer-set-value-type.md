**Changed**

- Designer: the value of a "set" action is kept as its tag takes it: true / false for a bool tag (from true, on, 1 /
  false, off, 0), a number for a number tag. It was always kept as text ("false", "0"); the device read it right, but
  a value the tag cannot hold ("abc" for a float tag) went unsaid. Such values are now listed as problems, as
  `--check` lists them.
