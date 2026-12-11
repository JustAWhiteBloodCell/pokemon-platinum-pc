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
| 0x27 | 1 | Ability | `confirmed` (Running, below) |
| 0x2C | 1 × 4 | PP of each move | `confirmed` |
| 0x34 | 1 | Level | `confirmed` |
| 0x4C | 2 | HP | `confirmed` (falls by the damage of a hit) |
| 0x50 | 2 | Maximum HP | `likely` |
| 0x68 | 4 | Personality value | `likely` |
| 0x6C | 4 | Status: 0x40 paralysed (Paralysis); bits 0-2 the sleep counter (Sleep); 0x08 poisoned, 0x10 burned (Burn and poison) | `confirmed` for these; other bits not read |
| 0x70 | 4 | Condition: bits 0-2 the confusion counter (Confusion); bits 8-9 Bide's counter and 0x1000 its lock (Bide); bits 13-15 the hold's counter (Wrap and Bind); 0x40000000 set by Defense Curl (effect 156; guess: Rollout's doubling) | `confirmed` for bits 0-2, 8-9, 0x1000, 13-15 and that Defense Curl sets 0x40000000 (stat-defense-curl cases); other bits not read |
| 0x80 | 4 | Move effects: 0x2000 Imprison's user, 0x40000000 the mark every Imprison leaves on its foes (Imprison); 0x08000000 Magnet Rise's (Magnet Rise); 0x10000 Mud Sport's user (Mud Sport) | `confirmed` for these four (imprison, rise and mud cases); other bits not read |
| 0x8C | 4 | Counters: bits 13-15 Magnet Rise's turns (Magnet Rise); bits 10-12 hold a counter of 1 or 2 in every case, not read | `confirmed` for bits 13-15 (rise cases) |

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

Other draws in a turn: 0x0224C6D5 (four, before any move), 0x022535C7 (only when speeds tie) and 0x0225B88F (before
and between moves, with no effect seen on damage or order); what those do is not known. 0x02260E1B and the trainer's
draws belong to the enemy's choice ([below](#the-enemys-choice)).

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

## Stages

Attack, defence, special attack and special defence stages (battler +0x19, +0x1A, +0x1C, +0x1D; 6 neutral) scale the
stat before the damage formula, rounding down: stage *s* multiplies by 10/(40 - 5*s) below 6 and by (10 + 5*(s - 6))/10
above, that is 10/40, 10/35, ... 10/15, 10/10, 15/10, ... 40/10. `confirmed`: interpreter, the player's move 33 (physical,
power 35) and 52 (special, power 40), level 50, stat 137 against 91, random factor and accuracy forced, every stage 0-12
of each of the four: 52 of 52 damages equal the rule (a scratch script, not kept). So +0x1C and +0x1D are the special
stages (`confirmed` by the same runs).

**With a critical hit**, the attacker's stage counts only when it is above 6 and the defender's only when it is below 6:
attack stages 0, 3, 5, 6 all gave 50 (twice the neutral 25), 7, 9, 12 gave 72, 118, 188; defence stages 0, 3, 5 gave
194, 120, 74, and 6, 7, 9, 12 gave 50. `confirmed` for the physical stages, 14 of 14; the special ones are not tried
(the engine treats them alike, `likely`).

## Stat-stage moves

A move whose effect only changes a stage (move record byte 0; moves.md) changes it by its amount, kept within 0-12:

| Effect | Change |
|---|---|
| 10, 11, 13, 16 | the user's attack, defence, special attack, evasion +1 |
| 50, 51, 52, 53, 54 | the user's attack, defence, speed, special attack, special defence +2 |
| 18, 19, 20, 23, 24 | the target's attack, defence, speed, accuracy, evasion -1 |
| 58, 59, 60, 62 | the target's attack, defence, speed, special defence -2 |
| 156 (Defense Curl) | the user's defence +1 |
| 211 (Calm Mind) | the user's special attack and special defence +1 |
| 205 (Tickle) | the target's attack and defence -1 (Tickle) |

A move on the user makes no accuracy draw (its accuracy is 0); one on the target makes the accuracy draw (Accuracy and
evasion). At the limit (12 up, 0 down) nothing changes, and the PP is still used. After the move, the 0x0225B88F pass
draws 4 values, as after a damaging hit, whether the stage changed or was at its limit; 2 when the accuracy draw
missed. Keen Eye (ability 51) keeps the target's accuracy: Sand Attack at the wild Starly lands, changes nothing, and
draws the same. Speed stages count in the turn order (Turn order).

`confirmed` by `tools/harness/battle_turns.py`'s `stat-` cases (Stat-stage cases in The engine's turn): the player uses
one such move every turn for eight turns from neutral, past the limit for most, against the wild Starly: effects 10,
11, 13, 16, 19, 20, 23, 24, 50, 51, 52, 54, 58, 59, 60, 156, 53 and 62 (moves 96, 110, 74, 104, 39, 81, 28, 230, 14, 334,
97, 133, 204, 103, 184, 111, 417, 319); and the Starly with Swords Dance, Sand Attack and Withdraw beside Tackle, ten
turns. Every turn's battlers and generator are the engine's. These are every stat-stage effect the ROM's moves use; the
explainer reads the numbers between them as other scripts (`likely`), and the engine plays none of those. Other abilities said to keep stages
(Clear Body 29, Hyper Cutter 52, White Smoke 73) are refused by the engine.

**Calm Mind** (effect 211) raises each of its two stages on its own: with one at 12, the other still rises, and the pass
after draws 4. With both at 12 the move fails: the pass after draws 2, as after a miss. In a double battle the failed
move has no pass after it, only the one at the end. In the trainer's scoring, flag 0 takes 10 off with the special
attack at 12, and 8 with only the special defence at 12 (the explainer's reading; Simple, which it reads apart, and
flag 3 are refused). `confirmed`: `battle_turns.py`'s calm cases,
the player's Calm Mind for eight turns from stage 6, with special defence at 12 and with both at 12, and the trainer's
Pokémon (flags 0x23) with Tackle beside Calm Mind, from stage 6 and with special attack at 12 (where it never chose
Calm Mind), and beside Growl with its special defence at 12 and the player's attack at stage 0 (Growl 90, Calm
Mind 92: 8 cases, 48 of 48 turns; with 10 off, 7 of the first 24 differ): 27 cases, 192 of 192 turns the same; with 4 draws after a failed Calm Mind, every case differs from the
first turn with both at 12. `battle_doubles.py`'s calm cases, battler 2's Calm Mind past the limit and both foes with
Tackle beside it: 6 cases, 60 of 60 turns the same, and with the pass after a failed one, every case differs from
turn 7.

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

`confirmed` for the stages tried. The engine takes 36, 43, 200, 233, 266 and 300 for stages 1, 2 and 9-12: stages 2 and
9-11 came up in two turns each of the stat-stage cases (Stat-stage moves), all the same as the game's (`likely`);
stage 1 is a `guess` (not seen). The draw is taken mod 100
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

