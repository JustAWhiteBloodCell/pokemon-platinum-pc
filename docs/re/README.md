# Reverse engineering workflow

How a finding is observed, proved and written up in `docs/re/`, how to ask the explainer, and the index of the
finding pages. Terms used in these files: [glossary](../glossary.md).

## Steps

1. Start from a save state in `.harness/states/` and use only the calls in [harness.md](../harness.md), so the run
   repeats.
2. Observe: memory snapshots and traces, watchpoints, inputs, rendered frames where they help.
3. **Prove by changing memory.** A hypothesis about a field ("this byte is the encounter rate of this route") is
   `confirmed` when writing a chosen value there changes the game's behaviour as predicted, and only then.
4. Write the finding here, in our own words, one file per subject.
5. Implement from that file, then compare engine and harness on the same inputs.

## What a finding records

| Item | Value |
|---|---|
| ROM | `CPUE` rev 0 unless said |
| DeSmuME | revision of the state |
| CPU mode | JIT or interpreter |
| Steps | steps |
| Seen | what was seen |
| Confidence | `confirmed`, `likely` or `guess` |

| May go in a finding | Never goes in a finding |
|---|---|
| Addresses, field layouts and constants | Disassembly, decompiler output, game text or asset bytes |

A claim about a file format can also be `confirmed` by a checker in `tools/re/` that tests it on every such file of
the ROM. Say that it is static.

## Asking the explainer

One session, the explainer, may read the game's code with disassembly tools, isolated from the rest. Its tools,
databases and notes stay in `~/pt-explainer/`, outside every checkout; it commits nothing and holds no capability.

1. **Ask** it a behaviour question by message: "which model does the game load for look 93, and from where?". Say
   what the harness has already shown.
2. **It answers** in plain prose, as in the table below.
3. **The asker proves it** in the harness by changing memory, as in step 3 of [Steps](#steps). Until then the claim is
   `guess` (or `likely` when the explainer read it directly); the write-up cites the harness run, and the explainer
   only as where to look. Do not paste or paraphrase an answer into the repository: write what the run showed.
4. Engine code is still written from the spec in `docs/re/`, never from an answer.

| An answer says | An answer never holds |
|---|---|
| which routine (by address) does it | instruction listings |
| what it reads (addresses, fields, tables) | pseudocode |
| what it decides and on what | code-shaped text |
| what it writes | names invented for a routine's locals |
| a harness experiment that would prove it | |

## Randomness in runs

| Kind of claim | How a run tests it |
|---|---|
| Behaviour | Pin the game's RNG: once its state is located ([rng.md](rng.md)), write a chosen state before the step it tests, as well as fixing the clock. |
| Distribution (what appears where, and how often) | Tested apart, over many seeds, with the test and threshold written beside the claim. |

## Findings

| Page | Subject |
|---|---|
| [rom.md](rom.md) | The ROM |
| [archives.md](archives.md) | Archives and compression |
| [files.md](files.md) | Map of the file system |
| [encounter-tables.md](encounter-tables.md) | Encounter tables |
| [field-weather.md](field-weather.md) | The field's weather |
| [species.md](species.md) | Species data |
| [pokedex.md](pokedex.md) | The Pokédex |
| [town-map.md](town-map.md) | The town map |
| [poketch-art.md](poketch-art.md) | The Pokétch's pictures |
| [trade.md](trade.md) | In-game trades |
| [trainer-card.md](trainer-card.md) | The trainer card |
| [rng.md](rng.md) | Randomness |
| [models.md](models.md) | 3D models (BMD0) |
| [textures.md](textures.md) | Texture sets (BTX0, and TEX0 inside BMD0) |
| [moving-textures.md](moving-textures.md) | The field's moving textures |
| [place-sign.md](place-sign.md) | The sign with a place's name |
| [field-light.md](field-light.md) | The field's light |
| [animations-3d.md](animations-3d.md) | 3D animations (BCA0, BMA0, BTA0, BTP0, BVA0) |
| [moving-models.md](moving-models.md) | The maps' models that move by themselves |
| [text.md](text.md) | Text |
| [maps.md](maps.md) | Maps |
| [events.md](events.md) | Events |
| [game-scripts.md](game-scripts.md) | Game scripts |
| [frontier-scripts.md](frontier-scripts.md) | Battle Frontier scripts |
| [frontier-sets.md](frontier-sets.md) | Battle Frontier trainers and sets |
| [frontier-factory.md](frontier-factory.md) | The Battle Factory |
| [frontier-castle.md](frontier-castle.md) | The Battle Castle |
| [distortion-world.md](distortion-world.md) | The Distortion World |
| [map-blocks.md](map-blocks.md) | The map block's kinds |
| [graphics-2d.md](graphics-2d.md) | 2D graphics |
| [sound.md](sound.md) | Sound |
| [moves.md](moves.md) | Moves and the type table |
| [move-animations.md](move-animations.md) | Move animations |
| [particles.md](particles.md) | Particle files |
| [items.md](items.md) | Items |
| [trainers.md](trainers.md) | Trainers and parties |
| [battle-scripts.md](battle-scripts.md) | Battle scripts |
| [looks.md](looks.md) | Looks |
| [new-game.md](new-game.md) | A new game's save |
| [trainer-sight.md](trainer-sight.md) | Trainer sight |
| [boulder-holes.md](boulder-holes.md) | Boulder holes |
| [battle.md](battle.md) | Battles |
| [battle-moves.md](battle-moves.md) | Battles: move effects |
| [battle-moves-2.md](battle-moves-2.md) | Battles: move effects, continued |
| [battle-moves-3.md](battle-moves-3.md) | Battles: move effects, part 3 |
| [battle-moves-4.md](battle-moves-4.md) | Battles: move effects, part 4 |
| [battle-doubles.md](battle-doubles.md) | Battles: double and multi battles |
| [boxes.md](boxes.md) | The PC's boxes |
| [contest.md](contest.md) | The contest's stage and results |
| [encounters.md](encounters.md) | Wild encounters |
| [evolution.md](evolution.md) | Evolution after a battle |
| [field-movement.md](field-movement.md) | Field movement |
| [field-moves.md](field-moves.md) | Field moves' pictures |
| [frontier-arcade.md](frontier-arcade.md) | The Battle Arcade |
| [ice-and-snow.md](ice-and-snow.md) | Ice and deep snow |
| [intro.md](intro.md) | The intro |
| [map-load.md](map-load.md) | Map loads |
| [movement-kinds.md](movement-kinds.md) | Movement kinds |
| [options.md](options.md) | Options |
| [saves.md](saves.md) | Battery saves |
| [story-order.md](story-order.md) | The story's order |
| [talking.md](talking.md) | Talking |
| [script-commands/](script-commands/) | What each script command does, one page a hundred ids |
