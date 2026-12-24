# pokemon-platinum-pc

A native C++ engine that runs Pokémon Platinum on a PC from the player's own ROM, with Vulkan or OpenGL, one screen
and PC controls. Design: [docs/architecture.md](docs/architecture.md). PC changes: [docs/design/pc.md](docs/design/pc.md).
RE workflow: [docs/re/README.md](docs/re/README.md). Harness: [docs/harness.md](docs/harness.md). Terms: [docs/glossary.md](docs/glossary.md).

## Hard rules

1. **No game content in this repository, in any form.** No ROM, assets, text, maps, scripts, music, screenshots of
   the game or the emulator, save states or battery saves, and no hand-made substitutes for them. Content comes from
   the player's ROM at run time. Derived data lives in the local cache or `.harness/`, both ignored by git. Nothing
   downloads a ROM. One exception: up to eight small PNG pictures of our own engine's output in `docs/screenshots/` (the gate
   enforces the count and size).
2. **No decompiler or disassembly output in this repository, verbatim or reworded**, and nothing copied from
   community decompilations of the game. RE produces a written spec in `docs/re/` (layouts, constants, observed
   behaviour) in our own words. Engine code is written from the spec. Do not port a routine line by line.
   **Reading the game's code** (disassembly, decompilers) happens only in the isolated explainer session, which works
   in `~/pt-explainer/`, outside every checkout, and never commits. It answers other sessions' questions in plain prose
   about behaviour: what is read, decided and written, with addresses, layouts and constants. It never sends listings,
   pseudocode or code-shaped text. Its answers say where to look and are at most `likely`; the spec is written from the
   harness run that confirms them. How: [docs/re/README.md](docs/re/README.md).
3. **No DeSmuME code in the engine.** DeSmuME is GPL-2.0-or-later and lives only in the harness, built in `.harness/`.
4. **Every RE claim carries evidence**: how it was observed, and a confidence of `confirmed`, `likely` or `guess`.
   Confirmed means a harness run reproduces it (usually by changing memory and seeing the predicted effect), or for
   a file format, a checker in `tools/re/` passes on every such file of the ROM. Never write a guess as a fact.
   Public community knowledge may say where to look; it is a `guess` until our harness shows it.
5. **ROM data is hostile input.** Parsers bounds-check every read, return errors, and have tests for truncated and
   corrupt input. Test fixtures are synthetic and built in the test.

## Steering

Conventions and the shape of each kind of code are in [docs/steering/](docs/steering/README.md). Read the page for
the area before you plan, and check your diff against it before you land:

| Working in | Read |
|---|---|
| any C++ (names, numbers, handlers, errors, comments) | [code.md](docs/steering/code.md) |
| `src/sim/`, `src/script/` (state, determinism, RNG order, handlers and hooks) | [sim.md](docs/steering/sim.md) |
| `src/rom/`, `src/fs/`, `src/formats/`, `tools/re/` | [formats.md](docs/steering/formats.md) |
| `src/apps/`, `src/render/`, `src/assets/` (screens, views, tools) | [screens.md](docs/steering/screens.md) |
| `tests/`, harness records and checks | [tests.md](docs/steering/tests.md) |
| docs, the README, open items, commit messages | [docs.md](docs/steering/docs.md) |

The rules no change may break: everything the simulation reads is in one saved state; same state and inputs give
the same next state; the simulation never depends on rendering, audio, platform or input; no bare numbers that need
context; behaviour that varies by kind goes in one handler per kind.

## Harness discipline

- Read [docs/harness.md](docs/harness.md) first. Times are emulated frames; never sleep on the host.
- Start from a save state in `.harness/states/`, so a run repeats. Prefer `run(trace=...)` and `watch()` (logged in
  the library) over Python callbacks or per-frame reads from Python.
- Render only the frames you will look at (`run(..., render=N)`). Estimate a run before starting it; over two
  minutes, narrow it or run it in the background.

## Working beside other sessions

Before researching, planning or building something, take its capability: `tools/claim.py take NAME "what you will
do"`. If it is held, ask the holder. Never break a claim unless the user says so. How: [docs/capabilities.md](docs/capabilities.md).
History is a straight line: rebase, no merge commits. `main` only moves by fast-forward.

## Done means

`tools/check.py` passes on the batch before `main` moves or anything is pushed, the diff follows the steering pages for its area, behaviour changes have a test, docs
match the code, and the summary says what was not verified. A change a player or contributor would notice (something new that works, a new tool, a part's status) also
updates the README's Status table and text, and its date, in the same commit; the manager checks it at each push.
Keep the README short: a Status row starts with its measured progress, XX of YY, then at most about 20 words and a
link to its doc, which says what is counted and how. Update the count when the work moves it, and the overall line
above the table with it. Evidence, options and keys go in the doc. The commit hook runs only the rules and
the tools' tests, so build your change and run its tests yourself before you commit; do not bypass the hook.