`confirmed`: higher priority first, then higher speed. **Ties**: equal speed calls 0x022535C7, which draws, at every
sort of the battlers by speed. 10 seeds split 5 and 5; forcing every call to the same value, even values put the player
(battler 0) first and odd the enemy (0, 2, 4, 32768, 65534 against 1, 3, 5, 32767, 65535), `confirmed`. The call that
decides is the one after the choice, before the turn's four opening draws: forcing it alone to even and every other
call to odd puts the player first, and the other way round the enemy; forcing only the call before the first move does
not change the order (`confirmed`, both ways, one state with both speeds set to 30). In a single battle of two equal
speeds the calls come, in order (`confirmed` in that state and in three natural ties of `battle_walk.py`, below): as the
battle starts, one before its ability pass and one after; in a turn, one after the choice, one before each move, and
at the turn's end two before the closing pair and one after it. **A tie with moves of different priority**: the call
after the choice does not draw and the higher priority goes first; the later sorts, by speed alone, still draw
(`confirmed`: the quick-tie cases, both speeds at 30 and the player's Quick Attack against Tackle or Growl, 32 turns,
order, damage and generator the game's).

**Quick Attack** (effect 103; Quick Attack, and seven other move records of the ROM, priority +1) plays as plain
damage, its priority from the move record (Turn order). `confirmed` by `battle_turns.py`'s quick cases (128 turns
the same): the slower player's Quick Attack, the slower wild Starly's beside Tackle (21 times chosen), and the
trainer's Pokémon's beside Tackle (flags 0x23, 10 times chosen by the AI, every choice the game's). Under flags 0, 1
and 5 the AI scores it as a damaging move.

**Speed stages** count: the order compares each speed scaled by its stage (Stages), and a tie is between the scaled
speeds. `confirmed` by the stat-stage cases with Agility, String Shot and Scary Face: speed stage pairs from (0, 6) to
(12, 6) and (6, 12), every order the game's.

## PP

A move used loses 1 PP (battler +0x2C + slot), the other slots none: `confirmed` in every turn above, both sides.
Running out of PP, and PP-draining effects, are not tried.

## Paralysis

**The chance.** A move of effect 6 (ten move records, Thunder Shock's chance 10) deals damage as plain damage, and
after a hit draws once from 0x022538B3, before the after-move draws (A move's draws): the target is paralysed when the
draw mod 100 is below the record's chance, it stands and it has no status. A target already paralysed, or knocked out
by the hit, still takes the draw. Paralysis sets 0x40 in the battler's status word (+0x6C).
`confirmed`: Thunder Shock probes (the player's, against the wild Starly, three seeds) set +0x6C to 0x40 on the turn
the draw was 2 mod 100 and on no turn with 13 or more; and the cases below.

**Full paralysis.** Before a paralysed battler's move, a draw from 0x0224EC8F: mod 4 equal to 0 stops it. A stopped
battler uses no PP and its move is followed by one pass, as a miss (A move's draws). A battler paralysed earlier in
the same turn draws too. `confirmed` by the cases below; the first probe's stop kept Growl's PP at 38.

**Speed.** The turn order compares a paralysed battler's speed, after its stage, divided by 4 (rounded down), in a
single battle's order and in every sort of a double battle. `confirmed`: a Starly at speed 20 against the player's 9,
and the player at 20 against the Starly's 8, move second once paralysed.

**Synchronize.** A target with ability 28 that the chance paralyses paralyses the move's user too, when the user has
no status (`confirmed`: in the doubles cases Ralts' Synchronize paralysed the Turtwig that hit it, six times of six).

**After the battle.** The status stays on the party member (`sim::wild` writes it back with the HP and PP), and command
334's heal clears it (game-scripts.md: status to 0).

**Cases.** `battle_turns.py`'s para cases (18, 180 turns): the player's Thunder Shock on a faster Starly, a faster
player against a Starly with Thunder Shock beside Tackle, and the trainer's Pokémon with Thunder Shock beside Tackle
(flags 0x23). `battle_doubles.py`'s para cases (18, 138 turns): both player battlers with Thunder Shock; both foes with
it beside Tackle under flag 7 (Flag 7 and resisted moves, below); and both player battlers with it against foes at
8 HP, so the shocks knock them out (para-ko). Every turn the same: in the singles 8 paralysed and 9 stops; in the
doubles 7 paralysed (Ralts each time in the para-player cases, and the Turtwig that hit it by Synchronize) and 17
stops. Without the draw after a knock-out, 6 of para-ko's 18 turns differ. No foe's Thunder Shock paralysed a player
battler in the doubles cases.

**Not measured, refused by the engine:** other status bits (sleep, poison, burn, freeze), Quick Feet (95), Limber (7)
and Shield Dust (19) against the chance, Synchronize onto a user with Limber, a run, switch, ball or item while a
battler has a status, effect 6 on a target its type cannot touch, Serene Grace (32) on the user, and Magic Guard (98)
on a paralysed battler. The explainer also reads Leaf Guard in sun, a substitute and Safeguard as blocking it; none
of those is played.

## Confusion

**Confusing.** Supersonic (48, effect 49) draws for accuracy as any move; when it lands on a target not confused, one
draw from 0x02242C91 sets bits 0-2 of the target's condition word (+0x70) to the draw mod 4 plus 2, so 2-5, and the
two pairs of a hit follow. On a target already confused it lands without effect, and the one pair of a miss follows.
Confusion (93, effect 76) deals damage as plain damage and after a hit draws from 0x022538B3, the paralysis chance's
draw (Paralysis): below the record's chance (10) mod 100, the length draw follows. `confirmed` by the cases below;
the explainer reads the chance's draw as made before every blocker, and a knocked-out or confused target as getting no
length draw (`likely`: no case knocked a target out with Confusion).

**Each move while confused.** Before a confused battler's move the counter falls by 1, with no draw. At 0 the battler
snaps out and moves. Otherwise one draw from 0x0224EBC5: odd, it moves; even, it hurts itself instead: one random
factor draw from 0x0225AEC3, damage as a physical move of power 40 with its own attack against its own defence (stages
counted), no critical draw, no type or same-type bonus, and then the one pair of a miss; no PP is used. So a length
of c gives c-1 coin draws. `confirmed` by the cases below: every self-hit's HP and every turn's draws the same; the
explainer reads the same (status-confusion answer, `likely` on its own).

**After the battle, a switch or a faint** the engine drops the counter: a party entry has no condition word, and a
battler sent in or fainted starts with none (`guess` for a faint and a send-in: no case shows them; a switch while
confused is refused, below).

**The trainer's AI.** Under flag 0 Supersonic on a target already confused scores -5 (explainer, `likely`; the trainer
cases below have flags 0x23 and match). Effect 76 has no scoring of its own: it scores as a damaging move.

**Cases.** `battle_turns.py`'s conf cases: the player's Supersonic and Confusion against the wild Starly with Tackle
in both slots, the Starly's Supersonic beside Tackle against the player, and the trainer's. `battle_doubles.py`'s conf
cases: Confusion for both player battlers, and for both foes beside Tackle. Singles: 24 cases, 240 of 240 turns the
same, 51 confused and 57 self-hits. Doubles: 12 cases, 120 of 120 turns, 18 confused and 17 self-hits. With Tackle
in both of the Starly's slots the game takes the PP from the first, in a single battle as in a double one (Double
battles).

**Not measured, refused by the engine:** a battler both confused and paralysed (the explainer reads the coin as first,
and the paralysis draw only after it moves), a self-hit that knocks the battler out, Own Tempo (20) on the target,
Shield Dust (19) and Serene Grace (32) with Confusion, Supersonic under flags 2, 8 or 10 or on Own Tempo, Supersonic
in a double battle, other condition bits, and a run, switch, ball or item while a battler is confused. The explainer
also reads a substitute and Safeguard as blocking both moves; neither is played.

## Drain

**The heal.** A move of effect 3 (Absorb, Mega Drain, Leech Life and two others) deals damage as plain damage, with
the same draws, and no draw of its own. After a hit the user regains half the HP the target lost (rounded down, at
least 1, and not past its maximum). `confirmed`: the drain cases below. Against a Starly of 1 HP the boosted Absorb
(damage 4 or more) gave back 1: half the HP lost, not half the damage. A miss gives nothing (`confirmed` in the
cases' misses). The explainer reads the same (drain answer), and Liquid Ooze (64) on the target as hurting the user
by the same amount, Big Root as raising the heal and Heal Block as stopping it (`likely`).

**Pinch abilities.** Overgrow (65) raises a Grass move's power by half when its user has a third of its maximum HP or
less (power x 15 / 10, before the formula). `confirmed`: the player's Turtwig at 60 of 200 HP; without the boost all six
drain-player cases differ on their first turn. Blaze (66, Fire), Torrent (67, Water) and Swarm (68, Bug) are
played the same way, `guess` (no case uses them).

**The trainer's AI.** Effect 3 scores as a damaging move under the flags measured (the trainer cases below, flags
0x23, match). Flag 2 takes 3 off a drain move the target resists, on a draw whose low byte is 50 or more: the
explainer's reading, and the multi battle's partner (flags 0x7) plays it with Absorb at Stunky in the multi-real and
multi-jubilife cases (section Focus Energy, Poison Gas and Fake Out), `confirmed`. Flag 0 loads the target's ability for
Absorb as for plain damage.

**Cases.** `battle_turns.py`'s drain cases: the player's Absorb at 60 of 200 HP against a Starly of special defence
5; the same against a Starly of 1 HP, knocked out; the Starly's Absorb beside Tackle; and the trainer's. 24 cases, 150
turns, 71 drains, all the same. `battle_doubles.py`'s drain cases: Absorb for both player battlers at 60 HP, and for
both foes beside Tackle: 12 cases, 96 of 96 turns the same.

**Not measured, refused by the engine:** Liquid Ooze on the target. Held
items (Big Root) are refused everywhere; Heal Block and substitutes are not played.

## Sleep and Thunder Wave

**Landing.** Hypnosis (95, effect 1) and Thunder Wave (86, effect 67) draw for accuracy as any move. When one lands on
a target with no status, sleep makes one draw from 0x02242C91, the draw confusion's length uses (Confusion), and sets
bits 0-2 of the status word (+0x6C) to the draw mod 4 plus 2; Thunder Wave makes no draw and sets 0x40 (Paralysis).
Then the two pairs of a hit follow. On a target with a status either lands without effect, and the one pair of a miss
follows. `confirmed` by the cases below.

**Asleep.** Before a sleeping battler's move the counter falls by 1, with no draw. While it stays above 0 the battler
sleeps: no PP, and the one pair of a miss. At 0 it wakes and moves in the same turn. So a length of c sleeps c-1
turns. `confirmed` by the cases below; the explainer reads the same (status-paralysis-sleep answer).

**The trainer's AI.** Under flag 0 either move scores -10 on a target with a status; flag 5's +2 applies as to other
status moves (`confirmed`: the trainer cases, flags 0x23). The explainer reads more -10s for Insomnia (15) and Vital
Spirit (72) against sleep, and for a Ground target, Limber (7), Volt Absorb (10), Motor Drive (78) or Magic Guard (98)
against Thunder Wave; the engine refuses those.

**Cases.** `battle_turns.py`'s sleep and wave cases: the player's Hypnosis or Thunder Wave against the wild Starly with
Tackle in both slots, the Starly's beside Tackle, and the trainer's beside Tackle. 36 cases, 360 of 360 turns the
same: 61 statuses landed, 91 turns asleep, 33 stops by full paralysis.

**Not measured, refused by the engine:** the abilities above against the move, Synchronize against Thunder Wave, a
Ground target of Thunder Wave, a battler both asleep and confused, both moves in a double battle. The explainer also
reads Leaf Guard in sun, a substitute, Safeguard and Uproar as blocking them; none of those is played.

## Flinching

**The chance.** A move of effect 31 (Bite, Headbutt, Stomp, Astonish and others) deals damage as plain damage and after
a hit draws from 0x022538B3, the paralysis chance's draw (Paralysis): below the record's chance (30 for Bite) mod 100,
with the target standing, the target flinches. A target that has not moved yet this turn then loses its move: no PP,
no draw, and the one pair of a miss (in a double battle, the move's end pass). A target that has moved already loses
nothing. `confirmed` by the cases below, in singles and doubles.

**Cases.** `battle_turns.py`'s flinch cases: the player's Bite against the slower wild Starly with Tackle in both
slots, a faster Starly's Bite beside Tackle, and the trainer's faster Pokémon's (flags 0x23). 18 cases, 180 of 180
turns the same, 50 chances passed. `battle_doubles.py`'s flinch cases: Bite for both player battlers (5 turns: by the
sixth a foe is knocked out, and the level gained rebuilds the player battlers' HP from the party, which the 200-HP
cases do not match), and for both foes beside Tackle: 12 cases, 78 of 78 turns the same, 39 chances passed.

**Not measured, refused by the engine:** Inner Focus (39) and Shield Dust (19) on the target, Serene Grace (32) on the
user, a flinch on a battler with a status other than freeze, or confusion (which check comes first is not measured), and an effect-31
move on a target its type cannot touch.

**Stomp** (effect 150) plays as effect 31 with Stomp's chance of 30, and its doubled power against a target that used
Minimize (the target's word +0x80 bit 0x100, as the explainer reads it) cannot come up: the engine plays no Minimize.
`confirmed` as a flinch chance: `battle_turns.py`'s stomp cases (the player's, and a faster wild Starly's beside
Tackle) and `battle_doubles.py`'s (both player battlers, and both foes beside Tackle).

## Burn and poison

**The chance.** Ember (effect 4, chance 10), Flame Wheel (effect 125, the same with a frozen user's thaw) and Poison
Sting (effect 2, chance 30) deal damage as plain damage and after a hit draw from 0x022538B3, the paralysis chance's
draw: below the chance mod 100, with the target standing, a target with no status and not of a type the status
cannot reach (Fire for a burn; Poison or Steel for poison) is burned (status bit 0x10) or poisoned (0x08). Synchronize
(28) on the target passes it back to a user with no status, as it does paralysis.

**The turn's end.** Each battler burned or poisoned loses an eighth of its maximum HP, rounded down, at least 1, with
no draw, in the turn's order (the explainer reads the speed list, each battler's steps before the next's).

**Damage.** A burned attacker's physical damage is halved before the 2 is added (the base damage, rounded down, then
halved, rounded down); special moves are not. The explainer reads Guts (62) raising attack by half with any status
and skipping the halving.

`confirmed`: `battle_turns.py`'s burn, wheel, poison and stomp cases, Ember, Flame Wheel, Poison Sting and Stomp for
the player against the wild Starly with Tackle in both slots, Ember and Poison Sting for the Starly beside Tackle and
for the trainer's Pokémon (flags 0x23), Stomp for a faster Starly, every battler at 300 HP: 68 cases, 408 of 408
turns the same, 31 statuses given and 122 losses at the turn's end, the burned battlers' Tackles halved.
`battle_doubles.py`'s burn, poison and stomp cases, the moves for both player battlers against the foes with Tackle
and Growl or Leer (Ralts has Synchronize: the burns and poisons it took came back to the Turtwigs), and for both foes
beside Tackle (flag 7 with Ember, super effective on the Turtwigs): 36 cases, 180 of 180 turns the same, 26 burned or
poisoned, 138 losses. The minimum of 1 and the halving's rounding are `likely` (synthetic tests only).

**Not measured, refused by the engine:** Water Veil (41), Immunity (17), Leaf Guard (102) and Shield Dust (19) on the
target, Serene Grace (32) on the user, Guts, Magic Guard and Quick Feet with a status, Synchronize's status on a user
it cannot reach, a faint at the turn's end in a single battle (a double battle's is in Double battles: The end),
a frozen Flame Wheel user (freeze is not played), and a run, switch, ball
or item with a status.

## Freeze

**The thaw.** A frozen battler (status bit 0x20) draws once at its move attempt, after the sleep check and before the
confusion coin (the draw from 0x0224E92F, as the explainer reads it): with r % 5 == 0 it thaws and moves; otherwise it uses no PP, makes no other draw and the action ends
with the one pair of a miss (in a double battle, the move's end pass). Flame Wheel and Sacred Fire (effect 125) and
Flare Blitz (253) still take the draw, and on a failure thaw the user and go on. The draw comes before a flinch: a
battler both frozen and flinched draws, then loses its move either way. There is no draw at the turn's end.
`confirmed`: `battle_turns.py`'s frozen cases (the wild Starly frozen at the start against the player's Tackle or
Ember, and the player frozen against the Starly), 84 of 84 turns the same with 34 frozen turns; and two Ice Fang turns
where a frozen battler also flinched, which differ when the flinch is played first. The explainer's reading
(`likely`) said where to look and named Flare Blitz, which is not measured.

**A Fire hit thaws.** A damaging Fire move that hits a frozen target and leaves it standing thaws it, with no draw.
`confirmed` by the frozen-ember cases (Ember thawed the Starly).

**Ice Fang** (move 423, effect 274) deals damage as plain damage, then after a hit draws twice from 0x02247E5D, each
below the record's chance of 10 mod 100: first a freeze, then a flinch (as Flinching). Both draws are made even when the
first passes or the target fainted. The freeze needs a standing target with no status, neither type Ice, and not Magma
Armor (40) or Shield Dust (19); both can happen at once. `confirmed`: `battle_turns.py`'s fang cases (the player's,
and the trainer's beside Tackle), 112 of 112 turns the same with 24 frozen turns and 19 flinches;
`battle_doubles.py`'s fang cases (both foes beside Tackle), 42 of 42 turns the same with 10 frozen turns. Safeguard
also blocks it (see Safeguard); sun cannot come up: the engine plays no weather.

**The freeze chance** (effect 5: Ice Punch 8, Ice Beam 58, Powder Snow 181 at both foes, each chance 10) deals
damage as plain damage, then after each hit makes the burn chance's draw (0x022538B3): below the chance mod 100 a
standing target with no status, neither type Ice, and not Magma Armor or Shield Dust is frozen. The draw is made even
when nothing can follow. Synchronize does not pass it back. Powder Snow plays each foe in full, the chance included,
before the next (`~/pt-explainer/out/effect-5.txt`). The AI has no block for it under flags 0, 1, 2 and 7: it is a
damaging move (`likely`, from the explainer). `confirmed`: `battle_doubles.py`'s freeze cases, Powder Snow beside
Tackle and Tackle beside Ice Beam for the player battlers against Tackle and Growl or Leer, and for Magnemite and
Ralts, six turns at 300 HP: 16 cases, 96 of 96 turns the same, 13 freezes and 23 frozen turns. Without the draw, 88
of them differ. Safeguard also blocks it (see Safeguard); sun cannot come up: the engine plays no weather.

**Twister** (move 239, effect 146, at both foes) plays as a flinch chance of 20 (Flinching). `confirmed`:
`battle_turns.py`'s twister cases (48 of 48 turns the same) and `battle_doubles.py`'s for both player battlers (36 of
36, 27 flinches). Its doubled power against a battler in Fly or Bounce cannot come up: the engine plays neither.

**Gust** (move 16, effect 149, Flying, power 40) plays as plain damage: its doubled power at a battler in Fly or
Bounce cannot come up, as for Twister. The AI scores it as plain damage (the sound load under flag 0). `confirmed`:
`battle_doubles.py`'s gust cases, Gust beside Tackle for the player battlers against Tackle and Growl or Leer, and for
Magnemite and Ralts against Tackle, five turns at 999 HP: 12 cases, 60 of 60 turns the same.

**Splash** (move 150, effect 85) does nothing: no draw, a pass as for a move that takes, and the pass at the end. The
AI scores it as a status move (the sound load under flag 0). `confirmed`: `battle_doubles.py`'s splash cases, as the
gust cases with Splash: 12 cases, 60 of 60 turns the same; with only the pass at the end, 31 of them differ.

**The trainer's AI.** No flag tests either effect, as the explainer reads it: they score as damaging moves,
`confirmed` by the trainer's Ice Fang cases. A frozen target counts as one with any status (`likely`: no case has a
status move aimed at a frozen target).

**Not measured, refused by the engine:** a burn chance whose draw passes against a frozen target (whether the thaw or
the burn check comes first), a Fire move with Normalize (96) on a frozen target, Serene Grace on Ice Fang's user, and a
frozen battler that is confused or in Bide.

## Fixed damage

**Effect 87** (Night Shade, Seismic Toss) draws for accuracy only: no critical or random factor draw. On a hit the
target loses HP equal to the user's level, whatever the types' factors, up to its HP; then the two pairs of a hit, or
the one draw after a knock-out, as for any move. `confirmed`: `battle_turns.py`'s fixed cases, the player's Seismic
Toss against the wild Starly (Normal and Flying), the Starly's beside Tackle, and the player's against a Starly of
12 HP, knocked out in two hits: 18 cases, 108 of 108 turns the same.

**Effect 130** (SonicBoom, move 49) draws and plays the same way, for 20 HP. In a double battle it draws as effect 87:
accuracy, a pass after the hit and one at the end. The trainer's scoring estimates it at 20, as a damaging move for
flags 0, 1, 5 and 7, and flag 7 skips its resisted and super-effective steps, as for effect 87 (the explainer's
reading). `confirmed` in doubles: `battle_doubles.py`'s sonic cases, battler 2's SonicBoom and Magnemite's beside
Tackle under flags 0 and 7 (chosen 39 times in 42), with Ralts's Teleport beside Tackle: 6 cases, 42 of 42 turns. `confirmed`: `battle_turns.py`'s sonic cases,
the player's SonicBoom against the wild Starly, and the trainer's Pokémon's beside Tackle under flags 0x23 (where
flag 1's −1 for the weaker Tackle made it choose SonicBoom every turn): 9 cases, 72 of 72 turns the same.

**Effect 41** (Dragon Rage, move 82, Dragon, special, power 1) is the same script for 40 HP. Dragon touches every
type. The AI estimates it at 40, by the move's number, and scores it as Sonic Boom
(`~/pt-explainer/out/effects-41-32-119-193-225.txt`). `confirmed`: `battle_doubles.py`'s dragonrage cases, Dragon
Rage beside Tackle and Tackle beside Dragon Rage for the player battlers against Tackle and Growl or Leer, and for
Magnemite and Ralts against Tackle, six turns at 999 HP: 72 of 72 turns the same; with 30 HP, none.

**At a type it cannot touch** (Night Shade at a Normal type, Seismic Toss at a Ghost type) effect 87 still draws for
accuracy, then has no effect, with no pass after it; the pass at the move's end follows. The trainer's scoring
estimates it at 0 and flag 0 scores it as useless (−10), as any damaging move the chart gives no effect against the
target; flag 7 still makes its strongest-move draw for a move estimated at 0. `confirmed`: `battle_turns.py`'s
shade-normal and toss-ghost cases, the player's Night Shade against the wild Starly and Seismic Toss against a
Ghost-type Starly (12 cases, 72 of 72 turns the same), and fx-shade-normal and fx-toss-ghost, the trainer's Pokémon's
Night Shade beside Tackle at a Normal-type player under flags 0x83, and Seismic Toss beside Tackle at a Ghost-type
player, which Tackle cannot touch either, under flags 0x83 and 0x1 (12 cases, 72 of 72 turns the same). Whether flag 0
takes −10 once or twice for effect 87 (the explainer reads a second test in its own block) is `likely` once: no case
tells them apart, as both lose to a move that lands.

**Not measured, refused by the engine:** effect 87 at an untouchable target in a double battle, and the trainer's AI
with effect 130 on another move id.

**Teleport** (move 100, effect 153) fails in a trainer battle, for either side: no draw, the PP spent, then a miss's 2
draws in a single battle, or only the pass at the end in a double battle. Flag 0 takes 10 off it always; flag 5
takes its chance as on any status move (the explainer's reading). `confirmed`: `battle_turns.py`'s tele cases, the
trainer's Pokémon with Tackle beside Teleport under flags 0x23 (never chosen, as the 10 off predicts) and the
player's Teleport in the trainer battle: 9 cases, 66 of 66 turns; and Ralts's Teleport in the doubles sonic cases
(chosen 20 times in 42, under flag 7 alone). In a wild battle it flees, which is refused.

## Multi-hit moves

**The count.** A move of effect 29 (Fury Attack, Double Slap, Pin Missile and others) first draws from 0x022422D9: mod
4 below 2 gives that plus 2 strikes; otherwise a second draw from 0x022422EB gives mod 4 plus 2, so 2-5 in all, the
first draw's 0 and 1 favouring 2 and 3. `confirmed`: every count in the probes and the cases below.

**The strikes.** Each strike draws for a critical hit and the random factor, as plain damage (A move's draws); the
first also draws for accuracy, and a miss there ends the move with the one pair of a miss. Each strike that leaves the
target standing is followed by a pair, and the last by one more, so a single strike's draws match a plain hit's. A
strike that knocks the target out ends the move (the draws after are not compared: a faint ends a single battle).
`confirmed`: `battle_turns.py`'s multi cases, the player's Fury Attack against the wild Starly, the Starly's beside
Tackle, and the player's against a Starly of 10 HP: 18 cases, 108 of 108 turns the same, 179 strikes.

**Not measured, refused by the engine:** a target the move's type cannot touch and the trainer's AI with effect 29.
In a double battle see Double battles: The end.

## Recoil

**Effect 48** (Take Down, Submission) deals damage as plain damage, with the same draws and none of its own. After a
hit the user loses a quarter of the HP the target lost, rounded down, at least 1. `confirmed`: `battle_turns.py`'s
recoil cases, the player's Take Down against the wild Starly, the Starly's beside Tackle, and the player's against a
Starly of 6 HP, knocked out, where the player lost 1, a quarter of the HP lost and not of the damage: 18 cases, 103 of
103 turns the same, 63 recoils. The minimum of 1 is `likely`: no case dealt less than 4.

**Not measured, refused by the engine:** Rock Head (69) and Magic Guard (98) on the user, recoil that knocks the user
out, and the trainer's AI with effect 48.

In a double battle the same: `confirmed` by `battle_doubles.py`'s takedown cases, both player battlers with Take Down
against the trainer's two: 6 cases, 36 of 36 turns the same.

## Brave Bird

**Effect 198** (Brave Bird) deals damage as plain damage, with the same draws and none of its own. After a hit the user
loses a third of the HP the target lost, rounded down, at least 1, also when the target faints. `confirmed`:
`battle_turns.py`'s bbird cases, the player's Brave Bird against the wild Starly, the trainer's Pokémon's beside
Tackle, and the player's against a Starly of 6 HP, knocked out: 18 cases, 78 of 78 turns the same. In a double battle
the same: `battle_doubles.py`'s strong cases (Brave Bird, Close Combat and Double Hit on both sides), 6 cases, 24 of 24
turns the same.

**Not measured, refused by the engine:** Rock Head, Magic Guard and Reckless (120: the power times 1.2, `likely`) on
the user, recoil that knocks the user out, and the trainer's AI with effect 198 under flags past 0, 1, 5 and 7.

## Close Combat

**Effect 229** (Close Combat) deals damage as plain damage, with the same draws. After a hit the user's defence, then
its special defence, fall one stage with no draw, also when the target faints; a stage at its floor stays. `confirmed`:
`battle_turns.py`'s ccombat cases, as for Brave Bird: 18 cases, 78 of 78 turns the same, and the strong double cases.
That a stage at its floor stays while the other falls is `likely`: no case started at the floor.

**Not measured, refused by the engine:** Simple on the user, and the trainer's AI with effect 229 under flags past 0,
1, 5 and 7.

## Double Hit

**Effect 44** (Double Hit) strikes twice with no draw for the count. Each strike draws a critical hit and a random
factor; only the first draws accuracy, as for effect 29. A knock-out at the first strike ends the move. `confirmed`:
`battle_turns.py`'s dhit cases, as for Brave Bird, where a Starly of 6 HP falls at the first strike: 18 cases, 80 of
80 turns the same, and the strong double cases. The trainer's AI estimates it as one strike, as effect 29.

**Not measured, refused by the engine:** a target the move's type cannot touch, a faint in a double battle, and the
trainer's AI with effect 44 under flags past 0, 1, 5 and 7.

## Foresight

**Effect 113** (Foresight, Odor Sleuth) makes no draw and never fails: it sets bit 0x20000000 of the target's condition
word, and from then on the type chart's rows after its mark are skipped against that target, so Normal and Fighting
moves hit a Ghost type. It passes for its message and at its end, as Lucky Chant. `confirmed`: `battle_turns.py`'s
foresight cases, the player's Foresight against the wild Starly, the trainer's Pokémon's beside Tackle, and the
Starly's Foresight beside Tackle against a Ghost-type player, whose Tackle then hits: 18 cases, 144 of 144 turns the
same. That it ignores raised evasion is a `guess` (the explainer); no case raised it.

## Mean Look

**Effect 106** (Mean Look, Spider Web, Block) makes no draw. It sets bit 0x04000000 of the target's condition word,
with a pass; used at a target already held it fails, with only the pass at its end. A held player who chooses Run is
told it cannot escape and chooses again: no turn is played and nothing is drawn past the enemy's choice. `confirmed`:
`battle_turns.py`'s meanlook cases, the player's against the wild Starly and the trainer's Pokémon's beside Tackle, 12
cases, 96 of 96 turns the same; and meanlook-run, the slower player touching Run against the Starly's Mean Look, 6
cases, 10 of 10 turns the same, where a slower player's escape would have drawn. Run Away still escapes (`likely`, from
the explainer).

**Not measured, refused by the engine:** a held player's switch, and the hold ending when its user leaves.

## Haze

**Effect 25** (Haze, target field 0x40) makes no draw and never fails: every battler's stages go back to 6, and bit
0x00100000 of each condition word (`guess`: Focus Energy) is cleared. It passes for its message and at its end.
`confirmed`: `battle_turns.py`'s haze cases, the player's Haze against the wild Starly using Growl and Sand Attack, and
the trainer's Pokémon's beside Tackle: 12 cases, 96 of 96 turns the same.

## Jump Kick

**Effect 45** (Jump Kick, Hi Jump Kick) deals damage as plain damage. On a miss the critical-hit and random-factor draws
are still made, and the user loses half the damage the hit would have dealt, at most half the target's maximum HP,
with no pass. At a target its type cannot touch it crashes too, for half the target's maximum HP. `confirmed`:
`battle_turns.py`'s jumpkick cases, the player's against the wild Starly using Double Team and Sand Attack, the
trainer's Pokémon's beside Tackle, and the player's at a Ghost-type Starly (100 HP lost each turn, half its 200): 16
cases, 102 of 102 turns the same. Hi Jump Kick is `likely` the same: no case used it.

**Not measured, refused by the engine:** Magic Guard and Reckless on the user, a crash that knocks the user out, and the
trainer's AI with effect 45 under flags past 0, 1, 5 and 7.

## Pursuit

**Effect 128** (Pursuit) is plain damage as a move. When the player switches out while the enemy has chosen Pursuit,
the enemy hits the battler leaving before the newcomer comes in: its PP comes off the first slot holding the move, then
a critical-hit and a random-factor draw with no accuracy draw, at double power, and a pass. The enemy does not act
again that turn. `confirmed`: `battle_turns.py`'s pursuit cases, the player's against the wild Starly, the trainer's
Pokémon's beside Tackle, and the Starly's Pursuit at the player's switch on the first turn: 18 cases, 120 of 120 turns
the same.

**Not measured, refused by the engine:** a pursuer with a status or condition, Pressure on the battler leaving, a
knock-out by Pursuit at a switch, the player's Pursuit at the trainer's switch, and the trainer's AI with effect 128
under flags past 0, 1, 5 and 7.

## Future Sight

**Effect 148** (Future Sight; Doom Desire is `likely` the same) works out its damage at use and deals it to the
target's slot at the end of the turn two turns later. At use, while none is due on that slot, it makes one draw, the
random factor (0x0225AEC3), and stores the damage: the formula with no critical hit and that factor, without the
same-type boost or the type chart. It passes for its message and at its end. While one is due on the slot it fails
after an accuracy draw (0x0224F231), with one pass. At each turn's end the slot's countdown (3 at use) falls by one;
at 0 the move lands on whoever stands in the slot: one accuracy draw for the stored user, then the stored damage, with
no type factor (a Psychic-type Ralts took it unhalved). That draw comes after the first of the turn's closing sorts
(A whole turn, below). `confirmed`: `battle_turns.py`'s future cases, the player's Future Sight every turn against
the wild Starly, and the trainer's Pokémon's beside Tackle, 12 cases, 96 of 96 turns the same; and
`battle_doubles.py`'s future cases, both player battlers' Future Sight at the same foe (the second fails) and Ralts'
beside Tackle, 12 cases, 72 of 72 turns the same.

**The AI.** It estimates Future Sight as an ordinary hit landing now. Flag 0 gives -12 while one is due on either
side (a type the move cannot touch gives -10 first). This rule and the -12 are the explainer's reading (`likely`), and
the AI's choices in the cases above agree with it.

**Not measured, refused by the engine:** a landing on a type immune to the move or weak to it, a landing that knocks
the target out, a Future Sight due on a slot or from a user that is down, two landing at one turn's end, flag 7 beside
a partner that knows Future Sight or Doom Desire, and the trainer's AI with effect 148 under flags past 0, 1, 5 and 7.
The explainer reads the slot's countdown as kept by the slot, so a newcomer takes the hit (`likely`, no case).

## Imprison

**Effect 192** (Imprison, move 286) makes no draw. Every use, even one that fails, sets bit 0x40000000 of the move-effect
word (+0x80) of each battler on the other side. It fails when the user's word already has 0x2000, or when no battler
on the other side, standing or not, knows one of the user's moves; else it sets 0x2000 on the user. It passes for its
message when it works and at its end, as Lucky Chant. While the user has 0x2000, a battler on its other side cannot
choose a move the user knows. A switch or a faint clears the word. `confirmed`: `battle_doubles.py`'s imprison cases.
In imprison-foes, Magnemite's Imprison fails (no player battler knows Pound) and Ralts' works (they know Growl), so the
player battlers carry 0x40000000 and Ralts 0x2000. In imprison-player, both player battlers use it at foes that know
none of their moves, so it always fails. 12 cases, 54 of 54 turns the same, the +0x80 word recorded each turn.

**The AI.** Flag 0 gives -10 when the target has 0x40000000 and the AI's own word has no 0x2000; with 0x2000 it
changes nothing. This is the explainer's reading (`likely`), and the AI's choices in the cases agree with it.

**Not measured, refused by the engine:** a battler choosing while one of its moves is blocked (the game leaves the
move out of the choice; for the player the move cannot be picked), a move blocked after it was chosen (the game shows
a message in its place), a Baton Pass, and the trainer's AI with effect 192 under flags past 0, 1, 5 and 7. For all
status moves, the engine also refuses flag 1 at a target the move's type hits four times over, a term it has not
measured.

## Mud Sport

**Effect 201** (Mud Sport, move 300, a field move: no target is chosen) makes no draw. It fails while its user carries
bit 0x10000 of its move-effect word (+0x80), with one pass; otherwise it sets the bit, with two passes. Only the user's
own bit counts. While any battler's word has the bit, fainted or not, an Electric move's power is halved, rounded
down, before the damage formula; the halving is in the trainer AI's damage estimate too. Nothing counts it down. **Not
measured:** that the bit goes when its user leaves the field (the explainer's reading, `guess`; no case switches). The explainer's
reading is `~/pt-explainer/out/effect-201.txt`.

`confirmed`: `battle_doubles.py`'s mud cases. In mud-player, both player battlers use Mud Sport every turn beside
Tackle (it works once each, then fails), against Magnemite's ThunderShock and Tackle and Ralts' Tackle and Growl; in
mud-foes, Magnemite has Mud Sport and ThunderShock beside Ralts with Tackle and Mud Sport. 12 cases, 72 of 72 turns the
same. Without the halving in the AI's estimate, the foes' choices from the second turn on differ.

**The AI.** Flag 0 loads the target's ability once (Soundproof's load), and gives -10 when the AI's own battler carries
the bit. Flag 2 gives -1 when the AI's HP is under half, else +1 at an Electric target and -1 at any other. Flags 1, 3
and 7 do nothing for it. The explainer's reading; the cases' choices replay with it, but no case puts the AI under
half its HP, so flag 2's -1 there is `likely`. The engine refuses Mud Sport under flags other than 0, 1, 2, 3 and 7.

## Water Sport

**Effect 210** (Water Sport, move 346, a field move) is Mud Sport's twin: bit 0x20000 of the user's move-effect word,
and Fire moves' power halved, rounded down, while any battler carries it, at the same step of the damage routine. The
same draws (none) and passes, failure while the user carries its own bit, and AI: flag 0's -10 when the AI's own
battler carries the bit, flag 2's +1 at a Fire target, else -1, and -1 under half HP. A Fire move under both Sports is
halved once; an Electric one too. Baton Pass keeps both marks (`guess` from the code; Baton Pass is not played)
(`~/pt-explainer/out/effect-210.txt`).

`confirmed`: `battle_doubles.py`'s water cases, the mud cases with Ember in place of ThunderShock: 12 cases, 72 of
72 turns the same. With no Fire halving, 51 of them differ.

**Not measured:** the halving in the AI's estimate (`likely`: no record's choice turned on it); flag 2 under half HP.

## AncientPower

**Effect 140** (AncientPower 246, Silver Wind 318, Ominous Wind 466; chance 10) deals damage as plain damage. After a
hit, one draw from 0x022538B3, the paralysis chance's draw: below the chance mod 100, with the target standing, the
user's attack, defence, speed, special attack and special defence each rise by 1; one at 12 stays there. The raise
adds no pass. The explainer reads Serene Grace doubling the chance, and the AI scoring it as plain damage under every
flag, the chance not valued (`~/pt-explainer/out/effect-140.txt`).

`confirmed`: `battle_doubles.py`'s ancient cases, AncientPower and Silver Wind for the player battlers against Tackle
and Growl or Leer, and for Magnemite and Ralts beside Tackle, eight turns at 300 HP: 12 cases, 96 of 96 turns the
same, 17 raises.

**Not measured, refused by the engine:** Serene Grace on the user; the AI with these moves under flags other than 0,
1, 2, 3 and 7.

## Low Kick and Grass Knot

**Effect 196** (Low Kick 67, Grass Knot 447; power 1 in the move record) deals damage as plain damage with a power from
the target's weight in hectograms, the Pokédex's list by species (pokedex.md): the first row of the table at 0x0226E5F0
whose limit is at least the weight, (100, 20), (250, 40), (500, 60), (1000, 80), (2000, 100), else 120. It makes the
draws of plain damage and no other. The trainer AI's estimate uses the same power, and flag 0 makes a third load of the
target's ability for Wonder Guard after the two of plain damage (`~/pt-explainer/out/effect-196.txt`).

`confirmed`: `battle_doubles.py`'s weight cases, Low Kick and Grass Knot beside Tackle for the player battlers against
Tackle and Growl or Leer, and for Magnemite and Ralts, six turns at 300 HP: 12 cases, 72 of 72 turns the same, every
foe choice the game's. Only the bands of 20 (Magnemite and Ralts) and 40 (Turtwig) come up; the rest of the
table is the explainer's reading (`likely`).

**Not measured:** a battler whose weight the game changed in the battle (the game keeps it in the battler record at
+0x20, read at the start; the engine reads the species' list); the AI with these moves under flags other than 0, 1, 2,
3 and 7, which the engine refuses.

## Metal Claw

**Effect 139** (Metal Claw 232, chance 10; Meteor Mash 309, chance 20) is AncientPower's chance with one stage: after a
hit, one draw from 0x022538B3, and below the chance mod 100 with the target standing the user's attack rises by 1, not
past 12 (`~/pt-explainer/out/effect-139.txt`).

`confirmed`: `battle_doubles.py`'s claw cases, Metal Claw and Meteor Mash beside Tackle for the player battlers against
Tackle and Growl or Leer, and for Magnemite and Ralts, eight turns at 300 HP: 12 cases, 96 of 96 turns the same, at
least 14 raises.

**Not measured, refused by the engine:** Serene Grace on the user; the AI with these moves under flags other than 0,
1, 2, 3 and 7.

## Aqua Ring

**Effect 251** (Aqua Ring, move 392, on the user) makes no draw. It fails while its user carries bit 0x1000000 of its
move-effect word (+0x80), with one pass; otherwise it sets the bit, with two passes, as Mud Sport. At each turn's end
a standing battler with the bit gets back a sixteenth of its maximum HP (at least 1), at most what it lacks; the
engine heals before poison, a burn or a hold takes HP (`guess`: no case has both).

`confirmed`: `battle_doubles.py`'s aqua cases, every battler at 150 of 300 HP: Aqua Ring beside Tackle for both player
battlers against Tackle and Growl or Leer, and for Magnemite and Ralts beside Tackle: 12 cases, 72 of 72 turns the
same, each marked battler 18 HP up at each turn's end.

**The AI.** Flag 0 loads the target's ability once (as Mud Sport) and gives -10 when its own battler carries the bit.
The explainer reads flag 2 drawing once when the AI's HP is 30% or more (+1 on a draw of 128 or more,
`~/pt-explainer/out/effect-251.txt`); flags 1, 3 and 7 do nothing. The cases' choices replay with flags 0 and 7.

**Not measured, refused by the engine:** the AI under flag 2 or flags past 0, 1, 3 and 7; that the bit goes when its
user leaves the field.

## Minimize

**Effect 108** (Minimize, move 107, on the user) is a stat-stage move (Stat-stage moves): evasion one stage up, with no
draw and the passes of a stat move on the user. Before the stage it sets bit 0x100 of the user's move-effect word
(+0x80), which stays when the stage is at 12 and the move fails. The explainer reads the bit as the mark Stomp's double
power reads (`guess`); the engine refuses Stomp at a marked battler. In the trainer's scoring it is Double Team's: flag
0 loads the target's ability twice, the second for No Guard (99), and gives -10 at evasion 12
(`~/pt-explainer/out/effect-108.txt`).

`confirmed`: `battle_doubles.py`'s minimize cases, Minimize beside Tackle for both player battlers against Tackle and
Growl or Leer, and for Magnemite and Ralts beside Tackle, eight turns at 300 HP: 12 cases, 96 of 96 turns the same,
the bit read in every record and evasion at 12 in 34 turn ends.

**Not measured, refused by the engine:** Stomp at a marked battler; the AI with Minimize under flags past 0, 1 and 7
(flag 2 draws up to five times, flag 3 once on the first turn).

## Wake-Up Slap

**Effect 217** (Wake-Up Slap, move 358) deals damage as plain damage, at double power (power x 20 / 10) when the
target's status has a sleep count (0x07). After the hit, a target left standing wakes: its sleep count is cleared. No
draw and no pass beyond a plain hit's. The trainer's scoring takes it as plain damage at the move's own power, under
flags 0, 1 and 7 (`~/pt-explainer/out/effect-217.txt`).

`confirmed`: `battle_doubles.py`'s slap cases, Wake-Up Slap beside Tackle for both player battlers with both foes
asleep for 3 turns at the start, and for Magnemite and Ralts beside Tackle with both player battlers asleep, six turns
at 300 HP: 12 cases, 72 of 72 turns the same, foes' choices included.

**Not measured, refused by the engine:** the AI with Wake-Up Slap under flags past 0, 1 and 7 (flag 2 scores it by the
type chart and the target's sleep).

## Follow Me

**Effect 172** (Follow Me, move 266, priority 3, on the user) makes no draw and cannot fail. It marks its user's side
(bit 0x100000 of the side record at ctx+0x1C4 + 8 x side, the user in bits 21-22; a second user that turn replaces
the first), with two passes, as Aqua Ring's success. For the rest of the turn a move of the other side aimed at one
battler goes to the marked battler while it stands, with no draw; spread moves and moves at the user or its side are
not redirected. The mark is cleared after the turn's end effects, at every turn's end, and not at a faint or a switch.
The explainer's reading is `~/pt-explainer/out/effect-172.txt` and `follow-me-wakeup.txt`.

**The AI.** Flag 0 loads the target's ability once (as Mud Sport); flags 1, 2 and 3 do nothing. Flag 7 makes one
draw: on 64 or more (of 256) the score changes by the AI's own HP and its partner's, each in bands above 30%, 50% and
90% of the HP (floored percent, strictly above): own at 30% or less -5; own above 90% with the partner above 90%, 51-90,
31-50 or at most 30: -1, +1, +2, +3; own 51-90: -2, -1, +1, +2; own 31-50: -2 (partner above 50), +1, +2.

`confirmed`: `battle_doubles.py`'s follow cases, Follow Me beside Tackle for Magnemite next to Ralts with Tackle and
Growl, the two foes' HP set per case so 10 of the table's band pairs come up, and Follow Me beside Tackle for both
player battlers against Tackle and Growl or Leer, six turns: 12 cases, 72 of 72 turns the same, 34 moves redirected,
every foe choice the game's.

**Not measured:** a move aimed at one foe at random (target kind 2, which the engine does not play), read as
redirected too without its draw; a move aimed at the user's own ally, which the engine redirects as the explainer
guesses; Lightning Rod beside it.

## Metronome

**Effect 83** (Metronome, move 118, target kind 0x01) picks a move with one draw per try: (value mod 467) + 1, so 1
to 467, tried again while the user knows the move or it is on the ROM's list of moves Metronome cannot call (overlay
16 at 0x33B1C, little-endian 16-bit move numbers, 0xFFFE a gap to skip, 0xFFFF the end; the engine reads it at load
and refuses a list with no end within 64 entries). The called move is then played as if chosen, with its own draws.
In a double battle a called move aimed at one battler gets its foe after the pick: the other side's Follow Me user
while it stands, with no draw; else, with both foes standing, one draw at 0x02253BC5 picks the foe by the value's low
bit, reversed (an even value gives the second foe of the pair); else the foe that stands. The explainer's reading is
`~/pt-explainer/out/effect-83.txt`. The trainer AI: flag 0 loads the target's ability once, and flags 1, 2, 3 and 7 do
nothing (as Mud Sport).

`confirmed`: `battle_doubles.py`'s metronome cases, Metronome for one player battler and for both foes, 8 turns each
over 12 cases: 96 turns, of which 52 the same, and 44 refused because the called move (or a later turn's state from
it) is not played yet; none differs. The foe's recorded target is not compared on a Metronome turn, since the AI
records the user's chosen target, not the called move's.

**Not measured:** Metronome in a single battle, which the engine refuses; the extra refusals the explainer reads under
Gravity and Heal Block (moves 19, 340, 26, 136, 150 and 393; 105 and thirteen others), which the engine does not play;
the 0xFFFE gap mark's place in the list, read but not seen to matter.

## Magnet Rise

**Effect 252** (Magnet Rise, move 393) makes no draw. It fails while the user's turns of it run (bits 13-15 of the
counter word, +0x8C, not 0) or with Levitate. Otherwise it sets bit 0x08000000 of the move-effect word and 5 turns, with
a pass for its message; a pass at its end either way, as Lucky Chant. At each turn's end the turns fall by one, with
no draw, and at 0 the bit goes: used on turn N, it is gone at the end of turn N+4 and works again on turn N+5. While
the turns run, a Ground move does not touch the battler: a hit at it draws for a critical hit, the random factor and
accuracy, and then only the pass at the move's end, with no chance draw. The AI's type routine reads it the same way: a
Ground move's estimate is 0 and its effectiveness score 0. `confirmed`: `battle_doubles.py`'s rise cases. In
rise-foes, Magnemite uses Magnet Rise and Tackle beside Ralts with Tackle and Leer. In rise-player, both player
battlers use it every turn against Ralts with Mud-Slap, which hit a risen player battler 3 times. 12 cases, 84 of 84
turns the same, the +0x80 and +0x8C words recorded each turn.

**The AI.** Flag 0 gives -10 when the AI's own bit is set, or it has Levitate or a Flying type. A Ground move at a
risen target gets flag 0's -10 for a move that cannot touch. This is the explainer's reading (`likely`), and the AI's
choices in the cases agree with it.

**Not measured, refused by the engine:** bit 0x0400 of the move-effect word (`guess`: Ingrain, which the explainer says
keeps a battler on the ground and makes Magnet Rise fail), flag 7 with an Electric status move beside Lightning Rod,
and the trainer's AI with effect 252 under flags past 0, 1, 5 and 7. A switch or a faint clears both words (`guess`:
no case switched). Gravity and Iron Ball are not played.

## Gyro Ball

**Effect 219** (Gyro Ball, move 360) is a damaging move whose power is worked out at each target before the draws: 25
times the target's speed over the user's, plus 1, an integer divide, at most 150. The speeds are not read fresh: they
are the ones the last turn-order compare stored for each slot. Every speed sort stores them for every battler it
compares, so the turn's first sort, before any move, stores the speeds the move then reads. Then it draws and hits
as plain damage, with no chance. The AI's estimate uses the same power from the same stored speeds. `confirmed`:
`battle_doubles.py`'s gyro cases. In gyro-player, both player battlers use Gyro Ball at their own speed. In gyro-slow
they use it at speed 20, set after the battle opened, so only the turn's compare stores it. In gyro-foes, Magnemite
and Ralts use it beside Tackle. 18 cases, 90 of 90 turns the same. The stored speeds are the explainer's reading
(`likely`): every case's speeds stayed the same within a turn.

**Not measured, refused by the engine:** a speed changed since the last compare (the explainer reads a second sort
after a speed change as a `guess`), a user of speed 0, and the trainer's AI with effect 219 under flags past 0, 1, 5
and 7.

## Captivate

**Effect 265** (Captivate, move 445, both foes) is a stat move: at each foe in speed order, one accuracy draw, then
two stages off its special attack, with a pass, as Growl's one stage off attack. It fails at a foe of the user's own
gender or when either is genderless: no stage change and no pass for that foe. A battler's gender comes from the
low nibble of battler byte +0x7E (0 male, 1 female, 2 none). The engine works it out from the species' gender ratio
and the personality's low byte (species.md, 0x10), as the game sets the byte when the battle opens (`likely`: the
cases' unedited Ralts and Turtwigs agree). `confirmed`: `battle_doubles.py`'s captivate cases, with Ralts made female
(the nibble and the personality's low byte, 0x10, together). In captivate-player, both player battlers' Captivate
takes Ralts to -6 and never touches Magnemite. In captivate-male, with Ralts left male, it never lands. In
captivate-foes, the female Ralts lowers the male Turtwigs and Magnemite's always fails. 18 cases, 84 of 84 turns the
same.

**The AI.** Flag 0 gives -10 at a target with Oblivious, or when the two are not of opposite genders; the stat rules
of Stat-stage moves (Clear Body, White Smoke, special attack at -6) follow. Only the first -10 counts: each ends flag
0 for the move. This is the explainer's reading (`likely`), and the AI's choices in the cases agree with it.

**Not measured, refused by the engine:** Oblivious on the target (the explainer: it fails with a message, unless the
user has Mold Breaker).

## Focus Energy, Poison Gas and Fake Out

Jubilife's multi battle gives the foes these three: Stunky has Focus Energy and Poison Gas, Glameow has Fake Out.
`battle_doubles.py`'s multi-jubilife cases play that battle as the game sets it (4 cases, 12 turns each), and its
multi-real cases the same battlers with their HP raised (6 cases, 8 turns). The explainer's reading is
`~/pt-explainer/out/effects-47-66-158.txt` (`likely`); the replay confirms what follows.

**Focus Energy (effect 47).** No draw at all, not even for accuracy. It sets the user's focus bit (condition bit
0x100000) with two passes, and fails when the bit is already set. A focused battler's moves land a critical hit at
odds of 1 in 4 (the stage-2 row of the odds table, 16, 8, 4, 3, 2) where an unfocused one's are 1 in 16; the
critical-hit draw is made either way.

**Poison Gas (effect 66).** One accuracy draw at its one target, then, if it lands, status 0x08 (poisoned) with a pass,
and the end pass. A target with a status already is not changed. The explainer reads it as failing at Immunity, a
Poison or Steel type and Safeguard; the cases do not meet those, and the engine refuses them.

