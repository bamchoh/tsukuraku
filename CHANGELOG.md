# Changelog

What changed from one release to the next, for the people who use Tsukuraku. The newest is on top.
The rules for the numbers are in the README ("Versions").

Each release lists, where there is something to say:
**Changed** - what behaves differently and may need a look at your projects or devices (always read this part);
**Added**; **Fixed**; **Security**.

(For contributors: a change is written into a file in changelog.d/, not here - see changelog.d/README.md.)

## Unreleased

Nothing yet: the entries wait in changelog.d/ until the release.

## 0.8.0 - 2026-12-04

The HMI says when a PLC does not answer, a project can be taken from a device and compared before a deploy, alarm floods,
first-out, shelving and procedures, tags from a PLC export, screens from a photo, a keyboard that opens next to the field, and
what the third quality review found.

**Changed**

- A project that raises more than 10 alarms within 10 minutes now has alarm floods: the list order and the mail change while
  one lasts (see "Added"). `"flood_count": 0` in `alarms` keeps the old behaviour.
- Designer: animations are set in cards instead of JSON. Choose what moves (blink, pulse, spin, fade, move, width / height,
  turn, grow, a color, pictures one after the other) and only its settings are shown, with their units; "Moves while" is a tag
  and a comparison as in a bind. Problems are shown under the cards; the JSON is still there, closed.
- Designer: the window's close button asks when the project has changes that are not saved: save and close, close without
  saving, or cancel.
- Designer: questions are asked in the designer's own box with buttons that say what they do ("Restore" / "Discard them",
  "Delete" / "Keep it" ...) instead of the browser's "this page says" box with OK / Cancel, which did not fit the questions.
- Designer: the condition of a data transfer is a form (a tag, a comparison, "invert"), as the condition of an animation.
- Designer: an MQTT publish / subscribe row as one JSON message of several tags is set in a dialog (the `{ }` button of the
  row): the places in the message and their tags, fixed values and the place of the time. Problems list a place that does not
  start with `/`, a message without a topic and one without tags.
- A screen that is heavy to draw no longer takes the whole main loop. The runtime measures each frame and draws less often
  when drawing would take more than half of the time (`display.draw_share`, 50 by default; `display.max_fps`, 60 by default),
  so that touches, tags and scripts keep their time. A 1080p screen with many moving things that took 57 ms a frame on a
  small device kept the main loop 98% busy at 17 frames/s; it is now drawn about 9 times a second. Light screens do not
  change. When frames stay limited for 5 s, the system log says so. Both settings are in the designer, Project > Display.
- Nothing is drawn while the screen saver has the screen dark (it drew everything behind the black layer before); turning the
  screen on draws it as it is then.
- A keyboard narrower than the screen (a large display, or the number pad on 800x480) opens next to the field being edited -
  to its right, else its left, else below or above it - instead of at the bottom edge far from the field. It never opens over
  a button, a switch, another field, anything with an action or the alarms; where every place would cover one it stays at the
  edge where the screen put it, as does a keyboard as wide as the screen.
- The on-screen keyboard is never larger than a finger needs: at most 1000 x 340 for the letters and 480 x 320 for the number
  pad (at 130 dpi; more on a display with a higher `dpi`), centred where it is aligned. On a 1920x1080 display "100%" x "45%"
  made a number pad 1920 px wide. A smaller size asked for is kept; on an 800x480 display the number pad is now 480 px wide
  instead of the whole width. The designer draws the keyboard with the same limit.
- `hml_runtime` without arguments (production) finds its project in its own folder: the deployed one (`active_project`),
  `hml_runtime.json`, then the only project in `projects/`. It stopped before looking at `active_project` when the current
  folder had no `project.json`. Nothing found: it says where it looked.
- The old name "HML" is gone from what people see: the designer's open / save dialogs ("Tsukuraku project"), the screen
  shown when no screen loads, the default mail subject and VNC desktop name ("Tsukuraku"), the demo projects' titles and texts,
  and the Raspberry Pi service's description. The file format (`.hmlproj`) and the program names stay (the OPC UA
  server's folder: below).
- OPC UA server: the default folder under `Objects/` is `Tsukuraku` (was `HML`); the demo projects use it too. A client that
  looked for `Objects/HML` needs the new name, or `"folder": "HML"` in the project.
- Esc ends the runtime only in a window: in full screen (a kiosk) it does nothing, in a text field it cancels the edit. A
  quit is written to the operation log.
- A `"severity": "critical"` alarm cannot be shelved unless its item says `"shelvable": true`.
- `./build.sh --sdl-builtin` (Linux) stops when SDL finds no Wayland on the build machine and names the packages to install.
  SDL left Wayland out without a word, and the runtime said `wayland not available` on the device. `-DHML_SDL_WAYLAND=OFF`
  for an X11-only runtime.
- `./build.sh --sdl-builtin` (Linux): when SDL finds no Wayland, the build names what pkg-config did not find (of
  `wayland-client`, `wayland-egl`, `wayland-cursor`, `egl`, `xkbcommon`, and `wayland-scanner`) and the `PKG_CONFIG_*` it looked
  with - for a cross build, where one of them is missing was not to be seen.

**Added**

- Skill: a screen from a photo of the HMI in use today, a screenshot or a sketch on paper (`reference/from-photo.md`): what
  to read from the picture, what to ask instead of guessing (addresses, what a button does), another screen size, empty
  placeholders for the screens the navigation names, and comparing the render with the picture. Tried with fresh AIs on a
  clean screenshot, a tilted photo with a reflection and a hand sketch (`tests/ai_trials/from_photo/`).
- Alarm management, part 2 of #371:
  - Alarm flood: more than `flood_count` alarms (default 10; 0 = off) within `flood_minutes` (default 10). The alarm list shows
    a red line and puts the most severe and the oldest first; the banner too; mail goes once when the flood starts and once
    when it is over instead of for every alarm; recorded as `flood` / `flood_end`; tag `sys.alarm.flood`.
  - First-out: alarms with the same `first_out` group mark the first one raised (`1ST`): the cause, not what followed it.
- Alarm management, part 3 of #371: `"kpis": true` on the alarm summary shows the numbers of alarm management for the span
  chosen, each with its target (ISA-18.2 / EEMUA 191) and red when over it - alarms a day (144), the most in 10 minutes (10),
  the share of time in floods (under 1 %), chattering alarms (0) and standing alarms (5). Messages (`"ack": false`) are not
  counted. In the designer: "Alarm summary" > kpis.
- Alarms: a procedure per alarm - `"procedure": { "steps": [ { "text", "image" } ], "contact" }` - what the operator can do
  before calling maintenance. `alarm_list` and `alarm_banner` show a "Procedure" button on such alarms; it opens the steps one
  page at a time (text and picture, the contact on every page, Back / Next / Done; it fits 480x320). Opening and finishing are
  written to the operation log. Action `alarm.procedure`. `--check` finds missing pictures and texts. In the designer: the
  Procedure button of a row of the alarm table. The demo's "temperature high" alarm has one.
- Alarm management (ISA-18.2 / IEC 62682), part 1 of #371:
  - Suppression by design: `suppress_tag` / `suppress_condition` / `suppress_value` on an alarm keep it away while the machine
    is stopped, during a changeover and so on.
  - Shelving by the operator: holding a row of the alarm list keeps that alarm away for a time (`shelve_minutes`, a reason of
    `shelve_reasons`, `shelve_level`); it comes back by itself, and as a new alarm if its condition holds. Shelved alarms stay
    in the list in grey; "Bring back now" on a tap. `"shelvable": false` forbids it (an emergency stop). Lasts over a restart.
  - Recorded: `suppressed` (the condition held meanwhile), `shelved`, `unshelved`; the operation log has who shelved what.
    Tag `sys.alarm.shelved`; action `call alarm.shelve`. Both are in the designer (the alarm table and the alarm settings).
