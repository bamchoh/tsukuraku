**Added**

- Designer: what changed, before a deploy - the deploy dialog's "What changed …" (and ⋯ > "Compare versions") shows the
  project against what the target runs now, the last Git commit or another project file: the screens that
  changed before / after with the places that differ marked, the other changes (tags, alarms, drivers, scripts, users without
  their PINs ...) as a list, and "Save record …" writes it all into one HTML page with the date, the target and an "approved
  by" line.
- Runtime: `--check --time "YYYY-MM-DD HH:MM:SS"` - the clock tags show that time, so that two renders can be compared.