**Fake Out (effect 158).** Priority +1, power 40, damage as plain damage: the critical-hit draw, the random factor,
accuracy, then a flinch draw at 100%, made even when the target has already moved. It works only on its user's
first turn in play; the game compares a turn number stored when the battler came in with the battle's turn count
(battler +0x94 and the context's +0x150, `guess` for which number each is). The engine keeps the turn each battler
came in on (`BattleState::arrived`, saved) and refuses a Fake Out after that turn, since its failure's draws are not
measured.

**The AI.** Under flags 0, 1 and 7 (the multi battle's foes and partner), `confirmed` by the replay:

- Flag 0 gives -10 to Focus Energy when its user is focused, to Fake Out after its user's first turn, and to Poison
  Gas at a target with a status or of the Poison or Steel type.
- Flag 0's ability loads: Focus Energy and Fake Out as for plain damage; Poison Gas loads twice more, once for
  Immunity, Magic Guard, Poison Heal and Leaf Guard and once for Hydration, unless the target is Poison or Steel
  (The AI's ability guess).
- Flags 1 and 7 score Fake Out as any damaging move.

The engine refuses these three effects under any other flag (flag 3 draws for them, the explainer reads), and Poison
Gas at a target with any ability flag 0 tests.

**Replay.** The cases' 84 turns are all the same, among them the faints the engine once refused (a multi-hit
move's faint and battler 2 fainting from poison: Double battles, The end). In multi-jubilife0's last turn the partner
takes Absorb at Stunky, as the engine does: the harness read the choice after the battle had freed its memory, and now
reads a battle's last choices as its first move draws. Three records (multi-real3, multi-jubilife1 and 2) end with
battler 0 knocked out and its replacement sent in: the game stops after "Go!", so no turn follows (open item O106).

## Swift

**Effect 17** (Swift, Faint Attack, Aerial Ace and others; the moves have accuracy 0) deals damage as plain damage
but makes no accuracy draw: the critical-hit and random-factor draws, then the after-move draws, and the move always
hits, whatever the stages. `confirmed`: `battle_turns.py`'s swift cases, the player's Swift against the wild Starly
using Double Team and Sand Attack (its evasion up to +6, the player's accuracy down to -5, every Swift a hit), the
Starly's Swift beside Double Team, and the trainer's beside Tackle (flags 0x23, chosen 48 times of 48): 18 cases, 144
of 144 turns the same. In a double battle, Faint Attack (one target) for both player battlers against foes with
Double Team or Sand Attack beside Tackle, and for the foes beside Tackle (flags 0x81): `battle_doubles.py`'s sure
cases, 12 cases, 72 of 72 turns the same. The trainer's AI scores it as a damaging move under flags 0, 1, 5 and 7.

**Not measured, refused by the engine:** the trainer's AI with effect 17 under other flags; a semi-invulnerable
target. Swift in a double battle aims at both foes (Double battles: spread moves).

## Stat drops by chance

**Effects 68-73** (Aurora Beam; Iron Tail; Bubble, Bubble Beam, Rock Tomb, Mud Shot; Mist Ball; Psychic, Acid, Shadow
Ball; Mud-Slap, Muddy Water, Octazooka) deal damage as plain damage. After a hit, one draw from 0x022538B3, the
paralysis chance's draw, even at chance 100: below the chance mod 100, with the target standing, its attack, defence,
speed, special attack, special defence or accuracy stage (68 to 73 in that order) falls by 1. At stage 0, or with
Keen Eye (51) against an accuracy drop, nothing changes and nothing shows. A move aimed at both foes (Bubble, Acid,
Muddy Water) makes the draw for each foe after its damage draws, in the speed order (Double battles: spread moves).
The explainer reads Mist, Clear Body, White Smoke, Hyper Cutter (attack), Shield Dust and a substitute blocking it
silently, Serene Grace doubling the chance, and no AI flag naming these effects except flag 2 with effect 70 (Icy
Wind, Rock Tomb and Mud Shot), which draws when the target would move first.

`confirmed`: `battle_turns.py`'s drop cases, Rock Tomb (chance 100), Acid (10) and Iron Tail (30) for the player
against the wild Starly with Tackle in both slots, Mud-Slap (100) for the Starly beside Tackle, eight turns, to the
player's accuracy stage 0, and Mud-Slap and Rock Tomb for the trainer's Pokémon beside Tackle (flags 0x23), 300 HP:
32 cases, 204 of 204 turns the same, 81 drops. `battle_doubles.py`'s drop cases, Muddy Water (both foes, 30) and Rock
Tomb for the player battlers against the foes with Tackle and Growl or Leer, and Mud-Slap and Bubble (both foes, 10)
for the foes beside Tackle (flag 7): 12 cases, 60 of 60 turns the same, 38 drops, among them speed stages in a
double battle's turn order. The synthetic tests cover Keen Eye and a fallen target.

**Not measured, refused by the engine:** Serene Grace on the user, Shield Dust, Clear Body, White Smoke and Hyper
Cutter (attack) on the target, and AI flag 2 with effect 70.

## Reflect and Light Screen

**Effects 65 and 35** (Reflect 115 and Light Screen 113, on the user's side) make no draw. Each sets its bit in the
user's side word (ctx+0x1BC + 4 x side: 0x01 Reflect, 0x02 Light Screen) with five turns in the side record (ctx+0x1C4
+ 8 x side, bits 2-4 and 7-9), and fails while the bit is set. Light Clay (item 269, hold effect 0x61, parameter 3)
makes eight turns; the engine refuses it. The engine plays a pass when it takes and one at the end, as Lucky Chant.

**The damage.** In the damage routine (0x0225A280), the defender's side word cuts a physical move by Reflect and a
special one by Light Screen after the burn's half and before the spread 3/4: by 2/3 in a double battle while both
battlers of the defender's side stand, else by half, rounded down. A critical hit skips it, and a confusion self-hit
meets none. The explainer reads effect 0xBA (Brick Break) skipping it too.

**The countdown.** Phase 9 of the turn's end lowers Reflect's count for side 0 then side 1, then Light Screen's, then
Mist's, Safeguard's, Tailwind's and Lucky Chant's, with no draw; at 0 the bit goes. A faint or a switch leaves the
screen (`guess`: no clear but the countdown was found).

**The AI.** The damage estimates of flags 1 and 7 meet the target's side's screens as a hit does (with them, 152 of the
152 turns below give the game's choices; without, 104). Flag 0 scores -8 while the AI's own side has the screen, after
the sound load. Flag 2 draws by the AI's HP
and the class of the target's last move (command 94); flag 3 draws once on the first turn: the engine refuses flags 2
and 3 with these moves. The explainer's readings are `~/pt-explainer/out/effect-35.txt`, `effect-65.txt` and
`screens-damage.txt`.

`confirmed`: `battle_doubles.py`'s screen cases, Reflect and Light Screen for the player battlers against Thunder Shock
and Tackle and against Tackle and Growl, ten turns at 300 HP; for Magnemite and Ralts against Tackle and Thunder Shock;
and Light Screen and Reflect for Magnemite at 300 HP beside Ralts at 8, so after Ralts faints its screens halve, eight
turns: 16 cases, 152 of 152 turns the same, the screens set, failing while up, cut and run out, with critical hits among
them. The replay carries the screens' turns from the engine's last turn, as the record does not hold them.

**Not measured:** Light Clay; Jump Kick's crash and Future Sight at a side with a screen, which the engine refuses; a
move at the user's own ally meeting its side's screen.

## Morning Sun

**Effect 132** (Morning Sun 234, Synthesis 235, Moonlight 236, on the user) makes no draw. With no weather the
user heals half its maximum HP, rounded down, not past the maximum; at full HP it fails. The engine plays a
pass when it heals and one at the end. In sand it heals a quarter, at least 1 (Sandstorm). The explainer reads
sun giving 2/3 (`guess`; the engine plays no sun), and Cloud Nine or Air Lock counting as no weather. The AI:
flag 0 scores -8 at full HP after the sound load; flag 2 reads the weather and the AI's HP with up to two
draws, which the engine refuses (`~/pt-explainer/out/effect-132.txt`).

`confirmed`: `battle_doubles.py`'s sun cases, Morning Sun and Synthesis for the player battlers against Tackle
and Growl or Leer, Moonlight and Morning Sun for Magnemite and Ralts, every battler at 150 of 300 HP, eight
turns: 12 cases, 96 of 96 turns the same, 43 heals, every foe choice the game's.

**Not measured:** sun, rain and hail; Cloud Nine and Air Lock; the AI with these moves under flags 2 and 3,
which the engine refuses.

## Feint

**Effect 223** (Feint 364, power 50, priority 2) deals damage only at a target that protected itself this turn (bit
0x04 of the target's word at ctx+0x1D4 + 0x40 x target), lifting the protection, and then is plain damage. At any
other target it fails: one draw at 0x0224F231, the accuracy draw, then the pass at the end. The AI scores it as plain damage:
two loads under flag 0, its estimate under flags 1 and 7 (`~/pt-explainer/out/effect-223.txt`).

`confirmed`: `battle_doubles.py`'s feint cases, Feint beside Tackle for the player battlers against Tackle and Growl or
Leer, and for Magnemite and Ralts, six turns at 300 HP: 12 cases, 72 of 72 turns the same, every foe choice the game's.

Feint at a protected target is measured with Protect (see Protect and Detect).

**Not measured:** the AI's flag 2 block for it (up to three
draws, `guess`: whether the target will protect), which the engine refuses with flag 3.

## Slash

**Effect 43** (Karate Chop 2, Razor Leaf 75, Crabhammer 152, Slash 163, Cross Chop 238 and nine more) deals damage as
plain damage with the critical stage one higher. The stage (command 38, 0x0225AEE4) is a move field (ctx+0x214C) plus
Focus Energy's 2 and, which the engine refuses, Super Luck, Scope Lens or Razor Claw, and the Stick and Lucky Punch; at
most 4, it picks the odds from the table at 0x0226EBA0: 1 in 16, 8, 4, 3, 2. Effect 43 adds 1 to the move field each
time its script runs, and the field is cleared only at the end of the action, so a move that reaches two foes has
stage 1 at the first and stage 2 at the second (Razor Leaf: 1 in 8, then 1 in 4). Battle Armor and Shell Armor on the
target, and Sniper on the user, are refused. The explainer's reading is `~/pt-explainer/out/crit-spread.txt`.

`confirmed`: `battle_doubles.py`'s keen cases, Razor Leaf and Slash for the player battlers against Tackle and Growl or
Leer, Karate Chop and Slash for Magnemite and Ralts, eight turns at 300 HP: 12 cases, 96 of 96 turns the same, 36
critical hits. Three of the 96 turns differ with a stage of 1 at Razor Leaf's second target, and match with 2: its
draws there were 12 mod 16.

**Not measured:** a third target (the explainer reads stage 3); Super Luck, Sniper, Battle Armor, Shell Armor and the
items, refused.

## Gravity

**Effect 215** (Gravity 356, on the field) makes no draw and fails while its turns run. It sets five turns (field word
ctx+0x180 bits 12-14); the explainer reads it clearing the battlers' airborne states. While it runs:
- each accuracy is x 10 / 6, rounded down, after the stages (so 100 hits always);
- Fly, Bounce, Jump Kick, Hi Jump Kick, Splash and Magnet Rise (19, 340, 26, 136, 150, 393) cannot be chosen, and fail
  if chosen before;
- Ground moves reach the Flying type and Levitate;
- Metronome's pick refuses the six moves too.

The count falls at the turn's end after the screens and with no draw. The engine refuses a barred move, a Ground move
at a Flying or Levitate foe, an AI battler holding a barred move, Metronome under Gravity, and Gravity beside Magnet
Rise. The AI: flag 0 scores -10 while Gravity runs, after its sound load, and its script for the move ends there.
Flag 2 draws for Gravity and is refused. Flag 7 has a block of its own, reached for status moves by the move's number:
- with Gravity up: -30, and nothing else;
- else, for the AI's battler and then its partner: -5 if it floats (Levitate, the Flying type or Magnet Rise's bit),
  with no draw;
- then for the target and the target's partner: if it floats, one draw, and +3 on 64 or more.

A foe's Levitate counts through the AI's ability test: the real ability if the AI has seen it, else the species' one
ability; a species with Levitate as one of two gives "maybe", which is not a float. The engine counts a foe's Levitate
only when its species has Levitate alone, and refuses one with Levitate as one of two (the AI's memory is not played).
No test reads HP: a fainted or empty slot counts with what it holds. The engine refuses one, as it does not keep a
fainted battler's values as the game does (`~/pt-explainer/out/effect-215.txt`, `mimic-gravity.txt`, `gravity-ai.txt`).

`confirmed`: `battle_doubles.py`'s gravity cases, ten turns at 300 HP:
- Gravity beside Tackle and Tackle beside Sand Attack, for the player battlers against Tackle and Growl or Leer, and
  for Magnemite and Ralts: 12 cases, 120 of 120 turns the same, Gravity set, failing and run out.
- `gravity-air`, Magnemite's Gravity with a player battler made Flying (one draw a walk), both of them (two), or
  Ralts made Flying (-5): 6 cases of six turns, 36 of 36 the same.

**Not measured:** the grounding and the barred moves (refused); the AI under flag 2; flag 7 beside a fainted slot or at
a foe that may have Levitate.

## Earthquake

**Effect 147** (Earthquake 89, target field 0x08) hits every other battler in the speed order, the user's partner
too, with the double battle's 3/4 at each hit while at least 2 battlers other than the defender stand (see
Discharge). Its draws per target are the usual ones: accuracy, critical hit, random factor. It doubles its power at a
battler underground from Dig (the defender's +0x80 bit 0x80), which the engine never holds: that bit is refused as a
battler's state. Levitate's hold against Ground moves is not played: a Ground move beside a battler with Levitate is
refused, as is one beside a Flying or Levitate battler under Gravity (`~/pt-explainer/out/effect-147.txt`).

The AI:
- flag 0 has no entry for 147, only the start every damaging move gets (the absorb and sound loads);
- flag 7's move list sends 89 to a term for the AI's partner, with no draw: +2 if it floats (Magnet Rise, Levitate or
  Flying), -10 if it is Fire, Electric, Poison or Rock, else -3;
- in a double battle the AI's damage estimate for flags 1 and 7 takes the spread 3/4 for a move at both foes or at
  every other battler. Without it, every foe case differs from its first turn (the bonus for the strongest move falls on another
  move); with it, none.

`confirmed`: `battle_doubles.py`'s quake cases, Earthquake beside Tackle for the player battlers against Tackle and
Growl or Leer, and for Magnemite and Ralts, six turns at 300 HP: 12 cases, 72 of 72 turns the same.

**Not measured:** Dig's underground state; Levitate.

## Held items

An item's hold effect and parameter are bytes 2 and 3 of its record (items.md). The engine plays three hold effects:
- 0: nothing in battle. 310 of the 468 items have it, among them every medicine, Repel, Escape Rope, the balls, the
  mail and the key items, so a party member given one fights as if it held nothing (`confirmed` for item 50, held by
  2 trainer Pokémon; `likely` for the others, which no battle reads by its number);
- 0x0D, a share: item 158 (Sitrus Berry, 52 trainers' Pokémon), 25: max HP x 25 / 100, at least 1;
- 0x01, flat: item 155 (Oran Berry), 10 HP.

A berry heals at half the maximum HP or less (HP <= max / 2) and is used up; there is no draw. It is checked:
- after a move: the user's, then the target's (0x0224FFD0, 0x0224FFE8); the engine checks every battler the move
  reached, in the order it reached them (`guess` for a move at more than one battler);
- at the turn's end, for each battler after Aqua Ring and before poison, a burn and a hold.

Klutz and Embargo stop it: the engine refuses an item with a hold effect held with Klutz, and Embargo is not played. The trainer AI's
flags 0, 1 and 7 do not read these items, and its damage estimate has no term for them; flag 2's Thief block does
(not played). A berry used up by the player's Pokémon stays gone after the battle. The battle screen shows the heal
([battle-view.md](../design/battle-view.md), Held items) (`~/pt-explainer/out/item-158.txt`).

`confirmed`: `battle_doubles.py`'s berry cases, Magnemite and Ralts holding items 158 and 155 at 150 or 160 of 300 HP,
and a player battler holding 158 at 152, against or with Tackle and Growl or Leer, six turns: 12 cases, 72 of 72
turns the same, 16 berries used up, after a hit and at the turn's end. The record holds the battler's item at +0x78
(`confirmed` by these heals). Every other hold effect is refused.

`confirmed`: `battle_doubles.py`'s berry-won cases, the battle won in a turn against foes at 1 HP, the player's
battler 0 holding 158 at 152 or 300 HP. After the battle the harness reads the item in the field party's entry
(`held` lines): 0 where a foe's Tackle brought it to half (1 case), 158 where it was not hit or stayed above half
(3 cases).

## Revenge and Avalanche

**Effect 185** (Revenge 279, Avalanche 419, priority -4) doubles its power (ctx+0x2158 at 20 tenths) when its target
dealt the user damage earlier this turn. The game keeps, per battler, the damage each battler dealt it this turn
(physical at ctx+0x1D8 + 0x40 x battler + 4 x hitter, special at +0x1F0, with hitter masks at +0x1EC and +0x204),
written only for damage above 0 and cleared at the turn's end. A status move, a miss, and a hit from the user's
partner while Revenge aims at a foe do not count. There is no extra draw. The engine reads the turn's actions for a
hit from the target with damage (`~/pt-explainer/out/effect-185.txt`).

The AI: its estimate does not double; flags 0, 1 and 7 score it as any damaging move; flag 2 has a block with a draw
and is refused.

`confirmed`: `battle_doubles.py`'s revenge cases, Revenge beside Tackle and Tackle beside Avalanche for the player
battlers against Tackle and Growl or Leer, and for Magnemite and Ralts, six turns at 300 HP: 12 cases, 72 of 72 turns
the same. Without the doubling, 46 of them differ.

**Not measured:** flag 2.

## Toxic

**Effect 33** (Toxic 92, accuracy 85) badly poisons: it sets status bit 0x80, with the counter in bits 8-11 at 0. Its
only draw is accuracy. It fails at a battler with a status, and the engine refuses it at a Poison or Steel type or
Immunity, as it does Poison Powder; Safeguard blocks it (see Safeguard), and Leaf Guard in sun is not played. At each turn's end the counter
rises by 1 (at most 15) before the loss, which is max HP / 16 (at least 1) times the counter: 1/16, 2/16, ... A
switch-out and the battle's end keep bit 0x80 and clear the counter (the party copy is written with it masked), so
a Pokémon comes back counting from 1. Synchronize passes the poison back to Toxic's user as plain poison (0x08); the
engine does the same for Poison Powder (`~/pt-explainer/out/effect-33.txt`).

The AI: flag 0 scores Toxic as Poison Powder (-10 at a Poison or Steel type or a target with a status, and the same
ability loads); flag 1 has nothing for it; flag 2 draws for it and is refused; flag 7 has a term only against its
own partner with Poison Heal, which it never aims at.

`confirmed`: `battle_doubles.py`'s toxic cases:
- Toxic beside Tackle for the player battlers against Magnemite made Electric only and Ralts at 600 HP, five turns;
- Toxic beside Tackle for Magnemite and Ralts, six turns at 300 HP.

12 cases, 66 of 66 turns the same: the counter's losses (18, 36, 54, ... at 300 HP) and Synchronize's plain poison
on the user (1/8 a turn). A level-up after a foe fainted from Toxic, in a case whose battle HP was set apart from the
battler's stats, gave the game's HP + the new maximum - the party's old one: not compared, as play never has it.

**Not measured:** Safeguard, Leaf Guard, Magic Guard and Poison Heal (refused); flag 2.

## Sucker Punch

**Effect 248** (Sucker Punch 389, power 80, priority +1) is checked as it is used: it strikes only when its target
has chosen a move with power above 0 and has not used it yet this turn. Otherwise it fails after its accuracy draw,
with no critical or damage-roll draw, as Feint's failure does. When it works it is plain damage. The engine keeps
each battler's chosen move until the battler acts (`~/pt-explainer/out/effect-248-118.txt`).

The AI: its damage estimate of Sucker Punch is 0, so under flag 7 it is never the strongest move, and beside Tackle
the foe takes Tackle about 3 times in 4. Why the estimate is 0 is not known (`guess`: a list of effects the
estimate skips, as it skips the recharge moves too: see Recharge). Flag 1 has draws of its own for it and flag 2 a block
with a draw; both are refused.

`confirmed`: `battle_doubles.py`'s sucker cases, Sucker Punch beside Tackle and Tackle beside Sucker Punch for the
player battlers against Tackle and Growl or Leer, and for Magnemite and Ralts, six turns at 300 HP: 12 cases, 72 of
72 turns the same. With the AI estimating it as plain damage, the foes take Sucker Punch where the game takes Tackle
on most turns.

**Not measured:** flags 1 and 2; a target's chosen move with variable power.

## Recharge

**Effect 80** (Hyper Beam 63, Blast Burn 307, Hydro Cannon 308, Frenzy Plant 338, Giga Impact 416, Rock Wrecker
439, Roar of Time 459) is plain damage, with the same draws, and then marks its user: bit 0x00400000 of the battler's
word at +0x70. A hit sets it, a knock-out too; a miss, no effect or a failure does not. The next turn the battler is
not asked: no menu and no AI draw. It keeps its place in the turn order, and its action ends after the sleep and
freeze checks with the bit cleared, a message, no PP used and no draw. The game also clears the bit at the end of
the turn after the one that set it, so a battler kept from acting does not carry it on (`~/pt-explainer/out/effect-80.txt`).
The game's record keeps the recharging battler's old target; the replay does not compare it.

The AI: its damage estimate of a recharge move is 0, as for Sucker Punch, so under flag 7 it is never the strongest,
and beside Tackle the foe takes Tackle about 3 times in 4. Flag 0 scores it as any damaging move; flag 1 as plain
damage (`likely`, from the explainer); flag 2 has a block with HP thresholds and a draw for Truant, and is refused.

`confirmed`: `battle_doubles.py`'s recharge cases, Hyper Beam beside Tackle and Tackle beside Hyper Beam for the
player battlers against Tackle and Growl or Leer, and for Magnemite or Ralts beside the other with Tackle and Growl or
Leer, six turns at 300 HP: 12 cases, 72 of 72 turns the same, 22 of them with the mark set at the turn's end. With
the AI estimating it as plain damage, 36 of them differ. Two foes recharging together make no AI draw, which is the
harness's mark of a turn's start, so each foe case has one Hyper Beam user.

**Not measured:** a recharging battler asleep or frozen (refused); flag 2; a substitute; a switch or faint between
the hit and the recharge.

## Swagger

**Effect 118** (Swagger 207, accuracy 90) raises the target's Attack two stages (at most +6), then confuses it
for 2-5 turns. At +6 it only confuses; at a confused target it only raises; at +6 on a confused target it fails. Its
draws: accuracy, then the confusion length when it confuses, then one pass for the whole effect and the usual end
pass (`~/pt-explainer/out/effect-248-118.txt`).

The AI scores it as Confuse Ray: flag 0 gives -5 at a confused target and refuses Own Tempo, as for confusion.

`confirmed`: `battle_doubles.py`'s swagger cases, Swagger beside Tackle and Tackle beside Swagger for the player
battlers against Tackle and Growl or Leer, and for Magnemite and Ralts, six turns at 300 HP: 12 cases, 72 of 72 turns
the same. With a pass for each part, 13 of them differ.

**Not measured:** Own Tempo, Safeguard and a substitute, which block the confusion or the whole move (`likely`, from
the explainer); flag 2's Psych Up block.

## Will-O-Wisp

**Effect 167** (Will-O-Wisp 261, Fire, accuracy 75) burns its target (status bit 0x10). Its only draw is accuracy.
After a hit it fails with no change at a battler already with a status; the engine refuses it at a Fire type, Water
Veil (41) and Flash Fire (18, which absorbs it); Safeguard blocks it (see Safeguard), and Leaf Guard in sun and a
substitute cannot come up.
Synchronize (28) passes the burn back to a user with no status, as it does poison
(`~/pt-explainer/out/effect-167-124.txt`).

The AI, flag 0: a load of the target's ability (Water Veil or Magic Guard -10, refused), then -10 at a target with a
status or of a Fire type, the first of these ending the script. Flag 1 draws at a target 4 times weak to Fire, and is
refused there; flags 2 and 7 add nothing at a foe.

`confirmed`: `battle_doubles.py`'s wisp cases, Will-O-Wisp beside Tackle and Tackle beside Will-O-Wisp for the player
battlers against Tackle and Growl or Leer (Ralts has Synchronize), and for Magnemite and Ralts, six turns at 300 HP:
12 cases, 72 of 72 turns the same, 11 burns given and 91 losses at the turn's end, with burns passed back by Ralts.

**Not measured:** Flash Fire, Water Veil, Magic Guard and Leaf Guard; flag 1 at a 4 times weakness; flag 7 at an ally.

## Safeguard

**Effect 124** (Safeguard 219, the user's side) sets the side's mark for 5 turns, the turn of use counted: the count
falls at each turn's end, after Reflect, Light Screen and Mist, and the mark goes at 0. It fails while the side has
it, with the count unchanged. No draw: a pass when it takes and one at the end, as Lucky Chant. It is kept through a
switch or a faint.

It covers every battler on the side, whoever uses the move: a status move (sleep, poison, Toxic, paralysis, burn) or
confusion (Confuse Ray, Supersonic, Swagger's confusion) fails there after its accuracy draw, with no other draw, and
a secondary chance of a status or confusion makes its draw and gives nothing. Swagger's Attack still rises. Abilities
get through it: Synchronize's pass-back, Static, Flame Body (`likely`, from the explainer). Rest and a Yawn that
lands are not stopped (`likely`; the engine plays neither) (`~/pt-explainer/out/effect-167-124.txt`).

The AI, flag 0: Safeguard on its own side -8; confusion and Will-O-Wisp at a side under it -10. Flags 1, 2 and 7 add
nothing at a foe (flag 7's -30 at an ally is not played). Sleep, poison, Toxic and Thunder Wave at a side under it are
refused: whether flag 0 reads it for them is not measured.

`confirmed`: `battle_doubles.py`'s safeguard cases, Safeguard beside Tackle and Tackle beside Safeguard for the player
battlers against Magnemite with Tackle and Supersonic and Ralts with Tackle and Confuse Ray, and for the foes against
Confuse Ray and Tackle, eight turns at 300 HP so the mark runs out: 12 cases, 96 of 96 turns the same. With Safeguard
blocking nothing, 24 of them differ. The count at each turn's end is the engine's (the record does not hold it).

**Not measured:** the AI's status moves other than confusion and Will-O-Wisp at a side under it; Defog.

## Flail and Reversal

**Effect 99** (Flail 175, Normal; Reversal 179, Fighting; power 1 in the record) takes its power from the user's HP
as it is used: r = HP x 64 / maximum HP, rounded down, at least 1 while it stands, and the power is that of the first
band r does not pass: 1 gives 200, 5 gives 150, 12 gives 100, 21 gives 80, 42 gives 40, 64 gives 20. Its draws are
plain damage's: accuracy, critical, random factor (`~/pt-explainer/out/effect-99-111.txt`).

The AI: its damage estimate is 0, as for Sucker Punch, so flags 0, 1 and 7 score it as a status move: no strongest
bonus, no knock-out gain, and flag 7's effectiveness draws do not come. This also holds for Sucker Punch and the
recharge moves (`likely`: the records hold no resisted or super-effective case for those). Flag 0 still takes -10 at
a type it cannot touch. Flag 1's draw for Reversal at a target 4 times weak to it and flag 2's HP-based block are
refused.

`confirmed`: `battle_doubles.py`'s flail cases, Flail beside Tackle and Tackle beside Reversal for the player
battlers against Tackle and Growl or Leer, and for Magnemite and Ralts against Growl, with the user's HP from 300 of
300 down to 12 across the cases, four turns: 12 cases, 48 of 48 turns the same. With the record's power of 1, 26 of
them differ; with the AI estimating it as plain damage, 18.

**Not measured:** flag 2; flag 1 at a 4 times weakness.

## Protect and Detect

**Effect 111** (Protect 182, Normal; Detect 197, Fighting; priority +3, at the user) protects the user for the rest of
the turn. Each battler has a counter of uses in a row, 0-3 (`guess` from the code: bits 11-12 of the battler's word
+0x88; the engine keeps it in `BattleState::protects`). As the move is used:

- the counter is cleared unless the user's last used move was Protect, Detect or Endure (203);
- one 16-bit draw is made (LR 0x02244A71), always;
- it works when the draw is at most 0xFFFF, 0x7FFF, 0x3FFF or 0x1FFF for a counter of 0, 1, 2 or 3, and the user is not
  the last battler to act this turn (the battlers standing as the turn's moves start, each counted until its turn
  comes);
- on success the user is protected and the counter goes up, at most 3, with a pass; on failure the counter is cleared.
  The pass at the end comes either way.

A move with bit 0x02 of its flag byte (Tackle, Growl, Flail and others) misses a protected battler other than its user
after its accuracy draw, as a miss: Swift, which draws none, misses too. Feint (flags 0) is not stopped and lifts the
protection (see Feint). The protection ends with the turn. A battler that comes in starts with the counter at 0
(`guess`). The AI scores it as a status move: the sound load under flag 0, nothing under flags 1 and 7
(`~/pt-explainer/out/effect-99-111.txt`).

`confirmed`: `battle_doubles.py`'s protect cases: Protect beside Tackle and Tackle beside Detect for the player
battlers against Tackle and Growl or Leer, and for Magnemite and Ralts against Growl; Feint beside Growl for the player
battlers against them; eight turns at 300 HP, 18 cases; and Protect or Detect alone for all four battlers, six turns,
4 cases: 168 of 168 turns the same, Feint lifting a protection 6 times. Without the halving, 28 of them differ; without
the last-to-act failure, 13.

**Not measured:** Endure; the counter after a switch, a turn without a move or a move called by Metronome; a move that
respects protection but does not draw for accuracy through the common test (refused); Future Sight landing on a
protected battler (refused); the AI's flag 2 block (0-4 draws), and flag 1's draw for Detect at a target 4 times weak
to it (refused).

## Curse

**Effect 109** (Curse 174, type ???, accuracy 0, target one chosen battler, flags 0x40) makes no draw.
- A user that is not a Ghost type: the target becomes the user as the move is chosen, and the records show it so,
  the trainer AI's choice too. Its Speed stage falls by 1, then its Attack and Defence stages rise by 1; a stage at
  its limit stays, with no failure. A pass, then the pass at the end.
- A Ghost type (either type): it fails at a target already cursed or protected (Protect stops only a Ghost's Curse).
  Else the target is cursed (bit 0x10000000 of the condition word +0x70) and the user loses its maximum HP / 2,
  rounded down, at least 1. A pass, then the pass at the end. The engine refuses a cost that would knock the user out.
- At each turn's end a cursed battler loses its maximum HP / 4, at least 1, after poison and a burn and before a
  hold; Magic Guard keeps it off. No draw. The engine refuses a loss that would knock it out. The curse lasts until the
  battler leaves (`guess` from the code: a Baton Pass keeps it).

The AI: flag 0 loads the target's ability (the sound load), and for a Ghost again unless the target is already
cursed (Magic Guard's load); it gives -10 at a target already cursed or at Magic Guard for a Ghost, and for another
user -10 with its Attack stage at +6, else -8 with its Defence at +6. Flags 1 and 7 do nothing; flag 2 has 1-4 draws
(`~/pt-explainer/out/effect-109.txt`).

`confirmed`: `battle_doubles.py`'s curse cases: Curse beside Tackle for a player battler, and for one made a Ghost at
999 HP, against Growl and Leer; for Magnemite made a Ghost at 999 HP and Ralts with Curse beside Tackle, against
Growl; three turns: 16 cases, 48 of 48 turns the same. With no turn-end loss, 31 of them differ; with no stage
change, 29; without the pass when a Ghost's Curse takes, 11.

**Not measured:** a stage at its limit; Curse knocking out its user or a cursed battler (refused); a cursed battler
switching out or Baton Pass; the AI's -10 at a target already cursed (`likely`: no record's choice turned on it),
Simple and Magic Guard (refused), and flag 2.

## Spite

**Effect 100** (Spite 180, Ghost, accuracy 100, flags 0x12 so Protect stops it) takes PP from the target's last move:
after the accuracy draw, the first slot holding that move loses 4 PP, or what it has left. No draw of its own. It
fails when the target has no last move, no longer holds it, or has no PP left for it. A pass if it takes, then the
pass at the end. The last move is the one Mimic reads (ctx+0x307C + 2 x battler); it is 0 after a battler comes in,
and after an action that ran no move (asleep, frozen, flinched, fully paralysed, recharging), which the engine
plays (`likely`: no record turned on it). The lost PP stays after the battle. The AI scores it as a status move: the
sound load under flag 0, nothing under flags 1, 2 and 7 (`~/pt-explainer/out/effect-100.txt`).

`confirmed`: `battle_doubles.py`'s spite cases, Spite beside Tackle and Tackle beside Spite for the player battlers
against Tackle and Growl or Leer, and for Magnemite and Ralts with the same against Tackle in both slots, eight turns
at 300 HP: 12 cases, 93 of 93 turns played the same, 3 refused where a move ran out of PP (Struggle is not played).
With 3 PP taken, 52 of them differ; without the pass when it takes, 50.

**Not measured:** the last move after an action that ran no move; a single battle, which plays it the same way
(`likely`); the AI under flags past 0, 1 and 7 (refused).

## Taunt

**Effect 175** (Taunt 269, Dark, accuracy 100, flags 0x52 so Protect stops it) bars the target's moves of power 0 for
3 to 5 turns. The count is bits 8-10 of the battler's word +0x88 (`guess` from the code; the engine keeps it in
`BattleState::taunted`). After the accuracy draw it fails at a target already taunted; else one draw (LR 0x02242C91)
sets the count to 3 + draw % 3, with a pass. The pass at the end comes either way. No ability or type stops it.

At each turn's end every standing taunted battler's count goes down by 1, the turn of the use too, so a count of 3
bars the rest of that turn and the next two turns. A taunted battler:
- cannot choose a move of power 0: the engine refuses that choice (the game asks again);
- whose move of power 0 comes after the Taunt landed that turn does not move, with no draw and no PP spent, after the
  flinch and sleep tests and before confusion's;
- under the trainer AI: each barred slot's score starts at 0 in place of 100, and no flag reads it; the draws are the
  same.

A battler that comes in starts with none (`guess`; the code clears it on every switch, Baton Pass too). The AI scores
Taunt as a status move: the sound load under flag 0, nothing under flags 1 and 7 (`~/pt-explainer/out/effect-175.txt`).

`confirmed`: `battle_doubles.py`'s taunt cases, Taunt beside Tackle and Tackle beside Taunt for the player battlers
against Tackle and Growl or Leer, and for Magnemite and Ralts against Tackle beside Growl, eight turns at 300 HP: 12
cases, 96 of 96 turns the same. With the count always 3, 10 of them differ; with no countdown, 9; with the AI scoring
barred slots as usable, 8 (and 5 refused); with no bar as the move comes, 1.

**Not measured:** a taunted battler with every move barred (Struggle, not played; refused); a taunted wild Pokémon's
choice (refused); the count after a switch; the AI under flags past 0, 1 and 7 (refused; flag 2 has no block for it,
`likely`).

## Charge

**Effect 174** (Charge 268, Electric, status, at the user) makes no draw and never fails. It sets bit 0x200 of the
user's move-effect word (+0x80) and a count of 2 (`guess` from the code: bits 6-7 of the word +0x88; the engine keeps
it in `BattleState::charged`), again at each use, then raises the user's sp. def by 1 with a pass, with no pass at
stage 12. The pass at the end comes either way. While the bit is set, the user's Electric moves have double power
(cut to 16 bits), before Mud Sport's and Water Sport's halving. At each turn's end a standing battler's count goes
down by 1, and at 0 the bit goes, so the boost lasts the rest of the turn of the use and all of the next one. A
switch clears both, Baton Pass too (`likely`, from the explainer: `~/pt-explainer/out/effect-174.txt`).

The AI scores Charge as a status move: the sound load under flag 0, flag 1's draw at a target 4 times weak to
Electric (refused), and flag 7's Electric block (Lightning Rod beside, refused). Its damage estimate for a charged
battler's Electric moves takes the double power, as the battle's routine reads the bit.

`confirmed`: `battle_doubles.py`'s charge cases, Charge beside ThunderShock and ThunderShock beside Charge for the
player battlers against Tackle and Growl or Leer, and for Magnemite and Ralts against Tackle, five turns at 999 HP: 12
cases, 60 of 60 turns the same. With no double power, 15 of them differ; with a count of 1, all 60; with a count of
3, 10; with no pass after the stage, 51; with the AI's estimate at the move's own power, 9.

**Not measured:** Charge at sp. def stage 12 (`likely`); a switch or Baton Pass while charged; the AI under flags
past 0, 1 and 7 (refused).

## Magnitude

**Effect 126** (Magnitude 222, Ground, power 1 in the record, at every other battler as Earthquake) makes one draw per
use (LR 0x022457A1) before the targets' draws (the records match with it there), and its power for every target is
that of the first band the draw mod 100 is below: 5 gives 10 (magnitude 4), 15 gives 30, 35 gives 50, 65 gives 70, 85
gives 90, 95 gives 110 and 100 gives 150 (magnitude 10). Then it plays as Earthquake: accuracy, critical hit and
random factor per target, the spread 3/4, and double power at a battler underground, which the engine never holds
(`~/pt-explainer/out/effect-126.txt`).

The AI does not estimate it (power 1): its estimate is 0, as for Flail, so flags 1 and 7 score it as a status move.
Flag 7's move list still gives Earthquake's term for the AI's partner. Flag 0 loads the target's ability up to three
times: the sound load, a load for Levitate (-10) after a Mold Breaker test, and one for Wonder Guard (-10 unless super
effective); -10 also at a type it cannot touch. Flag 2 has no block for it. Flag 1 gives no -1 for a weaker move to a
move estimated at 0, Flail's and Sucker Punch's too (`likely`, from the explainer: every record plays the same either
way).

`confirmed`: `battle_doubles.py`'s magnitude cases, as the gust cases with Magnitude: 12 cases, 60 of 60 turns the
same. With no draw, 30 of them differ; with every band off by one, 2; with the power always 70, 20; without the
partner term, 4; with the AI estimating it as plain damage, 30.

**Not measured:** Dig; flag 0's Levitate and Wonder Guard loads (`likely`: no record's target has two abilities with
one of them; Wonder Guard is refused); the AI under flag 3 (refused).

## Endeavor

**Effect 189** (Endeavor 283, Normal, physical, power 1, at one chosen battler) leaves the target with the user's HP:
after the accuracy draw, which comes either way, it deals the target's HP less the user's as fixed damage, and fails
with no pass when the target has no more HP than the user. There is no critical-hit or random-factor draw; a hit
takes a pass, and the pass at the end comes either way, as for Night Shade. A Ghost target is not touched
(`~/pt-explainer/out/effect-189.txt`).

The AI does not estimate it (power 1), so it scores as a status move: the sound load and -10 at a type it cannot touch
under flag 0, nothing under flags 1 and 7. Flag 0 does not compare the HPs.

`confirmed`: `battle_doubles.py`'s endeavor cases, Endeavor beside Tackle and Tackle beside Endeavor for the player
battlers, the user's HP from 300 of 300 down to 12, against Tackle and Growl or Leer; and for Magnemite and Ralts
against Growl, four turns at 300 HP: 12 cases, 47 of 48 turns the same. Without the accuracy draw on a failure, 13
differ. The one turn that differs follows a level-up from the case's made-up maximum HP (300 at level 6): the game
keeps the HP as it was, even above the new maximum, which the engine does not play.

**Not measured:** a Ghost target (refused in a double battle); flag 2's HP rules (refused); Wonder Guard (refused).

## Rage

**Effect 81** (Rage 99, Normal, physical, power 20, at one chosen battler) plays as plain damage: accuracy, critical
hit and random factor. A hit sets bit 0x800000 of the user's condition word (+0x70), the rage mark; a miss clears it
(`likely`: no record has a Rage miss). Each damaging hit a marked battler takes while it still stands raises its attack
stage by 1, up to 12, with no draw and no pass, from any attacker. When a marked battler chooses another move, the
game's start-of-turn clear ANDs its condition word with 0x800000: the rage bit stays and every other bit of the word
goes (confusion, Defense Curl, a curse, a hold and the rest), a bug in the game. The rage bit then goes as the
battler acts, so hits it takes before then still raise its attack; a switch clears it, Baton Pass too
(`~/pt-explainer/out/effect-81.txt`).

The AI scores it as plain damage of power 20: no flag reads the mark.

`confirmed`: `battle_doubles.py`'s rage cases, Rage beside Tackle and Tackle beside Rage for the player battlers
against Tackle and Growl or Leer, and for Magnemite and Ralts against Tackle, six turns at 300 HP: 12 cases, 72 of 72
turns the same. With no attack raise, 26 of them differ; with the mark kept after another move, 8; with the mark
cleared as the turn starts in place of as its battler acts, 2. The rage-curled cases, the foe cases with Defense
Curl's bit set on both foes: 6 cases, 36 of 36 turns the same; with the other bits kept, 5 differ.

**Not measured:** a Rage miss; a switch while raging; the wipe in a single battle.

## Hidden Power

**Effect 135** (Hidden Power 237, special, power 1 and Normal in the record, at one chosen battler) takes its type and
power from the user's IV word (+0x14, five bits each, HP first). From each IV it takes a bit, weighted 1 for HP, 2
attack, 4 defence, 8 speed, 16 sp. atk and 32 sp. def, summed to 0-63:
- the power: 30 + (the sum of the second-lowest bits) x 40 / 63, rounded down, so 30 to 70;
- the type: 1 + (the sum of the lowest bits) x 15 / 63, rounded down, plus 1 from 9 on, so 1 to 17 and never Normal
  or type 9.

Then it plays as plain damage: accuracy, critical hit and random factor (`~/pt-explainer/out/effect-135.txt`). The
engine works the type and power out as the move is used, before Charge and the Sports.

The AI estimates it at its real type and power, and scores its effectiveness by that type. Flag 0 gives -10 at a type
it cannot touch a second time, from its own block. Flag 2 has no block for it.

`confirmed`: `battle_doubles.py`'s hidden cases, Hidden Power beside Tackle and Tackle beside Hidden Power for the
player battlers at six IV words (0, all 31, and four patterns), against Tackle and Growl or Leer; and for Magnemite and
Ralts against Growl, four turns at 300 HP: 12 cases, 48 of 48 turns the same. With the type Normal, 44 of them differ;
without the skip past type 9, 16; with the power always 30, 44; with the AI reading the record's type and power, 24.

**Not measured:** flag 0's second -10 (no record's target is untouched); Wonder Guard (refused); flag 7's type test,
which reads the record's Normal (`likely`).

## Encore

**Effect 90** (Encore 227, Normal, status, at one chosen battler) holds the target to its last used move. After the
accuracy draw it fails, with no further draw and no pass, at a target already encored, one that has not moved since
it came in, one whose last move is no longer in its slots or has no PP, or one whose last move has the effect of
Transform, Mimic, Sketch, Mirror Move, Encore or Struggle. Else it stores the move and its slot (battler +0xAC and
+0xAE, `guess` from the code; the engine keeps them in `BattleState::encored` and `encoreSlot`), and one draw (LR
0x022442A7) sets a count of 3 + draw % 5, with a pass. The pass at the end comes either way
(`~/pt-explainer/out/effect-90.txt`).

While it lasts:
- the battler is not asked: the trainer AI makes no draw for it, and the player's choice is held to the slot. Its
  choice keeps the target of its last one (the engine keeps it in `BattleState::aimedAt`);
- as it acts, even on the turn the Encore landed, it uses the held slot, and a move at one chosen battler takes a foe
  drawn then (LR 0x02253BC5), as Metronome's pick does;
- at each turn's end, before Charge's and Taunt's counts: the count goes to 0 if the move left its slot or has no PP;
  a count above 0 goes down by 1; at 0 the Encore ends. So a count of 3 holds it for the rest of the turn of the use
  and the next three.

A switch clears it. The AI scores Encore as a status move: the sound load and -8 at a target whose count is above 0
under flag 0, nothing under flags 1 and 7.

`confirmed`: `battle_doubles.py`'s encore cases, Encore beside Tackle and Tackle beside Encore for the player
battlers against Tackle and Growl or Leer, and for Magnemite and Ralts against Tackle, six turns at 300 HP: 12 cases,
72 of 72 turns the same. With a count of 2 to 6, 12 of them differ; with 4 to 8, 7; without the drawn foe, 32; with
the AI asked under Encore, 26 (and 9 refused); without flag 0's -8, 3.

**Not measured:** an Encore on a move with no PP left or a barred effect; a switch; flag 2's block (refused); Encore
in a single battle (refused).

## Stockpile, Spit Up and Swallow

**Effects 160, 161 and 162** (Stockpile 254 and Swallow 256, status, at the user; Spit Up 255, Normal, special,
power 1, accuracy 100, at one chosen battler) share a count of 0 to 3 (battler +0x88 bits 21-23) and the Defense and
Sp. Def stages Stockpile added (bits 24-26 and 27-29), `guess` from the code; the engine keeps them in
`BattleState::stockpile`, `piledDefence` and `piledSpDefence`. A switch clears them
(`~/pt-explainer/out/effect-160-161-162.txt`).
- **Stockpile** fails at a count of 3. Else the count rises, with a pass, and Defense and Sp. Def each rise a stage
  where not at +6, with no pass of their own; only the stages it added are counted. A pass at the end.
- **Spit Up** fails at a count of 0 after the accuracy draw. Else the count and the stages it added go (each stage
  at least 0) before the hit, and it strikes at 100 power for each count, with no random factor and so no draw for
  it.
- **Swallow** fails at a count of 0. Else the count and its stages go, and it heals the maximum HP shifted right by
  3 less the count (a quarter, a half, all; at least 1), failing at full HP with the count already gone.

The AI estimates Spit Up at 0, as for Sucker Punch, so it is never the strongest move. Flag 0: -10 for Stockpile at
a count of 3, for Spit Up and Swallow at 0 and at a type they cannot touch, and -8 for Swallow at full HP.

`confirmed`: `battle_doubles.py`'s stockpile cases. Stockpile beside Tackle and Tackle beside Stockpile for the
player battlers against Tackle and Growl or Leer (6 cases); the three moves and Tackle for Magnemite and Ralts at 500
of 999 HP against Tackle (12 cases); Magnemite with Stockpile and Spit Up and Ralts with Stockpile and Swallow, eight
turns (8 cases): 172 of 172 turns the same. With the stages' passes, the player's 18 turns differ; with Spit Up's
random factor drawn, 1 of the 108; with Spit Up at 100 power whatever the count, 5 of the 64; with Spit Up
estimated, all 64; without flag 0's -10 at a count of 0, 8 of the 108, and at 3, 7 of the 64.

**Not measured:** Swallow's heal at a count above 1 (`likely`: no record heals past it); Spit Up or Swallow at a Ghost;
Stockpile at +6; Baton Pass; flag 2's blocks (refused).

## Frustration and Return

**Effects 123 and 121** (Frustration 218 and Return 216, Normal, physical, power 1) take their power from the user's
friendship F, the battler's byte at +0x35: Return F x 10 / 25, Frustration (255 - F) x 10 / 25, rounding down; a
power of 0 keeps the record's 1. The damage is otherwise plain (`~/pt-explainer/out/effect-123.txt`). The engine's
battler friendship comes from the party entry; the doubles records carry the byte after the held item.

The AI estimates them at that power. Flag 0 loads the target's ability for Wonder Guard, as for Low Kick.

`confirmed`: `battle_doubles.py`'s frustration cases, Frustration beside Tackle and Return beside Tackle for the
player battlers, and Magnemite with Frustration and Ralts with Return, each against Tackle, at friendship 0, 100 and
255, five turns at 999 HP: 60 of 60 turns the same. With the two rules swapped, 15 of them are the same; with the AI
estimating power 1, 30; with a power of 0 kept, 20 (and 40 refused).

**Not measured:** a Wonder Guard target (refused); whether the battler's byte follows the party's mid-battle; flag 2.

## Copycat

**Effect 242** (Copycat 383, Normal, status, target 0x01) plays the last move any battler used in the battle (ctx
+0x3048, `guess` from the code; the engine keeps it in `BattleState::battleLast`, set as each move ends, so Copycat's
own use counts as the last after it). With no move used yet, or a move on the ROM's list Metronome reads, it fails
with no draw and a pass. Else the move plays as if chosen, Copycat's PP spent, the called move's not; a move at one
chosen battler takes a foe drawn then (LR 0x02253BC5), as Metronome's pick does, and the game writes that target into
the user's chosen-target slot (`~/pt-explainer/out/effect-242.txt`).

The AI's flag 0 gives -10 when no move has been used yet and the AI moves first (`likely`: the records cannot tell it
apart, the AI's battler never wanting Copycat on the first turn either way).

`confirmed`: `battle_doubles.py`'s copycat cases, Copycat beside Tackle and Tackle beside Copycat for the player
battlers against Tackle and Growl or Leer, and for Magnemite and Ralts against Tackle, six turns at 999 HP: 72 of 72
turns the same. With the last move taken before Copycat's own use, 29 of them are the same; without the drawn foe,
35.

**Not measured:** a copied move on Metronome's list other than Copycat itself (`likely`); a copied move the engine
does not play (refused); Copycat in a single battle (refused); flag 2's block (refused).

## Assist

## Assist

**Effect 180** (Assist 274, Normal, status, target 0x01) plays a move of another member of the user's own
party (`~/pt-explainer/out/effects-28-127-181-9.txt`, part 3, `likely`). The game reads every party member
except the user, fainted ones too, and lists each move slot's move. It leaves out 0, and the moves on the
ROM's list that Metronome reads. With no move listed it fails with no draw and a pass. Else one draw (LR
0x022462AD) picks entry r % count, and the move plays as if chosen. A move aimed at one chosen battler takes a
foe drawn then, as Copycat's does, and the game writes that target into the user's chosen-target slot. The AI
has no term for it under any flag.

The engine keeps a double battle's party only as the battlers out, so it reads the partner's moves. This is
the game's list only where the party is the two out and the partner's moves are its party entry's. A side with
a member in reserve, a single battle, a multi battle and Gravity are refused.

`confirmed`: `battle_doubles.py`'s assist cases in trainer 368's double, where each side's party is the two
out: Assist beside Tackle for player battler 0 beside the second Turtwig's own moves, for Magnemite beside
Ralts's own, and for Ralts beside Magnemite's own, six turns at 999 HP. 108 of 108 turns the same, with 72
picks. With the user's own moves listed instead of the partner's, 56 of them are the same; without the drawn
foe, 61; with the pick % (count + 1), 66.

Assist plays in double battles only, so it is not counted among the moves the engine plays: a single
battle's party, with members in reserve, is not in the battle state yet.

**Not measured:** a partner with a move on Metronome's list, or with none to pick (the failure); a partner
whose moves Mimic changed, where the engine reads the changed ones; the guess that 0x02256044 and 0x02256078
bar more moves (Gravity's and Heal Block's); a side with a member in reserve, a single battle and a multi
battle (refused).

## Mirror Move

**Effect 9** (Mirror Move 119, Flying, status, target 0x01) plays the last move aimed at the user that has bit
0x10 of its flags byte (the mirror flag: Tackle, Growl and Leer have it, Mirror Move, Assist, Copycat, Mimic
and Swords Dance do not), whether it hit or missed (`~/pt-explainer/out/effects-28-127-181-9.txt`, part 4; the
game keeps it at ctx+0x3084 + 2 x battler, `likely`). The engine keeps it in `BattleState::mirrored`, set
after each move for every battler the move was aimed at, and cleared as a battler comes in. With no move, or
one whose effect is the effect of a move on the ROM's list Encore reads (Transform, Mimic, Sketch, Mirror
Move, Encore, Struggle), it fails with a pass. Else the move plays as if chosen; a move at one chosen battler
takes a foe drawn then, as Copycat's does, and the game writes that target into the user's chosen-target slot.

In a double battle with no move kept, the explainer reads a second table, the last move each battler used at
the user, and draws a battler from it until one has a move (LR 0x02242FE7). In the records it never draws: the
two are written together, so the table has a move only when the first does. It could differ for a battler that
came in during the battle, which the engine refuses.

The AI has terms only under flag 2 (not played).

`confirmed`: `battle_doubles.py`'s mirror cases in trainer 368's double, eight turns at 999 HP: Mirror Move
beside Tackle for player battler 0 against Tackle and Growl or Leer, and against them at accuracy stage 0, so
they often miss; for Magnemite beside Ralts's Tackle and Growl; and for player battler 0 against Magnemite's
Mimic. 256 of 256 turns the same. With only a move that hit kept, 102 of the 128 turns at accuracy stage 0 are
the same; without the flag test, 127; without the drawn foe, 83 of the other 128. In a single battle,
`battle_turns.py`'s mirror cases: Mirror Move for the player against the wild Starly and against the trainer's
Pokémon with Scratch, Leer, Tackle and Growl, and for the wild Starly beside Tackle, eight turns at 200 HP:
120 of 120 turns the same, and 14 of 29 when it always fails. A single battle has no foe to draw.

**Not measured:** the second table's draws (refused: a battler that came in); a move on Encore's list kept;
flag 2's terms.

## Leech Seed

**Effect 84** (Leech Seed 73, Grass, status, accuracy 90, at one chosen battler) seeds the target. After the accuracy
draw it fails at a Grass target or one already seeded. Else it sets the target's mark (battler +0x80 bit 0x04) and
the user's battler number in bits 0-1, with a pass; a pass at the end either way. At each turn's end, after the held
items' check and before poison, a seeded battler still standing loses an eighth of its maximum HP (at least 1), and
the battler in the stored slot, while it stands, gains the same, up to its maximum. Magic Guard keeps the loss off. A
switch clears the mark (`~/pt-explainer/out/effect-84.txt`).

The AI's flag 0 gives -10 at a target already seeded or Grass; past those tests it loads the target's ability, and
Magic Guard gives -10.

`confirmed`: `battle_doubles.py`'s leech cases, Leech Seed beside Tackle and Tackle beside Leech Seed for the player
battlers against Tackle and Growl or Leer, and for Magnemite and Ralts against Tackle (the Turtwigs are Grass), six
turns at 999 HP: 72 of 72 turns the same. Without the loss, 36 of them are the same; without the gain, 54; with no
failure at a Grass target, 66; with a seeded target seeded again, 50; without flag 0's tests, 68.

**Not measured:** a seeded battler that faints from the loss, and Liquid Ooze (both refused); Magic Guard on either
side (refused for the AI); Big Root and Heal Block; a substitute (`likely`: it fails); the seeder switched out
(`guess`: whoever stands in its slot gains); Baton Pass; flag 2's block (refused).

## Payback

**Effect 230** (Payback 371, Dark, physical, power 50) strikes at double power when its target has already had its
action this turn, and at 50 when the target is still to act; the test is made per target as the move plays, with no
draw (`~/pt-explainer/out/effect-230.txt`). The engine counts a battler as having acted once its place in the turn's
order has come, whether or not it moved (`Turn::pending` is 0).

The AI estimates it at 50 (`likely`); flags 0, 1 and 7 have no rule of their own for it.

`confirmed`: `battle_doubles.py`'s payback cases, Payback beside Tackle and Tackle beside Payback for the player
battlers against Tackle and Growl or Leer, and for Magnemite and Ralts against Tackle, six turns: 72 of 72 turns the
same. Without the doubling, 40 of them are the same.

**Not measured:** a target that switched or used an item this turn (`guess`: it counts as having acted); flag 2's
block (refused).

## Tickle

**Effect 205** (Tickle 321, Normal, status, accuracy 100, at one chosen battler) lowers the target's Attack and then
its Defense one stage each. It fails, with a miss's draws, only when both are at -6; with one at -6 the other still
drops. No draw beyond the accuracy draw (`~/pt-explainer/out/effect-205.txt`). The engine plays it as a stat-stage
move with a second stage, as Calm Mind.

Flag 0, `likely` from the explainer (no record's choice turns on it): unless the AI's battler has Mold Breaker it
loads the target's ability, and Clear Body or White Smoke give -10; then -10 with the target's Attack at -6, else -8
with its Defense at -6.

`confirmed`: `battle_doubles.py`'s tickle cases, the same shape as Payback's: 72 of 72 turns the same. With Attack
alone lowered, 30 of them are the same.

**Not measured:** Clear Body, White Smoke and Hyper Cutter (refused); Mist; a substitute; flag 2's block (refused).

## Disable

**Effect 86** (Disable 50, Normal, status, accuracy 80, at one chosen battler) bars the target's last move. After the
accuracy draw it fails at a target with a move already disabled, or whose last move is none, no longer in its slots,
or out of PP. Else it stores the move (battler +0xA8) and one draw (LR 0x02243FCF) sets a count of 3 + draw % 4 in
battler +0x88 bits 0-2, with a pass; a pass at the end either way (`~/pt-explainer/out/effect-86.txt`; the engine
keeps them in `BattleState::disabled` and `disableLeft`).

While it lasts:
- the player cannot choose the move;
- the trainer AI scores the move's slot as any other, with its draws, and then leaves it out of the choice;
- a battler that chose it before Disable landed does not move, after the flinch and sleep checks and before Taunt's.

At each turn's end the count goes to 0 if the move left the battler's slots; a count above 0 goes down by 1; at 0 the
bar goes. So a count of 3 bars the move for the next three turns. A switch clears it (`guess`).

Flag 0 gives -8 at a target whose count is above 0 (`likely`: no foe in the records knows Disable).

`confirmed`: `battle_doubles.py`'s disable cases, Disable beside Tackle and Tackle beside Disable for the player
battlers against Tackle and Growl or Leer, six turns: 36 of 36 turns the same. With a count of 3 to 5, 33 of them are
the same; with the bar lifted as the count reaches 0, 35; with the AI not scoring the barred slot, 22.

**Not measured:** a foe's Disable and flag 0's -8; a wild Pokémon's choice while disabled (refused); flag 2's block
(refused); a switch.

## Worry Seed

**Effect 247** (Worry Seed 388, Grass, status, accuracy 100, at one chosen battler) makes the target's ability
Insomnia. After the accuracy draw it fails at Truant, Multitype or a target holding the Griseous Orb (item 112); a
target that already has Insomnia takes it again. A pass if it takes, and one at the end; no draw
(`~/pt-explainer/out/effect-247.txt`). The ability stays until the battler leaves (`guess`).

Flag 0, `likely` from the explainer (no record's choice turns on it): it loads the target's ability, and Truant,
Insomnia, Vital Spirit or Multitype give -10; so does a sleeping target that knows neither Sleep Talk nor Snore.

`confirmed`: `battle_doubles.py`'s worryseed cases, the same shape as Payback's: 72 of 72 turns the same. Without the
ability change, 61 of them are the same.

**Not measured:** a sleeping target (refused: whether and when it wakes); a substitute; flag 2's block (refused).

## Helping Hand

**Effect 176** (Helping Hand 270, Normal, status, priority +5, target 0x100: the user's partner) makes no draw. It
fails outside a double battle, at a partner down or that has had its turn, or when the user or the partner is already
helped this turn. Else it marks the partner for the turn (its turn record, bit 0x08), with a pass; a pass at the end
either way. The partner's moves that turn strike at their power times 15 / 10, rounded down, after the power is
chosen (`~/pt-explainer/out/effect-176.txt`; the engine keeps the mark in `Turn::helped`).

The AI (`~/pt-explainer/out/flag7-helpinghand.txt`):
- flag 7, at a foe, beside a partner that knows Helping Hand: a move with a damage estimate gains 1 after the
  damage part, with no draw; Sonic Boom and the level-damage moves do not; status moves, Helping Hand among them, get
  nothing;
- at its own partner, the double battle's AI scores every move as at a foe: flag 7 gives Helping Hand, with the
  partner above half its HP, one draw (0x022201A9's kind, threshold 64): +2 at 64 or more, else -1; every other move
  -30. The partner is then a candidate target if its best is 100 or more, and the move goes to the partner whatever
  target the AI recorded;
- flag 0: -10 with no partner standing (`guess`).

`confirmed`: `battle_doubles.py`'s helpinghand cases, Helping Hand beside Tackle and Tackle beside Helping Hand for
the player battlers against Tackle and Growl or Leer, and for Magnemite and Ralts against Tackle, six turns: 72 of 72
turns the same. Without the boost, 23 of them are the same; without the pass on success, 13; without flag 7's +1, 53;
with Helping Hand at the partner always below 100, 42; without its draw, 37.

**Not measured:** a partner at half its HP or less (refused: AI command 95 is not known), or at 0; flags past 0 and 7
at the partner (refused); a move with its own flag 7 block, or of type Electric, Fire or Water, beside a partner that
knows Helping Hand (refused); Future Sight's own boost; Mud Sport or Water Sport with it (the engine halves the power
before the boost); Helping Hand in a single battle.

## Recover

**Effect 32** (Recover 105, Soft-Boiled 135, Milk Drink 208, Slack Off 303 and Heal Order 456; status, at the user)
heals half the maximum HP, rounded down and at least 1, up to the maximum, and fails at full HP. No draw; a pass if
it heals and one at the end, as Morning Sun with no weather, whose handler the engine plays it with. Flag 0 gives -8
at the AI's own full HP (`likely`: no record's choice turns on it)
(`~/pt-explainer/out/effects-41-32-119-193-225.txt`).

`confirmed`: `battle_doubles.py`'s softboiled cases, Soft-Boiled beside Tackle and Tackle beside Soft-Boiled for the
player battlers against Tackle and Growl or Leer, and for Magnemite and Ralts against Tackle, six turns from 500 of
999 HP: 72 of 72 turns the same. With a third healed, 60 of them are the same.

**Not measured:** Heal Block; flag 2's block (refused).

## Fury Cutter

**Effect 119** (Fury Cutter 210, Bug, physical, power 10, accuracy 95) strikes as plain damage at its power doubled
for each hit in a row before it, up to 16 times (160). The game keeps a count of 1 to 5 in battler +0x88 bits 18-20
(the engine keeps the hits before, 0 to 4, in `BattleState::furyCuts`). A miss clears it, and so does a turn the
battler does not move; the game clears it in the same routine as Rollout's lock
(`~/pt-explainer/out/effects-41-32-119-193-225.txt`). The AI estimates it at its base power (`likely`).

`confirmed`: `battle_doubles.py`'s furycutter cases, the same shape as Dragon Rage's: 72 of 72 turns the same.
Without the doubling, 21 of them are the same; with the power at most 40, 39; with a miss keeping the count, 60.

**Not measured:** Fury Cutter after another move: the explainer found nothing that clears the count then, and the
engine keeps it (`likely`); the records fit either way. A switch (`guess`: the count goes).

## Refresh

**Effect 193** (Refresh 287, status, at the user) fails unless the user is poisoned, badly poisoned, burned or
paralysed (status mask 0xD8); asleep or frozen it fails too. Else the whole status word is cleared, the Toxic counter
with it. No draw; a pass if it cures and one at the end. Flag 0 gives -10 with none of those statuses (`likely`: no
record's choice turns on it) (`~/pt-explainer/out/effects-41-32-119-193-225.txt`).

`confirmed`: `battle_doubles.py`'s refresh cases, the same shape as Dragon Rage's with the player battlers burned and
the foes poisoned: 72 of 72 turns the same. With a burn left, 66 of them are the same.

**Not measured:** flag 2's block (refused).

## Acupressure

**Effect 226** (Acupressure 367, status, accuracy 0, target 0x200: the user, or its partner when chosen) lists the
target's stages below +6, Attack to evasion in that order. With none it fails with no draw. Else one draw (LR
0x0224851A) picks list[r % count], and that stage rises 2, at most to +6, with a pass; a pass at the end
(`~/pt-explainer/out/effect-226.txt`).

The AI:
- the double battle's pick records a foe it chose Acupressure at as the user itself;
- flag 7 at the AI's partner: -30 with a partner stage at +6; else by the partner's HP: below 51%, -1; above 90%, a
  draw, +2 at 80 or more; between, a draw that ends below 128, then that draw;
- flag 0: -10 with one of the AI's own stages at +6, or past +2 with Simple (`likely`: no record's choice turns on
  it).

`confirmed`: `battle_doubles.py`'s acupressure cases, the same shape as Dragon Rage's: 72 of 72 turns the same. With
the raise 1, 3 of them are the same; with the draw over all seven stages, 13; without flag 7's term at the partner,
36; with its threshold at 64, 66; with a foe pick kept as recorded, 70.

**Not measured:** a substitute; a Simple partner (refused); flag 2's block (refused).

## Tailwind

**Effect 225** (Tailwind 366, status, target 0x20: the user's side) sets the side's count to 3; it falls by 1
at each turn's end and the wind stops at 0, so it blows on the turn of use and the next two. It fails while
the side has it, with the count unchanged. No draw: a pass when it takes and one at the end, as Safeguard
(`~/pt-explainer/out/effects-41-32-119-193-225.txt`, part 5).

While it blows, the turn-order compare doubles the speed of each battler on that side, after paralysis's
quarter. The compared speeds Gyro Ball reads hold it (`likely`). Where its countdown falls among the turn's
end steps is a `guess` (the engine puts it after Safeguard's; no draw depends on it).

The AI:
- its speed compare (flag 2's speed-drop terms) doubles a battler's speed under Tailwind (`likely`, from the
  explainer; no record reaches it);
- flag 0: -10 when Tailwind already blows on its own side (`likely`: no record's choice turns on it). The
  game's same -10 under Trick Room is not played: the engine has no Trick Room;
- flag 2's block, with its draws, is refused.

`confirmed`: `battle_doubles.py`'s tailwind cases, Tailwind beside Tackle and Tackle beside Tailwind for the
player battlers against Tackle and Growl or Leer, and for the foes, eight turns at 999 HP so it ends and is
used again: 12 cases, 96 of 96 turns the same. Without the doubling, 36 of them are the same; with a count of
2, 63; of 4, 58; with no failure while it blows, 53; without the pass on success, 73. The count at each turn's
end is the engine's (the record does not hold it).

**Not measured:** Gyro Ball under Tailwind; flag 2's block (refused).

## Sandstorm

**Effect 115** (Sandstorm 201, status, target 0x40: the field) sets the weather word (+0x180) to temporary
sand and its count to 5. It fails while sand is up, with the count unchanged. No draw: a pass when it takes
and one at the end, as Safeguard (`~/pt-explainer/out/effect-115.txt`; `effect-115-more.txt`). Smooth Rock
adds turns; the engine refuses every held item.

At each turn's end, in the field's steps after Reflect, Light Screen, Safeguard, Tailwind and Lucky Chant and
before every battler's own steps (Aqua Ring, the held items, Leech Seed, poison, Wrap), the count falls by 1.
At 0 the sand stops, with no loss that turn. Otherwise each battler loses a sixteenth of its maximum HP, at
least 1, unless it has fainted or is a Rock, Ground or Steel type, or has Sand Veil or Magic Guard. A faint
from it is refused (`guess`: the game handles it before the next field step).

While sand is up and no standing battler has Cloud Nine or Air Lock:
- a Rock defender's Special Defence is x 15 / 10, rounded down, before its stages (it matters to special moves
  only);
- a move's accuracy at a Sand Veil target is x 80 / 100 after the stage ratio and Gravity's rise, unless the
  user has Mold Breaker (`guess` for Mold Breaker);
- Morning Sun, Synthesis and Moonlight heal a quarter of the maximum HP, at least 1; Recover's moves still
  heal half.

The AI:
- flag 0: -8 with sand already up, Cloud Nine or not;
- flag 1: no change; at a target four times weak to Rock it is refused (a draw there is a `guess`);
- flags 2 and 3: no change;
- flag 7: +2 when the AI is a Rock type or has Sand Veil, and +2 more when its partner is; Ground, Steel and
  Sand Stream count for nothing. With no partner standing it is refused;
- a special move's estimate at a Rock target in sand is refused: whether the estimate reads the rise is not
  measured.

`confirmed`: `battle_doubles.py`'s sand cases, each with every battler at 999 HP for eight turns, so the sand
runs out and comes again: Sandstorm beside Tackle and Tackle beside Sandstorm for the player battlers against
Tackle and Growl or Leer; for the foes, with no, the first or the second foe a Rock type; Ember into
Rock-typed foes; Tackle into Sand Veil foes; and beside Morning Sun at 300 of 999 HP. 30 cases: 239 of 240
turns the same; the other follows a level gained, which resets the harness's 999 HP, as in the known
differences. With a loss of an eighth, 34 of them are the same; with 4 turns, 126; with no failure while it is
up, 78; with Rock and Steel taking the loss, 76; without the pass when it takes, 180; without the Rock rise,
204; with Sand Veil's accuracy unchanged, 234; with Morning Sun's half heal in sand, 229; without flag 0's -8,
214; without flag 7's +2, 209.

**Not measured:** a faint from sand; Cloud Nine and Air Lock (no record has them); Mold Breaker at Sand Veil;
Sand Stream's permanent sand; Smooth Rock; a battler underground or underwater (the engine plays neither);
Solar Beam (halved in sand) and Weather Ball (a power 100 Rock move in sand), which the engine does not play.

## Sunny Day

**Effect 137** (Sunny Day 241, Fire, status, target 0x40: the field) sets the weather word to temporary sun in
place of any other weather, with a count of 5. It fails while sun is up, with the count unchanged. No draw: a
pass when it takes and one at the end, as Sandstorm (`~/pt-explainer/out/effects-137-267-159.txt`, part 1).
Heat Rock adds turns; the engine refuses every held item.

At each turn's end, in sand's place among the field's steps, the count falls by 1; at 0 the sun stops. Sun
hurts no battler but those with Dry Skin or Solar Power, which lose an eighth of the maximum HP (`likely`).
The engine refuses Leaf Guard, Dry Skin, Solar Power, Flower Gift and Chlorophyll (speed x 2) on any battler
while sun is up: what each does in it is not measured.

While sun is up and no standing battler has Cloud Nine or Air Lock:
- a Fire move's damage is x 15 / 10, rounded down, and a Water move's / 2, after the screens and the spread
  3/4 and before the 2 added (so before the random factor, STAB and the chart);
- Morning Sun, Synthesis and Moonlight heal 20/30 of the maximum HP, at least 1; Recover's moves still heal
  half;
- no battler is frozen: the engine refuses a freeze chance in sun.

The AI:
- flag 0: -8 with sun already up, Cloud Nine or not; before it, -10 at a target with Hydration and a status
  (`likely`: no record has Hydration). With the AI's own ability Flower Gift, Leaf Guard or Solar Power the
  game skips to the sun test, which the engine refuses. Its ability loads are Hydration's;
- flag 1: no change; at a target four times weak to Fire it is refused (a draw there is a `guess`);
- flag 2: -1 below 40% HP, else +1 with hail, rain or sand up, else terms for Flower Gift and Leaf Guard,
  which are refused; no draw (`likely`: no record turns on it);
- flag 3: no change;
- flag 7: terms only for an AI or partner with Leaf Guard, Flower Gift, Dry Skin or Solar Power, which are
  refused. With no partner standing it is refused, as Sandstorm's;
- a Fire or Water move's estimate in sun is refused: whether the estimate reads the weather is not measured
  (played with sun's step, the foes' turns came out the same with it and without).

`confirmed`: `battle_doubles.py`'s sun cases, each with every battler at 999 HP for eight turns, so the sun
runs out and comes again. For the player battlers against Tackle and Growl or Leer, Sunny Day beside Water
Gun, Sandstorm, Ember, and Morning Sun at 300 of 999 HP; for the foes against Tackle, Sunny Day beside Ember
and Water Gun, and beside Growl. 36 cases: 244 of 288 turns the same. 41 are refused: the foes' estimates of
Ember and Water Gun in sun. The other 3 follow a level gained, which resets the harness's 999 HP, as in the
known differences. With Fire's x 15 / 10 removed, 206 of them are the same; with it after the 2 added, 207;
with Water's / 2 removed, 204; with no failure while sun is up, 107; with a failure while any weather is up
(so Sandstorm and Sunny Day do not replace each other), 197; with Morning Sun's half heal in sun, 238; without
flag 0's -8, 233.

**Not measured:** Dry Skin, Solar Power, Leaf Guard and Flower Gift; Cloud Nine and Air Lock; Heat Rock;
Drought's permanent sun; a freeze chance in sun; Hydration; flags 2 and 7; Solar Beam (no charge turn in sun),
Thunder (accuracy 50 in sun) and Weather Ball, which the engine does not play.

## Rain Dance and Hail

**Effect 136** (Rain Dance 240, Water, status, target 0x40: the field) and **effect 164** (Hail 258, Ice,
status, target 0x40) set the weather word to temporary rain (0x01) or hail (0x40) in place of any other
weather, with a count of 5. Each fails while its own weather is up, with the count unchanged. No draw: a pass
when it takes and one at the end, as Sandstorm (`~/pt-explainer/out/effects-136-164.txt`). Damp Rock and Icy
Rock add turns (`guess`); the engine refuses every held item.

At each turn's end, in the field's steps with sand and sun, the count falls by 1; at 0 the weather stops, with
nothing else that turn. Rain hurts nobody. Hail takes a sixteenth of the maximum HP, at least 1, from each
standing battler as sand does, sparing Ice types, Snow Cloak and Magic Guard. A faint from it is refused.

While rain is up and no standing battler has Cloud Nine or Air Lock:
- a Water move's damage is x 15 / 10, rounded down, and a Fire move's / 2, at sun's step (after the screens
  and the spread 3/4, before the 2 added);
- Morning Sun, Synthesis and Moonlight heal a quarter of the maximum HP, at least 1, as in sand; so they do in
  hail.

Hail does nothing else to damage. The engine refuses, while the weather is up, the abilities that work in it
(`likely`): in rain Swift Swim (speed x 2), Rain Dish (+ max/16), Dry Skin (+ max/8) and Hydration (a status
cured); in hail Ice Body (+ max/16) and Snow Cloak (accuracy x 80 / 100 at it, no loss). Thunder in rain and
Blizzard in hail always hit; the engine does not play either move.

The AI (`likely` where marked):
- flag 0: Rain Dance gives -8 at a target with Hydration and a status (`likely`: no record has Hydration),
  else -8 with rain up. Hail gives -8 with hail up, else -8 at a target with Ice Body (0 when the AI has it
  too; `likely`). With the AI's own ability one that works in the weather the move is refused. Rain Dance
  loads Hydration; Hail loads Ice Body when hail is not up;
- flag 1: no change; at a target four times weak to Water or Ice it is refused (a draw there is a `guess`);
- flag 2: -1 below 40% HP, else +1 with another weather up, Hail +2 more when the AI knows Blizzard; else 0.
  No draw (`likely`);
- flag 3: no change;
- flag 7: Rain Dance has terms only for Hydration and Dry Skin, which are refused; Hail gives +2 for the AI
  and +2 for its partner that knows Blizzard (`likely`). With no partner standing it is refused, as
  Sandstorm's;
- a Fire or Water move's estimate in rain is refused, as in sun.

`confirmed`: `battle_doubles.py`'s rain and hail cases, every battler at 999 HP for eight turns, so the
weather runs out and comes again. For the player battlers against Tackle and Growl or Leer: Rain Dance beside
Water Gun, Ember, and Morning Sun at 300 of 999 HP; Hail beside Tackle, into Ice-typed foes, and beside Rain
Dance. For Magnemite, Rain Dance or Hail beside Growl, with Ralts on Tackle and Growl. 48 cases: 384 of 384
turns the same. With rain's Water x 15 / 10 removed, 343 of them are the same; with its Fire / 2 removed, 339;
with no hail loss, 259; with Ice types not spared, 342; with Morning Sun's 20/30 in rain and hail, 380;
without flag 0's -8 with rain up, 371; with hail up, 368.

**Not measured:** the abilities above; Cloud Nine and Air Lock; Damp Rock and Icy Rock; Drizzle's and Snow
Warning's permanent weather (Hail does not fail on permanent hail); a faint from hail; Thunder, Blizzard,
Weather Ball and Solar Beam, which the engine does not play.

## Roar and Whirlwind

**Effect 28** (Roar 46, Normal, a sound move; Whirlwind 18, Normal; both status, accuracy 100, priority -6)
sends the target out for another member of its trainer's party (`~/pt-explainer/out/effects-28-127-181-9.txt`,
part 1). After the accuracy draw, in order:
- at a target with Suction Cups (21) or Ingrain (move-effect bit 0x400) it fails, with no draw;
- in a wild battle, the level test below and then the battle ends: nothing comes in, and nothing draws after
  it, neither the pass nor the turn's end (`confirmed` for the player's Roar in a single battle);
- in a trainer battle it fails unless the target's trainer has more members able to fight than places out: in
  a double both places count, so the move fails with one reserve and a fainted partner. Then the level test,
  and the member that comes in is drawn: r % party count, fainted members counted, drawn again until it lands
  on one able to fight that is not out. No one is asked. The newcomer comes in as on the trainer's own
  switch-out, then its ability pass and the pass at the end; in a single battle no sort (`confirmed` for the
  player's Roar at a single battle's trainer);
- the level test: no draw when the user's level is at least the target's; else one draw, passing when ((r &
  0xFF) x (the two levels' sum)) >> 8, plus 1, is greater than the target's level / 4 (`confirmed`).

A failure has the pass at the end only. The engine plays the failure, the player's Roar at a single battle's
trainer and at a wild Pokémon. It refuses the switch at the player's side and in a double battle, a wild
Pokémon's Roar, a wild double battle, a multi battle's split parties, a target with Soundproof, Stealth Rock
on the target's side, and a Roar before its target moved in the turn.

The AI (`likely` where marked):
- flag 0: -10 with no member on the target's side to come in, or at Suction Cups; Roar's -10 at Soundproof is
  refused with the sound load. With a member to come in, the AI's Roar is refused: the game's AI chose Roar
  over Tackle there (the roar-three cases), by terms not measured;
- flag 2 draws for it (`likely`: N=64, then N=128 at a target in for more than 3 turns, N=128 at a side with
  hazards or a stage at +3, else -3), so it is refused; flags 1, 3 and 7 add nothing (`likely`).

`confirmed`: `battle_doubles.py`'s roar cases in trainer 368's double, where neither side has a member to come
in, every battler at 999 HP for six turns: Roar for the player battlers beside Tackle, and Whirlwind for both,
against Tackle and Growl or Leer; and Magnemite's Roar beside Growl, with Ralts on Tackle and Growl. 18 cases:
108 of 108 turns the same. With no accuracy draw, 48 of them are the same; with a second pass, 48; without
flag 0's -10, 89. The 6 roar-three cases, with the player's third member as a reserve, are refused at every
turn.

`confirmed` in single battles: `battle_turns.py`'s roar cases, the player at 200 HP with Roar or Whirlwind
against trainer 368's lead with two reserves (roar-trainer, roar-whirl, and roar-low with the player at level
2, below the trainer's), and against the wild Starly (roar-wild, and roar-wildlow with the player at level 1
and the Starly at 60). 30 cases, 99 of 99 turns the same, with 56 switches and 10 ends. Changed each in turn:
with no level test at the trainer, 58 of 63 the same; passing at reach equal to a quarter, 82 of 83; picking %
(party size + 1), 4 of 18; without the newcomer's ability pass, or without the pass at the end, 0 of 14; with
no level test at the wild Starly, 4 of 10.

**Not measured:** the switch at the player's side and in a double battle; a wild Pokémon's Roar; Suction Cups,
Ingrain and Soundproof; flag 2; the AI's terms at a side with a reserve.

Roar and Whirlwind are not counted: their use at the player is refused, as the switch there needs the player's
party in the battle state, which Baton Pass needs too. The roar-three cases record the double's switch: the
accuracy draw, one pick draw at equal levels, then the switch-in's passes and sorts.

## Stealth Rock

**Effect 266** (Stealth Rock 446, Rock, status, accuracy 0, target 0x80: the foes' side) sets bit 0x80 of the
foes' side word. It fails while the bit is set. No count: nothing in the engine clears it (Rapid Spin and
Defog are not played). In a double battle the game makes one draw as the move starts, whether it takes or not:
the foe picker every move at the foes' side goes through (Spikes and Toxic Spikes too); a single battle has no
draw (`~/pt-explainer/out/effect-266-draw.txt`). Then a pass when it takes and one at the
end, as Safeguard (`~/pt-explainer/out/effects-266-224-188.txt`, part 1).

A battler coming in on a side with rocks loses its maximum HP over a share set by the chart's score for Rock
against its types: 2 at four times, 4 at twice, 8 at neutral, 16 at half, 32 at a quarter; at least 1, and
nothing at a score of 0 or with Magic Guard. Flying, Levitate and Magnet Rise do not avoid it. It comes right
after the send-out, before the faint check. The engine plays it for a double battle's replacement; a faint
from it, and the single battle's switches onto rocks, are refused.

The AI:
- flag 0: -10 with rocks already on the target's side, or (`likely`: no record turns on it) with no member
  there left to come in;
- flag 1: no change; at a target four times weak to Rock it is refused (a draw there is a `guess`);
- flag 2: a draw at 128 for +1, and after a pass, when the AI knows Roar or Whirlwind, a draw at 64 for +1
  (`likely`: no record reaches it);
- flags 3 and 7: no change.

`confirmed`: `battle_doubles.py`'s rocks cases, Stealth Rock beside Tackle for the foes with player battler 0
or 2 at 8 to 24 HP, so it falls and the third member comes in onto the rocks, and for the player battlers
against Tackle and Growl or Leer at 999 HP, eight turns: 12 cases, 96 of 96 turns the same, 3 members coming
in onto rocks at a neutral score. Without the first draw, 41 of them are the same; with no failure while the
rocks lie, 51; without the pass when it takes, 84; with the neutral share 4, 93; with no loss on coming in,
93; without flag 0's -10 for rocks already there, 92. The foes are at 999 HP so none falls: a level gained
raises friendship, which the engine does not play.

**Not measured:** the shares other than the neutral one; a faint from the rocks; a single battle's switches
onto rocks (refused); Magic Guard; Rapid Spin and Defog.

## Bug Bite and Pluck

**Effect 224** (Bug Bite 450, Bug; Pluck 365, Flying; physical, power 60, accuracy 100) is a plain hit, and
after the damage, at a target holding a berry, the user eats it and takes its effect; Sticky Hold keeps it
(`~/pt-explainer/out/effects-266-224-188.txt`, part 2). The engine refuses every turn with a held item, so it
plays the hit alone. The AI: flags 0, 1 and 7 score it as any damaging move; flag 2 (-1 when resisted, else
one or two draws) and flag 3 are refused.

`confirmed`: `battle_doubles.py`'s bite cases (below, with Knock Off).

**Not measured:** a berry eaten and its effects (Starf's draws among them); Sticky Hold; flag 2.

## Knock Off

**Effect 188** (Knock Off 282, Dark, physical, power 20, accuracy 100) is a plain hit with no power change,
and after the damage the target's item is knocked off, unless the target has Sticky Hold or Multitype, holds
the Griseous Orb, or the hit struck a substitute (`~/pt-explainer/out/effects-266-224-188.txt`, part 3). With
no item held, as the engine plays every turn, it is the hit alone. The AI: flag 0 gives -10 at a target with
no item or with Sticky Hold; flags 1 and 7 score it as any damaging move; flag 2 (a draw at 180 for +1 unless
the target is below 30% HP) and flag 3 are refused.

`confirmed`: `battle_doubles.py`'s bite cases, Bug Bite beside Tackle and Pluck beside Knock Off for the
player battlers against Tackle and Growl or Leer, and Bug Bite beside Knock Off and Knock Off beside Pluck for
the foes, every battler at 999 HP, six turns: 12 cases, 72 of 72 turns the same. Without flag 0's -10 at a
target with no item, 71 of them are the same.

**Not measured:** an item knocked off, and what that bars later (Thief, Trick); whether it comes back after
the battle; flag 2.

## Chatter

**Effect 267** (Chatter 448, Flying, special, power 60, accuracy 100, a sound move) is plain damage. After a
hit, a user that is Chatot (species 441) and not transformed, at a living target, makes one draw, after the
damage draw and before the passes, and confuses the target when the draw % 100 is at most a chance of 0, 10
or 30 (`~/pt-explainer/out/effects-137-267-159.txt`, part 2). The chance comes from the loudness of the cry
the player recorded; a foe Chatot, which has no recorded cry, has a chance of 0, so 1 in 100. Any other user
makes no draw. The engine does not keep the recorded cry, so it refuses Chatter by the player's Chatot.

The AI scores it as a plain damaging move; flag 0's Soundproof test for sound moves is the only other term
(`likely`). The engine measures it under flags 0, 1 and 7, as Bug Bite.

`confirmed`: `battle_doubles.py`'s chatter cases, Chatter beside Tackle for the player battlers against Tackle
and Growl or Leer, and for the foes, every battler at 999 HP, six turns: 12 cases, 72 of 72 turns the same.
With a draw after the hit, 5 of them are the same. Its chatot cases, Magnemite made Chatot with Chatter beside
Tackle against Tackle, eight turns: 12 cases, 96 of 96 turns the same, 95 draws and 2 targets confused. With a
chance of 10, 84 of them are the same; of 30, 62; with no draw, 5.

**Not measured:** Chatter by the player's Chatot, and its chance by cry; a transformed Chatot; Soundproof;
flags 2 and 3.

## Uproar

**Effect 159** (Uproar 253, Normal, physical, power 50, target 0x02: a random foe, a sound move) draws its foe
as it starts, as Metronome's called moves do: with both foes standing, one draw whose low bit picks the foe.
Then it plays as plain damage at that foe. After its first hit, the hit's chance draw (after the damage draw
and before the passes) sets the uproar's turns: the draw % 4 + 3, in bits 4-6 of the user's condition word
(+0x70) (`~/pt-explainer/out/effects-137-267-159.txt`, part 3).

While the turns are set, the user is locked into Uproar. The player is not asked, and the AI makes no draws
for it. Its locked choice keeps its last target, and the foe is drawn again each turn. A locked use spends no
PP, and makes no new draw for the turns. At each turn's end, after the field's steps and the battlers' own
steps, the turns fall by 1. At 0 the uproar ends, so it lasts 3 to 6 turns, counting the first.

Refused:
- a battler asleep while an uproar runs, since the game wakes it and keeps it awake;
- a miss during the uproar, or a turn in which its user did not hit, since the game may end the uproar early;
- Uproar beside Follow Me.

The AI scores Uproar as a plain damaging move, picking a foe as its target as for a chosen move; flag 0's
Soundproof test for sound moves is the only other term (`likely`). The engine measures it under flags 0, 1 and
7, as Bug Bite.

`confirmed`: `battle_doubles.py`'s uproar cases, every battler at 999 HP for eight turns, so an uproar ends
and starts again. Uproar beside Tackle for player battler 0 against Tackle and Growl or Leer; for Magnemite
beside Tackle, with Ralts on Tackle and Growl. 12 cases: 96 of 96 turns the same. With 2 to 5 turns, 69 of
them are the same; with PP spent on locked turns, 29; with the chosen target in place of the drawn foe, 3;
with the turns drawn again at each hit, 31; with the user's own slot as a locked choice's target, 62; with no
lock, 62.

**Not measured:** sleep during an uproar (the wake at the turn's end and before a move, and sleep moves and
Rest failing); its early end; Soundproof; Follow Me; flags 2 and 3. A record with both foes locked in an
uproar has no AI draw to mark where a turn starts, so the cases keep Ralts off Uproar.

## Endure

**Effect 116** (Endure 203, Normal, status, at the user, priority +3) has Protect's success rule, and shares its
counter: the chain of Protect, Detect and Endure, one 16-bit draw, and failure for the last to act. On success it
marks the user for the rest of the turn (the turn record's bit 0x200, `guess` from the code; the engine keeps it in
`Turn::endured`), and each hit that would knock it out leaves it 1 HP instead. It does not stop a move, so moves that
respect Protect still hit (`~/pt-explainer/out/effect-116.txt`).

The AI scores it as a status move with no entry under flags 0, 1 and 7.

`confirmed`: `battle_doubles.py`'s endure cases, Endure beside Tackle and Tackle beside Endure for the player battlers
against Tackle and Growl or Leer, and for Magnemite and Ralts against Tackle, six turns at 999 HP (12 cases), and the
same for three turns with the Endure users at 3 HP (12 cases): 96 of 102 turns the same. The other 6 follow a foe's
faint, which gives the player battlers a level from their real experience, and the game keeps the HP above the
made-up maximum. Without the 1 HP kept, 93 are the same; with Endure out of the chain, 80.

**Not measured:** Focus Band and Focus Sash (refused, as held items the engine does not play); Endure against Self-Destruct, a
multi-hit move, Bide or a fixed amount (`likely`: every hit takes the same step); flag 2's block (refused).

## Rollout

**Effect 117** (Rollout 205, Rock, physical, power 30, accuracy 90; Ice Ball 301, Ice) locks the user into the move
for five uses. The first use sets the lock bit (battler +0x70 bit 0x1000, the one Bide uses) and a count of 5 (+0x88
bits 15-17, `guess` from the code; the engine keeps it in `BattleState::rolls`, counted after the use). Each use
lowers the count and doubles the base power once for every use before it: 30, 60, 120, 240, 480; after Defense Curl,
twice that. The fifth use ends the lock, and so does a miss. No draw of its own: each use makes the usual accuracy,
critical-hit and damage draws (`~/pt-explainer/out/effect-117.txt`).

While it lasts the battler is not asked, as in Bide's turns: the trainer AI makes no draw for it, the player's choice
is taken from it, and it keeps the target of its last choice. PP comes off the first use only. The AI scores it as a
plain power-30 move: no flag has an entry for it.

`confirmed`: `battle_doubles.py`'s rollout cases, Rollout beside Tackle and Tackle beside Rollout for the player
battlers against Tackle and Growl or Leer (6 cases), and Rollout beside Tackle for Magnemite or for Ralts, the other
foe with Tackle and Growl or Leer, so its pick opens each turn of the record (12 cases), six turns at 999 HP: 108 of
108 turns the same, 45 of them with a foe in the chain. Without the doubling, 19 of the player's 36 turns and 35 of
the foes' 72 differ; with PP spent at each use, 23 and 37; with a miss not ending the chain, 2 of the player's.

**Not measured:** Defense Curl's doubling (`likely`, from the code); a protected target (`guess`: its own path ends
the lock, as a miss does); the battler kept from moving in the chain, asleep, paralysed or flinching (refused); a
switch; Ice Ball; both foes in a chain at once (the record has no pick to open the turn).

## Self-Destruct

**Effect 7** (Self-Destruct 120, Normal, physical, power 200; Explosion 153, power 250) hits every other battler on
the field, the ally included. On the first target the user's HP is set to 0, before the damage; then each target
takes its hit, with its raw Defense halved (rounding down) before the stage multiplier and the other modifiers. The
user faints at the end of the use (`~/pt-explainer/out/effect-7.txt`).

The trainer AI estimates it at 0, as for Sucker Punch, so it is never the strongest move and flag 7 gives it only the
partner terms. Flag 0: -10 at a Ghost target; the target's ability is loaded (unless the AI's own ability is Mold
Breaker) and Damp gives -10; when the AI's side has no Pokémon left off the field, -10 if the target's side still
has one, else -1.

`confirmed`: `battle_doubles.py`'s selfdestruct cases, Self-Destruct beside Tackle and Tackle beside Self-Destruct
for the player battlers against Tackle and Growl or Leer (6 cases), and for Magnemite and Ralts against Tackle (12
cases), three turns at 999 HP: 49 of 54 turns the same. The other 5 follow a foe's explosion, which gives the player
battlers a level from their real experience, so the made-up maximum HP of 999 goes to 25. With the Defense not
halved, 43 of them are the same; with the user not fainting, 43; with Self-Destruct estimated, 18; without flag 0's
-1, 47.

**Not measured:** Damp on the field (refused); a miss (`guess`: the user still faints in the engine; the game may
not run the effect at all when every target is missed); a target behind a substitute or protected; flag 1's rules
(refused) and flag 2's block (refused); Explosion.

## Mimic

**Effect 82** (Mimic 102) makes no draw. It copies the target's last used move (ctx+0x307C + 2 x battler) into the
slot that holds Mimic, with the move's PP but at most 5, and marks the slot in the counter word (bits 2-5, one a
slot); the party keeps its own move and PP there, so Mimic comes back after the battle. It fails with no last move,
a move the user knows, or Metronome, Struggle, Sketch, Mimic and Chatter (0x0226EC5C); then only the pass at the end
follows, success or not. The engine clears a battler's last move as it comes in (`guess`), and refuses Mimic in a
single battle, whose party write-back is not the double battle's. The AI: one load under flag 0, nothing else
(`~/pt-explainer/out/mimic-gravity.txt`).

`confirmed`: `battle_doubles.py`'s mimic cases, Mimic beside Tackle for the player battlers and for Magnemite and
Ralts, six turns at 300 HP: 12 cases, 72 of 72 turns the same, 6 copies. The replay carries each battler's last move
from the engine's last turn.

**Not measured:** a transformed user and a target behind a substitute (neither played); the slot after a switch-out
within the battle.

## Lucky Chant

Lucky Chant (move 381, effect 240) makes no draw. It sets a counter of 5 on the user's side (the explainer reads it as
bits 12-14 of the side word at battle context +0x1BC + 4 × side, `likely`). Each turn's end takes 1 from each side's
counter, so it covers the turn it is used and four more. Used again while the counter is not 0, it fails, and the
counter is not renewed. While it lasts, a hit on that side still takes its critical-hit draw, but is never critical.
After the move, a single battle draws as after a stat move: 4 values, or a miss's 2 when it fails. A double battle
makes a pass, then one at the end; a failed one makes only the pass at the end. In the trainer's scoring, flag 0 takes
10 off with Lucky Chant already on the trainer's side (the explainer's reading). Flags other than 0, 1, 5 and 7 are
refused with it.

`confirmed`: `battle_turns.py`'s chant cases: the player's Lucky Chant every turn and the trainer's Pokémon's beside
Tackle (flags 0x23), 12 cases, 120 of 120 turns; in the wild battle, where critical hits are drawn, the player's
Lucky Chant against the Starly and the Starly's beside Tackle against the player's Tackle: 11 cases, 110 of 110 turns
the same, and with the critical hits not stopped, 4 turns differ. `battle_doubles.py`'s chant cases: battler 2's
Lucky Chant every turn, and both foes with Tackle beside it: 6 cases, 60 of 60 turns; with the critical hits not
stopped, 8 differ; with a pass after a failed one, every case differs on its second turn.

## Lock-On

Lock-On (move 199, effect 94; Mind Reader shares the effect and is played the same way, not measured) makes no
draw: its accuracy is 0. It puts a lock of 2 turns on the target, for the
user (the explainer reads bits 3-4 of the target's word +0x80, and its +0x8C for the user, `likely`). Each turn's end
takes 1, so the lock covers the rest of its turn and the next. While it lasts, the user's moves at that target still
take their accuracy draw, but a miss hits. Using the lock does not end it. A switch or a replacement ends a lock on the
battler leaving and its own locks. A double battle draws a pass after it and one at the end. In the trainer's
scoring, flag 0 takes 10 off with a lock already on the target, or with No Guard (99) on either side (the
explainer's reading). Flags other than 0, 1, 5 and 7 are refused with it.

`confirmed`: `battle_turns.py`'s lock cases, the wild Starly's and the trainer's Pokémon's Lock-On beside Tackle with
their accuracy stage at 0: 14 cases, 140 of 140 turns the same; with a miss not turned into a hit, 13 of the first 65
differ. `battle_doubles.py`'s lock cases, both foes with Lock-On beside Tackle, accuracy stage 0: 6 cases, 60 of 60
turns; without the lock's hit, 6 differ. A lock ended by a switch is not measured.

## Bide

**Effect 26** (Bide, priority +1, accuracy 0) takes three turns with no draw of its own. The first uses 1 PP and sets
the user's condition word (+0x70) bits 0x1000 (locked into the move) and 0x200 (bits 8-9, a counter of 2). On the
next two turns the user is not asked: no choice and, for a trainer's or wild Pokémon, no AI draw; it uses Bide again
at priority +1, with no PP. The counter falls by 1 as the move begins. At 1 nothing more happens; at 0 the lock
clears and Bide deals twice the damage the user took from moves since it began, with no accuracy, critical or
random factor, at the last battler that dealt it (in a double battle, a foe drawn by the retarget when that one is
down, the explainer reads). With no damage taken it fails. A flinch or full paralysis on a later turn clears both
bits. The draws after the move are those of a move that lands (4 in a single battle; in a double battle a pass after
the user and one at the move's end), on every turn. The engine keeps the store and the last attacker in the battle
state (`BattleState::stored` and `struckBy`), as the game keeps them outside the battler
(ctx+0x30E4 and ctx+0x30F4 per battler, the explainer reads).

The trainer's AI (the explainer's reading, `likely`): flag 0 takes 10 off at a Ghost type or Wonder Guard (25); flag 2
takes 2 off when the user's HP is at 90% or less, with no draw; flags 1 and 7 score it as a status move.

`confirmed`: `battle_turns.py`'s bide cases, the player's Bide against the wild Starly with Tackle in both slots and
the Starly's beside Tackle (its locked turns make no choice draw; `record` ends such a turn at the next turn's
opening draws, and takes the first mover from the Bide bits as well as the PP): 12 cases, 90 of 90 turns the same,
22 releases.
`battle_doubles.py`'s bide cases, battler 0's Bide beside Tackle against the foes with Tackle and Growl or Leer, and
Magnemite's beside Tackle (flags 0x81; the record keeps an old target for a foe that is not asked): 12 cases, 72 of
72 turns the same, 11 releases. The failure with no damage, the retarget and the end by full paralysis are `likely`
(synthetic tests only).

**Not measured, refused by the engine:** Bide's release at a Ghost type, a faint from it in a double battle, Bide's
turns while confused or asleep, and the trainer's AI with Bide under flags past 0, 1, 2 and 7, at a Ghost type or
Wonder Guard.

## Wrap and Bind

**Effect 42** (Wrap, Bind and others) deals damage as plain damage. After a hit on a target not already held, one
draw from 0x02242C91, the confusion length's draw, sets bits 13-15 of the target's condition word (+0x70) to the draw
mod 4 plus 3, so 3-6; a target already held makes no draw and keeps its counter. At the turn's end, after poison or a
burn, each held battler's counter falls by 1; while it is not 0, the battler loses a sixteenth of its maximum HP,
rounded down, at least 1, with no draw; at 0 it is let go with no loss. So a hold costs 2-5 losses. The hold ends at
once when the battler that holds faints or its place is filled by another Pokémon (a switch, a send-in or, in a double
battle, a replacement): in a single battle the other side's counter is cleared, and in a double battle the engine
keeps, for each battler, which one holds it (`BattleState::trapper`, saved with the battle). A held trainer's Pokémon
does not test a switch out (The trainer's switch-out test, 0x2000 to 0x8000).

`confirmed`: `battle_turns.py`'s wrap cases, Wrap for the player against the wild Starly with Tackle in both slots,
Bind for the Starly beside Tackle, and Wrap for the trainer's Pokémon beside Tackle (flags 0x23), 300 HP, 8 turns:
18 cases, 144 of 144 turns the same, 67 losses to a hold. `battle_doubles.py`'s wrap cases, Wrap for both player
battlers against the foes with Tackle and Growl or Leer, and Bind and Wrap for the foes beside Tackle (flag 7): 12
cases, 60 of 60 turns the same, 38 losses. The minimum of 1 and the release on a newcomer are `likely` (synthetic
tests only); the explainer reads Grip Claw making the hold last its longest, and Rapid Spin ending it.

**Not measured, refused by the engine:** a faint from a hold, Magic Guard (98) on the held battler, Grip Claw, and a
run, switch, ball or item in a turn with a battler held, as with any condition.

## The enemy's choice

When the player's menu opens, the enemy chooses its move slot from the battle generator, five frames after
`ai-trainer-interp.dst` and `ai-wild-interp.dst` (made by `tools/harness/battle_ai.py states`). Where to look came from
the explainer ([README.md](README.md)); everything below is what the runs show. The battle's own block starts
0x2448 before the generator, at 0x022BF998 (`likely`: its +0x30 led to the AI work area below).

**Wild.** One draw (returns to 0x02260E1B). The slot is the draw modulo the number of usable moves, counted in slot
order: with four moves, slot = value mod 4; with slots 1 and 3 at 0 PP, slot 0 or 2 by value mod 2. `confirmed`: 800
and 400 seeds, every one as predicted, one generator step each.

**Trainer** (the first trainer battle, enemy moves written as the case needs). Every usable move starts at a score of
100, and the highest score wins. In order, the choice draws:

1. Four values, one per slot (returns to 0x0221FC97). The AI work area (pointer at battle +0x30, 0x022C2A14 here)
   keeps 100 - (value mod 16) for each slot at +0x36C. Nothing in these battles' choices depended on them.
2. One value for each move the trainer's scoring takes a chance on (returns to 0x022201A9): if its low byte is 100 or
   more, that move's score goes up by 2 (scores are signed bytes at work +0x358). Here these were the two
   stat-lowering moves, 43 and 45, in slot order; moves 10 and 33 took no draw.
3. One tie-break (returns to 0x0221FE13), taken even when one score is highest: among the slots sharing the highest
   score, in slot order, the one at value mod their count.

So with moves 10 and 43 (the battle as it comes), slot 1 has probability 156/256 + 100/256 × 1/2 ≈ 80.5%.

| Case | Seeds | Draws each | Result |
|---|---|---|---|
| Moves 10, 43 (as the battle has them) | 3,000 | 6 | every slot as predicted; slot 0 597 times |
| Moves 10, 43, 33, 45 | 1,500 | 7 | every slot as predicted |
| The same, flags word zeroed when stored | 400 | 5 | slot = fifth value mod 4, every seed |
| Moves 10, 43 with flags zeroed | 400 | 5 | slot = fifth value mod 2, every seed |

`confirmed` for these moves and this trainer.

**The flags.** The trainer's flags word is stored at work +0x360 as the choice starts (0x23 for the first trainer:
flags 0, 1 and 5); each set flag, lowest first, scores every slot in turn, so chance draws come in flag order, then
slot order. Zeroed, nothing is scored and every usable move ties. Each flag alone, written as the word is stored
(interpreter, exec hook at 0x0221FCDA), with moves 10, 43, 33 and 45 (two damaging moves of power 40 and 35, and
moves lowering Defense and Attack), both sides at level 5. The explainer predicted each row before its run; where
the run differed, the row says so.

| Flag | Situation | Scores of 10, 43, 33, 45 | Chance draws |
|---|---|---|---|
| 0 | as the battle is | 100 each | none |
| 0 | player's Defense stage 0 (lowest) | 43: 90 | none |
| 0 | player's Attack stage 0 | 45: 90 | none |
| 1 | as the battle is | 100 each (predicted 33 at 99: the two damaging moves do the same damage here, 4, so neither is weaker) | none |
| 1 | player's Defense stage 0 | 33: 99 (now 16 against 14 damage: the weaker damaging move loses 1) | none |
| 1 | player at 1 HP | 10 and 33: 104 (a move that knocks the target out gains 4) | none |
| 2, 4, 6, 8 | as the battle is | 100 each | none |
| 3 | as the battle is | 43, 45: +2 each on a chance | low byte ≥ 80 |
| 5 | as the battle is | 43, 45: +2 each on a chance | low byte ≥ 100 |
| 7 | as the battle is | 10, 33: +1 each on a chance (predicted for 10 only: the same damage tie) | low byte ≥ 128 |
| 9 | as the battle is | 105 each | none |
| 10 | as the battle is | 43, 45: +2 each on a chance | low byte ≥ 128 |
| 29 | as the battle is | no slot written, no tie-break draw: the enemy gives up choosing (a flee, `guess`) | none |
| 31 | player at 20 of 100 HP | as flag 29 | none |
| 31 | player at 21 of 100 HP | 100 each | none |

Flag 30 was not run (the explainer reads its script as a loop that never ends). Every row is `confirmed` for this
battle: the rows that change something by `battle_ai.py prove` below, slot and draw count seed by seed; the rows
with 100 each (flag 0 as the battle is; flags 2, 4, 6, 8) by the scores read at work +0x358 after the choice, every
seed 100 each with five draws (flag 0 over 200 seeds, flags 2, 4, 6 and 8 over 60 each; scratch runs, not kept in
the tool); what a flag does in other situations (other
moves, effects, HP, stages, weather, turns) is a `guess` from the explainer's reading until a run shows it.

**Flags 2, 3 and 10 with stat moves.** The explainer reads flag 2 as a list of effects, with no part every move
passes through; in its stat-drop blocks (a draw "N" below adds the change when the draw's low byte is N or more, as
the table's):

- Attack down (18, 58: Growl, Charm): with the target's attack stage not 6, -1, -2 when the AI's HP is at 90% or
  less, then draw 50, -2 when that stage is 3 or less; then -2 when the target's HP is at 70% or less; then draw
  128, -2 when the target's main move is special (the explainer's guess at what it reads).
- Defence, special defence and evasion down (19, 59; 22, 62; 24, 64): draw 50, -2 when the AI's HP is under 70% or
  the target's stage is 3 or less; then -2 when the target's HP is at 70% or less.
- Speed down (20, 60): draw 70, +2 when the target is the faster, else -3 with no draw.
- Accuracy down (23, 63): draw 100, -1 when the AI's HP is under 70% or the target's at 70% or less; draw 80, -2
  when the AI's own accuracy stage is 4 or less; then, with the AI's HP at 70% or less and the target's accuracy
  stage not 6, -2 when either HP is under 40%, else draw 70, -2. Other steps read conditions the engine refuses (bad
  poison, Leech Seed, Ingrain, Curse).

Flag 3 adds draw 80, +2 on the battle's first turn only, for the set-up effects of its list (every stat-stage effect
the engine plays, Defense Curl, confusion and Thunder Wave among them). Flag 10 adds draw 128, +2 for the effects of
its list: 1, 18, 19, 23, 24, 49, 58, 59, 60, 62, 66 and 67, not String Shot's 20.

`confirmed`: `battle_turns.py`'s f2, f3 and f10 cases, the flags written over the trainer's at every choice (`Case`'s
`flags`), the trainer's Pokémon with Tackle beside Growl, Leer, Charm, String Shot or Sand Attack under flags 0 and 2,
at full HP and with both sides hurt, String Shot with the trainer's Pokémon the faster; Growl and Withdraw under
flags 0 and 3; String Shot, Scary Face and Growl under flags 0 and 10: 60 cases, 360 of 360 turns the same. With
the rules before these (flag 3 on every turn, flag 2 scoring nothing, flag 10 for 18 and 19 only), 13 of the 15
kinds of case differ. The main move's class is not measured: the engine refuses flag 2's stat drops at a target
with a special damaging move, a special attack drop, and a speed drop at equal speeds. Flag 2's raises are not
measured (O90).

**Test.** `battle_ai.py prove ROM` runs each case above over 300 seeds, from a fixed Python generator, and passes
when the model predicts every seed's slot and number of draws, and the slot counts pass a chi-square goodness-of-fit
test against the model's exact distribution at p ≥ 0.001. Its last run (all 18 cases, 300 seeds each, every seed's
slot and draw count predicted; run under `tools/harness/run.sh`, under two minutes):

