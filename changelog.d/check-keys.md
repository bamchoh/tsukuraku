**Fixed**

- `--check` said nothing about a misspelled key at the top of project.json and in `display`, `theme`, `tags`, `alarms`,
  `data_log` (and its groups), `users` (and its list), `operation_log` and `system_log` (`flood_cout`, `mni` ...), nor
  about a tag `type` it does not know (taken as float): it does now.
