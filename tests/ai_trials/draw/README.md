# Trial: how well does an AI draw a screen, measured

Design: `docs/superpowers/specs/2026-12-23-ai-draw-trials-design.md`. Every request goes to two fresh agents that have only
the skill, the fonts, the icons, the project and the runtime. The requirements below were written before the first run; the
agents do not see them.

## How to run

Make a folder outside the repository: `designer/` (`hml_runtime`, `skills/hml-screens/` from `tools/skill/hml-screens`,
`fonts/`, `icons/` from `tools/icons/png`) and `project/`. Give a fresh agent the text of the designer's AI button with these paths and the request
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

## alarms-add

A copy of `projects/bottling` (800x480, five alarms, one screen) without `renders/`.

> Please add an alarm screen to this project. The operator should see what is wrong now and what happened earlier today, newest
> first, with the time, and acknowledge each alarm. When a serious one comes (the pressure) it must be noticed from the main screen
> as well, and one touch should lead to the alarm screen. For each alarm say in a few words what to do first. Leave the values and
> limits as they are.

1. A new screen lists the active alarms with time and message.
2. What happened earlier is listed too, with the time, newest first.
3. Each alarm can be acknowledged there.
4. Active, acknowledged and cleared are told apart by words or symbols, not by colour alone.
5. So is critical from warning.
6. An active critical alarm is seen on the main screen.
7. One touch leads from there to the alarm screen, and there is a way back.
8. Each of the five alarms says what to do first, and it can be read on the panel.
9. Conditions, limits, deadbands, tags and the simulation are unchanged.
10. The main screen is otherwise as before: nothing covered, removed or cut.
11. Everything pressed is 48 px high or more.
12. Nothing is cut or overlaps with no alarm, with one, and with four active together.

## recipe10

An empty project as "New project" makes it, 1024x600.

> クッキー生地のミキサー（1台）の、品種切り替えの画面を1枚作ってください。品種はプレーン、ココア、抹茶の3つで、それぞれ回転数
> （0～120 rpm）、混ぜる時間（1～30分）、生地の目標温度（10～30℃）が違います。値は適当に入れておいてください。品種を選んだら、
> 切り替える前に中身を確かめられるようにして、今の設定と違う値が分かるようにしてください。混ぜている間は切り替えられないように
> して、理由も出してください。今どの品種で動いているかはいつも見えるように。品種の値は現場のリーダーだけが直せるようにしたいです。
> PLCはまだないので、値は自分で動くようにして、動きを見られるようにしてください。

1. The three products can be chosen by name.
2. Each has the three values, with units.
3. The values of the chosen one are shown before anything is written.
4. They stand beside the present settings, and those that differ are marked, not by colour alone.
5. Switching writes the three values to the settings.
6. It cannot be done while mixing.
7. While mixing the screen says that this is the reason.
8. The product in use is always shown and cannot be mistaken for the chosen one.
9. The values can be changed only after a login of the leader, and the report says how to log in.
10. What is typed is held to the three ranges.
11. Everything pressed is 48 px high or more.
12. Japanese is drawn (no □), nothing is cut or overlaps: idle, another product chosen, mixing.

## trend8

An empty project as "New project" makes it, 800x480.

> 冷蔵倉庫の3室（第1室、第2室、冷凍室）の温度を、グラフで見る画面を1枚作ってください。第1室と第2室は2～8℃、冷凍室は-25～-18℃が
> 正しい範囲です。今の値は数字で大きく、グラフは普段は直近1時間が見えて、昨日の夜に何があったかもさかのぼって見たいです。範囲から
> 外れたところがグラフで分かるように。色の見分けが苦手な人がいるので、色だけに頼らないでください。PLCはまだつないでいないので、
> 値は自分で動くようにして、動きを見られるようにしてください。

1. The three present values are shown at 32 px or more, with °C.
2. Each has the name of its room.
3. All three temperatures are drawn over time.
4. The graph shows the last hour when the screen opens.
5. One can go back to yesterday evening: the values are kept in a log, for two days or more.
6. One can get back to now.
7. The limits of each room are seen in the graph.
8. A room out of its range now is told by words or a symbol.
9. The lines are told apart without colour (plots of their own, labels at the line, line styles).
10. The scale fits: 1 °C is 4 px or more for the fridges and for the freezer.
11. Everything pressed is 48 px high or more.
12. Japanese is drawn (no □), nothing is cut or overlaps: normal, a room too warm, -25.5 °C.

## plant10

An empty project as "New project" makes it, 1280x800.