- `./build.sh --sdl-builtin --no-wayland`: an X11-only runtime (the build stopped without Wayland since it was required);
  `build.sh` passes what follows `--` to CMake.
- Logging in with a card (a card reader that types, `scanner`): a card logs its user in, also on the login screen. Cards are
  registered on the device (System > Users > Register card / Remove card) or written as `"card"` in the user list; only a
  salted hash is kept. A card alone logs in up to `users.card_max_level` (default: one below `system_level`) - the system
  settings still ask for the PIN. A card's number is never handed on as a scan.
- A PLC or device that does not answer is said on every screen without the project doing anything: a red "No connection:
  <driver>" badge in the top right corner after 3 s, and the values its tags give are greyed at once, so that an old value is
  not taken for the present one. Tags `sys.comm.down` and `sys.comm.drivers`. `"comm_warning": false` leaves the badge out.
  Before, nothing on the screen changed (only the log said so) unless the project showed a `status_tag` itself.
- Designer: what changed, before a deploy - the deploy dialog's "What changed …" (and ⋯ > "Compare versions") shows the
  project against what the target runs now, the last Git commit or another project file: the screens that
  changed before / after with the places that differ marked, the other changes (tags, alarms, drivers, scripts, users without
  their PINs ...) as a list, and "Save record …" writes it all into one HTML page with the date, the target and an "approved
  by" line.
- Runtime: `--check --time "YYYY-MM-DD HH:MM:SS"` - the clock tags show that time, so that two renders can be compared.
- Deploy: "What changed …" compares with what the target runs now. Direct asks the runtime for its project (new request
  `GET` of the deploy protocol: only from a designer the device has accepted; logs, the device's own settings and certificates
  are left out; recorded in the security log). Over SSH it is packed on the target and copied. A runtime older than 0.8 cannot
  give its project: send the runtime along once, or compare with the last Git commit or another project file.
- `sys.health.*` tags, every 5 s: uptime, CPU and memory of the runtime, free disk of the project, CPU temperature (Linux),
  how busy the main loop is. Shown on a screen or sent on by the MQTT driver / OPC UA server like any tag.
- A manual (Japanese first): a site on GitHub Pages, https://bamchoh.github.io/tsukuraku/, built from `docs/manual` with
  MkDocs. One part for those who make screens in the designer (start, screens, tags and drivers, alarms / trends / logs, AI,
  deploy), one for those at the device (screens and login, alarms, system settings, USB memory, when something is wrong). The
  pictures are made again with `python -I tools/manual/shots.py`: the runtime draws the device screens, and the designer's own
  page is taken through its debugging port - never the desktop, and the addresses and folders of the PC become examples.
- `hml_runtime --print-config`: what `hml_runtime` alone starts with, as a `hml_runtime.json`.
- SDL on Linux: `XDG_RUNTIME_DIR` and `DISPLAY=:0` are set when missing and the session or the X server is there (a service or
  an autostart often lacks them).
- IC card readers through PC/SC (Sony PaSoRi RC-S380, ACS ACR122U ...): `"scanner": { "pcsc": true }` (designer: Project tab >
  Barcode / card reader). The number of a card put on a reader logs its user in, or is a scan. Windows: winscard; Linux:
  pcsc-lite, loaded when the runtime starts (`pcscd`, `libpcsclite1` on the device).
- Designer: "From a PLC file …" also reads PLCopen XML (CODESYS and others) into an OPC UA client: global variable lists and
  program variables, struct members, enums and array elements; the node id is made from a pattern
  (`ns=4;s=|var|<device>.Application.{path}`). `tools/karakuri_check.py plc-import-opcua` reads and writes them over OPC UA.
- Designer: tags and their addresses from a PLC program's export - Tags > "From a PLC file …" reads an L5X of Studio 5000
  (EtherNet/IP), a PLC tag table of TIA Portal (S7) or the global labels / device comments of GX Works (SLMP). The tags to
  import are chosen from a list (what cannot be read is shown with the reason); the tags and the driver's map rows are made
  in one undo step, read only by default. `tools/karakuri_check.py plc-import` reads and writes the imported GX Works labels
  over SLMP.
- `hml_runtime.json` next to the runtime (or `$HML_CONFIG`): `./hml_runtime` alone starts with the project and options written
  there, and its `env` sets environment variables (`SDL_VIDEODRIVER`, `DISPLAY`, `HML_INPUT_LOG` ...) before anything starts.
  The command line and variables that are set already win; a deployed project still comes first.
- Barcode and card readers that type like a keyboard (`scanner` in project.json; designer: Project tab > Barcode / card
  reader): a code typed fast and ended by Enter is read wherever the focus is, into `sys.scan.code` (and a tag of the
  project), `sys.scan.count` counts the scans, and `on_scan` runs actions. On Linux the keys of the keyboard are read by the
  runtime (US layout, shift for capitals). `--check` checks the section.
- SDL build: when no window can be made (`wayland not available`), the log says why as far as it can be told: the video
  drivers the runtime was built with, whether the Wayland socket is there and may be used (and where one is), and which of
  the libraries SDL loads for Wayland the device does not have.
- SDL build: the log says the video driver and the touch devices SDL found; `HML_INPUT_LOG=1` logs every touch and click.
- System settings: Operation log and System log pages (under Service), when the project records them - the logs newest first,
  a page at a time, the system log with a level filter. Read only.
- `--stats` also says what the drawing costs, in a `draw:` line under each `stats:` line: frames per second, the share of the
  screen a frame draws, the biggest area drawn (where), and per frame the time of layout, drawing and handing the picture to
  the screen (flush). It tells a screen that is redrawn whole from one that is sent whole, as on a device where the main loop
  was 98% busy with 55 ms frames.
- Linux: `./build.sh --sdl-builtin` builds the runtime with SDL2 inside, for a Wayland (or X11) desktop on a device where no
  libsdl2 can be installed. README: how to run on Wayland (`SDL_VIDEODRIVER=wayland`).
- Runtime on a PC (Windows, a Linux desktop): full screen - System > Display > "Show as" (Window / Full screen) or `F11`. The
  project keeps its size and is scaled to the screen with its proportions kept; clicks and touches land where they are seen.
  The choice is kept for the project on that PC (`project.local.json`, `"window": { "fullscreen": true }`);
  `--fullscreen` / `--window` on the command line win over it.
- System settings: the choices of a list are shown in the language of the system screens.
- `tools/rpi/hmlcpu.sh`: how busy a device is, for one without `top` (plain `sh`, reads `/proc`): the whole machine (user,
  system, interrupts), `hml_runtime` and each of its threads, and the busiest kernel threads over a few seconds
  (`sh hmlcpu.sh 5`). The README says how to read it together with `--stats`.
- README and NOTICE: a trademark notice. The device and protocol names (EtherNet/IP, S7, FINS, SLMP, Modbus, OPC UA, VNC,
  Raspberry Pi ...) belong to their owners; Tsukuraku is not affiliated with or certified by them and claims no conformance.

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

**Fixed**

