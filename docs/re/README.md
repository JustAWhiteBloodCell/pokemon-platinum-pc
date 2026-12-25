# Reverse engineering workflow

Terms used in these files: [glossary](../glossary.md).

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

## Asking the explainer

One session, the explainer, may read the game's code with disassembly tools, isolated from the rest. Its tools,
databases and notes stay in `~/pt-explainer/`, outside every checkout; it commits nothing and holds no capability.

- **Ask** it a behaviour question by message: "which model does the game load for look 93, and from where?". Say
  what the harness has already shown.
- **It answers** in plain prose: which routine (by address) does it, what it reads (addresses, fields, tables), what
  it decides and on what, what it writes, and a harness experiment that would prove it. No instruction listings, no
  pseudocode, no code-shaped text, no names invented for a routine's locals.
- **The asker proves it** in the harness by changing memory, as in step 3 above. Until then the claim is `guess`
  (or `likely` when the explainer read it directly); the write-up cites the harness run, and the explainer only as
  where to look. Do not paste or paraphrase an answer into the repository: write what the run showed.
- Engine code is still written from the spec in `docs/re/`, never from an answer.

## Randomness in runs

Behaviour runs pin the game's RNG: once its state is located ([rng.md](rng.md)), a run writes a chosen state before the
step it tests, as well as fixing the clock. Distribution claims (what appears where, and how often) are tested apart,
over many seeds, with the test and threshold written beside the claim.

Findings: [rom.md](rom.md), [archives.md](archives.md), [files.md](files.md), [encounter-tables.md](encounter-tables.md), [field-weather.md](field-weather.md),
[species.md](species.md), [pokedex.md](pokedex.md), [town-map.md](town-map.md), [poketch-art.md](poketch-art.md), [trade.md](trade.md), [trainer-card.md](trainer-card.md), [rng.md](rng.md), [models.md](models.md), [textures.md](textures.md), [moving-textures.md](moving-textures.md), [place-sign.md](place-sign.md), [field-light.md](field-light.md),
[animations-3d.md](animations-3d.md), [moving-models.md](moving-models.md), [text.md](text.md), [maps.md](maps.md), [events.md](events.md),
[game-scripts.md](game-scripts.md), [frontier-scripts.md](frontier-scripts.md), [frontier-sets.md](frontier-sets.md), [frontier-factory.md](frontier-factory.md), [frontier-castle.md](frontier-castle.md), [distortion-world.md](distortion-world.md), [map-blocks.md](map-blocks.md), [graphics-2d.md](graphics-2d.md), [sound.md](sound.md), [moves.md](moves.md), [move-animations.md](move-animations.md),
[items.md](items.md), [trainers.md](trainers.md), [battle-scripts.md](battle-scripts.md), [looks.md](looks.md),
[new-game.md](new-game.md), [trainer-sight.md](trainer-sight.md), [boulder-holes.md](boulder-holes.md).