| Case | Draws | Slot counts 0, 1, 2, 3 (expected) | χ², df | p |
|---|---|---|---|---|
| trainer-2 (moves 10, 43) | 6 | 58 (59), 242 (241) | 0.01, 1 | 0.931 |
| trainer-4 | 7 | 9 (11), 156 (139), 14 (11), 121 (139) | 5.51, 3 | 0.138 |
| trainer-flags0 | 5 | 64, 83, 75, 78 (75 each) | 2.59, 3 | 0.460 |
| flag0-defense0 | 5 | 92, –, 103, 105 (100 each) | 0.98, 2 | 0.613 |
| flag0-attack0 | 5 | 101, 103, 96, – (100 each) | 0.26, 2 | 0.878 |
| flag1 | 5 | 83, 76, 71, 70 (75 each) | 1.41, 3 | 0.702 |
| flag1-defense0 | 5 | 103, 101, –, 96 (100 each) | 0.26, 2 | 0.878 |
| flag1-hp1 | 5 | 152, –, 148, – (150 each) | 0.05, 1 | 0.817 |
| flag3 | 7 | 7 (7), 137 (143), 7 (7), 149 (143) | 0.53, 3 | 0.911 |
| flag5 | 7 | 12 (11), 135 (139), 17 (11), 136 (139) | 2.86, 3 | 0.413 |
| flag7 | 7 | 114 (131), 12 (19), 155 (131), 19 (19) | 9.00, 3 | 0.029 |
| flag9 | 5 | 81, 68, 90, 61 (75 each) | 6.75, 3 | 0.080 |
| flag10 | 7 | 21 (19), 132 (131), 21 (19), 126 (131) | 0.75, 3 | 0.860 |
| flag29 | 4 | no slot written, 300 of 300 | – | – |
| flag31-hp20 | 4 | no slot written, 300 of 300 | – | – |
| flag31-hp21 | 5 | 73, 85, 79, 63 (75 each) | 3.52, 3 | 0.318 |
| wild-4 | 1 | 73, 73, 77, 77 (75 each) | 0.21, 3 | 0.975 |
| wild-pp (slots 1, 3 at 0 PP) | 1 | 143, –, 157, – (150 each) | 0.65, 1 | 0.419 |

