# A whole HMI (a machine, a line, a specification)

Use this when the request is for the HMI of a machine or a line - several screens that work together - and not for one screen:
"make the HMI for this filling line", a specification document, a list of signals, an empty project with a description of the plant.
The steps of `SKILL.md` still apply (tags, rules for screens, checking, reporting); this file adds what comes before and after them.

The danger in a whole HMI is not a key written wrong (`--check` finds those). It is a screen that looks right and does the wrong
thing: a start button that writes nothing, a fault that no alarm watches, a machine one screen shows and another forgets.
So first write down what the HMI must do, have it confirmed, and at the end prove each line of it with the check and a scenario.

## 1. Write the list of what the HMI does

Before writing any file, write the list **in your answer** (not in a file). Five parts:

```
Equipment     id        name             running            fault                      other values
              filler    Filler           filler_run         filler_fault               speed (bottles/min)
              capper    Capper           capper_run         capper_fault, capper_jam   -

Operations    where         what the operator does           what happens                            who / confirm
              main          Start line                       line_start = true (PLC starts both)     operator, no
              main          Stop line                        line_stop = true                        operator, confirm popup
              filler        Fill volume 250-1000 ml          fill_ml written                         maintenance (level 2)

Alarms        name            when                          severity   machine
              filler_fault    filler_fault is true          critical   Filler
              capper_jam      capper_jam is true            warning    Capper
              tank_low        tank_level < 10 %             warning    Filler

Screens       name      shows                                     reached from
              main      both machines (running, fault), counts    start screen; Home on every screen
              filler    filler values, fill volume                main (tap the filler)
              alarms    alarm list with acknowledge               the alarm banner, the menu

Open questions
  - Is Start a pulse (true then false) or held while pressed?  (asked, not guessed)
  - Where does tank_level come from - a PLC address?         (the tag is made; it stays at init until the user says)
```

- **From a specification**: take every line from it, and mark what you added yourself (`(added)`) - a Home button, a confirmation
  the specification does not ask for. What the specification does not say goes to "Open questions", not into the list.
- **From a request only** (no specification): the list takes its place. Write what a machine of that kind usually needs
  (a fault per machine, an alarm per fault, a way back from every screen), each marked `(added)`, so the user sees what was assumed.
- One tag per thing, the same tag on every screen that shows it. Use the tags the project has; a new one is named in the list.
- Addresses and drivers stay out of the list, as in `SKILL.md` (connection is the user's, `reference/drivers-guide.md` when asked).

## 2. Have the list confirmed

**Stop and ask the user to check the list** - also when it came from a specification (a specification is read, and reading can be wrong).
Write nothing into the project before the answer. Ask the open questions in the same message, the most important first,
and end your answer there (an agent that reports to someone else: the list and the questions are the report; go on when the answer comes).

- When the user changes the list, write it again in full (the list is what step 4 tests).
- When the user says "just make it" or cannot answer a question: make it with what is in the list, and keep every assumption
  in the report (step 5). Do not stop again for the details of the look.

## 3. Make it

As in `SKILL.md`: tags, screens, `texts`, the font. Then, in `project.json`:

- `alarms`: one item per line of "Alarms" (`reference/project-features.md`, "Alarms"). Put the machine's `name` into the item's `equipment`.
- `equipment`: one entry per line of "Equipment", with its `running` and `fault` tags and the `screens` that show it
  (`reference/project-features.md`, "The equipment of a project"). This is what lets the check find a machine a screen forgot.
  Something that does not run (a tank, a sensor) has no `running`: write only its other roles (`"level": "raw_level"`) and no `screens`.
- Give a `"name"` to every widget that a line of "Operations" or "Screens" is done with (the buttons, the inputs, the navigation):
  the scenarios press them by that name. Letters, digits and `_`; no two widgets shown at once (the screen, its template,
  an open popup) have the same name.

## 4. Prove the list

**Run `--check`** (SKILL.md, "How to check"). No problem lines. Then read every `advice:` line against the list - in a whole HMI each
one is usually a line of the list that did not get made:

| Advice | Usually means |
| --- | --- |
| a button that does nothing when pressed | an operation without its action |
| a tag that is shown and that nothing gives a value | a value whose source is an open question (keep it in the report), or a forgotten `simulation` item |
| a screen that nothing opens | a line of "Screens" without its "reached from" |
| a tag of a machine no screen shows | an equipment value the screens forgot |
| a screen of `screens` that does not show the `running` tag | that screen forgot the machine |
| a `fault` tag no alarm watches | a fault without its line in "Alarms" |

An advice that is right as it is (a value the user will connect later): leave it and say so in the report.

**Write scenarios from the list** in the project's `tests/` (SKILL.md, "When you want to check what an operation does"). At least:

- one scenario per line of "Operations": go to its screen, `press` the widget, `expect` the tag it writes (or the popup that confirms,
  then the press in the popup, then the tag);
- one per line of "Alarms": `set` the tag to the condition, `expect` the alarm `active` (`within_ms` when it has a `delay_ms`),
  `set` it back, `expect` it not `active` (`active` is the condition; an alarm waiting for its acknowledgement is not active);
- one that walks "Screens": each `press` of the navigation, then `expect` the `screen`.

Name a file after what it proves (`tests/start_stop.json`, `tests/alarms.json`, `tests/navigation.json`) and run each with `--test`.
A `FAIL` is a finding: fix the project when the project is wrong. When the scenario follows the list and the project follows it too
but they disagree with each other, the list was not clear - ask, do not choose. Never change a scenario only to make it pass.
In a scenario nobody is logged in: a press on a widget with a `level` is refused, and a `goto` to a screen with a `level` opens
the login screen (`{ "expect": { "screen": "__login" } }` proves that the screen is guarded). Say in the report which operations
need a level and are therefore not proven by a scenario (do not remove the `level` to make them pass); typing into an input is not
a scenario step either.
A command that is true only while the button is held cannot be seen during the press (`expect` comes after it): the scenario
proves that the button can be pressed and that the tag is false again after it. Say so for each such line.

## 5. Report

Besides what `SKILL.md` asks for:

- the list again, each line with where it was made (screen and widget, tag, alarm) and the scenario that proves it
  (`main / start_btn -> line_start, tests/start_stop.json ok`). A line not proven says why;
- the open questions still open and the assumptions taken for them;
- the `advice:` lines left as they are, and why;
- how to run the scenarios again (`hml_runtime project.json --test tests/<file>.json`): they stay in the project for the next change.
