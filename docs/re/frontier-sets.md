# Battle Frontier trainers and sets

The Battle Tower's trainers and the Pokémon sets they use. The Battle Hall uses the same set layout.

Code: `src/formats/frontier_sets.cpp` reads the files. `tools/re/check_frontier_sets.py` checks, on every member of
the player's ROM, the layout of trainers and sets, the ranges marked `confirmed` and the classes of trainers 300-314.
Every other `confirmed` row names its own run or test. The explainer said where to look and gave the fields'
meanings: `~/pt-explainer/out/frontier-common.txt`, `likely`.

## Files

| File | Members | What |
|---|---|---|
| `battle/b_pl_tower/pl_btdtr.narc` | 315 | One trainer each |
| `battle/b_pl_tower/pl_btdpm.narc` | 951 | One 16-byte set each; set 0 is all zero |
| `battle/b_pl_stage/pl_bsdpm.narc` | 478 | The Hall's sets, in the same layout; set 0 is all zero |

## A trainer

| At | Size | What | Confidence |
|---|---|---|---|
| 0 | 2 | The trainer class | `confirmed` for 300-314, below |
| 2 | 2 | n, the number of sets | `confirmed` |
| 4 | 2 n | Set ids into `pl_btdpm.narc`, each 1-950 | `confirmed` |
| 4 + 2 n | 0 or 2 | Zero padding | `confirmed` |

| Fact | Value |
|---|---|
| Sets a trainer | 0 to 100 |
| Trainers with no sets | only 307-310 |
| Trainer's name | entry (trainer id) of message bank 21 (`guess`) |

### Classes of trainers 300-314

`confirmed` by `check_frontier_sets.py` (the class row of the trainer table).

| Trainers | Classes |
|---|---|
| 300-304 | 90, 94, 91, 92 and 93 |
| 305-314 | 97, 99, 100, 101 and 102 in pairs |

Each pair is silver then gold.

| Trainers | Who | Evidence |
|---|---|---|
| 305 and 306 | the Tower's Palmer | `confirmed` by `tools/harness/script_tower_set.py`: it drew 305 and 306 for the last battle of sets 2 and 6 |
| the other pairs of 305-314 | the pairing for the other facilities | the explainer's reading |

## A set

| At | Size | What | Confidence |
|---|---|---|---|
| 0 | 2 | Species, 1-493 | `confirmed` |
| 2 | 8 | Four moves | `likely` |
| 0xA | 1 | Effort flags: bit n means stat n gets effort values | `likely` |
| 0xB | 1 | Nature, below 25 | `confirmed` for the range |
| 0xC | 2 | Held item | `likely` |
| 0xE | 2 | Form, below 32 | `confirmed` for the range |

### The form

The form is the whole value of + 0xE, `likely`: Wormadam's other two cloaks. The explainer read it as the top 5 bits
of + 0xE. What the ROM holds at + 0xE:

| Sets | + 0xE |
|---|---|
| Every Tower set | 0 |
| The Hall's sets 269 and 270, both species 413 (Wormadam) | 1 and 2 |
| Every other Hall set | 0 |
