# Battles

ROM `CPUE` rev 0, DeSmuME `b549f71b`, JIT unless said, clock 2026-01-01 12:00:00. Two single battles, both reached
from boot by scripts:

| State | Battle | Made by |
|---|---|---|
| `battle-jit.dst` | The first trainer battle (one Pokémon a side) | `tools/harness/make_states.py` |
| `wild-jit.dst` | A wild battle, level 3, from `grass-jit.dst` with field seed 0x3DA95CD2 pinned for the second step ([encounters.md](encounters.md)) | `tools/harness/battle_force.py wild-state` |

Every address below was seen in both, unless said. They are likely in memory the battle allocates; that they stay
the same in other battles (doubles, other places, after other battles) is a `guess`. Code: `tools/harness/battle_force.py`.

## The battle's generator

A second LCG at **0x022C1DE0**, the same formula as the field's ([rng.md](rng.md)). `confirmed` (wild battle): the
first 160 frames of a turn advanced it by 7 LCG steps; the field's LCG did not move during the turn; with this word written
at the start of the battle, the enemy's move changed from seed to seed (10 seeds: 7 chose slot 0, 3 slot 1), and with
the field's LCG written instead it never did. Its seeding is not known. To pin a battle, write both generators.

## Battlers

Battler *i* at **0x022C5754 + 0xC0 × *i***: 0 is the player's, 1 the enemy's (single battles). `confirmed` for
species, level and HP place: the encounter markers ([encounters.md](encounters.md)) showed in battler 1, and the
numbers below change as a turn predicts (HP falls by the damage taken, PP by one for the move used, a stat stage by
one for a stat-lowering move).

| Offset | Size | Field | Confidence |
|---|---|---|---|
| 0x00 | 2 | Species id | `confirmed` |
| 0x02 | 2 × 5 | Five stats | `likely` |
| 0x0C | 2 × 4 | Move ids, 0 for none | `confirmed` (the move used is the one whose PP falls) |
| 0x18 | 1 × 8 | Stat stages, 6 neutral; a move lowering Attack moved 0x19, one lowering Defense moved 0x1A | `confirmed` for 0x19 and 0x1A, `likely` for the rest |
| 0x2C | 1 × 4 | PP of each move | `confirmed` |
| 0x34 | 1 | Level | `confirmed` |
| 0x4C | 2 | HP | `confirmed` (falls by the damage of a hit) |
| 0x50 | 2 | Maximum HP | `likely` |
| 0x68 | 4 | Personality value | `likely` |

## The turn's chosen actions

| Address | Size | Field | Confidence |
|---|---|---|---|
| 0x022C5AC8 + 2 × *i* | 2 | Move id battler *i* will use | `likely` (a copy: writing it alone changes nothing) |
| 0x022C5AD0 + 2 × *i* | 2 | Move slot (0-3) battler *i* will use; the battle acts on this one | `confirmed` |

**When they are written** (interpreter, write watch, wild battle): the enemy's pair once a turn, by the AI, when
the player's menu opens (about 180 frames before the move is picked); the player's pair 5 frames into the press that
picks the move. Nothing writes the enemy's pair again before the turn plays.

## Forcing the enemy's move

`battle_force.force_enemy(n, move=SLOT)` writes the enemy's slot (and the matching move id) between the AI's write
and the turn. `battle_force.py prove` runs one turn of each battle three ways: as the AI chose, forced to slot 0,
forced to slot 1; the battle RNG is pinned to the same value each time.

| Battle | Forced | Enemy used | Player HP | Player stage changed |
|---|---|---|---|---|
| Wild | none | slot 0 | 23 → 20 | none |
| Wild | slot 0 | slot 0 | 23 → 20 | none |
| Wild | slot 1 | slot 1 | 23 → 23 | 0x19: 6 → 5 |
| Trainer | none | slot 1 | 21 → 21 | 0x1A: 6 → 5 |
| Trainer | slot 0 | slot 0 | 21 → 18 | none |
| Trainer | slot 1 | slot 1 | 21 → 21 | 0x1A: 6 → 5 |

`confirmed`: in each battle, forcing the slot the AI did not choose made the enemy use that move, with its effect.

**Not located:** the target (single battles have one) and switching or items (neither battle's enemy has a second
Pokémon or uses items). `force_enemy` refuses `target=` and `switch=` with an error until they are.

## Not known

- Where the AI decides (its inputs, its use of the battle generator), and the field that says the enemy will switch.
- How the battle generator is seeded at the start of a battle.
- Doubles: whether battlers 2 and 3 follow at the same stride.
