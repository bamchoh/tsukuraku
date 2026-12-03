---
name: quality-review
description: Review Tsukuraku (runtime, designer, deploy, docs) along ISO/IEC 25010 - every quality characteristic (with safety from the 2023 edition) and every sub-characteristic, each with a concrete check - and report reproduced findings as one GitHub issue. Use when asked for a quality review, before a release, or after a large change. Japanese requests too: 品質レビュー、品質の見直し、ISO 25010 で点検、使いやすさの点検、リリース前の確認。
---

# Quality review (ISO/IEC 25010)

Two earlier reviews (#261 for 0.4.0, #294 for 0.5.0) found much, but a user later found what they missed: the designer
closed without asking about unsaved changes, the right button opened the browser's menu, questions had OK / Cancel that did
not answer them, a small window flashed at every start, settings could only be written as JSON, the old product name was
left in places. The reviews had read the code and driven the designer's page, but never used the window as a person does,
did not enumerate every input, and had no checklist per usability sub-characteristic. This skill is the procedure that
closes those gaps. Follow all of it; say in the report what could not be checked.

## 1. Before starting

- Note the version and commit (`git log -1`), build it (`cmd //c ".\\build.cmd"`), run `ctest --test-dir build -L small`.
- Read the open issues and the previous review issues: do not report again what is known; check that what was fixed stays fixed.
- Talk to the user in Japanese; write the issue in Japanese (as #261 / #294); commits and PRs in English.

## 2. What to cover: every characteristic, every sub-characteristic

ISO/IEC 25010 (2011) has eight characteristics; the 2023 edition adds **safety**, which matters for an HMI that moves
machines, so it is reviewed too. Split the work in the six areas used before (+ safety), one investigator each when using
agents, and give each the checklists of its area:

| Area (ID prefix) | Characteristics |
| --- | --- |
| Security (SEC) | security |
| Reliability and function (FR) | functional suitability, reliability |
| Safety (SAF) | safety |
| Device screens - usability (U) | usability, on the runtime's own screens (system settings, login, keyboards, dialogs) |
| Designer - usability (D-U) | usability, on the designer - **including the window** |
| Compatibility, portability, performance (PCP) | compatibility, portability, performance efficiency |
| Maintainability and documents (MD) | maintainability; README (en/ja) and the skill agree with the code |

**Every sub-characteristic below needs at least one concrete check, and the report says for each what was checked - also
when nothing was found.** A sub-characteristic without a check is a hole in the review, not a pass.

### Functional suitability

| Sub-characteristic | Check |
| --- | --- |
| Functional completeness | Every key the README documents is read by the runtime and offered by the designer; nothing the designer writes is ignored by the runtime (compare `schema.js`, `check.cpp`, the README sections). |
| Functional correctness | Values end to end: a tag written on a screen reaches the PLC (Karakuri, `tools/karakuri_check.py`), scaling, limits, string / number conversion, alarms raised and cleared at the right value, data log and CSV agree. |
| Functional appropriateness | The common jobs take few steps: a screen with a value, a button that writes, an alarm, a trend - count the steps in the designer; nothing needs a script that a widget or an action could do. |

### Performance efficiency

| Sub-characteristic | Check |
| --- | --- |
| Time behaviour | Start-up to the first screen, a screen change, a value from the PLC to the screen (Pi 4 and PC; the log's timestamps, `--stats`). |
| Resource utilization | CPU (`sys.health.cpu`, `tools/rpi/hmlcpu.sh`), memory (`sys.health.memory`) idle and with a moving screen; the log and data files' growth per day. |
| Capacity | `tools/make_stress_project.py` presets: 2000 tags, 60 screens, many alarms - the designer stays responsive, the runtime keeps its period. |

### Compatibility

| Sub-characteristic | Check |
| --- | --- |
| Co-existence | Runs beside a desktop (SDL on X11 / Wayland), beside another HMI on the same PLC, with the system's services (pcscd, NetworkManager); ports it opens do not collide. |
| Interoperability | Each driver against a real or simulated device (Karakuri, Snap7, cpppo, Mosquitto, an OPC UA client); CSV exports open in Excel; a project saved by an older designer opens. |

### Usability

See the checklist in section 3 (it applies to both U and D-U).

### Reliability

| Sub-characteristic | Check |
| --- | --- |
| Maturity | The open bugs and the medium tests: flaky tests, warnings in the log of a normal run of each demo. |
| Availability | A long run (hours) of a demo with a simulated PLC: no growth of memory, no stop; the watchdog / service restarts it. |
| Fault tolerance | Broken inputs do not stop the HMI: a damaged `alarm.db` / `project.local.json`, a PLC that disappears, NaN, a full disk, an image that is not an image, a script error. |
| Recoverability | After a power loss or a kill: what is kept (logs, users, settings), a deploy that fails rolls back, recovery of unsaved designer work. |

### Security

| Sub-characteristic | Check |
| --- | --- |
| Confidentiality | Passwords, PINs and card numbers are never in project.json, logs, backups or screens in plain text; VNC / MQTT / OPC UA without encryption are warned. |
| Integrity | A project, a script, a schedule or a network peer cannot change the device's settings, users or runtime without a person at it (`system.do` guards); file paths stay in the project. |
| Non-repudiation | Who did what is recorded where a project cannot erase it (operation log, `security.log`): logins, writes, deploys, accepted designers. |
| Accountability | Each operation log entry names the user; a card login and a PIN login are told apart. |
| Authenticity | Designers are accepted by fingerprint; a sender's own name is not trusted; a card above `card_max_level` needs the PIN. |

### Safety (ISO/IEC 25010:2023)

| Sub-characteristic | Check |
| --- | --- |
| Operational constraint | Writes to a PLC stay inside `write_ranges` and tag limits; system areas are not written unless allowed; a level guards dangerous buttons. |
| Risk identification | Dangerous operations (stop, reset, delete, install) are marked (red, apart) and ask first; the designer's problem list names risky settings (no TLS, no security, writes allowed everywhere). |
| Fail safe | When the PLC connection is lost the screen says so (status tags, greyed values) and does not show stale values as current; a crashed script or a full disk does not leave an output written. |
| Hazard warning | Alarms reach the operator even when logging fails (banner, sound, mail), and cannot be silenced by a project mistake (`alarms.enabled`). |
| Safe integration | A new runtime or project reaches a device only by a person's choice, is tried before it replaces the old one, and can be rolled back. |

### Maintainability

| Sub-characteristic | Check |
| --- | --- |
| Modularity | A driver, a page or a widget changes without touching the others; no file grows without bounds (look at the largest files). |
| Reusability | Shared code is shared (`hml_core`, condition editors, action cards), not copied. |
| Analysability | A problem on a device can be found from its logs (system log, `HML_INPUT_LOG`, `--stats`, `--print-config`); messages say what and where. |
| Modifiability | A change of a default or a name is in one place (the designer's schema and the runtime agree; `gen_reference.js` keeps the skill in step). |
| Testability | Each characteristic has tests (`TEST_SUITE` names), the small tests stay under 2 s each, the designer UI tests pass (CI runs them in the job "Designer UI"; run them locally while working on the page). |

### Portability

| Sub-characteristic | Check |
| --- | --- |
| Adaptability | Builds and runs on Windows, Linux x64, Pi (aarch64), fbdev / drm / sdl (X11, Wayland, built-in SDL), display sizes and rotations. |
| Installability | The release packages install on a clean machine by their README steps (`install_service.sh`, the designer's folder); `hml_runtime` without arguments finds its project. |
| Replaceability | A newer runtime takes an older project; the designer replaces the runtime on a device and rolls back; settings survive an update. |

## 3. Usability checklist (both U and D-U)

Go through every sub-characteristic; each needs at least one concrete check, written in the report even when nothing is found.

| Sub-characteristic | Check |
| --- | --- |
| Appropriateness recognizability | Every visible text uses the product name Tsukuraku (no "HML" / "LVGL HMI" as a name; the file format and program names stay). A first-time user can tell what each page and button is for. |
| Learnability | No setting needs JSON typed by hand: enumerate **every** field of `tools/designer/renderer/js/schema.js`, `panels.js`, `props.js` (and the system settings pages) and list those that are a JSON text box. Every field has a hint; hints are translated. |
| Operability | Mouse, keyboard (Tab, Enter, Esc, arrows, shortcuts) and touch all work; right button: only the designer's own menu (a text field keeps cut / copy / paste); touch targets 48 px or more on device screens. |
| User error protection | Every way to lose work or change a device by mistake asks first, with buttons that say what they do (no OK / Cancel to a question that is not OK-or-cancel): window close, New, Open, Open recent, Deploy, delete of each kind, discarding recovery. Esc never confirms. What cannot be undone is red. |
| User interface aesthetics | Start-up (no flashing window, maximized, restored to a sane size), no clipped or overlapping texts in ja and en, at 480x320 and 800x480 (`--check --render` per screen and language). |
| Accessibility | Contrast of texts, sizes of fonts (14 or more), colour is never the only signal (alarms, states), keyboard reach of every control. |

Walk these scenarios end to end, as a person, and record what happens:

1. First start: no project, no runtime next to the designer, no font for Japanese.
2. Make a project: screens, tags, a driver, an alarm, a script; preview; run.
3. Leave it: the window's close button with unsaved changes, and without; New / Open while unsaved; reopen - is recovery offered, and only when it should be?
4. Mistakes: a wrong tag, a wrong time, an unknown key - shown where the person is, in their language, with what to do next.
5. Deploy to a device and back; the device's system settings; log in with PIN and with a card.
6. Both languages (ja, en) for all of the above.

## 4. How to observe

- **Designer page**: `tools/designer/test/cdp.py` (start the designer with `WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS=--remote-debugging-port=9222`; open a copy of a project in a fresh folder - a folder used before may have a recovery prompt waiting). Read the DOM, texts of dialogs, problems.
- **Designer window** (outside the page - the reviews before never did this): send the close button's message (`(Get-Process hml_designer).CloseMainWindow()`), then read the page through CDP; sample the window's place and size during start-up with `GetWindowRect` every ~15 ms (a PowerShell script that starts the exe); dispatch `contextmenu` events.
- **Never copy the desktop** (`CopyFromScreen` or any screen grab): a window that is not in front shows the user's own windows. Pictures of the designer's page come from CDP (`Page.captureScreenshot`, as `tools/manual/shots.py` does), pictures of device screens from `--check --render`. If a real picture of a window is needed, ask the user.
- **Device screens**: `hml_runtime <project> --check --render <screen>,<file.png> [--lang en]` for every system settings page (`__system_<id>`) and the login screen.
- **Libraries' defaults**: read the source of what is used before trusting it - WebView2 (menus, `confirm()`), webview (window creation), LVGL drivers (SDL keyboard / mouse, evdev keys and touch), SDL's CMake (what it leaves out without a word). Several missed problems were defaults nobody read.
- **Hardware**: touch panels, card / barcode readers, Wayland desktops, the Pi: list what needs them and ask the user to try; do not report them as checked.

## 5. A finding

- Reproduce it before reporting: steps, what happened, what was expected, where in the code.
- Severity: **高** data lost, danger, work stops / **中** confusing or loses time, a way around exists / **低** finish.
- One line in the issue: `- [ ] 高 D-U3 <what, in plain Japanese>`, grouped by severity, IDs per area (SEC, FR, SAF, U, D-U, PCP, MD) numbered from 1.
- The issue ends with a table: every sub-characteristic of section 2 and 3, what was checked, the finding IDs or "none".

## 6. After the review

- One GitHub issue: 「品質レビュー N 周目（<version>）: ISO/IEC 25010」, the findings, what could not be checked, and the hardware checks asked of the user.
- Fix in grouped PRs (commit, PR, CI green, merge - the repository's usual flow); tick the issue's boxes with the PR numbers.
- Every fixed finding gets a test: runtime `TEST_SUITE("usability")` (or the matching characteristic) in `tests/`, designer `tools/designer/test/ui_tests.js` (run `python -I tools/designer/test/ui_test.py`; CI runs it too, in the job "Designer UI").
- Leftovers go to one follow-up issue (as #318).