The chi-square test is a second check on the generator's spread; the seed-by-seed predictions are the proof.

**Stat-stage moves in the trainer's scoring** (Stat-stage moves; the explainer's reading said where to look).
Flag 0 takes 10 from a stat move that cannot work: a raise with the user's stage at 12, a lower with the target's at 0,
or one the target's ability keeps (Keen Eye for accuracy); no draw. Flag 1 scores only damaging moves. Flag 5 takes its
chance (low byte 100 or more: +2) on every status move, a raise too, at the limit as well. `confirmed` by the
`stat-trainer` cases: the trainer's Pokémon, flags 0x23 (0, 1, 5), with Tackle, Swords Dance, Sand Attack and Withdraw,
60 turns the same as the game's choices and draws; and in play, the rival's Turtwig with Withdraw (tests/play_test.cpp,
opening). Flags 2, 3 and 10 with a stat move other than Growl and Leer, flag 7 with no damaging move beside one (Double
battles: stat-stage moves in the AI), and Simple or No Guard, are refused (O90).

**Multi-hit and level damage in the trainer's scoring.** The explainer reads the scripts as naming effect 29 nowhere and
effect 87 only in flags 0 and 7, and the damage estimate as one strike for a multi-hit move and the user's level for
Seismic Toss and Night Shade (picked by move id, not effect; 0 at a type the move cannot touch). So both are damaging
moves to flags 1, 5 and 7: flag 1's knock-out +4 uses one strike or the level, flag 7's strongest move compares the
same estimates, and flag 7 skips its resisted and super-effective steps for effect 87. Flag 1's −1 for a weaker move
is the branch without a knock-out: a weaker move that also knocks the target out keeps its +4 and loses nothing.
`confirmed`: `battle_turns.py`'s fx cases, the trainer's Chimchar with Tackle beside Fury Attack or Night Shade under
flags 0x83 (0, 1, 7), at full HP and with the player at 9 HP, and Night Shade under 0x21 (0, 5): 20 cases, 93 of 93
turns the same. With the −1 taken on a knock-out too, fx-shade-low2's second turn differs: Tackle (estimated 4) and
Night Shade (5) both knock out the player at 4 HP, and the game used Tackle. The fx cases never chose Fury Attack
(Tackle's estimate is higher); the doubles other-foes-b cases did, under flags 0 and 7 (Double battles: other moves at
one foe). A multi-hit move at a target it cannot touch, a multi-hit or level-damage move at Wonder Guard, effect 87 on other move
ids, and flag 1's four-times-effective draw (N = 80, +2, read by the explainer for any damaging move short of a
knock-out) are refused.

