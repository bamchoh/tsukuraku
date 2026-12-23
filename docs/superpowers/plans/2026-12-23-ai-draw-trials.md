# AI drawing trials, stage 1 - Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** Two requests, two fresh runs each, scored; a list of the failures that repeat.

**Architecture:** One folder per run in the scratchpad (skill, runtime wrapper, project). Requests, requirements and results are kept in `tests/ai_trials/draw/`.

**Tech Stack:** `hml_runtime --check --usability --render`, fresh general-purpose agents.

**Spec:** `docs/superpowers/specs/2026-12-23-ai-draw-trials-design.md`

## Global Constraints

- The requirements are written and committed before the first run, and not changed after it.
- An agent sees only its own folder; it is not told of the requirements.
- No change to the skill or to the sources in this stage. Stop after the report: the user decides.

## Review Focus

- An agent reads the repository, not its folder: its report lists what it read; such a run is thrown away.
- The wrapper changes what the runtime says or its exit code: compare both with a direct call.
- The project is not clean before the run: `--check --usability` of the start is recorded and taken off the score.

### Task 1: Requests, requirements, folders
- [ ] Write `tests/ai_trials/draw/README.md` (how to run, requests, requirements) and commit it.
- [ ] Build the runtime; `ctest --test-dir build-fbdev -L small` passes.
- [ ] Make the four folders; the wrapper gives the same output and exit code as the runtime.

### Task 2: Runs
- [ ] Start the four agents with the text of the designer's AI button and the request.
- [ ] Score each against the list: run the check again by hand, look at every picture, diff against the start.

### Task 3: Report
- [ ] Add the scores, the pictures of the final screens and the repeated failures to the README of the trial; commit.
- [ ] Update `HANDOFF.md`; report to the user and ask whether to go on.
