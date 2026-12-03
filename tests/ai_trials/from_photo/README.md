# Trial: a screen from a photo of an old HMI (#364)

Can an AI that knows nothing but the skill (`tools/skill/hml-screens`) make a Tsukuraku screen from a picture of the HMI
in use today? Three pictures, each given to a fresh agent (Claude Code, general-purpose, 2026-12-03) with the text of the
designer's AI button and one sentence of request, on an empty 800x480 project as "New project" makes it:

| Picture | Request | Result (`results/`) |
| --- | --- | --- |
| `hmi_front.png` - a clean 640x480 screenshot of a made-up pump station HMI | "the same screen as the main screen" | `front_main.png` |
| `hmi_photo.jpg` - the same screen as a phone photo: tilted, a ceiling light reflected, soft | "taken with a phone, a little tilted, a reflection" | `photo_main.png` |
| `sketch.png` - a mixer screen drawn by hand on squared paper, with notes in red ("← 大きく!", "赤", "押すとレシピの画面へ") | "this is a sketch, make it the main screen" | `sketch_main.png` |

The pictures are made by `make_photos.py` (Pillow) - no real product, and not yet a photo of a real machine.

What came out (all three: `--check` no problems, checked again by hand):

- Every element of the picture in the same area, with the same words, units, ranges and colour meanings; the old look
  (grey bevels, green-on-black digits) not copied, the project's dark theme used; 640x480 widened to 800x480 by areas.
- Lamps of three states as one int tag (0 / 1 / 2) with colour and word; the tank as a vertical `bar`; the setpoint as an input
  with its range; the alarm line as `alarm_banner`; date and time from `sys.datetime`.
- The navigation buttons made, the screens they name as empty placeholders ("send a photo of each"), the current one marked.
- The sketch's notes followed as instructions (temperature 48 px, the stop button red, the recipe button goes to a placeholder
  recipe screen), not shown as text.
- Nothing invented that the picture does not show: `drivers` untouched, each report ends with a table "where does the value
  come from? / what does the button really do (momentary, confirmation, level)?".
- Differences said in the report: the date format of the runtime, the colours of the alarm banner.

Seen and put into the guide afterwards: both photo agents added the one alarm the picture shows to `alarms` (with a bool tag
of its own), which `from-photo.md` now allows for exactly that alarm.

Run again after changing the skill: copy each picture next to an empty project and give a fresh agent the same request.