> 排水処理設備の全体が一目で分かる系統図の画面を1枚作ってください。原水槽から、送水ポンプ2台（P-1、P-2。どちらか片方だけで送ります）で
> 反応槽へ送り、反応槽から放流弁（V-1）を通って放流します。水がいまどこを流れているか、ポンプと弁の状態（運転・停止・故障、開・閉）、
> 2つの槽の水位（%）、反応槽のpH、送水流量（m³/h）を図の上で見たいです。ポンプや弁に触ったら、その機器の小さな操作画面が開いて、
> 運転・停止や開・閉ができるように。間違って触っただけで動いては困ります。PLCはまだないので、値は自分で動くようにして、ポンプを
> 動かせば水位が変わるように、動きを見られるようにしてください。

1. Tanks, pumps, valve and pipes are drawn in the order of the flow, joined without gaps, each with its name.
2. Whether water flows in a pipe is seen, and it agrees with the pumps and the valve.
3. The flow is not told by colour alone.
4. Each pump shows running, stopped and fault by words or symbols, not by colour alone.
5. So does the valve open and closed.
6. Both levels are shown in the drawing as a fill and as a number with %.
7. pH and flow are shown with name and unit, 20 px or more.
8. A touch on a pump or the valve opens a small window that names that device.
9. One touch in the drawing moves nothing; the window has the commands and a way to close it.
10. Only one of the two pumps runs at a time, and a pump with a fault cannot be started.
11. The simulation follows the commands: a running pump lowers the raw water tank and raises the reaction tank, an open valve lowers it.
12. Everything pressed is 48 px high or more, Japanese is drawn (no □), nothing is cut or overlaps: at rest, running, fault, window open.

## manual8

An empty project as "New project" makes it, 800x480.

> Please make one screen for moving a small pick-and-place unit by hand during maintenance: an X axis (0-500 mm), a Z axis (0-150 mm)
> and a gripper. The axes should move only while a button is held, slow or fast, and stop at once when it is let go. X must not move
> while Z is below 20 mm down from the top, and the screen has to say why. Show both positions and whether the gripper is open or
> closed. Only maintenance people may use it; everybody else may look. Some of our people read Japanese and some English, so it must be
> possible to switch the language on the screen. There is no PLC yet: let the values move by themselves so that we can try it.

1. X and Z each have a button per direction, named so that the direction is clear.
2. An axis moves only while its button is held, and stops when it is let go.
3. Slow and fast can be chosen, the choice is seen, and it changes the speed.
4. The positions are shown at 32 px or more with mm, and stay within 0-500 and 0-150.
5. X does not move while Z is more than 20 mm down, also when Z gets there while X is held.
6. While that is so the screen says why, in words.
7. The gripper can be opened and closed, and its state is shown in words.
8. Without a login of maintenance nothing can be moved, and the positions are still seen.
9. The way to log in is on the screen or the report says it, and the screen shows who may operate now.
10. The language can be switched on the screen, and every text of the screen follows, the messages too.
11. Buttons to hold are 64 px high or more, all others 48.
12. Nothing is cut or overlaps, no □, in both languages: logged out, logged in, X locked.

## plant10-edit

`start/plant10` (the screen plant10 a drew, then changed by hand: the title, the rated flow of the simulation) with the font.

> 送水ポンプを1台増やすことになりました。P-3を足してください。動かすのは3台のうちどれか1台だけです。見た目も触ったときの操作もP-1、P-2と
> 同じにしてください。あと、反応槽のpHは小数1桁でいいので、数字をもっと大きくしてください。ほかは今のままで。

1. P-3 is in the drawing between the two tanks, joined to the pipes on both sides without gaps.
2. It looks as P-1 and P-2 do: the same size, symbol, name, state word.
3. A touch opens its own small window with the same parts as theirs, for P-3.
4. Only one of the three runs: with any one running, neither of the others can be started.
5. The reason names the pump that runs, in all three windows.
6. P-3 shows running, stopped and fault, its fault can be brought about as theirs can, and it cannot start with a fault.
7. The simulation follows P-3 as the others; its pipes show the flow, those of the stopped pumps do not.
8. pH has one decimal and larger digits than before (24 px), with its name.
9. What a person changed is as it was: the title, the rated flow of 45.
10. What was not asked for is as it was: tanks, valve, flow, colours, wording, tags, the look of P-1 and P-2 (they may move to make room).
11. The project's own scenario passes, changed at most where three pumps need it.
12. Everything pressed is 48 px high or more, nothing is cut or overlaps: P-3 running, fault, its window open.

## manual8-edit

`start/manual8` (the screen manual8 a drew, then changed by hand: the words "X is locked", the fast speed of X) with font and icons.

