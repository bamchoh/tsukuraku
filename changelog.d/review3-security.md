**Security**

- A project could make the runtime overwrite any file it may write (the exports of the logs and recipes, `recipes.path`)
  and read any file (`recipe.import`): the device's keys, its runtime, its settings. A destination is now a `.csv` inside the
  project folder or on a USB drive; anything else is refused and noted in `security.log`. `recipes.path` must be a folder
  inside the project.
- `--check` (and so the designer's "What changed", which renders another project) ran the project's scripts with their
  exports, mail and uploads: they are not run there any more.
- Packing a project on Windows left `Project.Local.json`, `PKI/` and `Logs/` in when written in other letters: excluded in any case.
- Reading a PLC file stops at 100,000 tags: a small crafted L5X (arrays in arrays) made the designer run out of memory.
- "What changed" and its record showed a user's card number: hidden like the PIN.
- The driver type `"opcua"` (another name of the OPC UA server) was left out of what a project can do (`--capabilities`, the
  question before running another project): its open port is listed now.
