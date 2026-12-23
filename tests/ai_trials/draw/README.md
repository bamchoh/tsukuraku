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
