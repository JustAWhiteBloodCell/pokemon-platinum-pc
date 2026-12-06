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

## A move's draws

Each attack draws three times from the battle generator, from code returning to these addresses, in this order
(interpreter, write hook on the generator reading `r14`; `confirmed` in the wild battle, both sides):

| Returns to | Draw | Read as |
|---|---|---|
| 0x0225AF91 | Critical hit | value mod 16 = 0 is a critical hit (stage 0); see below |
| 0x0225AEC3 | Random factor | R = 100 - (value mod 16) |
| 0x0224F231 | Accuracy | hit when value mod 100 is below the move's adjusted accuracy |

Other draws in a turn: 0x0224C6D5 (four, before any move), 0x022535C7 (only when speeds tie), 0x0225B88F and
0x02260E1B (before and between moves, with no effect seen on damage or order). What those do is not known.

**Method for everything below.** Interpreter; exec hooks at those return addresses set `r0`; battler fields written
before the turn (level, attack or special attack, defence or special defence, both sides' types, the move in slot 0,
HP 999 so nobody faints); the enemy forced with `force_enemy`. Move data (power, type, class, accuracy, priority) read
from the ROM's move records ([moves.md](moves.md)); type factors from the type table in RAM at 0x0226ECD4.

## Damage

    base   = floor(floor(floor(2 * level / 5) + 2) * power * A / D / 50) + 2
    crit   : base * 2
    random : floor(x * R / 100), R = 100 - (random draw mod 16)
    same type as the attacker : floor(x * 15 / 10)
    type   : for each row of the type table, in table order, whose attacking type is the move's and whose defending type
             is one of the defender's (each type once): floor(x * factor / 10)
    at least 1, unless a factor was 0

A and D are attack and defence for a physical move (class 0, battler +0x02 and +0x04), special attack and special
defence for a special one (class 1, +0x08 and +0x0A).

`confirmed`. 100 trials with random level (1-100), A and D (5-400), move (every plain-damage move of the ROM: effect 0,
power and accuracy above 0), attacker and defender types, random draw 0-15 and critical hit or not: 100 of 100 equal
the formula, one of them (588 damage) after a longer wait for the HP to drain. Then 6 trials chosen where same type
before or after the type factor gives different results: all 6 equal same type first. Two details each decided by
those trials: the type factors apply one table row at a time, rounding down each time (a 0.5 then a 2 gives 10 where
1.0 at once gives 11), and a resisted hit that rounds to 0 still does 1. Dividing by D and then by 50, or the other way,
cannot differ with rounding down at both, so the formula does not say which the game does.

**Critical hits.** The draw at 0x0225AF91 forced to 0 doubles the damage before the random factor; 1 and 65535 do
not; every multiple of 4096 tried did (`confirmed` for those values). That a critical hit is "value mod 16 = 0" at
stage 0 is `likely`; where the stage is kept and how it changes the test is not known.

**Random factor.** Forced 0-15, the factor is 100 - value percent (`confirmed`, in the 100 trials); 65535 gave 85 %
(`confirmed`), so the value is taken mod 16 (`likely`, 65535 is the one value above 15 tried).

## Accuracy and evasion

A hit when the accuracy draw mod 100 is below floor(accuracy x ratio / 100), where the ratio depends on the attacker's
accuracy stage minus the defender's evasion stage, plus 6 (battler +0x1E and +0x1F, 6 neutral), and the result is
capped at 100. Binary search for the edge of the draw value, move 21 (accuracy 75) and move 33 (95):

| Stage (acc - eva + 6) | Tried as | Hits for | Ratio |
|---|---|---|---|
| 0 | acc 0; eva 12 | 0-23 | 33 |
| 3 | acc 3 | 0-36 | 50 |
| 4 | acc 4; eva 8 | 0-44 | 60 |
| 5 | acc 5; eva 7 | 0-55 | 75 |
| 6 | neutral; acc 7 with eva 7 | 0-74 (move 33: 0-94) | 100 |
| 7 | acc 7 | 0-98 | 133 |
| 8, 12 | acc 8, 12; eva 0 | 0-99 | 166 or more: capped |

`confirmed` for the stages tried; the ratios at stages 1, 2 and 9-11 are not measured. The draw is taken mod 100
(`confirmed`: value + 100 and value + 65500 gave the same result as the value). Accuracy stage at +0x1E and evasion at
+0x1F: `confirmed` by these runs.

## Turn order

Both sides use a damaging move; speed (battler +0x06) and the moves set before the turn:

| Player speed | Enemy speed | Player move priority | Enemy move priority | First |
|---|---|---|---|---|
| 50 | 10 | 0 | 0 | player |
| 10 | 50 | 0 | 0 | enemy |
| 10 | 50 | +1 (move 98) | 0 | player |
| 50 | 10 | -1 (move 233) | 0 | enemy |
| 10 | 50 | +1 | +1 | enemy |
| 50 | 10 | +1 | +1 | player |
| 30 | 30 | 0 | 0 | by the tie draw |

`confirmed`: higher priority first, then higher speed. **Ties**: equal speed calls 0x022535C7 (8 times in the turn);
10 seeds split 5 and 5; forcing every call to the same value, even values put the player (battler 0) first and odd
the enemy (0, 2, 4, 32768, 65534 against 1, 3, 5, 32767, 65535), `confirmed`. Which call decides, and the rule for
more than two battlers, are not known.

## PP

A move used loses 1 PP (battler +0x2C + slot), the other slots none: `confirmed` in every turn above, both sides.
Running out of PP, and PP-draining effects, are not tried.

## Not known

- Where the AI decides (its inputs, its use of the battle generator), and the field that says the enemy will switch.
- How the battle generator is seeded at the start of a battle.
- Doubles: whether battlers 2 and 3 follow at the same stride.
