# Reverse engineering workflow

1. Start from a save state in `.harness/states/` and use only the calls in [harness.md](../harness.md), so the run repeats.
2. Observe: memory snapshots and traces, watchpoints, inputs, rendered frames where they help.
3. **Prove by changing memory.** A hypothesis about a field ("this byte is the encounter rate of this route") is
   `confirmed` when writing a chosen value there changes the game's behaviour as predicted, and only then.
4. Write the finding here, in our own words, one file per subject.
5. Implement from that file, then compare engine and harness on the same inputs.

Record in each finding: ROM (`CPUE` rev 0 unless said), DeSmuME revision of the state, CPU mode (JIT or interpreter),
steps, what was seen, and confidence (`confirmed`, `likely`, `guess`). Do not paste disassembly, decompiler output,
game text or asset bytes. Addresses, field layouts and constants are fine.

A claim about a file format can also be `confirmed` by a checker in `tools/re/` that tests it on every such file of
the ROM. Say that it is static.

## Randomness in runs

Behaviour runs pin the game's RNG: once its state is located ([rng.md](rng.md)), a run writes a chosen state before the
step it tests, as well as fixing the clock. Distribution claims (what appears where, and how often) are tested apart,
over many seeds, with the test and threshold written beside the claim.

Findings: [rom.md](rom.md), [archives.md](archives.md), [files.md](files.md), [encounter-tables.md](encounter-tables.md),
[species.md](species.md), [rng.md](rng.md), [models.md](models.md), [textures.md](textures.md),
[animations-3d.md](animations-3d.md), [text.md](text.md), [maps.md](maps.md), [events.md](events.md),
[game-scripts.md](game-scripts.md), [graphics-2d.md](graphics-2d.md), [sound.md](sound.md), [moves.md](moves.md),
[items.md](items.md), [trainers.md](trainers.md), [battle-scripts.md](battle-scripts.md), [looks.md](looks.md).
