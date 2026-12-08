**Fixed**

- For contributors: the comparison with the previous release (`tools/compare`) no longer fails now and then on a read
  that landed on the other side of a step of the fake device's plan (`fins_reconnect`, `slmp_broken`,
  `slmp_noanswer` ...). The fakes take the steps on the runtime's clock of `--click` (they wait for its "running" line
  in the log; it was the first connection, a little earlier) and only between two rounds of reads, never in the middle
  of one or while a request is being answered (`tools/compare/plan_clock.py`). The runs of a comparison take their
  ports from `--port-base` .. `--port-base` + `--jobs` - 1. `enip_route`: the failing route lasts to 4 s.
