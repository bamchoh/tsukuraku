**Added**

- `--check --usability`: a number whose tag has no `min` / `max` was measured only with the value it had, and nothing said so.
  When a larger value would be cut, a line under the findings now names the tag and the value
  (`cut at: ng_count 99999`; `usability.unbounded` with `--json`). It is not counted as a finding.
