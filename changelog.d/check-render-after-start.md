**Fixed**

- `--check --render` (and the designer's preview picture): with the clock of the check (new in this release) the
  picture was the first 200 ms of the project - an alarm raised by an initial value was not there yet, a log view
  showed "...". The project now runs 3 s of its start before the first picture, and `--at` is 1000 by default.
