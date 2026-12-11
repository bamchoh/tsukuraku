**Added**

- `equipment` in project.json: which tags and screens belong to which machine (#491, stage 3). Names only - the runtime
  does not read it and a project runs the same with it and without it. `--check` and the designer's problem list say
  what cannot be (no `id`, an `id` twice, a tag or a screen that does not exist) and advise on a tag no screen shows,
  a screen of the machine that does not show its `running` tag and a `fault` tag that no alarm watches. The designer
  keeps it when it saves and renames its tags and screens with them.
