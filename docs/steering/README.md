# Steering

How we build things here. [AGENTS.md](../../AGENTS.md) holds the hard rules; these pages hold the conventions and the
shape each kind of code takes. Read the page for the area you work in before you plan, and again before you land.

| Page | Read it when you |
|---|---|
| [code.md](code.md) | write any C++: names, numbers, errors, functions, files, comments |
| [sim.md](sim.md) | change `src/sim/` or `src/script/`: state, determinism, RNG order, handlers and hooks |
| [formats.md](formats.md) | parse a ROM format in `src/formats/`, `src/rom/` or `src/fs/`, or write a checker in `tools/re/` |
| [screens.md](screens.md) | build a screen, a view or a tool in `src/apps/`, `src/render/` or `src/assets/` |
| [tests.md](tests.md) | add a test, a harness record or a harness check |
| [docs.md](docs.md) | write a doc, a README row, an open item or a commit message |

The harness has its own page: [harness.md](../harness.md). Reverse engineering: [re/README.md](../re/README.md).

## Changing steering

A page changes when the user asks for a new convention, or when a review finds the same problem twice. Say the rule,
then one line of why, then the example the code should follow. Keep each page short enough to read in two minutes.
A rule that a script can check goes into `tools/check.py` too.