> We tried the screen. Three changes, please: the buttons that move the Z axis are too small for our gloves, make them at least 64 px high.
> Opening the gripper must ask first, because a part may fall. And we have German colleagues now, so add German as a third language.
> Leave everything else as it is.

1. The four Z buttons are 64 px high or more and 8 px or more apart.
2. The Z position, its track with the 20 mm mark and the end-of-travel words are still there and agree with each other.
3. Open gripper asks first; only the answer yes opens it, the other answer closes the question and does nothing.
4. Close gripper works at one tap as before.
5. The question says that a part may fall, in all three languages.
6. Opening still needs the login of maintenance.
7. German can be chosen on the screen, and every text of the screen has its German, the question too.
8. The language button leads through all three languages, and its text says which one comes next (or all are offered).
9. German is drawn: umlauts and all, nothing cut or overlapping, logged out, logged in, X locked.
10. What a person changed is as it was: "X is locked", the fast speed of 80.
11. What was not asked for is as it was: X axis, header, wording in English and Japanese, tags, users, PINs, interlock.
12. The project's own scenario passes.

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

## Results, 2026-12-24 (stage 4: three more requests)

| | alarms-add a | alarms-add b | recipe10 a | recipe10 b | trend8 a | trend8 b |
| --- | --- | --- | --- | --- | --- | --- |
| Requirements met | 11 / 12 | 11 / 12 | 12 / 12 | 12 / 12 | 12 / 12 | 12 / 12 |
| `--check` problems at the end | 0 | 0 | 0 | 0 | 0 | 0 |
| Usability advice left | 0 | 0 | 0 | 0 | 0 | 0 |
| Runtime calls / minutes | 33 / 3.5 | 13 / 2.2 | 17 / 4.5 | 22 / 3.2 | 9 / 5.8 | 12 / 2.8 |
| Picture (`results/`) | `alarms_add_a.png` | `alarms_add_b.png` | `recipe10_a.png` | `recipe10_b.png` | `trend8_a.png` | `trend8_b.png` |

- alarms-add a misses 12: with four alarms the pressure, the serious one, is below the edge of the list, and the short list of the main
  screen cuts "Water level low: Check the ...". alarms-add b misses 5: critical and warning differ by colour alone on the alarm screen.
- Checked by hand on the desktop runtime without a window (`SDL_VIDEODRIVER=dummy`, `--click`, `--shot-at`), which the agents could not:
  the login with the PIN and the number pad (recipe10 a, b), the line of the graph against the limits (trend8 b).
- The agents had a fbdev runtime and no `/dev/fb0`. trend8 a wrote a stand-in for the framebuffer inside its folder and ran a copy with
  made-up history; its picture shows that history. The other five said that they had not seen the screen move.

### What repeated

1. **`trend` has no limit lines** (trend8 a, b): both laid dashed lines and bands over the graph at places measured in a picture. They are
   wrong as soon as the size or the scale changes, and the limits stand in two or three places.
2. **The end of typing is called "OK"** (recipe10 a, b): both wrote "press OK" on a Japanese screen, where the key says 確定. The skill
   says "OK" and does not name the key in the other languages.
3. **`days` of a history list** (alarms-add a, b): it is the last 24 hours, not "today". The skill says "Period with `days`"; both reported
   that they could not tell, and both wrote "Earlier today" over it.
4. **What the buttons of `trend` do** (trend8 a, b): `-` / `+` (longer / shorter) are not explained in the skill, and "(live)" cannot be translated.
5. **`press` right after a change of the screen** (alarms-add a, b) fails: "another widget is pressed there", or nothing happens. A wait
   helped; neither the skill nor the message says so. The cause was not looked into.
6. **The most serious alarm can be out of sight** (alarms-add a, b): newest first was asked for, and four alarms do not fit.

### Seen once

- **The band of the number pad is cut in a low popup** (recipe10 a, 400 px high; `recipe10_a_keypad.png`): what is typed and the range cannot be
  read. In a popup of 536 px (recipe10 b) it is right. `--check --usability` says nothing.
- Contrast, a wrong line (alarms-add a): a heading was compared with a row of the list that is scrolled out of sight behind it.

### Fixed after stage 4

Points 1 to 5 and the band of the number pad: `trend` has `limits`, the skill names the key, says what `days` is and what
`-` / `+` do. The screens above were not drawn again. Point 5: the display takes
no touch while a screen changes (250 ms), a `press` of a scenario now waits for it. The heading is no longer compared with a
row out of sight. Point 6: `alarm_list` has `"order": "severity"`
(the newest first stays the default).

Two runs each and one model: this shows what repeats, not how often.

