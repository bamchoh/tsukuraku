**Added**

- `hml_runtime --check --json`: the findings of `--check` as one JSON object (`ok`, `problems`, `items` with `level`,
  `source`, `file`, `where`, `text`, `line`, and `rendered`), for a program or an AI that reads them and fixes the project.
  The exit code is the same as without it.
