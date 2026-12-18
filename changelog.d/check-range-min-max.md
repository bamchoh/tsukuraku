**Fixed**

- Designer: a widget with max not above min (a bar of 100 .. 0, a numeric display of 0 .. -5) is listed as a problem.
  The designer said "no problems". `--check` says it for a numeric display too (for the others it did already).
