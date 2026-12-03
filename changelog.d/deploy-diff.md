**Added**

- Designer: what changed, before a deploy - the deploy dialog's "What changed …" (and ⋯ > "Compare versions") shows the
  project against what this PC sent last to that target, the last Git commit or another project file: the screens that
  changed before / after with the places that differ marked, the other changes (tags, alarms, drivers, scripts, users without
  their PINs ...) as a list, and "Save record …" writes it all into one HTML page with the date, the target and an "approved
  by" line. The designer keeps the project file of every deploy on the PC for this.
- Runtime: `--check --time "YYYY-MM-DD HH:MM:SS"` - the clock tags show that time, so that two renders can be compared.
