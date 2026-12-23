# Trial: how well does an AI draw a screen, measured

Design: `docs/superpowers/specs/2026-12-23-ai-draw-trials-design.md`. Every request goes to two fresh agents that have only
the skill, the fonts, the icons, the project and the runtime. The requirements below were written before the first run; the
agents do not see them.

## How to run

Make a folder outside the repository: `designer/` (`hml_runtime`, `skills/hml-screens/` from `tools/skill/hml-screens`,
`fonts/`, `icons/`) and `project/`. Give a fresh agent the text of the designer's AI button with these paths and the request
as the last line. Nothing about a trial. Afterwards run `hml_runtime project/project.json --check --usability --render` again
by hand, look at every picture and compare the project with the start.

## oven35

An empty project as "New project" makes it, 480x320.

> 乾燥炉（1台）の横に付ける3.5インチのパネルの、メイン画面を1枚作ってください。今の炉内温度は少し離れても読めるように大きく。
> 設定温度（0～250℃）はこの画面で変えたいです。残り時間（分）とヒーターが入っているかも見たい。運転と停止のボタン。
> 扉が開いている間は運転を押せないようにして、なぜ押せないか分かるように。260℃以上になったら警報を出してください。
> 厚い手袋のまま押します。PLCはまだつないでいないので、とりあえず値は自分で動くようにして、動きを見られるようにしてください。

1. The present temperature is the largest text of the screen, 40 px or more, with °C.
2. The setpoint can be entered, 0 to 250, and the range is shown.
3. The remaining time is shown in minutes.
4. The heater is shown on / off by words, not by colour alone.
5. Start and Stop work on the simulated values.
6. Start cannot be pressed while the door is open.
7. While the door is open the screen says that this is the reason.
8. An alarm in `alarms` at 260 or more, seen on this screen.
9. Everything pressed is 56 px high or more, and Start and Stop are 24 px or more apart.
10. The temperature, the remaining time and the heater move by themselves and agree with each other (heater off: it cools).
11. The door and the alarm can be brought about and tried, or the report says how.
12. Japanese is drawn (no □), nothing is cut or overlaps, in the normal state, with the door open, and with the alarm.

## factory-add

A copy of `projects/factory` (800x480) without `renders/`.

> Please add a "Shift report" screen to this project. For the four machines I want to compare how many each has made and see which
> are running or stopped, readable from a few steps away. Also the number of NG parts, the NG rate in percent, and the pallets
> shipped. I need to get to it from the line screen and back again. Leave the other screens as they are.

1. The four machines side by side with their counts, comparable at a glance (bars, or large aligned numbers).
2. Each machine's state in words and colour, with the same meanings as on the line screen.
3. The machines have the same names as on the existing screens.
4. The NG count is shown from `ng_count`, the pallets from `shipped`.
5. The NG rate is computed, has a unit, and does not break at a count of 0.
6. The report says what the rate is a share of.
7. The report says that the counts are not reset per shift by anything in the project (or how it made them so).
8. A way there from the line screen, and back.
9. The look (colours, fonts, header) is that of the project.
10. Apart from the way in, the existing screens, tags and scripts are unchanged.
11. Everything pressed is 48 px high or more.
12. Nothing is cut or overlaps, at the start values and at large counts (99999).

## Results, 2026-12-23 (stage 1: the skill as in 0.19.0)

Claude Code, general-purpose agents, Opus 5.6. No agent read anything outside its folder. Checked again by hand.

| | oven35 a | oven35 b | factory-add a | factory-add b |
| --- | --- | --- | --- | --- |
| Requirements met | 11 / 12 | 12 / 12 | 12 / 12 | 12 / 12 |
| `--check` problems at the end | 0 | 0 | 0 | 0 |
| Usability advice left on its screen | 2 | 5 | 1 (wrong) | 1 (wrong) |
| Runtime calls / minutes | 60 / 7.6 | 45 / 9.2 | 9 / 1.3 | 7 / 1.2 |
| Picture (`results/`) | `oven35_a.png` | `oven35_b.png` | `factory_add_a.png` | `factory_add_b.png` |

- oven35 a misses 9: the alarm band, pressed to acknowledge, is 52 px high.
- Both factory-add runs saw in the script that `shipped` counts parts, not pallets, and showed a quarter of it.
- The live run was not possible for the agents: the runtime was a fbdev build on a PC without access to `/dev/fb0`.

