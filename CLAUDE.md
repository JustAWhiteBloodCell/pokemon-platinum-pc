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

## Randomness

- **Simulation tests pin every RNG.** A run that compares behaviour sets the game's RNG state in memory (and our
  engine's) to a chosen value, and fixes the clock. A test that passes only by luck is a broken test.
- **Battles may force the opponent's choices.** A battle run may set what the enemy does (move, target, switch,
  item) by changing memory at the moment it decides, in the harness and in the engine alike, so a test of damage or
  turn order does not depend on the enemy's AI. The AI's own choices are then tested apart, like any RNG behaviour.
- **RNG behaviour has its own tests** (`rng` capability): how values are drawn and consumed, and distributions such as
  which Pokémon appear in a given patch of grass at what rate, checked over many seeds against the harness with a
  stated statistical test and threshold.

## Engine invariants

- **State**: everything the simulation reads lives in one serializable state object, RNG states included. No mutable
  globals, statics or singletons in simulation code. A new field lands with its save, load and test.
- **Determinism**: fixed-step simulation at the DS's frame rate. No wall clock (the game's clock is an input), no
  unseeded randomness, no iteration over unordered containers. Same state plus same inputs gives the same next state.
- **Speed** changes how many steps run per displayed frame, never the size of a step. 10x must hold with drawing on
  ([R1](docs/design/pc.md)).
- **Simulation never depends on rendering, audio, platform or input code.** Accurate and Enhanced are render
  settings and must produce identical simulation state. The screen layout (one screen, or both) is a render setting.
- **Cache**: a converted asset's key is source hash, converter name, converter version and options.

## Code

- C++23, warnings are errors, no exceptions across module boundaries. RAII only, no owning raw pointers.
- Small modules under `src/<module>/` with one-way dependencies. No `utils` or `common` dumping grounds.
- No bare numbers that need context: name them (an enum for ids, a named constant for a chance, mask or limit). A
  game address goes in the RE doc, not the code.
- Behaviour that varies by kind (a move effect, a script command) goes in one handler per kind, not in if-chains
  spread through one function.
- Comments say why, in a few words, where the code cannot. No comment that restates the code, tells the history of a
  change ("now", "no longer", "was", "fixed"), or copies evidence or reasoning that belongs in `docs/`: name the doc
  instead. No commented-out code, and no TODO without an entry in `docs/open-items.md`.
- No stubs that pretend to work: unsupported paths return an error that names what is missing.
- Fix causes. If a workaround is unavoidable, record it in `docs/open-items.md`.

## Commits

- **First line**: the change, said simply, in ASD-STE100 Simplified Technical English: approved simple words, active
  voice, present tense, one statement. `Area: what changes`, at most 72 characters, no full stop. For example
  `Battles: start a wild battle from grass`, not a list of every result.
- **Then a blank line and the body**: as long as it needs to be. Say what changed and why, the evidence, and what is
  not verified.
- `.githooks/commit-msg` checks the first line's length, its full stop, and the blank line.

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

`tools/check.py` passes, behaviour changes have a test, docs match the code, and the summary says what was not
verified. A change a player or contributor would notice (something new that works, a new tool, a part's status) also
updates the README's Status table and text, and its date, in the same commit; the manager checks it at each push.
Keep the README short: a Status row is at most about 20 words and links its doc; counts, evidence, options and keys
go in the doc, not the README. The commit hook runs the same check; do not bypass it.
