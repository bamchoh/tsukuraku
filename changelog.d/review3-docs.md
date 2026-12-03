**Added**

- Skill: the device's health tags (`sys.health.*`), `display.max_fps` / `display.draw_share` for a screen that is heavy to draw,
  and `--check --time` to render with a fixed clock.
- Tests: suites for every quality characteristic of ISO/IEC 25010, also compatibility, maintainability, portability and safety
  (`hml_tests -ts=safety`). README (en / ja) is checked to stay line-parallel (`tools/readme_parallel.js`, CI).

**Fixed**

- `tools/karakuri_check.py` without arguments: it looked for the OPC UA server's old folder `HML`, failed on the warning about
  slow frames, and a check that stopped took the remaining checks with it. Each check is now run and reported, with a summary.
- README.ja.md: the list about the corner of the system settings was cut in two by the paragraphs on light / dark and language
  (in the English README too); the unit test table lists the new test files.

**Changed**

- `tools/designer/test/shot.ps1` is removed: it copied the desktop, which can show other windows. Check the designer through CDP
  (`tools/designer/test/cdp.py`) and device screens with `hml_runtime --check --render`.
