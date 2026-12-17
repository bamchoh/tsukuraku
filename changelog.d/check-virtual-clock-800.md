**Changed**

- `hml_runtime --check --render`: the check runs on a clock of its own that moves only as the check goes on. The same
  project draws the same picture at every run (charts, simulations, `math.random` of the scripts, log views), and a
  check no longer waits `--at` for each screen (lcd35: 15 s before, under 1 s now). With `--time`, what the logs record
  and `os.time` / `os.date` of the scripts are at that time too. Nothing to change in projects (#800).
