# Docs and commits

For `README.md`, `docs/` and commit messages.

## Writing

- Plain, short sentences in our own words. ASD-STE100 Simplified Technical English where it fits: simple words,
  active voice, one statement a sentence.
- Use the terms of [glossary.md](../glossary.md). A new term goes there in the same commit.

## Where things go

- **`docs/re/`**: what the game does. Every claim has its evidence and a confidence of `confirmed`, `likely` or
  `guess` (AGENTS.md, hard rule 4). Addresses and layouts live here, not in code.
- **`docs/design/`**: how our code is built to do it. One page per system or screen, matching the code.
- **A script command**: its paragraph is in `docs/re/script-commands/`, one file per hundred ids. Name it by that file
  ("script-commands/500-599.md, Command 568"). `tools/check.py` fails on "game-scripts.md, Command N" for a command
  whose paragraph moved there; `python3 tools/command_refs.py --fix` rewrites them.
- **`docs/open-items.md`**: what is known to be missing or different, with an `O` number. Code and docs point to it.
- **`docs/steering/`**: how we build things. See its [README](README.md).

## Pages in docs/re

Engine code is written from these pages, and a reader looks a fact up rather than reading the page through. Sample:
[options.md](../re/options.md).

**Shape**
- Open with one or two sentences: what the page covers, the ROM, the start state and the CPU mode. A section or row
  that differs says so.
- One fact a row. A table for layouts, constants, ids, addresses, timings, rules and cases; a numbered list for steps
  in order; a formula on a line of its own; at most three short sentences of explanation in a row.
- Split a table before a cell needs a second clause. Do not make a column that has the same value in every row: say
  it in one line above the table.
- Confidence and evidence are columns when rows differ, and one line above the table when they do not. The
  confidence word is in backticks, and its scope is exactly its row or its table.

**Words**
- Say each fact once, where a reader looks for it, and link to it from elsewhere.
- Name the subject and the unit: "frames after B", not "after". Hex for addresses, ids and words, as the game uses
  them; decimal for counts and frames.
- No story of how a fact was found and no filler ("note that", "it seems"). The evidence is the run, the tool or the
  file, and what it showed.
- Open points go in one short list at the end, or get an `O` number in [open-items.md](../open-items.md).

**Rewriting a page**
- Keep every fact, number, address, condition and exception, and each claim's confidence and evidence. A claim never
  becomes stronger. Settle an unclear point from the repository (tests, commit messages, the history of the line)
  and say where in the commit; what stays unclear goes on the open list.
- Keep what others point to: headings named from code, tests, tools and docs ("options.md, Text speed in the
  field"), each script command's "Command N" entry, and what tools parse. `git grep` before renaming or moving one.
- Compare all numbers, addresses, confidence words and file names of the old and new page with a script.

## README

- Short. A Status row starts with its progress, `XX of YY`, measured from a list its doc keeps (screens, commands,
  trainers, places), then at most about 20 words and a link to that doc. Evidence, options and keys go in the doc.
- Above the table, one overall line: the places in story order that play with nothing refused, as XX of YY and a
  percentage, from `pt_story`. Each count changes in the commit that moves it, with the date.
- A change a player or contributor would notice updates the row, the text and the date in the same commit.
- At most eight pictures of our own engine in `docs/screenshots/`.

## Commits

- **First line**: `Area: what changes`, one statement in ASD-STE100 (simple words, active voice, present tense), at
  most 72 characters, no full stop. For example `Battles: start a wild battle from grass`.
- **Body**, after a blank line: what changed and why, the evidence, and what is not verified.
- `.githooks/commit-msg` checks the first line and the blank line. Never bypass the hooks.