## A whole turn

In a single battle where both sides use a move, the battle generator draws, in this order:

1. The enemy's choice ([below](#the-enemys-choice)): one draw wild, five or more for a trainer.
2. Four draws (returning to 0x0224C6D5) as the turn starts.
3. For each move, in turn order: a damaging move draws for a critical hit (when the battle makes that draw, below), the
   random factor and accuracy; a stat-lowering move draws for accuracy only. Then 0x0225B88F draws two pairs (6 to 8
   frames apart) when the move hit, one pair when it missed or had no effect (a type with ×0 against the target).
4. One more pair from 0x0225B88F as the turn ends.

`confirmed` by the engine's replay below: 467 turns. A move with no effect draws its random factor and accuracy and
then one pair: the player's Tackle against a Gastly, in the cases with a Gastly below. A miss's single pair was found by forcing the accuracy draw to miss
the second mover and both movers, in both battles (a scratch script, not kept). What the 0x0224C6D5 and 0x0225B88F
draws decide is not known; they are drawn and nothing seen depends on them. The 0x0225B88F pairs are passes of the
switch-in ability routine, one draw per battler whose foe is alive (the explainer's reading, `likely`): exec hooks at
its three callers (wild battle, misses forced) show the pass from 0x0224FFA2 and the one from 0x02250618 after a move
that hit, only the one from 0x02250618 after a miss, and the turn's last pair from 0x0224BAAE (`confirmed`, one turn
each: hit, second mover missing, both missing).

**Critical-hit draws.** The wild battle makes one for every damaging move; the first trainer battle never does, on any
turn, either side (in 106 recorded turns). Bit 0 of the word at battle +0x240C (0x022C1DE0 - 0x2448 + 0x240C) decides
it: 1 in `battle-jit.dst`, 0 in `wild-jit.dst`; cleared before a turn of the trainer battle, both moves drew for a
critical hit; set in the wild battle, neither did; left alone, each battle as before (`confirmed`, one turn each way,
where to look from the explainer). The battle-type word at +0x2C is 1 in the trainer battle and 0 in the wild one. What
sets the +0x240C bit when a battle starts is not known (open-items.md, O38): the engine takes it as a property of the
battle.

## The wild Pokémon

After the encounter's slot draw ([encounters.md](encounters.md)), the field generator (not the battle's) builds the
wild Pokémon, in this order:

1. One draw (returns to 0x02241B23): the nature, value / 0xA3E (0-24).
2. Pairs of draws (0x02074057, then 0x0207405D): a personality value, the first draw its low half and the second its
   high half, drawn again until the value mod 25 is the nature. This loop is why 9 to 284 draws were seen.
3. Two draws (0x02073F4D, 0x02073F8F): the IVs, 15 bits of each, HP, attack and defence from the first, speed, special
   attack and special defence from the second, 5 bits each from the lowest; kept packed at battler +0x14.
4. One more (0x02077F1F); what it decides is not known.

Stats: HP = (2 × base + IV) × level / 100 + level + 10; the others (2 × base + IV) × level / 100 + 5, then × 11 / 10 for
the stat the nature raises and × 9 / 10 for the one it lowers (nature / 5 and nature mod 5, over attack, defence, speed,
special attack, special defence; neither when they are the same), each step rounded down, no effort values. Moves: the
last four distinct moves of its learnset at or below its level, with their full PP. Personality at battler +0x68.

`confirmed`: `tools/harness/battle_wild.py record` made 300 wild battles from `grass-jit.dst` (record 140: species 396
and 399, levels 2 and 3, all 25 natures); `tests/battle_party_test.cpp` (with `PT_BATTLE_WILD`) builds each again from the
generator's state after the slot draw: 300 of 300 the same personality, IVs, stats, types, ability, moves, PP and
generator state after. The moves rule is only tried on learnsets with two moves by these levels: `likely` beyond that.

**The battle's start.** The battle generator is seeded once (written from 0x0223C323), then draws 4 times (0x022542D7)
and makes one ability pass (2 draws, 0x0225B88F) before the first choice (`confirmed`, one battle). The seed is not drawn
from the field generator: every one of the 300 battles above, started on the same frame, had seed 0x310CFF19, and
starting 37 frames later gave 0x320CFF3D. It follows the clock and a frame count; the formula is not known (O43).

## Running

The player touches Run in the bottom screen's menu (128, 178) in `wild-jit.dst`; the enemy has already chosen (its
draw comes as the menu opens). Then, in this order:

1. The turn's four opening draws (0x0224C6D5).
2. The player gets away with no draw when its ability (battler +0x27) is Run Away (0x32), or when its speed is above
   the enemy's. Otherwise one draw (returns to 0x02255E83): the player gets away when the value mod 256 is below
   (speed × 128 / the enemy's speed + 30 × tries) mod 256, divisions rounded down, and the try count (one byte at
   **0x022C5B32**) goes up by one, whether or not the player got away.
3. Away: the battle ends and nothing more draws. Not away: one pair (0x0225B88F), then the enemy's move as in A whole
   turn, then the closing pair.

Evidence (interpreter, a scratch script in `.harness/work/`, not kept): the player's and enemy's speeds written, the
draw forced by setting the generator at the call (exec hook at 0x02255E7E). Speeds 50 and 100: 0x003F and 0x013F get
away, 0x0040 and 0x0140 do not (mod 256; odds 64); 30 and 100: 0x25 away, 0x26 not (odds 3840 / 100 = 38). After a
failed try, the second try's edge is between 0x5D and 0x5E (odds 94), and the byte at 0x022C5B32 reads 0, 1, 2 at
the next choices; of main RAM only it and 0x022C2B64 do so, and writing 0x022C2B64 changes nothing. Written: 1 moves the edge to 94, 7 to 18 (64 + 210 = 274 kept to
a byte). Speed 150 against 100 and 100 against 100 got away with no draw; Run Away (0x32) written at battler +0x27
got away with no draw at speeds 50 and 100, and ability 0x31 did not. The pair and the enemy's move after a failed try
are `confirmed` by the turn replay in The engine's turn (31 runs, 19 of them failed). Equal speeds escape with no try draw, but whether a speed tie
draws on such a turn is not measured: the engine refuses it. A held item that lets the player flee, and battle types
that do, are where the explainer says to look (`likely`); held items the engine does not play are refused before this rule. A trainer battle
is not tried.

**Ability.** A Pokémon's ability is its species' second (species.md, +0x16) when it has one and the personality value
is odd, else the first: `confirmed` for wild Pokémon by the wild record below (battler +0x27 compared in all 300);
the engine gives the player's party the same rule, `likely` (the save's own ability byte is not read).

## Catching

The player opens Bag in the bottom screen's menu (40, 175), the ball pocket (190, 50), touches a ball and Use
(110, 172). The battle's bag is a copy made as the battle begins: balls written to the bag's ball pocket (0x0227E7E0
+ 0x6BC, [saves.md](saves.md)) before the encounter show; written during the battle, they do not. As with Running,
the enemy has already chosen. Then, in this order (`confirmed`, the replay below):

1. The turn's four opening draws (0x0224C6D5).
2. The catch value **a**: the species' catch rate ([species.md](species.md)) × the ball's rate in tenths ÷ 10,
   rounded down; then × (3 × maximum HP − 2 × HP) ÷ (3 × maximum HP), rounded down; then × 2 when the wild Pokémon
   sleeps or is frozen, or × 3 ÷ 2 (rounded down) for poison, burn, paralysis or bad poison. Ball rates: Poké Ball 10, Great Ball 15, Ultra
   Ball 20.
3. When a is 255 or more, the ball catches with no draw. Otherwise the shake threshold is **b** = 1048560 ÷ the
   integer square root, taken twice, of 16711680 ÷ a. One draw a shake (returns to 0x0224A939); a shake passes when
   the draw is below b, and the draws stop at the first that does not. Four passes catch.
4. A Master Ball (item 1) catches whatever its draws. It still draws shakes as in 3 with b = 0x4103 at every HP
   tried (16 and 1), stopping at the first failure.
5. Caught: the battle ends and nothing more draws. Not caught: one pair (0x0225B88F), the wild Pokémon's move as in A
   whole turn, then the closing pair, as after a failed run.

**Evidence.** A scratch script in `.harness/work/` (not kept) on a wild Starly (species 396, catch rate 255, 16 HP)
hooked the shake's call (exec 0x0224A938), where r7 holds b and r0 the draw, with the enemy's HP and the status word
(battler +0x6C) written before the throw. Poké Ball at HP 16, 15, 13, 11, 7, 5, 3 and 2: b = 0xC30B, 0xCCCC, 0xD793,
0xE38D, 0xF0F0, 0xFFFF, 0xFFFF and 0xFFFF, as the rule gives. Great Ball at 16: 0xD793; Ultra Ball at 16: 0xF0F0.
Ultra Ball at 1 HP and at 12 HP made no shake draw (a = 488 and exactly 255); Poké Ball at 12 HP with sleep made
draws (a = 254), which rules out applying the status before the division. The ball's product is rounded before the
HP factor: Onix (rate 45) at 14 of 16 HP and Snorlax (25) at 6 of 16 with a Great Ball gave b = 0x9248 (a = 27, from
67 and 37 first), where one division at the end would give a = 28 and b = 0x97B3. The explainer read the same order
in the code (0x0224A724). Status words
1 (sleep) and 0x20 (freeze) gave b of a × 2; 0x08, 0x10, 0x40 and 0x80 gave b of a × 3 ÷ 2. The integer square roots are `likely`: they fit every b measured. The catch rate is the species record's +0x08: with the wild battler's species written as
Onix (95), Snorlax (143) and Bibarel (400), whose bytes read 45, 25 and 127, b was 0x7FFF, 0x6BC9 and 0xA3D6, as the
rule gives from those bytes. The Master Ball's b of 0x4103 fits a = 1; the explainer reads a ball rate of 0 for it (the byte before the rate table), and the result forced to a catch after the shakes (`guess` for how 0 becomes 0x4103).

**The field's generator** (`confirmed`). The throw's picture draws twice from the field's generator (0x021BFB14,
[rng.md](rng.md)), not the battle's: returns to 0x022377A3, then 0x02236FA3, as the throw starts. A throw that does
not catch draws once more (0x022377A3) when the Pokémon breaks free. A write hook on the field generator in six runs
from `balls-wild-interp.dst`: Poké Balls caught after 4 shakes and failed after 0, 2 and 3 drew 2, 3, 3 and 3; a
Master Ball (caught after failing its first shake) and an Ultra Ball at 1 HP (no shake draw) drew 2; each draw was the
generator's next value. A turn with a move drew none. The explainer read the same two calls. The engine makes these
draws in `sim::wild::choose`.