- Designer: the text the AI button gives (and the skill's description) named the product "HML (LVGL HMI)"; it says Tsukuraku.
- `--check` said nothing about a misspelled key at the top of project.json and in `display`, `theme`, `tags`, `alarms`,
  `data_log` (and its groups), `users` (and its list), `operation_log` and `system_log` (`flood_cout`, `mni` ...), nor
  about a tag `type` it does not know (taken as float): it does now.
- Designer: the right button no longer opens the browser's menu (back, reload, save as, print ...). A widget still has the
  designer's own menu, and a text field keeps cut / copy / paste.
- Designer (Windows): no small window for half a second at the start - the window comes up maximized at once, and is
  restored to the middle of the screen.
- Designer: looking at an OPC UA server driver wrote `"tags": []` into the project - saved, the server published no tag at
  all. A table that is not there stays away until a row is added; removing the last published row means all tags again.
- Designer: Esc on "Changes that were not saved were found" threw the unsaved work away; it now decides nothing (asked again).
- Designer: F5 / Ctrl+R reloaded the designer's page (the undo history gone), Ctrl+P printed it, Alt+Left went back: these keys
  do nothing now.
- Designer: a "100%" wide widget put from the palette stood 340 px out of the screen, and the keyboard lost its bottom
  alignment: such a widget starts at the left edge, one its defaults align keeps that.
- Designer: a PLCopen node id pattern without `{path}` / `{name}` gave every tag the same node: refused. The pattern is kept on
  the PC. Importing a PLC file again keeps the access chosen by hand for each row.
- Designer: Japanese texts for what was left in English (PLC file errors, "What changed", what a project can do before it is
  run - also on the device when a deploy asks, the touch / OPC UA server / bar chart hints, the F1 list ...).
- Designer: a driver with rows and a user are deleted only after a question; a removed table row says Ctrl+Z brings it back.
  A row or a tile that opens something on a click is reached with Tab and pressed with Enter.
- Designer: the "call" action offers the runtime's functions; `--check` knew `alarm.procedure` as no function.
- Designer: a procedure step left empty by Esc, a procedure without steps and a recipe table without a book are in the
  problem list; Esc no longer closes the deploy dialog while it is busy.
- Shelving with reasons took the first reason when nobody chose one: no reason is chosen at first, and the times wait for one.
- A number typed out of the range of a field (its `min` / `max`, the tag's limits) was written as the nearest limit without
  a word: it is not written, and a red note says the range. The range is shown above the field while it is edited.
- A damaged `logs/system.db` stopped the system log for good: it is set aside and a new one is started, as the other logs do.
- A script that never ends was cut every time and run again, and the screen nearly stood still: after 3 timeouts in a row it
  is stopped until the project is loaded again (the system log says so).
- The same log line again and again (a failing script) filled `hml.log`: repeats are counted and said in one line.
- The log page's paging buttons and level choice are 48 px high (were 40).
- An alarm with a procedure on a narrow banner or list: the procedure button shows only its symbol and a narrow banner
  leaves out the time, so the message can be read; a long message in the list is one line instead of two half ones.
- The deploy asks again when a project writes to other addresses, or its `write_ranges` / `allow_system_write` change (the
  fingerprint covers them; a project that writes to a device is asked about once more after this update).
- `--check` and the designer's problem list name a PLC driver that writes without `write_ranges`, and `allow_system_write`.
- SDL build (PC, Linux desktop, Wayland): with `display.zoom` other than 1 every touch landed at the wrong place (LVGL divided
  a finger's position by the zoom once more), and a touch whose event did not name the window did nothing. Both are made right
  before LVGL sees them.
- System > Storage (Linux): an internal eMMC (or NVMe / SATA disk) mounted under `/mnt` or `/media` was listed as a USB
  memory, and an unmounted partition of it - or of the system's own SD card, which says HOTPLUG - was mounted by the runtime
  as one. Now only USB devices and cards in a slot are, never the disk the system runs from (`lsblk`'s TRAN and the parent
  disk); without `lsblk` the folders are listed as before.
- A project that was unloaded kept being asked to rebuild its screens when the language was switched (in the runtime's
  own tests, a later screen was rebuilt under them).

## 0.7.0 - 2026-12-02

Everything that is pressed is at least 48 px high, also in the 480x320 samples, and what remained of the two quality reviews.

**Changed**

- Alarms on a tag that no driver reads (a script's, a schedule's) wait 1.5 s after the start for the project's first value
  before they are raised on the initial value: they were raised and cleared at once on every start, an unacknowledged pair.
- The 480x320 samples: everything that is pressed is at least 48 px high now, as the README promises (were 26 to 36 px).
  `lcd35`: a tab bar of 48 px at the bottom, with who is logged in at its right end (a touch logs in; it was a small text
  in the title bar); the title bar is thinner. The Widgets screen has a second page (`widgets2`: Jog, lamps and things that
  move), reached with "More >". Recipe rows are 48 px high, so the table scrolls to show all five items. `factory35`:
  the run switch is 48 px high, and the name tags over the machines are not pressed any more - the machine under a tag
  opens its details, as before. A project copied from these samples keeps its own layout.
- The buttons inside the trend (range, scroll, Now), the alarm history (page back and forth) and the recipe table (Write, Read,
  Save as, Del) are 48 px high (were 40), as everything else that is pressed. The plot of a trend is 8 px lower for it.

**Fixed**

- System > About and its tile in the menu say when a log cannot be written, in short: the file's name and the reason in words
  (the disk is full, read-only ...), "and 2 more" - it was a long path and SQLite's English. On a Raspberry Pi whose service
  is older than its runtime (updated by deploy), System > Deploy and the system log say that a runtime that does not start is
  not put back, and to run `install_service.sh` again.
- `--check --render __system_transfers` said "no transfers" for a project that has some: it says they are listed while the
  project runs. The line over the keyboard (when it hides the field) names the field being typed into.
- Designer: the hints of the logs speak of buttons and actions instead of command lines.
- The runtime no longer prints LVGL's "Deprecated: use the dedicated lv_obj_set_<flag>() setters" warnings at every start.

## 0.6.0 - 2026-12-02

A second quality review along ISO/IEC 25010 (issue #294), of 0.5.0 and what changed in it. Read "Changed" before you update
a device.

**Changed**

- Raspberry Pi: run `sudo ./tools/rpi/install_service.sh` again after the update (without a project it keeps the one the
  service runs). Only then does the service put the runtime before back when a new one does not start.
- Alarms and the operation log are written to the file every second again (0.5.0: every 5 s); the data log keeps 5 s.
- TCP drivers on Windows wait at least 2.5 s for a connection, so that a wrong port is told apart from no answer.
- System settings from a project: the Storage page acts only on a touch on its own screen, like Deploy, Keys, Remote and Users.
  The other pages that change settings (network, mail, uploads, drivers ...) act for a person's touch - also a button of a project
  screen - but no longer for a script on a timer, a schedule or the start of the project. The tag pages (monitor, device) stay open.

**Security**

- A project's script could install a project from a USB memory (Storage: install, then yes) with nobody at the device - which also
  marked it approved for deploys - or write a backup with the device's passwords to it. (quality review, round 2)

**Fixed**

- Designer: `max_height` is drawn on the canvas as on the device (the box was drawn at full height), and its row says it works for
  a widget whose height is "content". (quality review, round 2)
- Alarms and the operation log are written every second again unless `commit_s` says otherwise (0.5.0 waited 5 s for them too:
  a kill lost the last alarms and acknowledgements); the data log keeps 5 s. Rows that could not be written until a stop are said
  to be lost (the last message said they were kept). The `max_rows` limit of the data log no longer sorts every group at every
  start and every hour (1.2 s and 13 MB on a Raspberry Pi): only a group over its limit. (quality review, round 2)
- Designer, Deploy without SSH: the note that the device runs another version (or kept its own settings) was a line in the log
  under a green "Deployed."; it is the result now, in yellow. It said "older than 0.4.1", a version that was never released.
  In Japanese, the device's answers (a damaged file, busy installing ...), the destination line, the methods and the steps at
  the device ("System > Deploy > Add a designer") are translated. (quality review, round 2)
- System settings: the rows and buttons of Tags, Schedule, Transfers and Storage, and the users of the login, were 30 to 44 px
  high, below the 48 px the README promises; they are 48 px now (the lists scroll). The PIN keys of the login at 480x320 stay at
  about 42 px, and the README says so. (quality review, round 2)
- System > Schedule and Transfers on a 480x320 display: a long name wrapped and the row cut both lines in half ("..." was
  asked for, but works only for a label of a fixed height). One line each now, the next time in full; a tap on a transfer shows
  it whole above the list. (quality review, round 2)
- The device's `security.log` now also keeps designers that are not accepted and tried to connect (the first try of each), and a
  project installed from a USB memory, going back to the project before, and a backup with the device's passwords. (quality
  review, round 2)
- A power cut while a project was installed, after the device's own files (users and settings, logs, pki) had been moved aside
  and before the swap, left the device without them - and the next install removed them. They are moved back at the next start.
  (quality review, round 2)
- Windows: a TCP driver to a wrong port said "no answer - check the address, the cable, and that the PLC is on" (Windows reports
  "refused" only after about 2 s). It waits for a connection at least 2.5 s on Windows and says "refused - check the port".
  (quality review, round 2)
- System settings in Japanese, German and Chinese: the messages of the Network page (a static IP without an address, no network
  device, nmcli failed ...) and the reasons a runtime from a designer was not installed were English. (quality review, round 2)
- Designer, Uploads: "Send every night" added a schedule again on every press, and one that named each upload - renamed, it
  silently sent nothing. It adds one `upload.run` for all uploads (with `catch_up`), once, and says so. A schedule naming an
  upload that does not exist is a problem. "Add tag" in the list of problems picks the type from all uses of the tag (text for
  a text field, bool for a switch), once per tag. English left in Japanese: the font hint of a new project, the actions reload,
  exit and language; the weekday field says "empty = every day". (quality review, round 2)
- Designer: the alarm table struck out `clear_delay_ms` and `deadband` as ignored where they work; a line under it explains the
  three. The list of problems finds what `--check` finds in alarms (a delay or deadband below 0) and schedules (set / toggle /
  inc / dec without a tag, goto without a screen - it said "undefined"). In Japanese, names in messages (a screen "Alarm list")
  were translated; only the reasons after "Deploy failed:" and the like are now. The problems of schedules, uploads and the bar
  chart are in Japanese. (quality review, round 2)
- Raspberry Pi, `tools/rpi/install_service.sh`: run again without a project (as 0.5.0 asked after the update), it could switch the
  device to the lcd35 demo; it keeps the project of the installed service now. A folder with a space or a sign in its name made a
  unit that did not start, and the script said it worked; it refuses such a folder now. The start limit of `hml.service` was in a
  section where systemd ignores it. `apply_lcd.sh` was not executable in the package. (quality review, round 2)
- A data log that could not be opened showed "Logs: recorded" on System > About: the problem was cleared as soon as it was noted.
- `system_log.path` could point outside the project (an absolute path, `..`): like the other logs, only a `.db` file inside the
  project is used now, else `logs/system.db`. The README said the system log is written every `commit_s` seconds: it is every
  second. (quality review, round 2)
- Alarms: a value that is not a number from a PLC (NaN, a broken sensor) cleared an active "high" alarm and never raised a "low"
  one. The alarm keeps its state now until a number comes, and the console names the tag. (quality review, round 2)
- Alarms with "record" switched off in the designer (`"alarms": { "enabled": false }`) were not watched at all: no banner, no
  mail, and `--check` said nothing. They are watched and shown now; only the history is not recorded. (quality review, round 2)
- The tag `sys.log.error` (0.5.0) stayed 0 on a normal start: the timer that sets it was made before LVGL ran. It is 1 now
  while a log cannot be written or opened. (quality review, round 2)
- Deploy without SSH with the runtime sent along: the designer said "send the runtime along" (the device is older, or its
  version differs) although it had just sent it - the version came from the runtime that ran before. It says which version the
  device ran before the new runtime now.

## 0.5.0 - 2026-12-01

A quality review along ISO/IEC 25010 (issue #261): what was hard to use, unclear, unreliable or unsafe on the device and in the
designer. Read "Changed" before you update a device.

**Changed**

- Raspberry Pi: run `tools/rpi/install_service.sh` again after the update. The new service puts the runtime before back when a
  runtime sent by a designer does not start 3 times in its first minute (`hml_runtime.trial`, `hml_runtime.prev`).
- Deploy without SSH: the designer and the device tell each other their versions. A designer of 0.5 still reaches devices of 0.4
  (it greets them the old way) and says to send the runtime along; keep the designer and the devices at the same version.
- TCP drivers (Modbus TCP, FINS, SLMP, S7, EtherNet/IP) give up connecting after their `timeout_ms` (at least 1 s), not after
  the 20 s or more of the system. A PLC on a slow network may need a larger `timeout_ms`.
- SLMP keeps the newest writes when its queue is full, as the other drivers (it dropped them).
- Logs are written to the file every 5 s (`commit_s`, 1 to 60), not every second: a data log of 5 tags wrote about 1.4 GB a day
  to a Raspberry Pi's SD card (now about a third). A power cut loses what was not written yet - up to `commit_s` seconds. (quality review)

**Added**

- Style `max_height`: a widget whose height is `"content"` grows up to it and scrolls beyond it. In the designer and in `--check`.
- Alarms: `delay_ms` (raised only when the condition has held that long), `clear_delay_ms` and `deadband` (a comparison clears only
  that far back over the limit): a signal wavering around its limit raised 14 alarms to acknowledge in 30 s. `--check` names an
  alarm's unknown keys. In the designer's alarm table too. (quality review)

**Security**

- What changes who may change the device - designers accepted or removed, runtimes, local settings removed, SSH keys (which were
  not recorded at all), remote viewing, users and PINs, refusals of the project - was kept only in the project's operation log,
  which a project can leave out. The device keeps it in `security.log` in its keys folder too. (quality review)
- The designer's key, taken over to `%APPDATA%\hml_designer\keys` in 0.4.0, was copied: the old `designer.key` stayed next to the
  program where every user of the PC could read it, and a `known_devices.json` there was merged on every start. They are moved
  now, once. On Windows a private key (designer, device) can be read by its owner and SYSTEM only. A USB backup says that it
  holds the device's passwords and PINs. (quality review)
- Deploy without SSH: one connection that sent a byte now and then held the only serving thread for hours (deploying was blocked
  for everybody): the handshake and the greeting must be done within 10 + 5 s. The operator's question named the sender by what it
  called itself in that connection ("Official Update Server"): an accepted designer is named as it was accepted, with the start of
  its fingerprint, and what it calls itself now only beside it. A log database `path` could point anywhere the runtime may write
  (absolute, `..`): only a `.db` file inside the project now. (quality review)
- A project's script, button or schedule could press the device's own security buttons through `system.do` - Install a runtime
  a designer had sent, Accept any designer, Allow the runtime - within a fraction of a second, without anybody at the device
  (quality review). Deploy, Keys, Remote and Users now act only on a touch on their own system screen; a project screen named
  `__...` (which could stand in for them) is skipped. The "can do more" fingerprint now includes the code of the scripts: a
  project whose script does something else is asked about again (projects with scripts are asked about once more after the update).

**Fixed**

- Designer in Japanese: the title ("(unsaved)"), the status bar ("screen", the widget type) and the hint of an empty Scripts tab
  were English. (quality review)
- Modbus TCP, FINS, SLMP, S7, EtherNet/IP: connecting to an address where nothing answers waited about 20 s on Windows (minutes
  on Linux), and the runtime could not stop meanwhile (21 s to stop instead of 3). A connection is given up after the driver's
  `timeout_ms` (at least 1 s). (quality review)
- System settings: a long question (a project that arrived, on a 480x320 display) pushed its buttons off the screen; its text
  scrolls now and the buttons stay. (quality review)
- Recipe table: the question before writing, reading or deleting showed Cancel and OK in the same colour; Cancel is grey now,
  and both are 48 px high (were 40). The lcd35 sample shows "Login" in its title bar while nobody is logged in (the place to
  tap was empty). (quality review)
- Designer: an unknown tag in the list of problems has a button that adds it (a bool when it shows or hides something). A trend or
  bar chart without a data log group says to choose one and where groups are made (it said `no data log group ""`). In Japanese,
  a tag named like a word of the designer (`running`) was translated in messages; names stay as they are now. The README calls
  the Modbus data types as the designer does (`uint16` `int16` ..., the short names still work). (quality review)
- SLMP: with its write queue full (a long time without a connection, or thousands of tags written at once) it dropped the newest
  write. Like the other drivers, the oldest gives its place now, and the console says once that writes are waiting. Driver logs
  name the page System > Addresses (it was System > Device). (quality review)
- A log that cannot even be opened (the runtime installed into a folder it cannot write) is said on System > About and in
  `sys.log.error` too, not only in the console. (quality review)
- A runtime sent by a designer that did not start on the device stayed there, and the service restarted it until it gave up.
  It is on trial now for its first minute: on a Raspberry Pi the service puts the runtime before back after 3 starts that did not
  last (run `tools/rpi/install_service.sh` again to get it). On Linux the device no longer has a moment without a runtime while it
  is replaced. (quality review)
- Designer: what a schedule does ("do") was typed as JSON. It is edited like the actions of a button now, one card per action,
  and Schedules and Transfers show each item as a small form (they were squeezed into one line of the narrow column). A new
  schedule or action writes `true` only into a bool tag (it wrote `true` into a float tag). Uploads: a button adds a schedule that
  sends them every night, in place of a hint with the JSON of the action. (quality review)
- A log that could not be written (a full disk, an SD card gone read-only) said so once in the console and nowhere else. System >
  About shows which file and why, and the tag `sys.log.error` is 1 while it lasts. (quality review)
- Designer in Japanese: the reasons of a failed deploy, open or save stayed English ("Deploy failed: nobody accepted this
  designer at the device in time"). They are translated now, with what to do at the device. (quality review)
- Deploy without SSH: a designer and a device of different versions did not know it (a newer project ran on an older runtime with
  parts left out). The device says its version now and the designer shows it, and says to send the runtime along when they
  differ or the device is older than 0.4.1 (devices of 0.4.0 are still reached). The designer said "0.1" as its own version:
  it is the release's now. (quality review)
- System > Remote: the switch showed ON while the state said "Off (the project does not use it)", and Remove the password
  answered as if one had been removed when none was set. The switch shows off then, Apply says where it is switched on (the
  designer), and Remove says that no password is set. (quality review)
- System > Network: Apply changed the address at once with only "not empty" checked - a typing mistake made the device
  unreachable. The address (a.b.c.d/8..30, not the network or broadcast address), the gateway (in that network) and DNS are
  checked, and a change is applied only when Apply is pressed a second time (the page says what will happen). (quality review)
- System settings: Back on a page with Apply threw away what was typed and not applied, without a word. With changes not applied
  it says so once and stays; pressed again, it leaves. (quality review)
- Login at 480x320: the PIN keys, the users and Back / Logout were 30 to 34 px high (about 5 mm on a 3.5 inch screen). The user
  and the PIN share a line there now, and the keys are about 42 px, the users 42 px, the buttons 40 px. (quality review)
- Designer: with 2000 tags every edit froze the designer for about 2 s (the tag suggestions were built again each time): now about
  0.3 s; they are built again only when the tags change. (quality review)
- Recipes: a damaged recipe file on the device was silently replaced by the project's recipes on the screen, and the next save
  wrote over it. It is kept as `<book>.json.damaged-<time>` and `sys.recipe.status` says so. (quality review)
- System settings: Runtime and Remove (Deploy), Delete (Keys, Users) and Save (Schedule) were grey until a row of the list was
  tapped, with nothing saying so - at 480x320 the list is below the fold. They can be pressed now and say what to do first; the line
  over each list says it too. (quality review)
- Designer: Preview and Run were grey with no lasting reason when `hml_runtime` is not next to the designer (their tooltips say it
  now); the status tag of a driver and the Modbus address had no explanation; map rows without a tag or address, and alarms or
  data log groups without a name, showed "no problems" while the runtime skipped them. (quality review)
- The system screens in Japanese, German and Chinese still showed English where a text has names or numbers in it: the questions
  of Deploy (a runtime or project that arrived, a new designer, Remove, allowing the runtime), Keys and Storage, and messages
  such as "mail is switched off", "Delete the user ...?", "The password needs at least 6 characters.", "0 to 86400 seconds",
  "all run". They are translated piece by piece now. (quality review)
- A log write that failed (the file busy, full, an SD card read-only for a while) threw the rows away, and the message said
  "not an error": the rows wait in memory now and are written when it works again (said in the log). `max_size_mb` took the
  oldest rows of all groups - a busy group took a quiet one's history - and cut the data log's minute summary: now the group
  with the most rows gives way, and the summary is not cut by the size of the samples. (quality review)
- A PLC that was never reached (a wrong address, a PLC that is off) left only "disconnected" in the log, as information: it is a
  warning now, with what to check (no answer / refused / no route). The login message was cut at 480x320 (a misspelt `long_mode`);
  the Sound tile had the wrong icon; the widget names cut off in the designer's palette show whole when pointed at. (quality review)
- Installing a folder project (Deploy, USB) wrote the new files into the live folder: a power cut halfway left a project that did
  not load, and a runtime that ended at start without its system screens. The new project is now put together beside it and the
  folders swap places by renames; a cut between the renames is finished (or undone) at the next start. (quality review)
- Recipes: Write with the PLC away put the values into the tags - the recipe table showed them as "Current" - and the driver
  dropped them. Write is refused now while a tag's driver has no connection (nothing is written), and the recipe table shows
  why over the recipe's name (a project screen may not show `sys.recipe.status`); also for Read, Save as and Delete. (quality review)
- Raspberry Pi: `tools/rpi/hml.service`, `hml-splash.service` and `hml.sudoers` named the developer's own account, folder and
  project, so a service installed as the README said did not start on anybody else's Pi. They are templates now, filled in by
  `sudo ./tools/rpi/install_service.sh [project.json] [--splash] [--sudoers]` for the user who runs it and the runtime's folder;
  the README shows that one way (it also showed a second, different unit). (quality review)
- Docs and texts that sent a beginner the wrong way (quality review): the quickstart told to switch on Receive projects *and* Add a
  designer - the second tap switched adding off again and the deploy was refused; the Japanese Deploy dialog and README.ja named the
  device's buttons in English (Receive projects, Accept ...) where the Japanese device shows プロジェクトを受け取る, 承認 ...; the Deploy
  button said "over SSH"; the quickstart had no word about the Pi's desktop and a link to the skill that did not work in the package;
  plc-testing named a Logs page that does not exist; README named an action `set_language` (it is `{ "action": "language" }`) and
  said the system screens are always dark (a light theme makes them light).
- System settings: a button of a page with Apply (Send a test mail, Send now ...) threw away what was typed and not applied,
  without a word, and ran with the old settings. What was typed stays, and the page says it is not applied yet. (quality review)
- Windows: a project in a folder with Japanese (any non-ASCII) letters ended the runtime at start (also Run / Preview from the designer
  and `--check`): the runtime now uses UTF-8 for its command line and file names. (quality review)
- A damaged `project.local.json` was read as empty and written back a few seconds later with one section: the device's users and
  PINs, driver addresses and passwords were gone. It is now kept as `project.local.json.damaged-<time>` first (and said in the log);
  the users and the driver page write it all-or-nothing, as the others did.
- A damaged `logs/alarm.db` switched the alarms off (the screen said "no alarms" while one was active). A damaged log database is
  set aside and a new one started; alarms are watched also when their history cannot be recorded.
- With the PLC away at the start, an alarm that was active was recorded "cleared" after 10 s and one true on the tag's initial value
  was "raised". Alarms on tags a PLC driver reads now wait for its first value.

## 0.4.0 - 2026-12-01

Deploying without SSH takes fewer steps: a runtime is confirmed on the device when it arrives, the designer stays the same designer
when it is unpacked again, and the first designer is accepted with one switch. The Deploy dialog shows only what a first deploy needs.

**Changed**

- Deploy without SSH, simpler: a runtime from a designer that was not allowed beforehand is no longer refused - the device shows it
  (who sent it, its size) and the operator presses Install or Reject; nothing of it runs before that. Runtime / Allow on System > Deploy
  stays for devices nobody stands at (no question). The designer's identity is kept per user of the PC (`%APPDATA%\hml_designer\keys`),
  so a designer unpacked again or a newer version need not be accepted again (the keys next to the program are taken over once).
  Switching on Receive projects on a device that has accepted no designer switches on Add a designer too.
- Designer, Deploy: the dialog shows the target's address and, for Direct, the two steps on the target's screen; what else can be done
  (send the runtime, remove the local settings ...) is under **Options**, how the target is reached (method, port, SSH user and key)
  under **Connection**. A section opens by itself when it is in use.

**Fixed**

- Designer, Deploy (Direct): ticking local settings took "This designer" / "The target" (the two fingerprints) out of the dialog.

## 0.3.1 - 2026-11-30

Deploying without SSH (Direct) is the default and can now also remove the settings made on the device. The Deploy dialog explains
how to send a runtime. Projects and devices of 0.3.0 work unchanged.

**Added**

- Deploy, Direct: **local settings** can be ticked as over SSH - the device removes its own `project.local.json` of the project with
  the install, and asks its operator first (unless "Ask before ..." is off). An older runtime ignores it; the designer says so.
- Designer, Deploy: **Direct** (no SSH) is the default method; the method is remembered for each project only.
- Designer, Deploy > send runtime: says which file to send (the `hml_runtime` of the release package for the target, of the same version),
  warns when it is a build of the source tree ("dev"), and for Direct gives the steps on the target (System > Deploy: scroll to the
  designers, tap this one, Runtime, Allow - the button is grey until a designer is chosen), also when the target refused. The target's
  refusal says the same; README (en / ja).

## 0.3.0 - 2026-11-30

Two bug hunts through the parts that were used little: drivers, the system settings, the designer's canvas and `--check`.
Drivers no longer send what was written while the connection was away - read **Changed**. The designer can now set the VNC
server, the mail of alarms, the system settings screens and more that needed project.json before.

**Changed**

- **Drivers** (bug hunt 2): a write made while the connection is away is no longer kept and sent when it comes back (Modbus, SLMP, FINS,
  S7, EtherNet/IP; a button press arrived 13 s late, old setpoints in order) - the log says so once, the value comes back from the device.
  A value that does not fit the register (u16 70000, s16 40000) is not written (it wrapped around). Modbus TCP is online only once the
  device answers, and reconnects with backoff (a device that took the connection and said nothing kept the status tag true). `poll_ms` is
  10 ms at least. A driver password is never put in a tag on the device page (any script or MQTT publish could read it). `--check`
  reports unknown driver types, ports, poll / timeout of 0, unit_id, a password in project.json, a non-bool status_tag, unknown Modbus
  row keys ("address"), unknown access / area values, writes to input registers, and a tag written by two drivers.
- Drivers (bug hunt 2, the rest): MQTT takes a single value only when the whole text is a decimal number ("42abc", "0x10", "3,14" and 12.7 for
  an int tag are refused) and backs off when a session breaks at once (a retained message too large was asked for every second). The OPC UA
  client shows the server's value again after a refused write. Modbus sends a write between the reads (it waited for the whole round). A
  driver without a host does not try to connect (the stop waited 10 s). The OPC UA server refuses NaN / inf and texts over 256 bytes, and
  takes 20 clients at most (on Windows the 62nd hung and kept new ones out).
- Tag names are letters, digits and `_`: no dot (a dot is for the runtime's `sys.` tags, and a script cannot write `tag.a.b`). The designer
  refuses one, `--check` reports one, the runtime still loads one with a warning.
- Data log: `max_rows` is for each group (a busy group pushed the history of a quiet one out). The data log and the alarm log note when
  the runtime starts and stops: a bar chart draws no bar for the time it was off (not 0) and does not put what came meanwhile on the next
  bar; the alarm statistics do not count the time it was off as active.

**Security**

- On Windows a deployed project could write over the device's own `project.local.json` (its users, PINs and
  remote settings) and its `logs/` / `pki/` with another case of letters or a dot / space at the end (`Project.Local.json`, `project.local.json.`);
  such names are refused or kept out, also 8.3 short names, and a project file may unpack to 1 GB / 20000 files at most. A user who may
  open the system settings could raise themselves above their level and change or remove users above it: refused. Each PIN lock in a row
  is twice as long (up to an hour). A VNC viewer that stopped reading held the runtime's stop and the restart after a deploy: cut after 5 s.

**Added**

- Runtime (bug hunt 2, on the Pi): the Network page's labels in Japanese, German and Chinese; Modbus warns about an unknown `status_tag`
  (the device page refuses one: a typed " gv" left the PLC lamp dark); system pages open at their top; the schedule rows of a small screen
  stay on one line; a rejected designer and a failed install are in the operation log; the tests build for ARM.
- Designer (bug hunt 2, the canvas): a new screen could take another screen's file (after a rename, or "MAIN" next to "main" on
  Windows) and one of them was lost on save; a small selected widget was resized instead of moved (its handles covered it); changing,
  removing, adding or moving an action was not undone; align / distribute / snap were off for widgets placed by align (centre ...);
  a widget clicked in from the palette landed outside a popup's box; a button's children were not drawn and a button bound only by a
  colour read "Label"; a locked widget could be resized and nudged; try values left out the template's tags; duplicates of widgets
  without x / y lay on the original; selecting a chart wrote "series": []; fonts were saved as text; in / out of a panel from the
  tree made the widget jump; a paste into a flex panel kept x / y.
- Designer: settings that could be set only in project.json: **System settings screens** (their language, the corner held to open them and
  how long), **Mail** (which alarms are mailed: events, severities, interval, subject, body; timeout, sending again, the queue),
  **Uploads** (certificate check, CA file, timeout, sending again, files kept; each upload is now a small form), a schedule's
  **catch_up**, and a chart's **no_points**.
- Designer: **Project > Remote display (VNC)** turns the VNC server on, with the port and view only (it could be set only in project.json).
- Designer: a user's level the list no longer has shows as such; driver / script summaries and the font hint in Japanese; the font problem
  opens the Project tab; a tag's type change converts its init. `--capabilities`: an action said once, the days of a schedule, no transfers
  or scripts that never run, no MQTT wildcard topics.
- `--check` (bug hunt) also finds: two conditions in one binding, formats with two conversions / %n / %c / a huge width, a popup larger than
  the display, `close` of a screen that is not a popup, a `set` value that does not fit the tag, an unknown `call` fn or data log group,
  out-of-range options of trends, bar charts, alarm lists / summaries and log views, alarms with an unknown or value-less condition,
  recipe values that are not items, twice, not numbers or outside the tag's range, a script interval under 10 ms, a screen_show of no screen,
  a script file outside the project, screen_saver mistakes, simulation items that cannot work, a past once-only schedule, an empty `do`,
  MQTT on 1883 with TLS on, missing glyphs in tables, and an `@ID` given through `template_args` that is not in `texts`.
- Runtime (bug hunt): `os.date` with a conversion C does not have (`%Q`) ended the whole runtime, and `--check` with it - now an error of
  the script; `os.date("!...")` / `"*t"`, `os.time{...}` and `os.difftime` as in Lua. A disabled panel was drawn dimmed with its widgets, yet
  they could be pressed - now they cannot. `scale` / `offset` apply to text bindings. A restart no longer clears and raises again an alarm
  that was active and acknowledged (it waits for the tag's first value, 10 s at most). A bar chart / long trend no longer freezes after a
  restart within a minute. `chart_type: "scatter"` draws dots. The simulation counter counts on from a reset. `--capabilities` names
  simulated values. A script cannot write what the runtime reports (`sys.screen`, `sys.alarm.*` ...) nor put a word, `nan` or `inf` into a
  number tag. A script file outside the project is not run. A schedule due in the second the runtime starts is no longer lost.
- Designer (bug hunt): the Recipes tab showed items written as { tag, label, unit } as "[object Object]" and would have overwritten them;
  a tag rename missed simulation items, bar charts, sim driver conditions and those recipe items; opening the Simulation pane added an empty
  "simulation" (the runtime then said SIMULATION); a screen rename missed popup / close and schedule actions, took a name in use and did not
  clean it; tags with a quoted comma did not import back; a word typed as an int init was saved as null; a leading apostrophe was lost in
  CSV; a table import dropped what a row has beyond its columns (an alarm's delay, an MQTT row's fields); renaming a data log group left
  its trends, bar charts, log views, calls and uploads behind; a thin panel and "%%" in a table looked wrong on the canvas; the toolbar went
  past a 1024 px window; resizing kept the theme font; the Project tab added an empty "touch"; deleting a text in use asked nothing.
- Runtime: an empty "simulation" (no items) is not "simulated values" (sys.sim.active stays 0).
- Runtime: a table, chart, trend, XY chart, bar chart, log view, alarm list or summary, or recipe table in a popup was never updated (it waited for "its screen" to be shown, and a popup is not one); they follow while the popup is open.
- Demo: AURORA MICROGRID grew an AUTO story (a day in 3 minutes, storm, night, the REPORT screen), touch details, three languages, rain and sound.
- Demo: `projects/microgrid` (AURORA MICROGRID) - turbines, power flowing as sparks, battery, grid frequency, NIGHT and STORM; written by `tools/gen_microgrid.py`.
- Designer: a small picture of each screen in the screen list; the row buttons show on the row pointed at, names are no longer cut by them.
- Designer: a screen map - the screens and the goto / popup buttons between them, screens nothing reaches, buttons to a missing screen.
- Designer: "Try values" - give the screen's tags values and the canvas follows (visible, colours, texts, numbers, bars, lamps, enabled); not saved.
  Colour bindings (`bg_color` / `text_color` / `border_color` with a `map`) are drawn with the initial values too.
- Designer: several selected widgets are edited at once - size, flags, access, style, and their settings when of one type (one undo).
- Designer: a grid (toolbar, 5 - 20 px, kept per PC) drawn on the canvas; moving, resizing and adding snap to it (Alt: not).
- Designer: X and Y, width and height share a line each in the properties (the style section is less far down).
- Designer: "Import / export …" on every table with rows - a driver's map, alarms, ... - to copy it into a spreadsheet or paste it from
  one (tabs or commas, columns named in any order); the tags it names that are missing can be made from `dtype`.
- Designer: a widget dropped onto a panel goes into it, dragged out of it goes back to the screen, where it is seen (the panel is
  lit while dragging; Alt: only move). Before, it only lay on top of the panel and stayed behind when the panel moved.
- Designer: a number field with something that is not a number (the browser calls it empty) cleared the value - a widget's X
  jumped to 0; it is left as it was, with a note. A negative width or height is not taken either.
- Designer: after "+ Add a tag" the new tag's name is selected, ready to be typed over; after "+ Add" a driver, its first field
  (the address of the device). The "+" of the screen tabs makes a new screen (it only opened one there was); the screens without a tab
  are in the list beside it.
- Designer: a double-click on a label, button or check box edits its text on the canvas (Enter keeps, Esc leaves, one undo step).
- Designer: the borders of the side panels can be dragged (kept on this PC, double-click = default); a fitted screen fits again when
  the room changes; in a narrow window the toolbar stays one row and the centre tabs fit.
- Designer: in a narrow window (a laptop) the side panels are narrower and the palette is one column, so the canvas keeps its room (at
  1024 px the demo was shown at 30 %, now 55 %); a click on a problem scrolls its widget into view.
- Designer: the on-screen keyboard is faint on the canvas and lets the mouse through, unless it is selected (on the device it shows only
  while text is typed; it hid half of a screen here); the alarm list and banner previews show the text of an `"@ID"`, not the ID.
- Designer: resize handles on all corners and sides, on a layer above the screen and the same size at any zoom (a panel's rounded,
  clipped edge cut the one handle there was mostly away); a widget from the palette goes into the middle of the view instead of the top
  left corner; Ctrl + / - / 0 zoom the canvas while a screen is edited; the edge of the screen is a solid line.
- Designer: the screen sits in the middle of the view, with room around it for what reaches outside; Ctrl + mouse wheel over the canvas
  zooms the canvas around the pointer (not the whole window); "Fit" includes what is outside.
- Designer: a widget that reaches outside the screen stays visible on the canvas, dimmed, and can be grabbed (it disappeared behind the
  edge before); the problem list names it, because the device cuts it off and lets the screen scroll.
- Designer: "Convert to a light theme…" / "to a dark theme…" (Project tab > Theme) - every colour written on the screens turned over in
  lightness with its hue kept, accents kept, dark text added to buttons whose background became light (#187).
- The names of the user levels can be `"@ID"` of `texts` and follow the language shown (`sys.user.level_name`, the login and Users screens).
- `recipes.messages`: the texts of `sys.recipe.status` in the project's language, or as `"@ID"` of `texts`. `--check` names an unknown key and
  an `"@ID"` that is not in `texts`, here and in the level names.

**Fixed**

- `--check` called a `goto` to a page of the system settings (`"__system"`, `"__system_driver_plc"`) an unknown screen; the test
  projects of 0.2.1 showed it. A driver's page is checked against the drivers of the project.

## 0.2.1 - 2026-11-29

The programs are the same as in 0.2.0. What comes with them changed: test projects for trying the drivers with a real PLC, and
smaller packages.

**Added**

- `docs/plc-testing.md` and `projects/plc_check/` (s7, enip, slmp, fins): how to try a driver with a real PLC safely - a test project per
  driver that only reads, except in a test area the tester creates - and an issue form to report it. Made with `tools/gen_plc_check.py`.
  The address of the PLC is set on the screen (button "Set the PLC address"); until then the project connects to nothing.

**Changed**

- The packages leave out the demo videos of the READMEs (7.8 MB): 0.2.0 was twice the size of 0.1.1 because of them.

## 0.2.0 - 2026-11-29

For China and North America: Simplified Chinese on the device, and a driver for EtherNet/IP (Rockwell Logix, Omron NJ / NX).
The alarm list gets an equipment column and the project's colours.

**Changed**

- `trend`: a legend that does not fit next to the buttons now goes on a row of its own, so the chart above it is about 30 px lower
  where that happens. `"legend": false` keeps the old height (and shows no legend).
- `alarm_list`: the columns line up from row to row (each is as wide as its widest cell), so the message column may start a little
  further right than before.

**Added**

- **Simplified Chinese** for the system settings screens, the login screen and the keyboard's keys (`"system_language": "zh"`, or a
  project whose language is `zh`). The translation has not been read by a native speaker yet.
- A font for Simplified Chinese comes with the designer (Noto Sans SC, the hanzi of GB 2312, 1.7 MB).
- `README.zh-CN.md`: an overview in Simplified Chinese (also in the packages), with the video in Chinese.
- `trend`: a name for each line in the legend (`"tags": [{ "tag": "p", "label": "Pressure" }]`), and `"legend": false`.
- Alarms (#130): `equipment` of an alarm and an `equipment` column in `alarm_list`; `colors` of `alarm_list` / `alarm_banner` (per severity,
  the text, the cleared and the history rows); `labels` `"severity.<name>"` translates the severity words. The columns of the list line up.
- Driver **`enip`** (EtherNet/IP, CIP explicit messages): tags of a Rockwell ControlLogix / CompactLogix or an Omron NJ / NX by
  name, as in Studio 5000 (`Tank_Level`, `Program:Main.Count`, `Line.Speed`, `Values[3]`, a bit `Flags.5`). The type is the PLC's:
  BOOL, SINT .. LINT, USINT .. ULINT, REAL, LREAL, the STRING of Logix (and, read only, the strings of Omron); many tags in one
  Multiple Service Packet, the route to the CPU (`"path": "1,0"`, or none), `write_ranges` by tag name, the Addresses page.
  **Tested against a fake PLC and against cpppo's simulator; not yet against a real controller.**
- `projects/bottling`: a screen an AI made from one request, with the picture and notes of every round (`renders/`), and the video of it
  at the top of the README.

**Fixed**

- `trend`: a legend that did not fit next to the buttons was cut off (at the documented smallest width of 400, even a short tag name). It goes on a
  row of its own now.
- `chart`: `min`, `max` and the values were drawn as whole numbers - 3.2 on a 0 to 6 axis was drawn at 3. Decimals are drawn as they are now.
- The tests on Linux: a write to a socket the other end had closed ended the test program (SIGPIPE). The runtime was not affected
  (it ignores SIGPIPE); its TCP link now also sends without it.

## 0.1.1 - 2026-11-28

For users in Europe: a driver for Siemens S7, German on the device, accented letters, and dates and numbers written the local way.
One fix that matters for safety (first item).

**Security**

- **FINS and SLMP: a `"write_ranges"` without a valid range let every write through.** `write_ranges` limits what the HMI may write
  to the PLC. With a list that named no valid range - a typing mistake in every entry, or an empty list - the log said "nothing can
  be written", and everything was written. Now such a list allows nothing, as it says. If you use `write_ranges`, run
  `hml_runtime <project.json> --check` and look at the log once: a project that relied on the mistake stops writing.

**Changed**

- See above: a project whose `write_ranges` has no valid entry no longer writes to the PLC.
- The "Apply" button in the head of the system screens is as wide as its word; "Refresh" on the USB page is a sign.

**Added**

- Driver **`s7`**: Siemens S7-300 / 400 / 1200 / 1500 over S7comm (ISO-on-TCP, port 102). Addresses as in TIA Portal
  (`DB1.DBW4`, `M0.0`, `IW2`, `QB0`; the German `E` / `A` too), bool / 8 / 16 / 32-bit integers / float / STRING, `write_ranges`,
  the Addresses page. S7-1200 / 1500 need "PUT/GET communication" permitted in the CPU.
  **Checked against a simulated PLC and against the Snap7 server, not yet against a real Siemens PLC.**
- **German** for the system settings screens, the login screen and the keys of the on-screen keyboard (`"system_language": "de"`, or
  a project whose language is `de`), with a font that has ä ö ü ß. The translation has not been read by a native speaker yet.
- The on-screen keyboard has a key "äé" for the letters with accents of Western Europe (ä ö ü ß é è ñ ç å ø …, capitals, €), when
  the font of the project has them.
- `"locale": { "date": "dmy" | "mdy", "decimal": "," }` in `project.json`: how dates and decimal numbers are written on the
  screen and typed (28.11.2026, 12,5). What is stored and exported keeps one form. In the designer: Project tab > "Dates and numbers".
- Every package of a release has an attestation of where it was built (`gh attestation verify <file> --repo bamchoh/tsukuraku`).
- The Windows programs carry their product name and version (Properties > Details).
- `CHANGELOG.md` and `docs/` (the quick start) are in the packages.

**Known limits**

- As 0.1.0: the programs are not signed; no driver for EtherNet/IP.
- With `locale`: the rollers of `datetime_input` stay in the order year, month, day; there is no 12-hour clock.
- The keyboard cannot type the letters of Central and Eastern Europe, Cyrillic or Greek.

## 0.1.0 - 2026-11-28

The first public version. Tsukuraku is work in progress (0.x): it works, and it still changes.

**What it is**

- **Designer** (Windows): screens, tags, drivers, scripts, logs, users, recipes and texts of a project; preview and run with the
  real runtime; a problem list; deploy to a device.
- **Runtime**: Windows, Linux x64 and Raspberry Pi (aarch64, framebuffer). The same project runs on all of them.
- **An AI makes the screens**: a project is text, the runtime checks it (`--check`) and draws it to a picture (`--render`), and the
  skill (`skills/hml-screens`, English) tells an assistant how. The designer's **AI** button hands it over.
- **Drivers**: Modbus TCP / RTU / ASCII, SLMP (Mitsubishi MELSEC), FINS (OMRON), OPC UA client and server, MQTT; a simulation.
- **Widgets**: labels, buttons, switches, sliders, meters, charts (trend, bar, XY), tables, alarm list and summary, recipe table,
  log view, date and time input, images, popups, templates, animations.
- **On the device**: alarms, data log, operation log, system log (SQLite, CSV export), recipes, schedules, sound, mail, log upload,
  data transfer between PLCs, Lua scripts, users with levels and PINs, several languages, a screen saver, remote view (VNC).
- **System settings on the device** (hold the top left corner): network, display, users, drivers, tags, addresses of a PLC,
  deploy, update from a USB memory. In English or Japanese, dark or light after the project.
- **Deploy**: over SSH, or directly over TLS with fingerprints on both sides and a question on the device's screen
  (also for a new runtime). `--capabilities` says what a project may do before it is run.
- **Fonts** for Japanese and for the languages of Europe come with the designer.

**Security**

Three problems were found in a review and fixed before this first release; no released version has them. They are published as
advisories for those who built from source before 2026-11-26 (commit 62296eb):

- The designer read and wrote files outside the project through paths in `screens` of a project made by somebody else.
- A project could open remote access (VNC) to the device on the network with a password known to its author.
- A Lua script could use up the memory of the device.

**Known limits**

- The programs are not signed: Windows warns when the designer is started for the first time.
- The system screens and the designer are in English and Japanese only.
- No drivers yet for Siemens S7 and EtherNet/IP.
