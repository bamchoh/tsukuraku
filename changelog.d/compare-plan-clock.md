**Fixed**

- For contributors: the comparison with the previous release (`tools/compare`) no longer fails now and then on a read
  that landed on the other side of a step of the fake device's plan (`fins_reconnect`, `slmp_broken`,
  `slmp_noanswer` ...). The fakes take the steps on the runtime's clock of `--click` (they wait for its "running" line
  in the log; it was the first connection, a little earlier) and only between two rounds of reads, never in the middle
  of one or while a request is being answered (`tools/compare/plan_clock.py`). The runs of a comparison take their
  ports from `--port-base` .. `--port-base` + `--jobs` - 1. Steps that came at the same moment as a round of a
  runtime, by the scenario's timing, moved between two: `enip_route` (the failing route lasts to 4 s),
  `mb_reconnect` and `slmp_reconnect` (the slow answers end at 6.3 s, not 7 s, when one of them ended),
  `mb_write_between_rounds` (another station sets p at 7.5 s, not 6.5 s, when 0.11.0 sent q with its round).
