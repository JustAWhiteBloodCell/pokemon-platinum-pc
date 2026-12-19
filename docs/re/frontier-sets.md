# Battle Frontier trainers and sets

The Battle Tower's trainers and the Pokémon sets they use. The Battle Hall uses the same set layout. Read by
`src/formats/frontier_sets.cpp`. Each claim marked `confirmed` is checked by `tools/re/check_frontier_sets.py` on
every member of the player's ROM. The explainer said where to look and gave the fields' meanings:
`~/pt-explainer/out/frontier-common.txt`, `likely`.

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

A trainer has 0 to 100 sets. Only 307-310 have none. Trainers 300-304 have classes 90, 94, 91, 92 and 93. Trainers
305-314 have the classes 97, 99, 100, 101 and 102 in pairs, silver then gold; 305 and 306 are the Tower's Palmer
(`confirmed` by `tools/harness/script_tower_set.py`, which drew 305 and 306 for the last battle of sets 2 and 6;
the pairing for the other facilities is the explainer's reading). The trainer's name is entry (trainer id) of message
bank 21 (`guess`).

## A set

| At | Size | What | Confidence |
|---|---|---|---|
| 0 | 2 | Species, 1-493 | `confirmed` |
| 2 | 8 | Four moves | `likely` |
| 0xA | 1 | Effort flags: bit n means stat n gets effort values | `likely` |
| 0xB | 1 | Nature, below 25 | `confirmed` for the range |
| 0xC | 2 | Held item | `likely` |
| 0xE | 2 | Form, below 32 | `confirmed` for the range |

The explainer read the form as the top 5 bits of + 0xE. In the ROM, + 0xE is 0 in every Tower set. Only the Hall's
sets 269 and 270 have other values, 1 and 2, and both are species 413 (Wormadam). So the form is the whole value,
`likely`: Wormadam's other two cloaks.
