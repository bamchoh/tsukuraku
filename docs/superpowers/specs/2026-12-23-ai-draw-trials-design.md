# Measuring how well an AI draws screens, and raising it - design

Date: 2026-12-23. Status: approach and design approved by the user (2026-12-23, "left to you").

## Why

"An AI draws the HMI" is the lead claim, and it rests on single runs (`projects/bottling`, `tests/ai_trials/`): each
request was tried once, and what was fixed afterwards was not measured again. We do not know which failures repeat.

## Goals

- The same request, given to fresh AIs that have only the skill and the runtime, scored the same way before and after a change.
- Failures that repeat are fixed at their source: the skill, the advice of `--check`, or a default look.
- A change that does not make the result better is taken back.

## Non-goals

New widgets, new drivers, a benchmark in CI, comparing models of different makers.

## Approaches

- **A. Fresh agents, a fixed request, a list of requirements written beforehand, scored by hand and by `--check`** (chosen):
  finds what a machine cannot see. Costs tokens for each run.
- B. Read the skill and tidy it by judgement: cheap, but no proof that anything became better.
- C. Automatic scoring only (`--check --usability`): repeatable, but blind to a wrong meaning or an ugly picture.

## The trial

- Stage 1 (this plan): two requests, two fresh runs of each, so that chance and a repeated failure can be told apart.
  - **oven35**: an empty 480x320 project, a customer's words in Japanese, gloves. The README says 480x320 was never tried.
  - **factory-add**: a new screen in the existing `projects/factory`, in English: does it match the project and leave the rest alone?
- Each run has its own folder outside the repository: the skill, fonts, icons, the project, and a wrapper round
  `hml_runtime` that logs every call and its output. The agent is not told that it is a trial.
- Recorded: calls and render rounds, problems of the first and the last `--check --usability`, requirements met (list
  written before the runs), files changed that should not be, faults seen in the pictures.
- **The user decides after stage 1** whether to go on (fixes and runs again; then about three more requests; pictures for #813).

## Limits

One model family, few runs: the numbers show large differences only. The report says so.
