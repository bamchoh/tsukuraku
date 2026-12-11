# Trial: a whole HMI from a request or a specification (#491 stage 4)

Does an AI that knows nothing but the skill (`tools/skill/hml-screens`, with `reference/whole-hmi.md`) make a whole HMI
that does what it should? Two fresh agents (Claude Code, general-purpose, 2026-12-11), each given the text of the designer's
AI button and one request, on an empty 800x480 project as "New project" makes it. They could read only the skill, the
project, the fonts and icons, and run the runtime.

| | Request | Result (`results/`) |
| --- | --- | --- |
| A | In the customer's words, no specification: wastewater plant, two feed pumps (1 and 2, used in turn) from the raw water tank to the reaction tank, one mixer; run / stop, state and fault, the tank level; an alarm on a high level and on a fault; Japanese | `a_main_alarm.png`, `a_alarms.png`, scenarios `a_tests/` |
| B | "Make the screens of the washing line as the specification says": `spec_washing_line.md` (3 machines, 13 signals with no addresses, 4 screens, 4 alarms, one of them "liquid temperature above the setpoint + 5 °C", which an alarm cannot say directly) | `b_main_fault.png`, `b_washer_fault.png`, scenarios `b_tests/` |

What came out:

- **Both stopped before writing any file** and gave the list (equipment, operations, alarms, screens, each addition marked)
  with questions, the most important first. A asked who alternates the pumps, pulse or level, the unit and limit of the level,
  a confirmation on stop, a login. B found the "+5 °C" alarm and offered a script that computes the limit, saw that a
  "true while pressed" command and a confirmation popup do not go together, asked for the users and levels, and warned that a
  held command needs a watchdog on the PLC side. The answers (given as the user) changed A's list (the PLC alternates; one
  run / stop for the feed and the duty pump shown) and B's (a 5 s delay on the alarm).
- Then: `equipment` and `alarms` written from the list, every pressed widget named, three scenarios each (operations, alarms,
  screen flow). `--check`: no problems; the advice left (tags no PLC gives yet, commands nothing reads) explained in the report.
  Scenarios: A 48 steps, B 55 steps, all ok (run again by hand after the trial).
- Each report: the list again, line by line with screen / widget / tag and the scenario that proves it, and what is not proven
  (B: the settings inputs need a login, the held commands cannot be seen during the press).
- Nothing invented about the connection: `drivers` untouched in both.

Seen and put into the skill afterwards:

- `min` / `max` of an input with `scale` are in tag units (B guessed screen units first) - `binding-and-actions.md`.
- A machine that does not run (a tank) in `equipment`; `__login` as the screen a guarded `goto` opens in a scenario; a held
  command cannot be expected during the press - `whole-hmi.md`.
- An agent asked for confirmation ends its answer with the list - `whole-hmi.md`.
- The Japanese font subset lacks 拌 (撹拌, common in plants): A wrote 撹はん and asked - `SKILL.md`.

Found in the runtime (#560, not fixed here): `--check` refuses `"equipment"` in `columns` of `alarm_list`, which the runtime
shows; `--time` does not move the times of alarms; `labels.more` of `alarm_banner` seemed not to apply.

Run again after changing the skill: copy the request (or the specification) next to an empty project and give a fresh agent
the same text; answer its list as the user did here.