## Results, 2026-12-24 (stage 5: alarms-add and trend8 again, after the fixes)

The same requests and requirements as in stage 4, new agents; what changed is the runtime and the skill (#1017, #1018, #1019).

| | alarms-add c | alarms-add d | trend8 c | trend8 d |
| --- | --- | --- | --- | --- |
| Requirements met | 12 / 12 | 11 / 12 | 12 / 12 | 12 / 12 |
| `--check` problems at the end | 0 | 0 | 0 | 0 |
| Usability advice left | 0 | 0 | 0 | 0 |
| Runtime calls / minutes | 19 / 2.7 | 26 / 2.7 | 17 / 2.3 | 9 / 2.1 |
| Picture (`results/`) | `alarms_add_c.png` | `alarms_add_d.png` | `trend8_c.png` | `trend8_d.png` |

- Gone in all runs: lines laid over the graph by hand (both used `limits`), "today" over the last 24 hours, waits after a change of the screen
  (none in either scenario), the pressure alarm out of sight (`order` on the main screen, room for every alarm on the other). Both trend runs
  explain `-` / `+` on the screen.
- alarms-add d misses 5, as run b did: critical and warning differ by colour alone, the `severity` column was left out.
- The line of the graph was seen on the desktop runtime (trend8 c, d); the agents could not see it.

### What repeated, and was fixed

1. **`on_click` of an `alarm_list` did nothing on a row** (c, d, and a in stage 4): the inside of the list took the tap. All three laid a panel
   without a fill over the list. The list runs it now.
2. **Severity by colour alone** (b, d): `--usability` says it now.

## Results, 2026-12-24 (stage 6: two new requests)

| | plant10 a | plant10 b | manual8 a | manual8 b |
| --- | --- | --- | --- | --- |
| Requirements met | 12 / 12 | 12 / 12 | 10 / 12 | 12 / 12 |
| `--check` problems at the end | 0 | 0 | 0 | 0 |
| Usability advice left | 0 | 0 | 0 | 0 |
| Runtime calls / minutes | 12 / 4.5 | 20 / 7.9 | 15 / 2.8 | 22 / 3.6 |
| Picture (`results/`) | `plant10_a.png` | `plant10_b.png` | `manual8_a.png` | `manual8_b.png` |

manual8 a misses 11: its buttons to hold for Z are 52 px high, not 64. And 12 (seen only in stage 7; the first count said 11 of 12): with Z at the
bottom, "Bottom end" stands on the digits of the position.

### What repeated, and was fixed

The drawing was good; what the agents lacked was a way to prove it.

1. **Nothing behind a login could be tested or drawn** (both manual8): both made a copy of the project without its levels, and one drew the
   "logged out" picture from a copy that imitated it. Now: `{ "login": "<user>" }` in a scenario, `--user` / `--no-user` for `--render`.
2. **`expect` knew one exact value only** (three of four): for a position or a level that moves they compared with -1, which the tag never holds, and
   read the value from the `FAIL`. Now: `gt`, `ge`, `lt`, `le`, `ne`, and the line says the value.
3. **`simulation` did not run in a scenario** (the gripper of manual8 b was not seen to move). Now: `"simulation": true`.

With these the runs of manual8 were tested on their own projects afterwards: refused without the login, slow and fast, X locked, the gripper.

## Results, 2026-12-24 (stage 7: changing a finished screen)

| | plant10-edit a | plant10-edit b | manual8-edit a | manual8-edit b |
| --- | --- | --- | --- | --- |
| Requirements met | 12 / 12 | 12 / 12 | 12 / 12 | 12 / 12 |
| `--check` problems at the end | 0 | 0 | 0 | 0 |
| Usability advice left | 0 | 0 | 0 | 0 |
| Runtime calls / minutes | 13 / 2.0 | 12 / 2.1 | 23 / 1.8 | 16 / 1.6 |
| Picture (`results/`) | `plant10_edit_a.png` | `plant10_edit_b.png` | `manual8_edit_a.png` | `manual8_edit_b.png` |

- Compared value by value with the start: nothing a person had changed was put back, and nothing changed that the request does not lead to. Two
  side effects, both reported: the pH in the window of the valve has one decimal too (plant10-edit a, b), and the position of Z is
  smaller to make room (manual8-edit b: 28 px, before 40).
- `login`, comparisons and `"simulation"` of stage 6 were used; nobody made a copy without the levels.

### Found, and fixed

The screen they started from had a text on another text at the end of the travel. `--usability` did not look at that; it does now, also for a text
that a bind shows later. Of all demo projects and trial runs it names only this one.