**The catch.** The game adds the wild Pokémon to the end of the party after the Pokédex page and the nickname
question (No at (128, 140)). In the run that caught Starly at 6 of 13 HP (after a Tackle), the party's third entry
held species 396, HP 6 of 13, the wild battler's personality, IVs and PP, the player's trainer id (0xC8CE7175),
experience 9 (the level-2 total of its growth table), no effort values and its species' name in section C
(`confirmed` for those fields, one run). Section D's bytes after the trainer's name differ from the player's own
entry where the ball and the place met are expected (`guess`: not decoded). No experience is given for a catch.
With six in the party, the catch goes to a PC box ([saves.md](saves.md#boxes)); `sim::wild::catchInto` places it there, and refuses a ball when every slot is full.

**Replay** (`confirmed`). `battle_turns.py` throws a ball on every turn in 30 cases from `balls-wild-interp.dst`
(`battle_turns.py state ROM`: `two-wild-interp.dst` with 30 of each ball in the bag), the player at 200 HP: 16 with
Poké Balls at full HP, 6 of them with the enemy forced to Tackle, 4 with Great Balls at 8 of 13 HP, one Ultra Ball at
1 HP and 3 Master Balls. `tests/battle_turn_test.cpp` plays them as in The engine's turn: **64 of 64 turns the same**, 155
shakes, 29 caught and 35 failed throws after which the wild Pokémon moved (one critical hit, two misses). The three
Master Balls each failed their first shake and caught.

**In the engine.** `battle::step` with `TurnInput::ball` plays steps 1-5 and returns the shakes in `Turn::thrown`;
`BattleState::caught` ends the battle. The engine does not play statuses, so it throws as at none; the status rule is
in `battle::catchValue` for when it does. Refused: other balls (their rates are not measured), a ball in a trainer
battle, equal speeds or a speed stage (the order's draws are not measured, as for Running). `sim::wild::choose` with
`Choice::Kind::Item` takes the ball from the bag (`wild::usable` says why one cannot be used) and on a catch adds the
Pokémon to the party: the player's trainer id, the experience of its level, stages neutral, no nickname (the species'
name stands); the battle ends with `Outcome::Caught`.

**Distribution** (`rng`). `tests/battle_party_test.cpp` throws a Poké Ball (b = 0xC30B) from 20000 seeds and compares the
count of 0-4 shakes with stopping at the first failure, each passing with probability b ÷ 65536: Pearson's
chi-square, 4 degrees of freedom, must stay below 18.47 (p = 0.001); last run 0.13. That tests the engine's draws;
the replay above ties each draw to the game's.

## The Great Marsh's battle

A wild battle met while flag 0x967 is set (a Great Marsh visit, [game-scripts.md](game-scripts.md), Commands
514 and 795) is the Marsh's: battle type bit 0x20 (`likely`). Its bottom-screen menu is Ball (128, 90), Bait
(40, 170), Run (128, 175) and Mud (215, 170); the player's Pokémon is not sent out and there are no moves or
bag.

- **Balls.** The visit's count (save section 6 + 0x98) goes to the battle system's + 0x2414 (the battle
  generator - 0x34) as it starts and back as it ends (`likely`: a battle whose second ball caught left 28 of
  30). A ball takes one before its draws.
- **Two bytes**, both 6 as the battle starts, 0 to 12, kept for the whole battle: the catch byte (context +
  0x311C) and the flee byte (+ 0x311D). Each indexes the shares 10/40, 10/35, 10/30, 10/25, 10/20, 10/15,
  10/10, 15/10, 20/10, 25/10, 30/10, 35/10, 40/10.
- **Start.** As a wild battle's (seed, four draws, the closing pair), then the wild Pokémon's flee test.

A turn, in this order:

1. The turn's four opening draws (0x0224C6D5), for every action, a run's too.
2. Run: the player gets away, with no more draws.
3. Ball: the catch value is Catching's with a ball rate of 15, and the species' catch rate first × the catch
   byte's share, rounded down; then the shakes (0x0224A939). Four catch. A miss that leaves no ball ends the
   battle at once (`likely`: message 850).
4. Bait: one draw (0x0224E07F), r % 10. The catch byte goes up by 1, and the flee byte too unless r % 10 is 0.
   Mud: one draw (0x0224E0DF); the flee byte goes down by 1, and the catch byte too unless r % 10 is 0.
5. The wild Pokémon flees if its last flee test said so, and the battle ends.
6. Else the closing pair (0x0225B88F), and the wild Pokémon's flee test for the next turn (0x02260B47): it
   will flee when r % 255 is at most the species' flee rate ([species.md](species.md), +0x18) × the flee
   byte's share, rounded down. Speed plays no part.

So bait makes the catch easier and a flight likelier; mud the other way.

`confirmed`: `battle_marsh.py` from Route 201 with flag 0x967 set and 30 balls, its wild Wooper (species 194,
catch rate 255, flee rate 120) made species 115 (45, 150) or 130 (45, 60) in some cases. Each case pins the
battle generator and touches the menu: balls only, bait or mud three or seven times then balls, every kind in
turn, 2 balls left, the wild Pokémon at 1 HP, and runs. Logged: every draw's return address, and the bytes and
balls as it was made. 66 cases, 249 actions: `battle_turn_test` with PT_BATTLE_MARSH plays them all the same,
with 26 catches, 42 flights, 3 battles out of balls and 4 runs. With each share at 10/10 above 6, 238 are the
same; below 6, 182 of 200; a Safari Ball at 10, 223; a flight below F only, 242; without the closing pair, 17
of 189; with bait's and mud's second byte always moving, 212 of 242; with no end at the last ball, 241; with
the flee test reading the catch byte, 241 of 242; a run without the opening draws, 245 of 249. A logged start,
with and without the flag, made the same seed and four draws; with it, the pair and the flee test followed as
the menu came up, and the wild Pokémon's choice read 5 (watch).

The engine plays it in `battle::step` (TurnInput::marsh) and `sim::wild::beginMarsh` and `choose` (Ball, Bait,
Mud, Run), which put a catch in the party or a box with the Safari Ball (5). A flight and the last ball's miss
end the battle as a run; Turn::marsh says which, and gives the balls left.

**At equal speeds** the lead's and the wild Pokémon's, the speed sort draws (LR 0x022535C7), as in any battle.
The start makes one before the pass pair and one after it, before the menu's flee draw, as `battle::begin`
does. A turn makes one after its four opening draws, before even a run, and one after the action; if the
battle goes on, two more before the closing pair and one after it, before the flee draw. `confirmed`:
`battle_marsh.py`'s marsh-tie cases, the wild Pokémon's speed written to the lead's (9) after the start, bait,
mud and balls until it flees, and marsh-tierun, bait then a run: 20 of 20 actions the same. Without any one of
the four sorts in a turn, none of them. The start's draws were seen in a run that wrote the speed as the
battle set it: one sort before the pair and one after, as above.

**Not measured:** the Great Marsh's own encounters (the engine uses the zone's record); the field generator's
draws for a throw's picture (the engine makes none); a catch or the last ball's miss at equal speeds (the
battle is over, so the draws after the action change nothing kept); a flee rate of 0; the Safari Ball's place
and terrain in the caught Pokémon's entry; Smoke Ball; what the field does after the battle (O123).

## Healing items

The player opens Bag (40, 175), the HP/PP Restore pocket (64, 50), touches an item, Use (110, 172) and a party member
(the first at (64, 40), the second at (190, 50)). Items that only restore HP (items.md, Party use) do this
(`confirmed`, the replay below):

1. As the member is chosen, before any draw of the turn, its HP rises by the item's amount (20 for a Potion, 50 for
   a Super Potion, 200 for a Hyper Potion; all of it for a Max Potion and a Full Restore) and stops at its maximum.
   For the fighter the battler's HP (+0x4C) is written at once; for another member, the battle's copy of the party
   (0x022C9A48, the second of the three copies of each party entry in RAM while a battle is on).
2. The turn then plays as after a failed ball: the four opening draws, one pair, the enemy's move, the closing pair.
   The item comes first whatever the speeds: with the enemy's speed written as 1 or 200 the heal came before its move
   and the draws were the same.
3. An item that would not help (a member at full HP, or one at 0 HP for an HP item) shows "It won't have any effect"
   and the turn is not used.

**Evidence.** A write hook on the battler's HP saw the Potion's heal at the frame after the member's touch, about 600
frames before the turn's opening draws. Party member 1, written to 5 HP in every copy of its entry, rose to 23 of 23
in the battle's copy only, and the turn's draws were the same in shape as for the fighter.
`battle_turns.py` has 10 cases from `heals-wild-interp.dst` (`battle_turns.py state ROM`: balls-wild-interp.dst's
start with 30 each of the five items) with the player's Pokémon at 10 of 250 HP (written to the battler and every copy
of the entry), a Starly forced to Tackle with attack 70 and 200 HP: the player uses the item whenever it is hurt as
the turn begins and fights with Tackle otherwise. Each item's amount shows on the first turns (Potion: 10, 18, 26, …;
Super Potion: 35, 73, 110; Hyper Potion 198). `tests/battle_turn_test.cpp` plays them as in The engine's turn: **80 of 80
turns the same**, 78 items used. Which bytes give the amount is `confirmed` with them (items.md, Party use). The
explainer reads that the turn's item action makes no draw and that the bag's screen applies the heal (`likely`, it
fits). Items that cure a status, revive, restore PP, raise stats or change friendship are not measured; nor is the
message's wording.

**In the engine.** `battle::step` with `TurnInput::heal` heals the fighter within its maximum and plays the turn
(`Turn::healed`); refused at equal speeds or with a speed stage (not measured) and on a fighter that is not hurt.
`sim::wild::choose` with `Choice::Kind::Item` and an HP item heals the fighter through it, or another member in the
party with a turn that heals no one in the battle (`heal` of 0); `wild::healing` reads an item's amount from its
record and `wild::usable` refuses what would have no effect.

## Experience

When the player's side beats a Pokémon, the fighter gains, in this order (`confirmed`, 11 wins in the harness, the
player's Turtwig of `wild-jit.dst` and `battle-jit.dst`, 3 of them the traded cases below; scratch scripts in `.harness/work/`, not kept):

- **Experience**: the foe species' experience yield (species.md, +0x09) × the foe's level / 7, rounded down; in a
  trainer battle that × 3 / 2, rounded down again. Starly (yield 56) at levels 3, 5, 7, 10 and 40 (written at battler
  +0x34) gave 24, 40, 56, 80 and 320; Chimchar (65) in the trainer battle at levels 3, 5 and 6 gave 40, 69 and 82
  (65 × 3 × 1.5 / 7 would give 41 at level 3). The experience is that of the species the battle was built with: a
  species id written at battler +0x00 changed the effort values but not the experience.
- **Traded**: when the party entry's original trainer id (saves.md) is not the player's, × 3 / 2 again, rounded down.
  With the entry's id changed by one bit, Starly at levels 3 and 5 gave 36 and 60, and Chimchar at level 3 in the
  trainer battle 60 (40 × 3 / 2); changing only the battler's copy (+0x74) changed nothing. The bonus for a Pokémon
  of another language is not tried.
- **Effort values**: the foe's effort yield (species.md, +0x0A, two bits a stat) added to the entry's (saves.md);
  with a total of 510 (100, 101, 102, 200, 104, 105 or 255, 255, 0, 0, 0, 0 or 200, 200, 110, 0, 0, 0) nothing is
  added. What happens when the yield would cross 510, or one stat 255, is not seen: the engine adds up to the total
  and caps each at 255 (`guess`).
- **Level-up**: while the total reaches the next level's in the species' growth table (species.md, Experience
  tables), the level rises; the stats are worked out again as in The wild Pokémon with each stat's effort value / 4
  added to 2 × base + IV, and HP rises by as much as its maximum did (10 of 23 became 12 of 25). At each level
  reached, a move the learnset gives at that level goes into an empty slot with full PP (Absorb, 71, at level 9).

`battle::gain` plays this; `sim::wild` calls it when the player wins and gives the result in `Turn::gain`.
`tests/battle_party_test.cpp` replays the 11 wins from the ROM's data (`PT_ROM`): **11 of 11 the same** experience, level,
stats, HP, effort values and learnt move. Shared experience is in Switching. Not played (O44): a move learnt with four already
known (the game asks which to forget; the engine keeps the four), evolution after the battle, items that change the
experience, and the other-language bonus.

## Switching

The player touches POKéMON (215, 175) in the bottom screen's menu, the second member (190, 40), then SHIFT (128, 90);
the enemy has already chosen. The switch comes before any move. The generator draws, in this order: the turn's four
opening draws, one pair from 0x0225B88F (the newcomer's ability pass, as in A whole turn), the enemy's move against the
newcomer, and the closing pair. The newcomer's stages start at 0. `confirmed` by the turn replay in The engine's turn
(6 cases, switch0 to switch5: party member 0 copied to entry 1, both at 200 HP, a switch on the first turn, moves
after). A switch at equal speeds, and an item or ability that stops it, are not tried.

**Experience shared.** A won battle's experience is split equally between the members that were out against the foe
and can still fight, each share rounded down (`confirmed`, one win: a 16 gain became 8 and 8 after a switch on the
first turn; scratch script in `.harness/work/`, not kept). The effort values are not split (`guess`, not measured:
the engine gives each member the full yield).

## Fainting

When a move brings its target to 0 HP, the move draws one value after itself (0x0225B88F) in place of its two pairs
or one pair. A second mover that fainted before acting draws one value for its lost action. The turn then ends with
one draw in place of the closing pair. When the player's Pokémon fainted and another can fight, the game asks "Use
next Pokémon?" (touch (128, 60); Flee below it is not played); the chosen member comes in with one pair (its ability
pass), and the next turn's choice follows. `confirmed` by the turn replay below, where the generator is compared after
each send-in: faint0 to faint5 (the player at 1 HP, the foe at 60, so the player faints on the first turn and its
second member fights on) and faint-slow0 to faint-slow3 (the same with the foe's speed at 200, so the foe moves first
and the player's action is lost). When a faint ends the battle, the draws after it are not known: the replay compares
those turns without the generator.

A trainer's Pokémon that faints with one more in the party is followed by it with no prompt in `battle-jit.dst`, and
the same draws: one pair as it comes in, then the next choice (`confirmed`, 6 cases, trainer-next0 to trainer-next5,
31 turns). The experience for the fainted one is given at once: a level-up showed before the next came in. When the
game asks "will you switch?" is open (Not known, below). Which of several comes next: the next section.

## The trainer's next Pokémon

When a trainer's Pokémon faints in a single battle and two or more members can still fight, the game picks one in two
phases. The explainer read the rule (overlay 16, 0x0225BA88); the cases below confirm it. No draw from the battle
generator is made between the faint and the send-in.
- **Phase 1, the type score.** Each member that can fight gets a score: 40 × each chart factor of its first type
  against the opponent's types, ÷ 10 at each step, plus the same for its second type. A single-typed member counts its
  type twice. A single-typed opponent's type counts once. The member with the highest score, the earlier on a tie, is
  sent in if one of its moves is super effective against the opponent. Otherwise it is struck out, and the next highest
  is tried.
- **What counts as super effective:** the move's type against the opponent's types, the factors multiplied. A status
  move counts by its type. A move that is ×2 against one type and ×0.5 against the other does not count.
- **Phase 2, the damage.** When every member is struck out, each member's best move is scored by a damage estimate,
  and the highest comes in, the earlier on a tie. If every score is 0, the first in order that can fight comes in.
  The estimate takes only the moves from the member. The rest comes from the fainted Pokémon, still in its battler
  slot: its level, Attack or Special Attack with its stage, and its types for the same-type bonus. Against it stand the
  opponent's Defence or Special Defence with its stage, and its types. The steps, each with integer division:
  stat × power × (level × 2 / 5 + 2), then ÷ the defence, ÷ 50, + 2, then × 15 / 10 for the same type, then each
  chart factor ÷ 10. There is no random factor and no critical hit. A status move scores 0, and a move of power 1 is
  skipped. Weather, screens, Flash Fire, Adaptability, Normalize, Levitate and held items change it in the
  explainer's reading (`likely`); the engine refuses those.

Evidence (`confirmed`): `tools/harness/battle_next.py` runs 16 cases from `ai-trainer-interp.dst`, all as the rule
says. The trainer's party is edited to copies of its first member with other species and moves. The first member is
put at 1 HP, and the player's Turtwig (grass) knocks it out:
- Charmander with Ember beat Bulbasaur in either order. Bulbasaur beat Charmander when neither had a super-effective
  move.
- Mega Punch from Squirtle beat Tackle and Scratch.
- With the player's types written to ground, Rattata beat Chinchou on a tie of 80 when Rattata came first, and
  Chinchou beat Rattata when Chinchou came first.
- Sunny Day made Charmander count.
- Against grass and water, Ember did not make Bulbasaur count: Rattata's Body Slam won.
- Pound from Bulbasaur beat Tackle from Rattata in either order. In that battle the Chimchar had used Leer on turn 1,
  so the Turtwig's Defence stood at stage 5. The game's estimate, read where it returns, was 4 for Pound and 3 for
  Tackle, as the steps above give (scratch script, not kept). Without the stage, both would be 3.
`battle_ai_test` checks `battle::nextMember` on the same 16 cases with the ROM's data, and all 16 agree.
Six cases with three reserves are recorded as `tools/harness/battle_turns.py` records turns: two where damage picks
Squirtle (trainer-pick-damage0, 1), two where the type score picks Pidgey (Charmander, Rattata, Pidgey;
trainer-pick-type0, 1), and two where it picks the first of two Pidgeys (trainer-pick-tie0, 1). `battle::nextMember`
picks the same member in all six, and all six match turn by turn, with the switch-out test below.

## Battle style

With the options' battle style SHIFT (options word bit 6 clear, [options.md](options.md)), when a trainer is about to
send in its next Pokémon in a single battle, the game asks "Will you switch your Pokémon?". The bottom screen offers
Switch Pokémon and Keep battling. Switch Pokémon opens the party; the member picked comes in before the foe, with no
turn. With SET (bit 6 set) the game does not ask. `confirmed` by `tools/harness/battle_style.py` (trainer 195, two
Pokémon, the save's party of two Turtwigs, the generator pinned at the trainer's first Pokémon at 1 HP):
- SHIFT: command 175's routine (0x02247BD4) runs, and the question shows, 17 draws after the pin. Keep battling and
  Switch Pokémon with the second member both reach the command menu 7 draws later, the same draws. After the switch,
  the player's battler has the second member's HP (23, not 202).
- SET: the routine does not run, and the command menu comes after 24 draws, 17 and 7.
So the switch draws nothing, and its newcomer gets no ability pass of its own. With SHIFT, the routine at 0x02250A14
(overlay 16) queues the question's script, 231; with SET it does not run (same run). That the game asks only when
another member can fight is a `guess` (not run with one); the engine asks only then. Not run: a double battle, and experience after the switch; the engine counts both
members as out against the foe, as a switch by choice does (Switching; `guess`).

The engine: `sim::wild::TrainerStart::shift` carries the style, `State::switchOffered` holds the question, and
`sim::wild::answer` plays the answer (`battle::shiftIn`).

## The trainer's switch-out test

Before each choice of a move, a trainer's AI tests whether to switch its Pokémon out. The explainer read it (overlay
14, 0x022243BC and 0x022241A4) as a chain of tests in a fixed order, the first that decides winning; the readings
below are `likely` except where a run is named. Runs: scratch script `.harness/work/sw1.py` (not kept), and the
recorded cases at the end.

**Effectiveness flags.** The tests ask a helper for a move's flags against a battler: 2 super effective, 4 not very
effective, 8 no effect. They start at 0 and are built row by row in the chart's order: a ×0 row sets 8 and clears 2
and 4; a ×0.5 row clears 2 if it is set, else sets 4; a ×2 row clears 4 if it is set, else sets 2. Levitate against
a Ground move sets 8; Wonder Guard sets 8 unless the move is super effective.

**The last move.** Two tests read the move last used on the trainer's Pokémon (`ctx` + 0x3064 + 2 × battler) and who
used it (+0x306C). Read at each decision (`confirmed`): 0 and 0xFF when the battle starts and after a new Pokémon
comes in, then the player's move and 0 after the player used one, Tackle hit or missed.

**The chain**, in order:

1. Nothing is tested while no member could come in (not out, not fainted): `confirmed`, a lead with Peck drew twice
   before each choice with one reserve, and nothing with none. A state that keeps the Pokémon from switching (the
   battler's word +0x70 bits 0x2000, 0x4000, 0x8000, 0x04000000, or +0x80 bit 0x0400; the explainer's reading) ends
   it: `confirmed` for 0x2000, nothing drew. So do the opponent's Shadow Tag (23) or Arena Trap (71), and Magnet Pull
   (42) against a Steel type.
2. Perish Song about to end: switch, no draw.
3. Against Wonder Guard (25), when no move is super effective: switch to a reserve with one, no draw.
4. Test c: when every damaging move has no effect on the opponent and there are two or more, a reserve's move that is
   super effective draws % 3 (0 or 1 switches to it), and then one that is neutral draws % 2 (0 switches).
5. The absorbing-ability test (0x02223C8C): when a move is super effective, a draw % 3 (LR 0x02223CA7); not 0 ends the
   test. On 0, or with no such move: when the last move used on the Pokémon is Fire, Water or Electric with power,
   each reserve with Flash Fire (18), Water Absorb (11) or Volt Absorb (10) to match draws bit 0 (LR 0x02223DD3), and
   1 switches to it. `confirmed`: with the % 3 draw pinned to 0, Water Gun written as the last move and a Lapras with
   Water Absorb in reserve, bit 0 pinned to 1 brought the Lapras in, and pinned to 0 kept Pidgey in.
6. Test e: only when the Pokémon is asleep, has Natural Cure (30) and at least half its HP; up to three bit-0 draws.
7. The stay-in test (0x02223B34): each move that is super effective, in slot order, draws % 10 (LR 0x02223BC1); not 0
   keeps the Pokémon in. `confirmed`: Pidgey with Peck and Tackle drew once; pinned to 0, Tackle drew nothing more.
8. Test g: the Pokémon's eight stages, each above 6 counted by how far: 4 or more keep it in, no draw. `confirmed`:
   with Attack and Defence at 8, Pidgey stayed where the run without them switched (below).
9. Test h: with a last move that has power, first each reserve that the move does not affect, then each that resists
   it: for each of that reserve's moves that is super effective against the opponent, a draw % 2 in the first pass
   and % 3 in the second (LR 0x02224023); 0 switches to it. `confirmed`: with the stay-in draw pinned to 0 and Tackle
   as the last move, a Gastly with Ember in reserve came in on Pidgey's second decision (none on its first, after it
   came in). With Squirtle out, or a Charmander and a Rattata in reserve, nothing drew.
10. Otherwise it stays.

**The switch out.** When the chain decides a switch, the trainer chooses no move: the AI's move-choice draws
(0x0221FC97) do not come. The turn is the player's own switch the other way round (`confirmed`, the recorded cases
below, and logs of the draws in `.harness/work/sw1.py`): the turn's four opening draws, the newcomer's ability pass
(one pair from 0x0225B88F), the player's move against the newcomer, the closing pair. The explainer reads the order
and the steps (the switch goes before any move, its action state 15 draws nothing, the speeds are sorted
again before each action with a draw only at equal speeds; `likely`). The newcomer's stages start at neutral; the
one that went out keeps its HP and PP. The last move used on the trainer's Pokémon goes back to 0 with the newcomer.

**In the engine.** `battle::step` plays the chain for a trainer before its move choice, and a switch out it decides,
with `BattleState` holding the reserves (battlers with their HP and PP, and their places in the trainer's party) and
the last move; `battle::chooseEnemy` alone refuses a switch. Tests 2, 3 and 6 cannot apply: Perish Song, sleep and
Wonder Guard's battles are not played. It refuses what is not measured: test c's draws, a switch at equal speeds or
with a forced enemy move, the opponent's Shadow Tag, Arena Trap, Wonder Guard, Levitate, Normalize or Magnet Pull
against Steel, a reserve holding an item or with Wonder Guard, Levitate or Normalize, and the last move after the
player's own switch, when a test would read it. After a faint, `battle::sendInNext` picks the next one with
`battle::nextMember` from the reserves; `sim::wild` refuses a pick after the player's Pokémon rose a level (which
battler the estimate then reads is not measured).

**Recorded cases.** `tools/harness/battle_turns.py` counts the chain's draws with the choice they come before. Three
cases have a lead with Peck and one reserve (trainer-lead-peck0 to 2), and twelve a lead with Scratch and Leer and one
reserve with Peck: a Gastly, which the player's Tackle cannot touch (trainer-immune0 to 5, test h's % 2), or a Geodude,
which resists it (trainer-resist0 to 5, % 3). In all twelve the game switched out at some turn, and the turns after
the switch were recorded too: they match turn by turn.

## Prize money

Beating a trainer pays the class's prize rate × 4 × a level (`confirmed` for the rate, one run each, scratch scripts
`.harness/work/pz*.py`, not kept). The rates are one byte per trainer class at 0x02270B20 (overlay 16, offset 0x359E0: `kPrizeRatesOffset`). Winning
`battle-jit.dst` paid 500 (3,000 to 3,500): class 63's rate is 25, and the Pokémon was level 5. With the rates of
classes 63, 95 and 96 written as 30, 40 and 50 in RAM, it paid 600, so the rival is class 63. With the beaten
battler's level (+0x34) written as 10, it still paid 500: the level is not the battler's. Which level it is when the
trainer has more than one Pokémon, and what else multiplies the prize, are open (Not known, below).

## Losing

When the player's last Pokémon able to fight faints, the battle is lost (`confirmed`, scratch scripts
`.harness/work/wo*.py`, not kept; `wild-jit.dst` with the player's battler at 1 HP and the foe at 200):

- **Money.** The player loses the rate of the badge count × 4 × the highest level in the party, but never more than
  they have. The rates, by number of badges 0-8, are the bytes at 0x0226E564 (overlay 16, offset 0x33424: `kLossRatesOffset`): 2, 4, 6, 9, 12, 16, 20, 25,
  30. The badge count is the number of set bits in the badge byte (saves.md, 0x82). The level is the party entry's,
  fainted members included. Seen: level 6 lost 48 of 3,500; level 20, 160; level 20 with the badge byte at 3, 480;
  level 6 with it at 0xFF, 720; level 6 with 30 money, all 30; a fainted level-30 second member with the fighter at
  6, 240. The battle keeps its own copies of the party, the money and the badge byte; each was written in every copy
  (found by searching RAM for the values).
- **The rival's battle** (trainers 850-852, `battle-jit.dst`) follows the same rule (`confirmed`, one run each way, scratch
  script `.harness/work/rlose.py`): with the player's Turtwig written to 1 HP the money went from 3,000 to 2,960 (rate 2 ×
  4 × level 5) and the player woke at home, zone 414, at frame 44,640; with the rival's Pokémon at 1 HP the prize paid
  500 and the player also ended in zone 414 (frame 45,420), there by the script, not by a loss.
  In play, `tests/play_test.cpp` (opening) talks to Route 201's briefcase and runs the scene to its end: with the
  first starter it beats trainer 851 (prize 500, zone 414, the starter at level 6), and with the second it loses to
  trainer 852 (3,000 to 2,960, zone 414, the starter healed). With the third, it fights trainer 850, whose Turtwig uses
  Withdraw (Stat-stage moves), to the end.
- **Where the player wakes.** The respawn id (saves.md, 0x12E8; 1 in `wild-jit.dst`) names an entry, id - 1, of a
  table of 20 16-byte entries at 0x020E97B4 (ARM9 offset 0xE97B4, `sim::kRespawns`): the inside zone, x and z (u16 each), the outside zone, x and z,
  a byte that lets entering the zone make it the respawn, a fly-point byte and a u16. Id 1 woke the player in zone
  414 at (8, 8), a house; written to 2, in zone 420 at (8, 6), a Pokémon Center (`confirmed`). The live location
  becomes (inside zone, -1, x, z, 0) and the player faces up (0). The record at block 0 + 0x12D0 becomes (outside zone, -1, x, z, 1):
  (411, 116, 886) for id 1 and (418, 177, 843) for id 2, as the table says; what reads it is not known. Entering an
  allowed entry's inside zone makes it the respawn (`confirmed`, one run: after waking in zone 420, the id written to
  3, the player walked out to zone 418 and back in, and the id was 2 again).
- **After the warp.** A black screen says the player scurried away, and waits for A. Then a field script runs: number
  0x7E4 at home and 0x7E5 at the Pokémon Center (Not known, below, for the other respawn ids). At the
  Pokémon Center the nurse speaks, and
  the party's HP is full about 569 frames after the A press (`confirmed`): the script heals, not the warp, since the
  party is still at 0 HP 2,000 frames after the warp while the message waits.
  At home (`confirmed`, wo13 and wo14 runs from `wild-jit.dst`):
  - With A held 6 frames in every 60, the player lands in zone 414 at frame 2730. Only the zone's own commands run
    there (17, 29, 32, 29, 2).
  - Without A, no other command runs for 1,270 frames.
  - With the press at frames 2880-2885, the script's first command, 96, starts at frame 2901. Then come 94, 94, 95,
    188, 189, 205 and 44.
  `.harness/states/whiteout-home.dst` is saved one frame before that 96.
- **Script state.** Flag 0x961 is cleared and variable 0x403F set to 0: written as set and 7 before the loss, both were
  clear after (`confirmed`, one run).

What the battle's last screens draw, and the money message's text, are not followed here.

## The engine's turn

`src/sim/battle/` ([battle-engine.md](../design/battle-engine.md)) plays a single battle a turn at a time from the rules on this page: the enemy's choice (wild, and
the trainer flags of the table above for moves of effect 0, 18 and 19), `force_enemy` as an input that replaces the
choice after the AI has drawn, turn order, damage with stages and critical hits, accuracy, PP and the draws of a turn.
Anything not measured is refused with an error that names it: other move effects, a speed tie, the trainer AI's
flag 2 with a stat raise, or a stat drop at a target with a special move (Flags 2, 3 and 10 with stat moves), flag 7
with only status moves, a trainer flag not in the table, a fleeing trainer.

**Test.** `tools/harness/battle_turns.py compare ROM` plays 134 cases in the game (interpreter, the battle generator
pinned, the player using slot 0 every turn, the enemy forced in 20 of them): wild and trainer, as the battles come, with
the trainer's four moves, with the player at level 30 and attack 60, and with both sides at 200 HP for long battles;
12 wild cases where the player touches Run every turn: speed 50 or 30 against 100, 150 against 100, and Run Away;
and, from `two-wild-interp.dst` (a party of two, made by `battle_turns.py state ROM`), 6 cases that switch on the
first turn and 10 that send the second member in after a faint (Switching, Fainting); and 6 trainer cases where the
trainer has a copy of its Pokémon as a second (written into both copies of its party in RAM, 0x022A94D4 and
0x022C9FF8, the count in the word before each), its first at level 2 and 1 HP (Fainting); 6 more like those with
three reserves (The trainer's next Pokémon); and 15 with one reserve and a first that tests a switch out (The
trainer's switch-out test); 30 that throw a ball every turn (Catching); and 10 that use healing items (Healing
items).
It records the battlers and the generator at the end of every turn; `tests/battle_turn_test.cpp` then plays each case in
the engine from the same start and seed and compares, turn by turn, both battlers (HP, PP, stages and every other
field, the status word too), who moved first or whether the player got away or caught the Pokémon, and the generator (not when a faint ends the battle). Last
run, every case of the file at once (these and the stat-stage, Quick Attack, paralysis, confusion, drain, sleep and
Thunder Wave, flinch, fixed-damage, multi-hit, recoil, swift, burn, wheel, poison, stomp, wrap, drop, bide and flag
cases: 584 cases): **3930 of 3930 turns the same**, among them 246 critical hits, 479 misses, 92 faints, 53 turns forced against
the AI's choice, 31 runs of which 12 got away, 6 switches, 26 send-ins after a faint, 11 trainer switches out, 64
balls thrown (155 shakes, 29 caught), 78 items used, 8 paralysed by Thunder Shock, 42 fully paralysed, 51 confused, 57
self-hits, 71 drains, 92 statuses given by a move, 91 turns asleep, 69 flinch chances passed, 179 strikes of multi-hit
moves, 63 recoils, 122 losses to poison or a burn, 67 to a hold, 81 stat drops by chance and 22 Bide releases; none refused.

