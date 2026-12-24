# Tests

For `tests/` and the checks in `tools/harness/` and `tools/re/`.

- **Every behaviour change has a test**, in `tests/<module>_test.cpp`. A test of the simulation pins every RNG and
  fixes the clock. A test that passes by luck is broken.
- **Fixtures are synthetic**, built in the test. A test that needs the ROM reads it through `PT_ROM` and skips when it
  is absent; it never copies game data into the repository.
- **Harness records** (battle turns, field timings) are recorded from the game in `build/` and replayed by the
  engine. A refactor passes only when every record replays unchanged.
- **Battles may force the foe's choice** in the harness and the engine alike, so a damage or order test does not
  depend on the AI. The AI's choices are tested apart.
- **RNG distributions** (encounter slots, catch rates) are checked over many seeds against the harness, with a named
  statistical test and threshold, in the `rng` capability.
- **A harness check** (`tools/harness/*.py`) states its claims, prints `ok` or the difference for each, and starts
  from a save state so it repeats. Its claims match the doc's.
- `tools/check.py` runs everything. It must pass before a landing and before a push. The commit hook runs it with
  `--staged`: the rules and the tools' tests, no build.
- Code that passed is not built again for a day: the check notes it in the common git directory, and the same code in any
  worktree then runs only the rules and the tools' tests. Documents do not count as code. Nothing is noted if files on disk
  differ from the index. `--again` builds anyway.
- Two checks run at once where the memory allows it (`SLOT_GIB`), else one. The speed gate waits for a quiet moment and
  holds the others back while it measures.
- `play_test` runs as `play_0` to `play_5`, a sixth of its cases each. Call a new case as `part.run(name, arguments...)`: a
  plain call runs in all six. `play_test` with no argument runs every case, `play_test 2/6` those of `play_2`.
