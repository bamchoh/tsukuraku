**Added**

- Barcode and card readers that type like a keyboard (`scanner` in project.json; designer: Project tab > Barcode / card
  reader): a code typed fast and ended by Enter is read wherever the focus is, into `sys.scan.code` (and a tag of the
  project), `sys.scan.count` counts the scans, and `on_scan` runs actions. On Linux the keys of the keyboard are read by the
  runtime (US layout, shift for capitals). `--check` checks the section.
