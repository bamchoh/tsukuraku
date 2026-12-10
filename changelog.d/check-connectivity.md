**Added**

- `--check` gives advice on how the parts of a project are connected (#491, stage 1): a button that does nothing when
  it is pressed, a tag that is shown or used by an alarm and that nothing gives a value, a tag that is written and that
  nothing uses, a screen that nothing opens. They are `advice:` lines - the project runs as it is written and the check
  still passes. A name that appears in a script counts as used, and a script that builds a name (`tag["m" .. i]`)
  covers every name it may mean: a miss rather than advice that is wrong. The designer's problem list follows.
