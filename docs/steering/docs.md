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