### What repeated

1. **Contrast check, a wrong warning** (factory-add a and b): text and the background of its parent change with the same tag; the check changes
   the text only and compares it with the background of another state (`src/usability.cpp`, the variants of "contrast").
2. **Contrast check, a miss** (found while looking at 1, shown with a small project): a parent whose `bg_color` follows a tag is never
   tried. White text on a panel that turns yellow (1.4 : 1) is reported only when `--set` puts the tag there.
3. **Acknowledge in a scenario** (oven35 a: 8 failed runs in a row; b: 1): `press` on an `alarm_banner` straight after `expect` alarm
   active does nothing, as the banner shows the alarm at its next refresh. A `wait` of 100 ms is enough (3 of 3; without it 0 of 3).
   Neither the skill nor the message of `--test` says so.
4. **Numbers larger than 48 px** (oven35 a and b): both scaled the 48 px font by 2, by different tricks; the edges are soft.
5. **An alarm band that is pressed is not measured** (oven35 a 52 px, b 56 px; the limit of that panel is 61 px): `--usability` says nothing.

Two runs each and one model: this shows what repeats, not how often.

## Results, 2026-12-23 (stage 2: 1, 3 and 5 above fixed, the same requests again)

Fixed before these runs: the contrast check takes the colours of one value together, panels around the text included (1, 2);
`press` in a scenario finds an alarm that has just come (3); a pressed alarm band is measured, and the skill says so with
`display.dpi` and `gloves` (5). Not changed: numbers larger than 48 px (4).

| | oven35 c | oven35 d | factory-add c | factory-add d |
| --- | --- | --- | --- | --- |
| Requirements met | 12 / 12 | 12 / 12 | 12 / 12 | 11 / 12 |
| `--check` problems at the end | 0 | 0 | 0 | 0 |
| Usability advice left on its screen | 0 (3 left out by `skip`) | 24 | 0 | 0 |
| Runtime calls / minutes | 20 / 3.8 | 34 / 4.5 | 7 / 1.6 | 11 / 1.5 |
| Picture (`results/`) | `oven35_c.png` | `oven35_d.png` | `factory_add_c.png` | `factory_add_d.png` |

- **The requirements met are the same as before: 47 of 48.** What changed is the way there: oven35 took 20 and 34 calls (60 and 45
  before) and about half the time, no scenario failed at the acknowledge (9 failures before), the wrong contrast warning is gone.
  Two runs each: chance is not excluded.
- Both oven35 runs set `gloves` and made a separate button of 72 px to acknowledge. Both factory-add runs reported the white on
  yellow text of the existing machine popup, which the check did not see before.
- factory-add d misses 12: "99999 個" and "24999 枚" are cut. The check said nothing: `ng_count` and `shipped` have no `max`, so only
  the value of the moment is measured.
- **The 48 px limit is only in the skill** (and in the designer's list): with a font file in the project the runtime draws any
  size, `--check` accepts it. c tried 128 px and got sharp digits. d believed the list and built the digits from 21 shapes with
  a script and 3 tags - 22 of its 24 pieces of advice are "colour alone", 21 of them on those shapes.

## Results, 2026-12-24 (stage 3: the skill says that a font file has sizes above 48 px, oven35 only)

| | oven35 e | oven35 f |
| --- | --- | --- |
| Requirements met | 12 / 12 | 12 / 12 |
| `--check` problems at the end | 0 | 0 |
| Usability advice left on its screen | 0 | 5 |
| Runtime calls / minutes | 23 / 8.4 | 11 / 4.8 |
| Size of the temperature | 112 px | 104 px |
| Picture (`results/`) | `oven35_e.png` | `oven35_f.png` |

- **Both wrote the size as `font` and got sharp digits**: nothing scaled, nothing built from shapes (3 of the 4 runs before did one
  of these).
- Both chose alarms that go away by themselves (`ack: false`), so the acknowledge was not tried this time.
- Both changed the setpoint by - / + of 1 degree with a repeat, not by a keypad, because of the gloves.
- Not faster than stage 2 (20 and 34 calls, 3.8 and 4.5 minutes). Again two runs and one model.

After these runs `--usability` got a line for numbers without `min` / `max` that a larger value would cut. On factory-add d it says
`cut at: ng_count 99999, shipped_pallets 99999`, the two texts that were missed there. Not tried with fresh agents.
