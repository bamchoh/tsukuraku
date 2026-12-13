**Fixed**

- A setting file the device writes (project.local.json, deploy.json, the users, recipes, certificates ...) is now on the
  disk before it replaces the old one. A power cut right after a change could leave an empty file, and the settings made
  on the device were gone at the next start (#725).
