# Contributing to Tsukuraku

Thank you for looking. Tsukuraku is an HMI designer and runtime: the runtime is C++17 on LVGL 9.6 (`src/`), the designer
is a webview app (`tools/designer/`), and a project is JSON (`project.json` + `screens/*.json`).

## Issues and discussions

- **Write in English or Japanese**, whichever is easier for you. Most of the tracker is in Japanese so far; an English
  issue is just as welcome and is answered in English.
- A bug: what you did, what you expected, what happened, and the version (`hml_runtime --version`, or System > About on
  the device). A project that shows it (`hml_runtime --check` on it first) helps the most.
- A PLC that does not work as it should: the issue form "Test with a real PLC" asks for what is needed
  (see `docs/plc-testing.md`).
- Questions and ideas: GitHub Discussions.
- A security problem: **not** in an issue - see [SECURITY.md](SECURITY.md).

## Building and testing

- Windows: `build.cmd` (Release) or `build.cmd Debug`; the programs go to `build\bin\`. Linux: `./build.sh sdl` (desktop)
  or `./build.sh` (framebuffer). The README has the details ("Building").
- After every build, the small tests (about 10 s): `ctest --test-dir build -L small`. A test in a new file is small, and
  a small test may take at most 2 s.
- The medium tests (minutes; mock servers, timeouts) when you change drivers, deploy, remote display, mail or uploads:
  `ctest --test-dir build -L medium`. A test that waits for a network or a timeout belongs in a medium file
  (`tests/CMakeLists.txt`).
- The designer: `node --test tools/designer/test/*.test.js`; its UI tests: `python -I tools/designer/test/ui_test.py`.
- A project without a window: `hml_runtime --check --render <project>` (the problems, and a picture of each screen).
- Every screen of `projects/` is compared, pixel for pixel (a colour channel may differ by 2 of 255), with its picture
  in `tests/golden/` (the test `hml_runtime_golden`, run with the remaining tests: `ctest --test-dir build -E hml_tests`).
  A screen that differs leaves the picture drawn and `<screen>.diff.png` (what differs in magenta) in `build/golden/`;
  the CI keeps them as the artifact `golden-<system>`. When the change is meant, commit the projects first, then
  `tools/update_goldens.sh` draws the pictures again from the committed files; look at them before you commit them.

## A pull request

- **One change per pull request**, as small as it can be. A fix does not also tidy up what is around it: that is a
  pull request of its own.
- A change to what a running project does (what is read from or written to a PLC, what is shown, the files written) is
  compared with the previous release: CI runs the scenarios of `tests/compare/` on both and lists the differences. A
  difference you mean goes into `tools/compare/expected/`, naming the changelog entry that says it.
- **The changelog**: a change a user would notice adds one file to `changelog.d/` (see `changelog.d/README.md`); never edit
  `CHANGELOG.md`. `node tools/changelog.js --check`.
- **README.md and README.ja.md are line-parallel**: line N of one is the same kind of line as line N of the other. Change
  both at the same place (English is the base; write the Japanese line too, or leave the English text on that line and
  say so in the pull request). `node tools/readme_parallel.js`.
- **Project keys**: the table is `tools/designer/renderer/js/schema.js`. After a change there, run
  `node tools/skill/gen_reference.js` (it writes `src/check_schema.inc` and the skill's reference). `node tools/spec_drift.js`
  finds keys that the runtime, the table, the designer and the README disagree on.
- A new feature also goes into the skill (`tools/skill/hml-screens/`): it is how an AI learns to draw screens with it.
- Commit messages, pull requests and code comments are in English.

## Licence

Tsukuraku is under the Apache License 2.0 ([LICENSE](LICENSE)). A contribution is made under the same licence
(section 5 of the licence).
