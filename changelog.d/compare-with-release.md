**Added**

- For contributors: the CI compares what a running project does with the previous release (job "Compare with the previous
  release"). The projects of `tests/compare/` (Modbus TCP reads of every data type, units, writes from buttons, held
  buttons across a disconnect and a refusal, a refused address, a device that ignores long requests, an alarm with a
  `suppress_tag`, a data log export, SLMP) run on the release named in `tools/compare/BASELINE` and on the new build
  against fake devices that write down every request; a difference fails the job unless
  `tools/compare/expected/<scenario>.txt` names the changelog entry that says it. See README, "Comparison with the
  previous release".