**Stat-stage cases.** `battle_turns.py record ROM --cases stat-` plays the stat-stage cases alone (Stat-stage moves):
48 cases, 18 moves used by the player, and the wild Starly's or the trainer's stat moves (flags 0x23). Last run:
**408 of 408 turns the same**.

**Move coverage.** Single battles play 225 of the ROM's 470 move records: 143 damaging moves (among them effects 0,
103, 6, 76, 3, 31, 48, 17, 2, 4, 125, 150, 42, 68-73, 146, 274, 198, 229, 44, 45, 128, 219 and 158), the 35 stat-stage moves (Captivate among them), the 3 of effect 49, the 12 of
effects 1, 67 and 66, the 2 of effect 87, SonicBoom, the 12 of effect 29, Bide, Lucky Chant, Lock-On, Teleport, Focus Energy, Mud Sport, and the 6 of
effects 113, 106 and 25, the 2 of effect 148 (Future Sight, Doom Desire), Imprison and Magnet Rise (wild_test's moveSurvey prints the
count). `tests/wild_test.cpp` (moveSurvey, with PT_ROM) counts which effects the early game's Pokémon use:
273 wild Pokémon (grass slots of level 15 or less, their last four moves) and 414 trainers' Pokémon (trainers whose
Pokémon are all level 22 or less). A Pokémon counts once per effect. The most used: plain damage 430, effect 19
(Leer, Tail Whip) 245, effect 103 (Quick Attack's priority) 244, effect 18 (Growl) 95, effect 3 (drain: Leech Life,
Absorb) 70, effect 49 (Supersonic, confusion) 59, then 106, 109, 156, 100, 76, 201, 210, 31 (flinch), 6 (paralysis
chance), 11 (Withdraw, Harden), each 29 to 47.

**Trainers.** `sim::wild::beginTrainer` begins a single battle against a trainer's first Pokémon
([trainers.md](trainers.md), Building a trainer's Pokémon) with the trainer's AI flags and the critical-hit draw off, as
in the first trainer battle (O38). A turn with a held item the engine does not play (see Held items) on either side is refused. When a trainer's Pokémon faints
and others are left, the experience is given (the fighter's battler takes a level-up, its stages kept) and the one
`battle::nextMember` picks comes in (`battle::sendIn`, side 1; The trainer's next Pokémon). With two or more left, a
pick after the player's Pokémon rose a level is refused: which battler the estimate then reads is not measured (O44).

**From the field.** `battle::begin` starts a battle as "The battle's start" says: the seed, then six draws (eight when
the speeds are equal, Turn order).
`sim::wild` ([encounters.md](encounters.md), The engine's rule) begins a wild battle after an encounter with the party's
first member able to fight (a `guess` for parties of more than one; an egg is not able, `battle::able`, also a
`guess`) and the critical-hit draw on (bit 0 of +0x240C is
clear in every wild battle seen, O38), plays turns with the player's move slot, and when either side faints writes the fighter's HP and PP
back to its party entry; when the player runs away the battle ends the same way (Running, above). When the player's
fighter faints and another member can fight, it waits for a switch (`wild::waiting`); a switch on a turn
(`Choice::Kind::Switch`) is played as in Switching, and a win's experience is shared among the members that fought. The seed is the game's
only when pinned (O43). `tools/harness/battle_walk.py` records 24 walks into Route 201's grass and the first turn of
the battle each starts; `tests/play_test.cpp` replays them through `apps::Game` with the same pins: **24 of 24 the
same**, the steps, the battle, both battlers at the start and after the first turn, three of them speed ties.

## Double battles

**The runs.** `tools/harness/battle_doubles.py state ROM` starts trainer 368 (battle kind 2, AI flags 1: flag 0
alone; trainers.md) from the house state with command 229, after copying `two-wild-interp.dst`'s party of two
Turtwigs (387, level 6) into the save in RAM, and saves `doubles-trainer-interp.dst` five frames before the first
draw of the first enemy choice. The trainer's Magnemite (81) and Ralts (280) are level 6 too. `record ROM` plays 80
cases from that state (interpreter, the battle generator pinned, a write hook on it reading `r14`, exec hooks on the
three callers of the passes below), pressing A every second, and touching Magnemite's box once Ralts is down (the
target menu's cursor rests on the empty box, where A does nothing): 4 with the moves as they come, 8 with the enemies'
moves set to Tackle and Growl (Magnemite) and Tackle and Leer (Ralts) and the players' to Tackle in both slots, and 4
of those with every battler at 200 HP; 24 more for the battle's end and the stat-stage moves, and 6 for a
replacement (below); then the Quick Attack, paralysis, confusion, drain, flinch, sure, burn, poison, stomp, swift, wrap, drop, bide and other cases (their sections).
1454 turns compared, the
natural cases not. The players aim at Ralts (battler 3), or Magnemite once Ralts is down. A level-up rebuilds a player battler's
moves and HP from its party entry, so `record` copies the case's moves, PP and HP (within the entry's maximum) into
the battle's copy of the party too.

**Battlers.** Four records at the same stride, 0xC0 from 0x022C5754: 0 and 2 the player's, 1 and 3 the trainer's
(`confirmed`: species 387, 81, 387 and 280 read there, and every HP, PP and stage change below lands on them). Battler
b's foes are b XOR 1 and b XOR 3. The trainer has no third Pokémon: a battler that faints stays down,
and the battle goes on three against two.

**A whole turn.** In every recorded turn (`confirmed`, 107 turns), the battle generator draws in this order:

1. Battler 1's choice, then battler 3's, each standing one (The AI, below).
2. A sort by speed (below). Its order is the turn's order.
3. Four draws from 0x0224C6D5, three battlers standing or four.
4. For each of the four places in the turn's order: a sort, then that battler's move. A battler down by then makes no
   move and draws only the move's closing pass (from 0x02250618, below): it is at the end of the order when it was
   down as the turn began, and keeps its place when it fell during the turn.
5. A sort, the end-of-turn effects (Future Sight's accuracy draw), a sort, the closing pass from 0x0224BAAE, and a
   sort.

**Sorting by speed.** From the list 0, 1, 2, 3, every pair of places i < j in turn: the later battler goes before the
earlier when it is faster or the earlier is down; when both stand at the same speed, one draw from 0x022535C7, and
the later goes first on an odd draw. A battler that is down draws no tie with one that stands, but two down at the
same speed draw as two standing do (`confirmed` for battlers 0 and 3, both at speed 9, in the 41 compared turns that
began with one down on each side; that two down are ordered by speed at all is a `guess`). The same pair can be compared twice, as
the list changes. `confirmed`: with speeds 9, 10, 9 and 9 every sort drew three times, and once Ralts was down once;
the rule gives the order and the draws of all 83 turns the engine's replay below compares. A paralysed
battler's speed is quartered in the sort (`likely`: a paralysed Turtwig, status 0x40 at battler +0x6C, moved last and
its tie draws stopped). **Priority**: the sort after the choices, which gives the turn's order, puts a standing
battler with a higher priority first and draws a tie only between equal priorities; the other sorts are by speed
alone (`confirmed`: the quick cases, both player battlers with Quick Attack, 48 turns the same, generator and all).
With Quick Attack beside Tackle, Ralts' choices follow Flag 7 and Quick Attack (below).

**Passes.** A pass from 0x0225B88F is Trace's pick of a foe to copy, made for every battler whether it has Trace
or not: a battler, standing or down, draws once when both its foes stand and neither has Trace, Forecast or Multitype
(abilities 36, 59 and 121). So 4 while all four stand, 2 once one is down, 0 with one down on each side or both of
one side. In a single battle the one foe is both, so 2 with both up; the single-battle records draw none once a
battler is down, where the rule gives 1 (why is not known). The reading is the explainer's
(`~/pt-explainer/out/pass-draws.txt`, `likely` for the abilities, which no case gives a foe). After a move, one pass
from 0x0224FFA2 for each target hit, then one from 0x02250618; a miss gives only the second. `confirmed` in every
recorded turn, each pass marked by its caller: 2516 double and 147 multi turns, with battler 0, battler 3, battlers 2
and 3, and 0 and 3 down.

**Moves.** A damaging move at one foe draws as in a single battle: critical hit, random factor, accuracy. When its
target is down, one draw from 0x0225705B comes first and the move goes to the foe still standing (`confirmed`, 5
times; with one foe standing the draw decides nothing that can be seen). Growl and Leer (target field 0x04, both
foes) draw for accuracy once for each standing foe, in the order of the sort before the move, with a pass after each
hit and one at the end, for one PP (`confirmed`, 18 targets in the compared turns). **Stat-stage moves** (Stat-stage
moves) draw the same way at their targets: one aimed at one foe, Metal Sound, draws for accuracy at it (with the
retarget when it is down), a pass if it lands and one at the end; one on the user, Withdraw, draws no accuracy, a pass
and one at the end. At the limit the stage stays and the draws are the same (`confirmed`: the metal and guard cases
below, Withdraw to 12 and 20 turns past it, and Ralts' Withdraw). **Spread moves.** A damaging move aimed at both
foes (target field 0x04, Swift) hits each standing foe in the order of the sort before the move, each with its own
critical-hit and random-factor draws (and accuracy, for a move that has it), a pass after each hit and one at the end.
Its damage is 3/4 of the base, after a burn's half and before the 2 is added, while the target's partner stands at
that hit. `confirmed`: `battle_doubles.py`'s swift cases, Swift for both player battlers and for the foes beside
Tackle, 12 cases, 60 of 60 turns the same, the foes' Swift under flag 7 too. **Discharge.** A move aimed at every
battler but the user (0x08: Discharge, Earthquake, Surf) hits each standing one in the same order, the user's ally
included, with the same draws per target (for Discharge, its 30% paralysis chance last). A battler that fell earlier
in the move is skipped. Its 3/4 applies at a hit while at least 2 battlers other than the target stand, the user
counted, so with the ally and one foe down the last foe takes full damage. Flag 7 adds a term for Discharge (move 435
only) after its strongest-move step, with no draw, from the AI's partner: Motor Drive or Volt Absorb +3, else a Water
or Flying type -10, else a Ground type +3, else -3. `confirmed`: `battle_doubles.py`'s discharge cases: both player
battlers' Discharge against the foes with Tackle and Growl or Leer; the foes' Discharge beside Tackle, with Ralts as
it is (-3) or made Water (-10 for Magnemite's Discharge); and the players' Discharge at foes of 8 HP, so a foe falls
mid-move: 24 cases, 102 of 102 turns the same. Ralts' ability was made Run Away in every case. The order, the 3/4
rule and the partner term are the explainer's reading (`likely`), which these cases agree with. Earthquake and Surf
are `likely` the same: no case used them. In earlier runs with Ralts' own ability, its Synchronize passed paralysis
back to the user in two turns and not in two others (in both, the user's ally was already paralysed). That is open,
so a spread move with a status chance at a target with Synchronize is refused, the ally included. An Electric move at
Volt Absorb or Motor Drive is refused in the battle and in the AI. So is flag 7's Discharge with no partner standing. **PP**: the players picked their Tackle in slot 1 (with a touch on the move menu), and
the game took the PP from slot 0 every time: the PP comes off the first slot holding the move (`confirmed` in every
such turn; with two different moves the two are the same slot). **Other moves at one foe** play as in a single
battle, with the retarget: Hypnosis (sleep), Supersonic (confusion) and Thunder Wave draw for accuracy, then the
status's own draws, a pass when the status takes and one at the end; Night Shade (the user's level) draws for
accuracy, a pass after the hit and one at the end; Fury Attack (multi-hit) draws its count, then each strike's
critical-hit and random-factor draws (accuracy at the first), a pass after each strike and one at the end. A sleeping
battler counts down and passes once, as a flinch. `confirmed`: `battle_doubles.py`'s other cases, Hypnosis, Fury
Attack, Supersonic and Night Shade for the player battlers against the foes with Tackle and Growl or Leer, and
Supersonic for Magnemite beside Tackle (flags 0x81), 18 cases, 90 of 90 turns the same, 17 turns asleep, 70 strikes.
**Each foe's flags.** Only the first foe (battler 1) scores with the trainer's flags; the second (battler 3) has
none of them, and the double battle's flag 7 is added for both. The explainer reads the flags as taken from a word per
battler (battle + 0xB8 + 0x34 × battler), which a one-trainer double fills for battler 1 alone (`likely` for the
address). `confirmed`: Ralts (battler 3) with Hypnosis beside Tackle or Night Shade and Magnemite with Thunder Wave
(other-foes cases, both records, 180 turns): with battler 3 under flag 7 alone every turn is the game's, among them two
where Ralts chose Hypnosis at a battler with a status, which flag 0 would take 10 from; with battler 1 under flag 7
alone too, 10 turns differ; the 1454 turns before keep matching. A target whose best move scores below 0 is refused:
the explainer reads each target's best as an unsigned byte, so such a target would win.

**The AI.** Each enemy's choice draws: one value from 0x0225705B, four from 0x0221FC97; then, for each other standing
battler in index order, four values from 0x0221FC97 and, for a foe, the flag scripts' chance draws (here flag 7's from
0x022201A9: the double battle adds flag 7, bit 0x80, to the trainer's flags) and the move tie-break from 0x0221FF5D
among the slots with the highest score; for the ally, the four values and the tie-break only. Then one tie-break from
0x0221FFE9 among the foes with the highest best score, in index order, and the move is that foe's best slot. The
scores are those of a single battle (The enemy's choice), against that foe. `confirmed`: from each turn's pinned
generator this predicts every enemy choice, slot and target, of the 83 turns of the cases with set moves (a Python
model over the records, then the engine below); with the ally a candidate at a score of 100 it mispredicts 17 turns. The
ally is a candidate only with a best of 100 or more, which among the moves played only Helping Hand and Acupressure
reach (Helping Hand; Acupressure); flag 7 gives every other move -30 at the ally.

**Stat-stage moves in the AI.** With Metal Sound (effect 62) beside Tackle, flag 7 draws only for the strongest
damaging move, as with Growl: the status move gets no chance draw (`confirmed`, 9 picks of Metal Sound and every
other choice of the metal cases), and flag 0 takes 10 from it once the target's special defence is at 0, as in a single
battle (seen once). Flag 7 with no damaging move beside a stat move is refused (O90).

**Flag 7 and Quick Attack.** The explainer reads flag 7's strongest-move step (AI command 105, 0x02222648; its
answer in `~/pt-explainer/out/ai-flag7-effect103.txt`) as: a move whose estimate is at least that of each of the
attacker's moves and, in a double battle, each of its partner's, gets +1 on a chance draw, low byte 50 or more for
effect 103 and 128 or more for the rest (none for effect 7); a failed draw goes on to a super-effective chance. Flag 1
adds 2 more to the knock-out bonus of a move of effect 103 (+6). The engine plays this, with the partner's moves
counted while it stands. `confirmed`: the quick-ai cases,
Ralts with Tackle and Quick Attack beside Magnemite, 100 turns the same, 200 enemy choices; and `battle_turns.py`'s
quick-ko cases, the trainer's Mega Punch (80) and Quick Attack both knocking the player out at 1 HP: Quick Attack
chosen 4 times of 4, as only the +6 predicts. That a partner's stronger move takes the bonus away is `likely` (not
set up).

**Flag 7 and resisted moves.** Before the strongest-move step, flag 7 reads the move's effectiveness on the target as
40 × the chart's factors. At 20 (a half) a chance draw takes 1 off when its low byte is 64 or more, unless the
estimate knocks the target out or the target's ally is at 0% of its HP (HP × 100 / maximum, rounded down: AI command
7 with battler selector 2, as the explainer reads it). The explainer reads the same step at 10 (a quarter) taking 2
off, and a super-effective chance after the strongest-move step when it gave nothing (not the strongest, or its draw
failed): at 80, +1 on 100 or more; at 160, on 64 or more. The engine refuses a quarter under flag 7 (O90).
`confirmed` for the half step with both foes standing: the doubles para-foes cases, Thunder Shock (Electric) against
the Turtwigs (Grass), 60 turns, 120 enemy choices the same; for the double step: the doubles burn-foes cases, Ember
(Fire) against the Turtwigs, 30 turns, 60 enemy choices the same. The four-times step is `likely`. The ally at 0% is `likely` (no case has a fallen player battler then).

**The ROM's trainers.** `battle_doubles_test` (with PT_ROM) lists, for each of the 28 trainers of battle kind 2, the
moves a double battle does not play and the AI's refusals on its first choice, from the speeds the opening sorts
store. All 28 have none; the last to play was 687, whose Gravity needed flag 7's block (see Gravity).
`tests/play_test.cpp` (doublesThrough) plays trainer 112's battle from a script's request through `apps::Game`, as
pt_play does, against three level 30 Turtwigs, the first at 1 HP: a win in 3 turns, the third Turtwig sent in for
the first, the result given to the scripts. Synthetic members and a pinned seed: the game's own run of it is not
compared.

**The end.** A battler that faints has its stat stages set back to 6 (`confirmed`: the record shows its stages
neutral at the turn's end, in the win, loss and one-each cases). When both battlers of a side are down the battle
ends after that move: the record's draws stop (the win and loss cases: each foe at 8 HP and defence 5, or each foe's
attack at 60 and the players at 12 HP). Turns with one battler down on each side (one-each: battlers 0 and 3 at 1 HP,
Magnemite at 200) play by the rules above, with no passes while neither standing battler faces another.
A battler that falls to poison or a burn at the turn's end faints there as one that falls to a move, and a strike
of a multi-hit move that knocks its target out ends the strikes, with no pass after it, then the move's end pass.
`confirmed`: the multi records (Multi battles), where the partner falls to poison and Stunky's Fury Swipes knocks a
battler out: every such turn the same.

**A replacement.** `state --three ROM` saves `doubles-three-interp.dst` the same way with a third Turtwig, a copy of
the second, in the party (party count 3). In its replace cases battler 0 or 2 starts at 1 HP; once it falls `record`
stops pressing A (on the party screen A picks the fainted member), waits for 600 frames with no draw, and touches the
third member's panel and Shift. The game asks for the member after the turn's two closing sorts: it sorts twice more
(one draw each here, the fainted battler still down), waits, puts the member in, and then makes the turn's closing
pass from 0x0224BAAE (with all four standing) and its sort. The member's share of a foe's experience after that is
as for any standing battler. `confirmed`: 6 replacements, and every turn of the 6 cases the same in the engine's
replay. Two player battlers down together with a member left is not run.

**Experience.** When an enemy faints, each standing player battler gets its share at once, before the next move:
the foe's yield × its level / 7, split between them, × 3 / 2 for a trainer battle, as in a single battle (Experience,
and Switching for the share). Ralts (yield 70, level 6) gave each Turtwig 60 / 2 × 3 / 2 = 45, and Magnemite 57;
both rose to level 7 as Ralts fell, and a later Tackle on Magnemite did 2 HP instead of 1 (`confirmed`: the
experience read from the battle's copy of the player's party at 0x022C9A48 as it was won, and the engine's replay
below, levels and all). Effort values are given as in a single battle (`likely`: the replay's battlers match, effort
included, but a gain that crosses a limit is not tried).

**Other effects seen.** Thunder Shock and Confusion draw once more after damage, from 0x022538B3 (their effect's
chance), and a paralysed battler draws from 0x0224EC8F before its move (`likely`, 14 and 3 draws in the cases with the
moves as they come). Not played.

**The engine.** `src/sim/battle/turn.cpp` plays a turn of 4 battlers by these rules (the design: docs/design/battle-engine.md): both enemies' choices, the sorts, the
passes, damage at one foe with the retarget, the stat-stage moves at the user, one foe or both, the stages reset at
a faint, the end when a side is down, a player's replacement (`battle::replace`, after step leaves the battler
`replacing`), and the experience of each foe as it falls (`battle::gain`). It refuses, by
name, any other move effect or target field, a held item, an aim at the ally,
three battlers down, both player battlers down with a member left, and a move with no effect on its target; a
refused turn changes nothing. `tests/battle_doubles_test.cpp` plays each recorded
turn of the 42 cases with set moves from the recorded battlers and generator (`PT_BATTLE_DOUBLES`, the file `record`
writes) and compares the enemies' choices, every field of the four battlers (level, stats, HP, PP, stages,
experience and effort values among them), and the generator after the turn; after the last faint, only that the
battle ended; a battler the turn left `replacing` gets the record's member first. Last run: **280 of 280 turns the
same**, none refused; 457 enemy choices, 19 retargets, 132 status-move targets, 46 misses, 58 critical hits, 46 levels
gained, 47 faints, 6 replacements; 84 turns began with a battler down.

**From a script.** `sim::wild::beginTrainer` begins a double battle for a trainer whose record says battle kind 2: its
first two Pokémon against the party's first two able to fight, the trainer's AI flags, the critical-hit draw on (as
in trainer 368's), the first turn drawing from the battle seed (the draws as a double battle opens are not measured;
the seed is the game's only when pinned, O43). `sim::wild::chooseDouble` plays its turns; at the end the members out
take back their HP, PP, level, stats, moves, experience and effort values, and a win pays the prize, a loss costs
money, as in a single battle. After a turn that leaves a player battler `replacing`, `sim::wild::replaceDouble`
brings in a member able to fight that is not out, and the fainted one takes back its fields; chooseDouble waits for
it. Refused: a second trainer without a partner or the other way round (multi battles below), a trainer of
kind 2 with other than two Pokémon, and a party with fewer than two able to fight. `tests/wild_test.cpp` plays one to
a win on synthetic data. Before a turn, `chooseDouble` also refuses a standing member's choice aimed at a fainted foe
or the ally (`battle::aimed`): the game retargets only a foe that falls during the turn, and play offers only
standing foes. `battle::played` says whether a move is one the engine plays, so a menu can leave out the rest.

**The explainer's checks** (`~/pt-explainer/out/doubles.txt`): (c) the retarget draw, `confirmed` with one foe
standing (the replay's 4 retargets); (e) the per-target order, `confirmed` for Growl and Leer; (f) the AI's draws, `confirmed`; (g) the ally
rule, `confirmed` for these moves; (a) positions, (b) send-outs with a fainted member, (d) the 3/4 damage and the
trainer's replacements in (h) (trainer 368 has none) are not run; the player's are, above.

## Multi battles

Command 672 (Jubilife's script 4) starts a battle of type 0x4B: the player and a partner trainer against two
trainers. The explainer read it (`~/pt-explainer/out/multi-battle.txt`, `likely`); `battle_doubles.py --multi` saves
`multi-trainer-interp.dst` from command 672 with partner 613 against trainers 414 and 415 (one Pokémon each), the
player's party of two. Its `multi-` cases record 28 battles (with the 10 multi-real and multi-jubilife cases): `plain` (Tackle and Growl or Leer each side, 300 HP, 5
turns), `win` (both foes at 14 HP), `partner` (the partner at 9 HP against foes of Attack 60), `replace` (battler 0
at 9 HP: the second member comes in, by touch on the party screen) and `lose` (the second member at 0 HP). Each
record holds the player's money at the start and after the battle.

- **The battlers.** Battler 0 is the player's, 1 foe 1's, 2 the partner's and 3 foe 2's. Each has its own party and
  trainer record. `confirmed`: the recorded battlers.
- **The AI.** Battlers 1, 2 and 3 each choose with the double battle's AI (Double battles: the AI), each with its
  own trainer's flags (trainer record +0xC: 0x1 for 414 and 415, 0x7 for 613) with 0x80 ORed in. The partner aims at
  the foes as an enemy battler aims at the player's side. The choices come in the order 1, 2, 3, after the player's
  for battler 0. `confirmed`: 63 recorded turns replay with choices and generator the same.
- **Experience.** Only battler 0 gains, and it does not share with the standing partner: a foe's experience goes to
  battler 0 whole. `confirmed`: the `win` cases' level-ups replay. The partner's own experience is not read.
- **A faint.** A fallen partner or foe is not replaced (each has one Pokémon); the battle goes on. When battler 0
  falls with a member left, the turn ends as usual and the game waits for the player's pick, without the double
  battle's two extra sorts; the member comes in as battler 0. `confirmed`: the `partner` and `replace` cases.
- **The end.** The battle is lost as soon as battler 0 is down with no member left, the partner standing or not:
  the game draws nothing more that turn, and the loss costs money as any loss (48 here). It is won when both foes are
  down, and a win pays foe 1's prize and foe 2's (880 here). `confirmed`: the `lose`, `replace` and `win` cases'
  money and draws.

**A fallen ally.** Flag 7's strongest-move step still counts the moves of the AI battler's fallen ally: with the
ally down and its Tackle stronger, foe 1's Tackle gets no bonus draw (`multi-win1`, turn 2). `confirmed` by that
turn; the engine keeps the fallen ally's battler for the estimate.

**The engine.** `BattleState::multi` with `partnerFlags` and `secondFlags`; `battle::step` asks the AI for battler
2 and leaves the input's second choice unread, and `Turn::partner` holds the partner's choice.
`sim::wild::beginTrainer` with a partner and a second enemy begins one (`State::partner` and `secondTrainer` keep the
trainers): the party's first member able to fight as battler 0, the rest its reserves; `chooseDouble` plays it, a
win pays both prizes and a loss comes with battler 0's side out. `battle_doubles_test` replays the 28 records:
**147 of 147 turns the same**, prizes included; 3 replacements the records do not hold are not compared.

## A scripted wild battle

Command 701 (`701 species level`, two 2-byte operands; 13 uses in the ROM with species 377-493 and levels 1-80, from
`tools/re/survey_script_commands.py`) starts a battle with one wild Pokémon, such as the Drifloon at the Valley
Windworks. `tools/harness/battle_scripted.py` rewrites the test-bed script after its 73 to `701 425 15` with the
field generator pinned to 0x12345678, and logs the field generator's writes until the battle's generator is seeded:

- The wild Pokémon takes 16 field draws, as an encounter's does after its slot draw: the nature draw (0x02241B23),
  personality halves (0x02074057, 0x0207405D) until the personality's nature is the drawn one (6 tries here), the two
  IV words (0x02073F4D, 0x02073F8F) and one more (0x02077F1F). Personality 0x768710E8 and IVs 0x1211185A, as
  `battle::wildPokemon` builds from the same seed. `confirmed`.
- The battle's generator is seeded from 0x0223C323 and then draws 4 times (0x022542D7), as an encounter's battle.
  `confirmed`.

The explainer's reading (`~/pt-explainer/out/command-701.txt`, `likely`, not run beyond the draws above): each
operand may be a variable; the battle is type 0, so the player may run and catch, and critical hits draw; the place
and terrain come from the map and the tile as for an encounter; the build reads party slot 0 as the lead even when it
has fainted, and a Synchronize, Cute Charm or Compound Eyes lead changes the draws; the last draw (0x02077F1F) is the
held item's. The result goes to the script's slot 0x17, which command 236 turns into 0x800C: 0 for a loss, 1 for
anything else. A loss neither heals nor whites out; the script runs 235 itself.

`sim::wild::beginScripted` begins one: the Pokémon from `battle::wildPokemon`, against the party's first member able
to fight, with the place and terrain of the zone and tile, and the step counter kept. It refuses a slot-0 lead of
those three abilities. The held item is not kept, as in an encounter.

## The AI's ability guess

Flag 0's script loads the target's ability with AI command 41 (`~/pt-explainer/out/ability-guess.txt`, `likely`). A
load reads the AI's own battler, a battler whose ability the AI has seen (AI memory +0x390 plus the battler), and
Shadow Tag, Magnet Pull and Arena Trap without a draw. Otherwise, when the species has two abilities, it draws once
(return address 0x02220F49): an odd value gives the first ability, an even one the second. The drawn ability is not
remembered, so every load draws again. What writes the memory is not known; the engine takes it as empty.

For one move against one target, flag 0 loads:

| Move | Loads | Tests after the load |
|---|---|---|
| a damaging move with damage, the AI's own ability not Mold Breaker | 1 | Volt Absorb, Motor Drive, Water Absorb, Flash Fire, Wonder Guard, Levitate |
| every move | 1 | Soundproof |
| Attack down (effect 18), the target's Attack stage not at its lowest | 2 | Hyper Cutter; Clear Body, White Smoke |
| Poison Gas (effect 66), the target neither Poison nor Steel | 2 | Immunity, Magic Guard, Poison Heal, Leaf Guard; Hydration |

Absorb (effect 3), Focus Energy (47) and Fake Out (158) load as plain damage or a status move does: the first two rows
only (Focus Energy, Poison Gas and Fake Out; the explainer's reading, and the multi cases replay with it).

All of them come before the chance draws. `confirmed` by count: in the multi battle, the partner (flags 0x7) draws 2
per target for Tackle and 3 for Growl against Stunky and Glameow, which have two abilities each, and the 30 turns
replay with these draws. The engine refuses a guess for any other effect, a damaging move without effect, and a load
whose tests either of the two abilities meets, since it reads the true ability after the draw.

## Not known

- What each trainer flag scores beyond this battle's situations, flag 30, and what a flee (flags 29 and 31) does
  to the turn.
- The field that says the enemy will switch.
- How the battle generator is seeded at the start of a battle.
- The AI's ability guess for effects other than plain damage, Absorb, Attack down, Focus Energy, Poison Gas and Fake
  Out, and what fills the AI's memory of a shown ability.
- Doubles: the AI's choice when Ralts was at level 1 (a scratch case): it took Leer over Tackle where the table's
  scores tie and the tie-break drew for Tackle; what scored it is not known.
- The switch-out test's steps 2, 3, 4 and 6 (not run), and a trainer's switch out at equal speeds.
- The next-Pokémon estimate with weather, screens, the abilities that change it, and held items.
- The "will you switch?" question when the trainer's next Pokémon comes in: the explainer reads it as coming only in
  the Shift style (bit 6 of the options word clear), and `battle-jit.dst` gave none (`guess`; its options not read).
- The prize's level for a party of more than one: the explainer reads the trainer data's last member (`guess`). An
  item held by the player's Pokémon that doubles it (hold effect 0x3A), a second doubling in double battles, and
  money stopping at 999,999, as the engine does (`guess`).
- The white-out's field script: for respawn id 1 the game runs 0x7E4 (`confirmed`: from `whiteout-home.dst`, its 26
  commands match ours in order, `tools/harness/script_home.py`), and for id 2 the nurse's 0x7E5 (`confirmed`,
  `tools/harness/script_center.py`). That every id other than 1 runs 0x7E5 is the explainer's reading (`likely`):
  ids 3-20 are not run.
