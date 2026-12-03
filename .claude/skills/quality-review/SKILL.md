---
name: quality-review
description: Review Tsukuraku (runtime, designer, deploy, docs) along ISO/IEC 25010 - all eight quality characteristics with their sub-characteristics - and report reproduced findings as one GitHub issue. Use when asked for a quality review, before a release, or after a large change. Japanese requests too: 品質レビュー、品質の見直し、ISO 25010 で点検、使いやすさの点検、リリース前の確認。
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

## 2. What to cover: the eight characteristics

Split the work in six areas (as before), one investigator each when using agents; give each the checklist of its area.

| Area (ID prefix) | Characteristics and sub-characteristics |
| --- | --- |
| Security (SEC) | confidentiality, integrity, non-repudiation, accountability, authenticity - what a project, a script, a network peer or a USB stick can make the device do without a person |
| Reliability and function (FR) | functional completeness / correctness / appropriateness; maturity, availability, fault tolerance, recoverability - broken files, lost connections, NaN, full disks, restarts |
| Device screens - usability (U) | the usability checklist below, on the runtime's own screens (system settings, login, keyboards, dialogs) |
| Designer - usability (D-U) | the usability checklist below, on the designer - **including the window** |
| Compatibility, portability, performance (PCP) | co-existence, interoperability; adaptability, installability, replaceability; time behaviour, resource use, capacity (Pi 4, 480x320, 2000 tags, `--stats`, `tools/rpi/hmlcpu.sh`) |
| Maintainability and documents (MD) | modularity, reusability, analysability, modifiability, testability; README (en/ja) and the skill agree with the code |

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
- **Never copy the desktop** (`shot.ps1`, `CopyFromScreen`): a window that is not in front shows the user's own windows. If a real picture is needed, ask the user.
- **Device screens**: `hml_runtime <project> --check --render <screen>,<file.png> [--lang en]` for every system settings page (`__system_<id>`) and the login screen.
- **Libraries' defaults**: read the source of what is used before trusting it - WebView2 (menus, `confirm()`), webview (window creation), LVGL drivers (SDL keyboard / mouse, evdev keys and touch), SDL's CMake (what it leaves out without a word). Several missed problems were defaults nobody read.
- **Hardware**: touch panels, card / barcode readers, Wayland desktops, the Pi: list what needs them and ask the user to try; do not report them as checked.

## 5. A finding

- Reproduce it before reporting: steps, what happened, what was expected, where in the code.
- Severity: **高** data lost, danger, work stops / **中** confusing or loses time, a way around exists / **低** finish.
- One line in the issue: `- [ ] 高 D-U3 <what, in plain Japanese>`, grouped by severity, IDs per area (SEC, FR, U, D-U, PCP, MD) numbered from 1.
- Note for each sub-characteristic of usability what was checked when nothing was found.

## 6. After the review

- One GitHub issue: 「品質レビュー N 周目（<version>）: ISO/IEC 25010」, the findings, what could not be checked, and the hardware checks asked of the user.
- Fix in grouped PRs (commit, PR, CI green, merge - the repository's usual flow); tick the issue's boxes with the PR numbers.
- Every fixed finding gets a test: runtime `TEST_SUITE("usability")` (or the matching characteristic) in `tests/`, designer `tools/designer/test/ui_tests.js` (run `python -I tools/designer/test/ui_test.py`; it is not in CI).
- Leftovers go to one follow-up issue (as #318).
