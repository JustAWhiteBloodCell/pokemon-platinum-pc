# Battles

How a battle runs: the generators, the battlers in memory, a move's draws, damage, turn order, and each status and
move effect measured here. ROM, emulator, clock and the two start states: [States](#states).

## Coverage

Counted 2027-01-02 with `PT_RANK_MOVES=1 battle_turn_test`, which also lists each refused move by the trainers it
holds up.

| Count | Of | Measure | Source |
|---|---|---|---|
| 920 | the 927 trainers | uses only played moves | `battle_turn_test` |
| 890 | single battles | nothing refused up front (moves, held items, abilities) | `battle_turn_test` |
| 146 | the 146 hold effects the ROM's items have | the engine plays what the item does in a battle, or it does nothing there (battle-moves.md, Items that act in a turn) | `battle_turn_test` |
| 896 | the 927 trainers | nothing refused up front, with the trainer's items and its AI under its flags too | `pt_story`'s last lines |
| 519 | the 530 trainers the story meets | the same | `pt_story` |
| 114 | the story's 124 places | no trainer, wild Pokémon or script command its zones reach that play does not play, and every trainer a variable may name, as Dawn's beside the player is (story-order.md); last counted 2027-01-02 (110 the day before, 108 on 2026-12-23); the 10 left come after the League | `pt_story` |
| 105 | the story's 124 places | as for 114, without the refusals met only in the zones' scripts; last moved 2026-12-14 (66af9df5), when the first measure was 99, so it is older than the 114 | `pt_story` |

The AI is counted against a plain target (story-order.md), and a partner's or companion's ability guess, whose targets
are foes with two abilities, for each of its moves.

**How `pt_story` walks a place**

| Step | What it does |
|---|---|
| Scripts | walks each zone's script file from every entry through every jump and call |
| Named scripts | walks the scripts its people, signs, triggers and level scripts name |
| Other files | walks each script of another file a reached 20 calls by number, from its entry |
| Signs never read | skips a sign with no tile beside it on the grid that is neither blocked (permission bit 15) nor barred (behaviour 0xFF): five, zone 45's sign naming the missing script 45 among them (events.md, Script numbers); `likely` |
| Commands with no meaning | counts a command with no meaning in play's table, except 515 and 163, which play's answers leave unreached (game-scripts.md, The link desks with no link) |
| Empty inputs | counts a command whose handler needs an input play leaves empty (371, 522, 596 and 805) |
| Map block kinds | counts a command giving the map block a kind the field does not make (369, 371, 372 and 754: kinds 2, 3, 4 and 9) |
| Not followed | does not follow a script called by a variable, nor test a command's operands |

**Refusals by the battle's kind.** A move or an ability is refused in the battles play measures it in only (`Battles`
in `effects_internal.h`; Assurance in singles). `pt_story` takes a trainer of battle kind 2, or in a multi
battle, as a double battle, and a place's wild Pokémon as a double battle where the companion walks.

**Records.** Singles, trainers' bag items among them, double battles and multi battles with the foes' replacements
replay the harness's records turn by turn (battle-doubles.md, Multi battles).

**Rules not measured.** What is refused up front is not all: a turn is also refused when a rule it meets is not
measured. `battle_play_on_test` plays the 26 trainer battles on the story's required path with two parties and 50
seeds each, by the best move each turn (`PT_PLAY_ON_SEEDS=50`, 2026-12-24). The test lists each rule passed over by
how often it is met.

| Rules | Battles that reach their end |
|---|---|
| the measured rules alone (`PT_PLAY_ON_STRICT=1`) | 2369 of the 2600 |
| play, with the engine's own fallbacks ([battle-engine.md](../design/battle-engine.md), Playing on) | all 2600 |

Two of these in a double battle are seen by the player (from the engine's code, not run): Healing Wish spends its PP
and does nothing, and a move Snatch should take is lost, its PP spent and nobody given its effect. No trainer of
battle kind 2 has either move ([battle-moves-4.md](battle-moves-4.md)).

## States

ROM `CPUE` rev 0, DeSmuME `b549f71b`, JIT unless said, clock 2026-01-01 12:00:00. Two single battles, both reached
from boot by scripts:

| State | Battle | Made by |
|---|---|---|
| `battle-jit.dst` | The first trainer battle (one Pokémon a side) | `tools/harness/make_states.py` |
| `wild-jit.dst` | A wild battle, level 3, from `grass-jit.dst` with field seed 0x3DA95CD2 pinned for the second step ([encounters.md](encounters.md)) | `tools/harness/battle_force.py wild-state` |

Every address below was seen in both, unless said. They are likely in memory the battle allocates; that they stay
the same in other battles (doubles, other places, after other battles) is a `guess`. Code:
`tools/harness/battle_force.py`.

The move effects' sections are in [battle-moves.md](battle-moves.md), and double and multi battles in
[battle-doubles.md](battle-doubles.md). The states, addresses and terms below hold there too.

## The battle's generator

A second LCG at **0x022C1DE0**, the same formula as the field's ([rng.md](rng.md)). Its seeding is not known. To pin
a battle, write both generators.

`confirmed` (wild battle):

| Observation | Result |
|---|---|
| The first 160 frames of a turn | advanced it by 7 LCG steps |
| The field's LCG during the turn | did not move |
| This word written at the start of the battle | the enemy's move changed from seed to seed (10 seeds: 7 chose slot 0, 3 slot 1) |
| The field's LCG written instead | the enemy's move never changed |

**The field's generator across a battle.**

1. The battle's setup keeps the field generator's state (battle context +0x2434) after the encounter, before the
   intro.
2. The battle's teardown, its only exit, writes it back.

So after any battle the field generator is where it was as the battle began, and the draws made on it in between are
lost:

| Draws lost | When | Routine |
|---|---|---|
| two | the intro | animation timers, `guess` |
| Pokérus's infection roll | the end | LR 0x020776BF |
| Pokérus's spread roll | the end | LR 0x0207783D |

`likely` for the routines (`~/pt-explainer/out/battle-field-rng-save.txt`). `confirmed` by `battle_field_rng.py`, a
watch on the field generator's word (0x021BFB14) from 5 frames before the first choice:

- no writes in the turns (0 in 4260 and 5040 frames);
- at the end the two rolls, then one frame later the seed routine (pc 0x0201D2DE) writes the state of 2 steps before
  the first roll;
- the same value in three won wild battles of different lengths and seeds, a run and a loss, and in three catches
  (Catching, below).

The engine draws nothing on the field generator in a battle, so it matches; Pokérus is not played (O239).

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
| 0x6C | 4 | Status, bits below | |
| 0x70 | 4 | Condition, bits below | |
| 0x80 | 4 | Move effects, bits below | |
| 0x8C | 4 | Counters, bits below | |

Bits of the four words. Other bits of the status, condition and move-effect words are not read.

| Word | Bits | Meaning | Confidence |
|---|---|---|---|
| Status +0x6C | 0-2 | the sleep counter (Sleep) | `confirmed` |
| Status +0x6C | 0x08 | poisoned (Burn and poison) | `confirmed` |
| Status +0x6C | 0x10 | burned (Burn and poison) | `confirmed` |
| Status +0x6C | 0x40 | paralysed (Paralysis) | `confirmed` |
| Condition +0x70 | 0-2 | the confusion counter (Confusion) | `confirmed` |
| Condition +0x70 | 8-9 | Bide's counter (battle-moves-3.md, Bide) | `confirmed` |
| Condition +0x70 | 0x1000 | Bide's lock (battle-moves-3.md, Bide) | `confirmed` |
| Condition +0x70 | 13-15 | the hold's counter (battle-moves-3.md, Wrap and Bind) | `confirmed` |
| Condition +0x70 | 0x40000000 | set by Defense Curl (effect 156); its use: Rollout's doubling, `guess` | `confirmed` that Defense Curl sets it (stat-defense-curl cases) |
| Move effects +0x80 | 0x2000 | Imprison's user (battle-moves.md, Imprison) | `confirmed` (imprison cases) |
| Move effects +0x80 | 0x40000000 | the mark every Imprison leaves on its foes (battle-moves.md, Imprison) | `confirmed` (imprison cases) |
| Move effects +0x80 | 0x08000000 | Magnet Rise's (battle-moves.md, Magnet Rise) | `confirmed` (rise cases) |
| Move effects +0x80 | 0x10000 | Mud Sport's user (battle-moves.md, Mud Sport) | `confirmed` (mud cases) |
| Counters +0x8C | 13-15 | Magnet Rise's turns (battle-moves.md, Magnet Rise) | `confirmed` (rise cases) |
| Counters +0x8C | 10-12 | hold a counter of 1 or 2 in every case; not read | |

## The turn's chosen actions

| Address | Size | Field | Confidence |
|---|---|---|---|
| 0x022C5AC8 + 2 × *i* | 2 | Move id battler *i* will use | `likely` (a copy: writing it alone changes nothing) |
| 0x022C5AD0 + 2 × *i* | 2 | Move slot (0-3) battler *i* will use; the battle acts on this one | `confirmed` |

**When they are written** (interpreter, write watch, wild battle):

| Pair | Written |
|---|---|
| The enemy's | once a turn, by the AI, when the player's menu opens (about 180 frames before the move is picked); nothing writes it again before the turn plays |
| The player's | 5 frames into the press that picks the move |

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

Other draws in a turn; what they do is not known:

| Returns to | When |
|---|---|
| 0x0224C6D5 | four, before any move |
| 0x022535C7 | only when speeds tie |
| 0x0225B88F | before and between moves, with no effect seen on damage or order |

0x02260E1B and the trainer's draws belong to the enemy's choice ([below](#the-enemys-choice)).

**Method for everything below.**

- Interpreter; exec hooks at those return addresses set `r0`.
- Battler fields written before the turn: level, attack or special attack, defence or special defence, both sides'
  types, the move in slot 0, HP 999 so nobody faints.
- The enemy forced with `force_enemy`.
- Move data (power, type, class, accuracy, priority) read from the ROM's move records ([moves.md](moves.md)); type
  factors from the type table in RAM at 0x0226ECD4.

## Damage

    base   = floor(floor(floor(2 * level / 5) + 2) * power * A / D / 50) + 2
    crit   : base * 2
    random : floor(x * R / 100), R = 100 - (random draw mod 16)
    same type as the attacker : floor(x * 15 / 10)
    type   : for each row of the type table, in table order, whose attacking type is the move's and whose defending type
             is one of the defender's (each type once): floor(x * factor / 10)
    at least 1, unless a factor was 0

| Move class | A | D |
|---|---|---|
| 0, physical | attack, battler +0x02 | defence, +0x04 |
| 1, special | special attack, +0x08 | special defence, +0x0A |

`confirmed`:

| Trials | Result |
|---|---|
| 100 with random level (1-100), A and D (5-400), move (every plain-damage move of the ROM: effect 0, power and accuracy above 0), attacker and defender types, random draw 0-15 and critical hit or not | 100 of 100 equal the formula, one of them (588 damage) after a longer wait for the HP to drain |
| 6 chosen where same type before or after the type factor gives different results | all 6 equal same type first |

Two details each decided by those trials:

- The type factors apply one table row at a time, rounding down each time (a 0.5 then a 2 gives 10 where 1.0 at once
  gives 11).
- A resisted hit that rounds to 0 still does 1.

Dividing by D and then by 50, or the other way, cannot differ with rounding down at both, so the formula does not say
which the game does.

### Critical hits

| Draw at 0x0225AF91 forced to | Damage |
|---|---|
| 0 | doubled before the random factor |
| 1 | not doubled |
| 65535 | not doubled |
| every multiple of 4096 tried | doubled |

`confirmed` for those values. That a critical hit is "value mod 16 = 0" at stage 0 is `likely`; where the stage is
kept and how it changes the test is not known.

### Random factor

| Forced value | Factor | Confidence |
|---|---|---|
| 0-15 | 100 - value percent | `confirmed`, in the 100 trials |
| 65535 | 85 % | `confirmed` |

So the value is taken mod 16: `likely`, 65535 is the one value above 15 tried.

## Stages

Attack, defence, special attack and special defence stages (battler +0x19, +0x1A, +0x1C, +0x1D; 6 neutral) scale the
stat before the damage formula, rounding down. Stage *s* multiplies the stat by:

    below 6: 10/(40 - 5*s)
    above 6: (10 + 5*(s - 6))/10

That is 10/40, 10/35, ... 10/15, 10/10, 15/10, ... 40/10.

`confirmed`: interpreter, the player's move 33 (physical, power 35) and 52 (special, power 40), level 50, stat 137
against 91, random factor and accuracy forced, every stage 0-12 of each of the four: 52 of 52 damages equal the rule
(a scratch script, not kept). So +0x1C and +0x1D are the special stages (`confirmed` by the same runs).

**With a critical hit**, the attacker's stage counts only when it is above 6 and the defender's only when it is below
6. `confirmed` for the physical stages, 14 of 14; the special ones are not tried (the engine treats them alike,
`likely`).

| Stage | Damage |
|---|---|
| attack 0, 3, 5, 6 | 50 (twice the neutral 25) |
| attack 7, 9, 12 | 72, 118, 188 |
| defence 0, 3, 5 | 194, 120, 74 |
| defence 6, 7, 9, 12 | 50 |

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

| Case | What happens |
|---|---|
| A move on the user | no accuracy draw (its accuracy is 0) |
| A move on the target | the accuracy draw (Accuracy and evasion) |
| At the limit (12 up, 0 down) | nothing changes, and the PP is still used |
| After the move, the stage changed or at its limit | the 0x0225B88F pass draws 4 values, as after a damaging hit |
| After the move, the accuracy draw missed | the pass draws 2 |
| Keen Eye (ability 51) on the target | keeps the target's accuracy: Sand Attack at the wild Starly lands, changes nothing, and draws the same |
| Hyper Cutter (52) on the target, for its attack; Clear Body (29) and White Smoke (73), for each stage | the same: kept, with the draws of a stage that falls, and no draw of its own. The other target's stage falls. A line names the ability (below) |
| Speed stages | count in the turn order (Turn order) |

`confirmed` by `tools/harness/battle_turns.py`'s `stat-` cases (Stat-stage cases in The engine's turn), every turn's
battlers and generator the engine's:

- the player uses one such move every turn for eight turns from neutral, past the limit for most, against the wild
  Starly (effects and moves below);
- the Starly with Swords Dance, Sand Attack and Withdraw beside Tackle, ten turns.

| Effect | 10 | 11 | 13 | 16 | 19 | 20 | 23 | 24 | 50 | 51 | 52 | 54 | 58 | 59 | 60 | 156 | 53 | 62 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Move | 96 | 110 | 74 | 104 | 39 | 81 | 28 | 230 | 14 | 334 | 97 | 133 | 204 | 103 | 184 | 111 | 417 | 319 |

The ROM's moves use these stat-stage effects and no other, as 1585bb65 listed them when it added this section (before
211 and 205 joined the table): 10, 11, 13, 16, 18-20, 23, 24, 50-54, 58-60, 62 and 156. The explainer reads the
numbers between them as other scripts (`likely`), and the engine plays none of those. The `stat-` cases use all of
them but 18 (Growl, move 45). Growl is in other cases: the lastclass cases, the trainer's and the player's (The last
move's class), and the calm cases, the trainer's (Calm Mind).

**Hyper Cutter, Clear Body and White Smoke**, `confirmed` by the kept- cases (interpreter, 2026-12-26):

| Cases | What they play | Turns the same |
|---|---|---|
| `battle_doubles.py` | Growl beside Leer at two battlers, one a holder, each of the four in turn, by the trainers and by the player | 16 cases, 64 of 64. Hyper Cutter keeping each stage: 32; White Smoke or Clear Body keeping only attack: 48 each |
| `battle_turns.py` | the trainer's Leer, Growl, Rock Tomb and Aurora Beam at the player's holder | 12 cases, 60 of 60 |

The line, an entry of bank 368 (`PT_DOUBLES_LINES`), stands where the fallen stage's would: for Hyper Cutter 704 at a
holder of the player's and 706 at a trainer's, for the other two 669 and 671. A chance drop's is not looked at. Our screen
shows none of them. Not measured: a user with Mold Breaker, and Tickle or Memento at a holder.

### Calm Mind

Effect 211. Each of its two stages rises on its own.

| Case | Result |
|---|---|
| One stage at 12 | the other still rises, and the pass after draws 4 |
| Both at 12 | the move fails: the pass after draws 2, as after a miss |
| Failed, in a double battle | no pass after it, only the one at the end |
| Trainer's scoring, flag 0, special attack at 12 | takes 10 off |
| Trainer's scoring, flag 0, only the special defence at 12 | takes 8 off |

The scoring is the explainer's reading; Simple, which it reads apart, and flag 3 are refused. `confirmed`:

- `battle_turns.py`'s calm cases: the player's Calm Mind for eight turns from stage 6, with special defence at 12 and
  with both at 12; the trainer's Pokémon (flags 0x23) with Tackle beside Calm Mind, from stage 6 and with special
  attack at 12 (where it never chose Calm Mind); and beside Growl with its special defence at 12 and the player's
  attack at stage 0 (Growl 90, Calm Mind 92: 8 cases, 48 of 48 turns; with 10 off, 7 of the first 24 differ). In all
  27 cases, 192 of 192 turns the same; with 4 draws after a failed Calm Mind, every case differs from the first turn
  with both at 12.
- `battle_doubles.py`'s calm cases, battler 2's Calm Mind past the limit and both foes with Tackle beside it: 6 cases,
  60 of 60 turns the same; with the pass after a failed one, every case differs from turn 7.

### Dragon Dance

Effect 212: Calm Mind with Attack and Speed in place of the two special stats, in that order. The turn's order is
fixed before the raise.

| Case | Result |
|---|---|
| One stage at 12 | the other still rises |
| Both at 12 | the move fails |
| Trainer's scoring, flag 0, Attack at 12 | takes 10 off |
| Trainer's scoring, flag 0, only Speed at 12 | takes 8 off |

The scoring is the explainer's reading (`likely`), which also has flag 0 take 10 off under Trick Room, not played;
Simple and flag 3 are refused as for Calm Mind. `confirmed`: `battle_turns.py`'s dance cases, the player's Dragon
Dance for eight turns from stage 6, with Attack, Speed or both at 12, and the trainer's Pokémon (flags 0x03) with
Tackle beside Dragon Dance, from stage 6 and with Attack or Speed at 12, and beside Growl with its Speed at 12 and the
player's Attack at stage 0: 34 cases, 240 of 240 turns the same; with Speed raised first, 197 of 205.

**Flag 2 with Dragon Dance** (`~/pt-explainer/out/refusals-batch1.txt` §1, block 0x19C2):

1. With the target moving first (the order test, operand 1): a draw at 128 for +1.
2. Else, above half its own HP: nothing.
3. Else: a draw at 70 for -1.

`confirmed`: `battle_turns.py`'s dance2 cases, Dragon Dance beside Tackle under flags 0x07, by the order, at 100% or
40% of its HP: 30 cases, 90 of 90 turns the same; without flag 2's block, 15 of 40.

## Accuracy and evasion

A hit when the accuracy draw mod 100 is below

    floor(accuracy x ratio / 100), capped at 100

where the ratio depends on the attacker's accuracy stage minus the defender's evasion stage, plus 6 (battler +0x1E
and +0x1F, 6 neutral). Binary search for the edge of the draw value, move 21 (accuracy 75) and move 33 (95):

| Stage (acc - eva + 6) | Tried as | Hits for | Ratio |
|---|---|---|---|
| 0 | acc 0; eva 12 | 0-23 | 33 |
| 3 | acc 3 | 0-36 | 50 |
| 4 | acc 4; eva 8 | 0-44 | 60 |
| 5 | acc 5; eva 7 | 0-55 | 75 |
| 6 | neutral; acc 7 with eva 7 | 0-74 (move 33: 0-94) | 100 |
| 7 | acc 7 | 0-98 | 133 |
| 8, 12 | acc 8, 12; eva 0 | 0-99 | 166 or more: capped |

`confirmed` for the stages tried. Accuracy stage at +0x1E and evasion at +0x1F: `confirmed` by these runs. The draw
is taken mod 100 (`confirmed`: value + 100 and value + 65500 gave the same result as the value).

**Stages the table does not try.** The engine's ratios:

| Stage | Engine's ratio | Confidence |
|---|---|---|
| 1 | 36 | `guess` (not seen) |
| 2 | 43 | came up in two turns of the stat-stage cases (Stat-stage moves), all the same as the game's, `likely` |
| 9 | 200 | as stage 2 |
| 10 | 233 | as stage 2 |
| 11 | 266 | as stage 2 |
| 12 | 300 | |

**Past the table.** The combined stage is held within 0 to 12: below 0 it reads as 0. `confirmed`:
`battle_turns.py`'s accfloor cases, the player's Tackle at accuracy -6 against the wild Starly at evasion +6, a
combined -6: 8 cases, 48 of 48 turns the same, 15 hits (the 31 of 100 that ratio 33 gives Tackle's 95); and 6
jumpkick turns at a combined -1. With a miss every time below 0, 6 of 13. Above 12 is `likely` held the same: the
ratio is capped there anyway.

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

`confirmed`: higher priority first, then higher speed.

**Ties.** Equal speed calls 0x022535C7, which draws, at every sort of the battlers by speed.

| Fact | Evidence |
|---|---|
| 10 seeds split 5 and 5 | |
| With every call forced to the same value, even values put the player (battler 0) first and odd the enemy | 0, 2, 4, 32768, 65534 against 1, 3, 5, 32767, 65535, `confirmed` |
| The call that decides is the one after the choice, before the turn's four opening draws | forcing it alone to even and every other call to odd puts the player first, and the other way round the enemy; forcing only the call before the first move does not change the order (`confirmed`, both ways, one state with both speeds set to 30) |

In a single battle of two equal speeds the calls come in this order (`confirmed` in that state and in three natural
ties of `battle_walk.py`, below):

1. As the battle starts: one before its ability pass, and one after.
2. In a turn: one after the choice, and one before each move.
3. At the turn's end: two before the closing pair, and one after it.

**A tie with moves of different priority.** The call after the choice does not draw and the higher priority goes
first; the later sorts, by speed alone, still draw. `confirmed`: the quick-tie cases, both speeds at 30 and the
player's Quick Attack against Tackle or Growl, 32 turns, order, damage and generator the game's.

**Speed stages** count: the order compares each speed scaled by its stage (Stages), and a tie is between the scaled
speeds. `confirmed` by the stat-stage cases with Agility, String Shot and Scary Face: speed stage pairs from (0, 6) to
(12, 6) and (6, 12), every order the game's.

### Quick Attack

Effect 103: Quick Attack, and seven other move records of the ROM, priority +1. It plays as plain damage, its
priority from the move record (Turn order). Under flags 0, 1 and 5 the AI scores it as a damaging move.

`confirmed` by `battle_turns.py`'s quick cases (128 turns the same): the slower player's Quick Attack, the slower wild
Starly's beside Tackle (21 times chosen), and the trainer's Pokémon's beside Tackle (flags 0x23, 10 times chosen by
the AI, every choice the game's).

## PP

A move used loses 1 PP (battler +0x2C + slot), the other slots none: `confirmed` in every turn above, both sides.
Running out of PP, and PP-draining effects, are not tried.

## Paralysis

**The chance.** A move of effect 6 (ten move records, Thunder Shock's chance 10):

1. Deals damage as plain damage.
2. After a hit, draws once from 0x022538B3, before the after-move draws (A move's draws).
3. The target is paralysed when the draw mod 100 is below the record's chance, it stands and it has no status.
   Paralysis sets 0x40 in the battler's status word (+0x6C).

A target already paralysed, or knocked out by the hit, still takes the draw. `confirmed`: Thunder Shock probes (the
player's, against the wild Starly, three seeds) set +0x6C to 0x40 on the turn the draw was 2 mod 100 and on no turn
with 13 or more; and the cases below.

| Rule | Confidence and evidence |
|---|---|
| **Full paralysis.** Before a paralysed battler's move, a draw from 0x0224EC8F: mod 4 equal to 0 stops it | `confirmed` by the cases below |
| A stopped battler uses no PP, and its move is followed by one pass, as a miss (A move's draws) | `confirmed` by the cases below; the first probe's stop kept Growl's PP at 38 |
| A battler paralysed earlier in the same turn draws too | `confirmed` by the cases below |
| **Speed.** The turn order compares a paralysed battler's speed, after its stage, divided by 4 (rounded down), in a single battle's order and in every sort of a double battle | `confirmed`: a Starly at speed 20 against the player's 9, and the player at 20 against the Starly's 8, move second once paralysed |
| **Synchronize.** A target with ability 28 that the chance paralyses paralyses the move's user too, when the user has no status | `confirmed`: in the doubles cases Ralts' Synchronize paralysed the Turtwig that hit it, six times of six |
| **After the battle.** The status stays on the party member (`sim::wild` writes it back with the HP and PP), and command 334's heal clears it (game-scripts.md: status to 0) | |

**Cases.** Every turn the same.

| Script | Cases | Turns | What | Seen |
|---|---|---|---|---|
| `battle_turns.py` para | 18 | 180 | the player's Thunder Shock on a faster Starly; a faster player against a Starly with Thunder Shock beside Tackle; the trainer's Pokémon with Thunder Shock beside Tackle (flags 0x23) | 8 paralysed, 9 stops |
| `battle_doubles.py` para | 18 | 138 | both player battlers with Thunder Shock; both foes with it beside Tackle under flag 7 (Flag 7 and resisted moves, below); both player battlers with it against foes at 8 HP, so the shocks knock them out (para-ko) | 7 paralysed (Ralts each time in the para-player cases, and the Turtwig that hit it by Synchronize), 17 stops |

Without the draw after a knock-out, 6 of para-ko's 18 turns differ. No foe's Thunder Shock paralysed a player battler
in the doubles cases.

**Not measured, refused by the engine:**

- other status bits (sleep, poison, burn, freeze);
- Quick Feet (95);
- effect 6 on a target its type cannot touch.

Shield Dust and Serene Grace: Abilities at an added chance (Abilities). Limber and Leaf Guard, and Synchronize at a
user with one of them: What keeps a status off.

## Infatuation

`likely`, from the explainer; the cure by Oblivious gained later, a Mental Herb and bag items is not played:

| Rule |
|---|
| Condition bits 16-19 (battler +0x70, 0xF0000) are a set of holders: bit 16 + n means infatuated with the battler in slot n |
| Cute Charm and Attract (battle-moves.md) set it |
| Before its move, after the paralysis check and before Bide's, an infatuated battler makes one draw |
| With the draw's low bit clear the move is stopped, with no PP spent, and Bide ends as at full paralysis |
| With the low bit set the move goes ahead |
| A battler stopped before that (asleep, frozen, flinched, hurting itself in confusion, fully paralysed) makes no infatuation draw |
| The bit of slot n is cleared from everyone when the battler in slot n faints or anything comes into that slot |
| An infatuated battler's own bits go as it leaves, and Baton Pass does not pass them |
| No turn counter |

| Claim | Confidence | Evidence |
|---|---|---|
| The draw | `confirmed` | the charm cases (Abilities, Cute Charm), where the infatuated battler's moves stop on an even draw. With odd draws stopping, 95 of 110; with no stop, 106 of 121 |
| The clearing at a faint | `confirmed` | `battle_turns.py`'s love cases, the player infatuated with a trainer's lead at 1 HP that falls to its Tackle, then its copy sent in: 7 cases, 35 of 35 turns the same; with the bit not cleared, 3 of 10 |
| The clearing at a switch | `likely` (above) | not run in the harness (a switch beside a condition is refused) |

The trainer AI under flag 2 reads infatuation for Attract, Wrap, Mean Look, Counter, Mirror Coat, Metal Burst, Focus
Punch, Revenge, Protect and Feint (`likely`, from the explainer). The engine refuses these under flag 2 when either
battler is infatuated, and scores any other move as without it.

## Confusion

**Confusing.**

| Move | Rule |
|---|---|
| Supersonic (48, effect 49) | draws for accuracy as any move |
| Supersonic, landing on a target not confused | one draw from 0x02242C91 sets bits 0-2 of the target's condition word (+0x70) to the draw mod 4 plus 2, so 2-5; the two pairs of a hit follow |
| Supersonic, on a target already confused | lands without effect; the one pair of a miss follows |
| Confusion (93, effect 76) | deals damage as plain damage; after a hit draws from 0x022538B3, the paralysis chance's draw (Paralysis): below the record's chance (10) mod 100, the length draw follows |

`confirmed` by the cases below. The explainer reads the chance's draw as made before every blocker, and a
knocked-out or confused target as getting no length draw (`likely`: no case knocked a target out with Confusion).

**Each move while confused.**

1. Before a confused battler's move the counter falls by 1, with no draw.
2. At 0 the battler snaps out and moves.
3. Otherwise one draw from 0x0224EBC5: odd, it moves; even, it hurts itself instead.

So a length of c gives c-1 coin draws. A self-hit:

- one random factor draw from 0x0225AEC3;
- damage as a physical move of power 40 with its own attack against its own defence (stages counted);
- no critical draw, no type or same-type bonus;
- then the one pair of a miss; no PP is used.

`confirmed` by the cases below: every self-hit's HP and every turn's draws the same. The explainer reads the same
(status-confusion answer, `likely` on its own).

**After the battle, a switch or a faint** the engine drops the counter: a party entry has no condition word, and a
battler sent in or fainted starts with none (`guess` for a faint and a send-in: no case shows them; a switch while
confused is refused, below).

**The trainer's AI.** Under flag 0 Supersonic on a target already confused scores -5 (explainer, `likely`; the trainer
cases below have flags 0x23 and match). Effect 76 has no scoring of its own: it scores as a damaging move.

**Cases.**

| Script | What | Cases | Turns the same | Confused | Self-hits |
|---|---|---|---|---|---|
| `battle_turns.py` conf | the player's Supersonic and Confusion against the wild Starly with Tackle in both slots; the Starly's Supersonic beside Tackle against the player; the trainer's | 24 | 240 of 240 | 51 | 57 |
| `battle_doubles.py` conf | Confusion for both player battlers, and for both foes beside Tackle | 12 | 120 of 120 | 18 | 17 |

With Tackle in both of the Starly's slots the game takes the PP from the first, in a single battle as in a double one
(Double battles).

**A self-hit that knocks the battler out** faints it as any hit would. In a single battle the turn then ends as after
a faint; if it moved first, the other battler's move goes at no target: its PP is spent and it makes no draw.
`confirmed`: `battle_turns.py`'s confko cases, a wild Starly and a trainer's first Pokémon confused at 3 HP against the
player's Growl, the trainer's with a copy sent in after it: 19 cases, 55 of 55 turns the same in format 2 (the
trainer's at level 2, so the player did not rise), and in format 3, with the player's Turtwig rising a level as the
trainer's faints, 55 of 55 again. With a draw in place of the other's move, 23 of 29.

**Confusion beside a status** (the explainer's reading):

| Status | Before its move |
|---|---|
| Asleep | the battler neither draws for its confusion nor counts it down |
| Poisoned, badly poisoned or burned | nothing changes |
| Paralysed | the confusion draw comes first, and the paralysis draw only when it does not hit itself |

`confirmed` by `battle_turns.py`'s confstat cases, the player confused for 4 turns and poisoned, badly poisoned,
burned, paralysed or asleep, using Tackle at the wild Starly's Tackle: 27 cases, 135 of 135 turns the same. With the
paralysis draw first, 105 of 111.

**Not measured, refused by the engine:**

- Own Tempo (20) on the target;
- Supersonic under flags 2, 8 or 10, on Own Tempo, or in a double battle;
- other condition bits;
- a run, switch, ball or item while a battler is confused.

The explainer also reads a substitute and Safeguard as blocking both moves; neither is played.

## Drain

**The heal.** A move of effect 3 (Absorb, Mega Drain, Leech Life and two others) deals damage as plain damage, with
the same draws, and no draw of its own.

| Case | Heal | Evidence |
|---|---|---|
| After a hit | the user regains half the HP the target lost (rounded down, at least 1, and not past its maximum) | `confirmed`: the drain cases below |
| A target of 1 HP | the boosted Absorb (damage 4 or more) gave back 1: half the HP lost, not half the damage | `confirmed`: the drain cases below |
| A miss | nothing | `confirmed` in the cases' misses |

The explainer reads the same (drain answer), and Liquid Ooze (64) on the target as hurting the user by the same
amount, Big Root as raising the heal and Heal Block as stopping it (`likely`). Liquid Ooze: below, under Abilities.

**Pinch abilities.** Overgrow (65) raises a Grass move's power by half when its user has a third of its maximum HP or
less (power x 15 / 10, before the formula). `confirmed`: the player's Turtwig at 60 of 200 HP; without the boost all
six drain-player cases differ on their first turn. Blaze (66, Fire), Torrent (67, Water) and Swarm (68, Bug) are
played the same way, `guess` (no case uses them).

**The trainer's AI.**

| Rule | Evidence |
|---|---|
| Effect 3 scores as a damaging move under the flags measured | the trainer cases below, flags 0x23, match |
| Flag 2 takes 3 off a drain move the target resists, on a draw whose low byte is 50 or more | the explainer's reading, and the multi battle's partner (flags 0x7) plays it with Absorb at Stunky in the multi-real and multi-jubilife cases (battle-moves-2.md, Focus Energy, Poison Gas and Fake Out), `confirmed` |
| Flag 0 loads the target's ability for Absorb as for plain damage | |

**Cases.** All the same.

| Script | What | Cases | Turns |
|---|---|---|---|
| `battle_turns.py` drain | the player's Absorb at 60 of 200 HP against a Starly of special defence 5; the same against a Starly of 1 HP, knocked out; the Starly's Absorb beside Tackle; and the trainer's | 24 | 150, 71 drains |
| `battle_doubles.py` drain | Absorb for both player battlers at 60 HP, and for both foes beside Tackle | 12 | 96 of 96 |

**Not measured:** Held items (Big Root) are refused everywhere; Heal
Block and substitutes are not played.

## Sleep and Thunder Wave

**Landing.** Hypnosis (95, effect 1) and Thunder Wave (86, effect 67) draw for accuracy as any move. `confirmed` by
the cases below:

| Case | Result |
|---|---|
| Hypnosis lands on a target with no status | one draw from 0x02242C91, the draw confusion's length uses (Confusion), sets bits 0-2 of the status word (+0x6C) to the draw mod 4 plus 2 |
| Thunder Wave lands on a target with no status | no draw; sets 0x40 (Paralysis). Synchronize passes it back to a user with no status, with no draw (`confirmed`: `battle_doubles.py`'s `cure-given-paralysis-0` cases, where Ralts eats its berry after it and its user stays paralysed) |
| Either, after landing | the two pairs of a hit follow |
| Either, on a target with a status | lands without effect, and the one pair of a miss follows |

**The trainer's AI.** Under flag 0 either move scores -10 on a target with a status; flag 5's +2 applies as to other
status moves (`confirmed`: the trainer cases, flags 0x23). The explainer reads more -10s:

| Move | Targets |
|---|---|
| Hypnosis, against sleep | Insomnia (15), Vital Spirit (72) |
| Thunder Wave | a Ground target, Limber (7), Volt Absorb (10), Motor Drive (78), Magic Guard (98) |

The engine refuses those but Volt Absorb, which it plays (Abilities, Water Absorb).

Under flag 2 the paralysing move (effect 67) is favoured at a target that is the faster:

| Point | Rule |
|---|---|
| The order test | the AI's speeds; at equal speeds one draw, read as the AI first |
| The target the faster | a draw; its low byte at 20 or more puts the move above a plain hit |
| How much | +3 in the engine, a `guess`: only that it is more than Tackle's score is seen |
| The target's HP | not read, at 200, 120 or 50 of 200 |

`confirmed`: `battle_turns.py`'s `waveai` cases, Thunder Wave beside Tackle under flag 0x04, the target faster, slower and as fast: 36 cases, 108
of 108 turns the same. Without the rule the two `wallai-67` cases differ at their first turn.

**Cases.** `battle_turns.py`'s sleep and wave cases: the player's Hypnosis or Thunder Wave against the wild Starly with
Tackle in both slots, the Starly's beside Tackle, and the trainer's beside Tackle. 36 cases, 360 of 360 turns the
same: 61 statuses landed, 91 turns asleep, 33 stops by full paralysis.

**Not measured, refused by the engine:**

- the abilities above against the move;
- a Ground target of Thunder Wave;
- a battler both asleep and confused;
- both moves in a double battle.

A substitute blocks them ([battle-moves-3.md](battle-moves-3.md#what-a-substitute-keeps-off)). The explainer also reads Leaf Guard in sun,
Safeguard and Uproar as blocking them; none of those is played.

### Asleep

1. Before a sleeping battler's move the counter falls by 1, with no draw.
2. While it stays above 0 the battler sleeps: no PP, and the one pair of a miss.
3. At 0 it wakes and moves in the same turn.

So a length of c sleeps c-1 turns. `confirmed` by the sleep and wave cases (above); the explainer reads the same
(status-paralysis-sleep answer).

With **Early Bird** (48) the counter falls by 2, to 0 at the lowest, with no draw more; it changes no other status.
Rest's sleep included:

| Sleep length | Moves slept through |
|---|---|
| 2 | 0 |
| 3 | 1 |
| 4 | 1 |
| 5 | 2 |

`confirmed`: `battle_turns.py`'s early cases, the player or the wild Starly with the ability asleep, poisoned, badly
poisoned, burned, frozen or paralysed, a trainer's Pokémon that rests, and the same sleeps with another ability
(earlyno): 43 cases, 254 of 254 turns the same. Not measured: Early Bird in a double battle, and Sleep Talk or Snore
with it.

## Flinching

**The chance.** A move of effect 31 (Bite, Headbutt, Stomp, Astonish and others) deals damage as plain damage and
after a hit draws from 0x022538B3, the paralysis chance's draw (Paralysis). Below the record's chance (30 for Bite)
mod 100, with the target standing, the target flinches. `confirmed` by the cases below, in singles and doubles:

| Target | Result |
|---|---|
| Has not moved yet this turn | loses its move: no PP, no draw, and the one pair of a miss (in a double battle, the move's end pass) |
| Has moved already | loses nothing |

**Cases.** All the same.

| Script | What | Cases | Turns | Chances passed |
|---|---|---|---|---|
| `battle_turns.py` flinch | the player's Bite against the slower wild Starly with Tackle in both slots; a faster Starly's Bite beside Tackle; the trainer's faster Pokémon's (flags 0x23) | 18 | 180 of 180 | 50 |
| `battle_doubles.py` flinch | Bite for both player battlers (5 turns: by the sixth a foe is knocked out, and the level gained rebuilds the player battlers' HP from the party, which the 200-HP cases do not match), and for both foes beside Tackle | 12 | 78 of 78 | 39 |

**A flinched battler with a status.** The flinch comes before the paralysis check: a flinched paralysed battler makes
no full-paralysis draw, and a burned or poisoned one loses its move as any other. `confirmed`: the tfang and ffang
cases (battle.md, Thunder Fang and Fire Fang) flinch 2 paralysed and 5 burned battlers, 286 of 286 turns the same;
with a full-paralysis draw made for the flinched, tfang has 136 of 138.

**A flinched battler asleep or confused.** The sleep check comes first: the sleeper's counter falls, and one still asleep does not
move for its sleep; one that wakes then flinches. The flinch comes before confusion: no confusion draw, and its counter
stays. `confirmed`: `battle_turns.py`'s flinch-dazed cases, Fake Out and Headbutt by either side at a battler asleep or confused,
32 cases, 96 of 96 turns the same; with the flinch before the sleep check 20 cases differ, after the confusion check 15.

**Not measured, refused by the engine:** an effect-31 move on a target its type cannot touch in a double battle (played in a
single battle: A type it cannot touch).

**Stomp** (effect 150) plays as effect 31 with Stomp's chance of 30. Its doubled power against a target that used
Minimize (the target's word +0x80 bit 0x100, as the explainer reads it) cannot come up: the engine plays no Minimize.
`confirmed` as a flinch chance: `battle_turns.py`'s stomp cases (the player's, and a faster wild Starly's beside
Tackle) and `battle_doubles.py`'s (both player battlers, and both foes beside Tackle).

## Burn and poison

**The chance.** These moves deal damage as plain damage and after a hit draw from 0x022538B3, the paralysis chance's
draw:

| Move | Effect | Chance | Status |
|---|---|---|---|
| Ember | 4 | 10 | burned (status bit 0x10) |
| Flame Wheel | 125: as Ember, with a frozen user's thaw | | burned (0x10) |
| Poison Sting | 2 | 30 | poisoned (0x08) |

The status is given when the draw mod 100 is below the chance, with the target standing, a target with no status and
not of a type the status cannot reach (Fire for a burn; Poison or Steel for poison). Synchronize (28) on the target
passes it back to a user with no status, as it does paralysis.

**Damage.** A burned attacker's physical damage is halved before the 2 is added (the base damage, rounded down, then
halved, rounded down); special moves are not. The explainer reads Guts (62) raising attack by half with any status
and skipping the halving.

`confirmed`:

| Script | What | Cases | Turns the same | Given | Losses at the turn's end |
|---|---|---|---|---|---|
| `battle_turns.py` burn, wheel, poison and stomp | Ember, Flame Wheel, Poison Sting and Stomp for the player against the wild Starly with Tackle in both slots; Ember and Poison Sting for the Starly beside Tackle and for the trainer's Pokémon (flags 0x23); Stomp for a faster Starly; every battler at 300 HP. The burned battlers' Tackles halved | 68 | 408 of 408 | 31 statuses | 122 |
| `battle_doubles.py` burn, poison and stomp | the moves for both player battlers against the foes with Tackle and Growl or Leer (Ralts has Synchronize: the burns and poisons it took came back to the Turtwigs), and for both foes beside Tackle (flag 7 with Ember, super effective on the Turtwigs) | 36 | 180 of 180 | 26 burned or poisoned | 138 |

The minimum of 1 and the halving's rounding are `likely` (synthetic tests only).

**Not measured, refused by the engine:**

- Guts and Quick Feet with a status;
- a frozen Flame Wheel user (freeze is not played).

### The turn's end

Each battler burned or poisoned loses an eighth of its maximum HP, rounded down, at least 1 (a burned Heatproof
battler half that, at least 1: Abilities), with no draw of its own.

### The order at the turn's end

1. The battlers are sorted by speed anew as the moves are over (Speed), so a battler that Agility made the faster goes
   first though it moved second; at equal speeds that sort's own draw decides, not the turn's order.
2. What lasts some turns on a side runs out first (battle-moves.md, Reflect and Light Screen, The countdown), then the
   weather goes on or stops.
3. The weather's loss comes next, for one battler after the other in that order.
4. Then each battler runs all its steps before the next one begins: Aqua Ring's gain, Leech Seed, poison or the burn,
   the curse.

| Case | What happens |
|---|---|
| A fall ends a single battle there (the wild foe's, a trainer's last, the player's last) | the steps left do not come: the slower one keeps its HP and its own poison does nothing |
| Sand | the weather's loss is one step for both, so sand can take both, and only then is the battle over |
| A fall that leaves the player a member to send in | ends nothing: the foe's steps still come, and it may fall too |
| Both down and nobody left | the player has lost, whatever the foe has (the lines of a loss are read) |
| Both down, a member left and the foe with none | the player has won |
| Self-Destruct in the middle of the turn | the same: lost with the player's last, whichever side used it |

`confirmed`, one run a case: `view_battle_end.py`'s ORDERS, both sides hurt, in wild and in trainer battles, with the
faster on each side, six battles at equal speeds, and one double battle, four poisoned at four speeds.

When a trainer's falls with a member left, the experience and a level come at once, then the player's own steps, then
the next member; a fighter that then falls to its own poison has had them. After a fall in the sand they come when the
sand has hurt both. (Three cases, one run each.)

Dry Skin's loss and gain going by speed with the weather's, and a hold's loss (Wrap) coming among the battler's own
steps by speed, are `likely`, not run (O277).

### A faint at the turn's end

A battler the loss brings to 0 HP faints there, as one knocked out by a hit, in a single battle as in a double. In a
single battle nothing more draws, neither the turn's closing pair nor the one draw a hit's faint leaves. Then the
battle ends, or the player's next Pokémon or the trainer's comes in as after a hit (Fainting).

`confirmed`:

| Cases | Battler | Count |
|---|---|---|
| `battle_turns.py`'s endfaint | at 25 of 200 HP with poison, a burn, a curse or Leech Seed: the player's in a wild and in a trainer battle with a member to send in, the wild foe, and the trainer's with a member left (poison and burn only) | 41 cases, 128 of 128 turns the same |
| skyfaint (sand and hail the same) | at 20 of 200 HP on each side, wild and trainer's | 24 cases, 84 of 84 turns the same |

## Freeze

**The thaw.** A frozen battler (status bit 0x20) draws once at its move attempt, after the sleep check and before the
confusion coin (the draw from 0x0224E92F, as the explainer reads it). There is no draw at the turn's end.

| Case | Result |
|---|---|
| r % 5 == 0 | it thaws and moves |
| otherwise | it uses no PP, makes no other draw and the action ends with the one pair of a miss (in a double battle, the move's end pass) |
| Flame Wheel and Sacred Fire (effect 125), Flare Blitz (253) | still take the draw, and on a failure thaw the user and go on |
| Frozen and flinched | the draw comes before the flinch: the battler draws, then loses its move either way |

`confirmed`: `battle_turns.py`'s frozen cases (the wild Starly frozen at the start against the player's Tackle or
Ember, and the player frozen against the Starly), 84 of 84 turns the same with 34 frozen turns; and two Ice Fang turns
where a frozen battler also flinched, which differ when the flinch is played first. The explainer's reading
(`likely`) said where to look and named Flare Blitz, which is not measured.

**A Fire hit thaws.** A damaging Fire move that hits a frozen target and leaves it standing thaws it, with no draw.
`confirmed` by the frozen-ember cases (Ember thawed the Starly).

### Ice Fang

Move 423, effect 274. It deals damage as plain damage, then after a hit draws twice from 0x02247E5D, each below the
record's chance of 10 mod 100:

1. a freeze;
2. a flinch (as Flinching).

Both draws are made even when the first passes or the target fainted. The freeze needs a standing target with no
status, neither type Ice, and not Magma Armor (40) or Shield Dust (19); both can happen at once. Safeguard also blocks
it (see battle-moves.md, Safeguard); sun cannot come up: the engine plays no weather.

`confirmed`: `battle_turns.py`'s fang cases (the player's, and the trainer's beside Tackle), 112 of 112 turns the same
with 24 frozen turns and 19 flinches; `battle_doubles.py`'s fang cases (both foes beside Tackle), 42 of 42 turns the
same with 10 frozen turns.

### Thunder Fang and Fire Fang

Moves 422 and 424, effects 275 and 273: Ice Fang with a paralysis or a burn in place of the freeze. The two draws from
0x02247E5D after a hit: the status first (as the paralysis chance or the burn chance, with their checks), then the
flinch, both made every time (the explainer's reading, `likely`).

`confirmed`: `battle_turns.py`'s tfang and ffang cases, the player's against the wild Starly and the trainer's beside
Tackle, 36 cases: 144 of 144 and 142 of 142 turns the same, with 2 paralyses and 10 burns given. Without the flinch
draw, 64 of 74 and 1 of 19. Not measured: double battles, where the engine plays them as Ice Fang.

### The freeze chance

Effect 5: Ice Punch 8, Ice Beam 58, Powder Snow 181 at both foes, each chance 10.

1. It deals damage as plain damage.
2. After each hit it makes the burn chance's draw (0x022538B3), even when nothing can follow.
3. Below the chance mod 100, a standing target with no status, neither type Ice, and not Magma Armor or Shield Dust
   is frozen.

| Rule | Confidence and evidence |
|---|---|
| Synchronize does not pass it back | |
| Powder Snow plays each foe in full, the chance included, before the next | `~/pt-explainer/out/effect-5.txt` |
| The AI has no block for it under flags 0, 1, 2 and 7: it is a damaging move | `likely`, from the explainer |
| Safeguard also blocks it (see battle-moves.md, Safeguard); sun cannot come up: the engine plays no weather | |

`confirmed`: `battle_doubles.py`'s freeze cases, Powder Snow beside Tackle and Tackle beside Ice Beam for the player
battlers against Tackle and Growl or Leer, and for Magnemite and Ralts, six turns at 300 HP: 16 cases, 96 of 96 turns
the same, 13 freezes and 23 frozen turns. Without the draw, 88 of them differ.

### Twister

Move 239, effect 146, at both foes. It plays as a flinch chance of 20 (Flinching). Its doubled power against a battler
in the air is Gust's (battle-moves.md, Bounce). `confirmed`: `battle_turns.py`'s twister cases (48 of 48 turns the
same) and `battle_doubles.py`'s for both player battlers (36 of 36, 27 flinches).

### The freeze's trainer AI and refusals

**The trainer's AI.** No flag tests Ice Fang's effect (274) or Twister's (146), as the explainer reads it: they score
as damaging moves, `confirmed` by the trainer's Ice Fang cases. A frozen target counts as one with any status
(`likely`: no case has a status move aimed at a frozen target).

**Not measured, refused by the engine:**

- a burn chance whose draw passes against a frozen target (whether the thaw or the burn check comes first);
- a Fire move with Normalize (96) on a frozen target;
- a frozen battler that is confused or in Bide.

### Gust

Move 16, effect 149, Flying, power 40. It plays as plain damage, at double power at a battler in the air from Bounce,
as Twister (battle-moves.md, Bounce). The AI scores it as plain damage (the sound load under flag 0). `confirmed`:
`battle_doubles.py`'s gust cases, Gust beside Tackle for the player battlers against Tackle and Growl or Leer, and for
Magnemite and Ralts against Tackle, five turns at 999 HP: 12 cases, 60 of 60 turns the same.

### Splash

Move 150, effect 85. It does nothing: no draw, a pass as for a move that takes, and the pass at the end. The AI scores
it as a status move (the sound load under flag 0). `confirmed`: `battle_doubles.py`'s splash cases, as the gust cases
with Splash: 12 cases, 60 of 60 turns the same; with only the pass at the end, 31 of them differ.

## Fixed damage

| Effect | Moves | HP lost on a hit |
|---|---|---|
| 87 | Night Shade, Seismic Toss | the user's level |
| 130 | SonicBoom, move 49 | 20 |
| 41 | Dragon Rage, move 82, Dragon, special, power 1 | 40 |

**Effect 87** draws for accuracy only: no critical or random factor draw. On a hit the target loses HP equal to the
user's level, whatever the types' factors, up to its HP; then the two pairs of a hit, or the one draw after a
knock-out, as for any move. `confirmed`: `battle_turns.py`'s fixed cases, the player's Seismic Toss against the wild
Starly (Normal and Flying), the Starly's beside Tackle, and the player's against a Starly of 12 HP, knocked out in two
hits: 18 cases, 108 of 108 turns the same.

**Effect 130** draws and plays the same way, for 20 HP. In a double battle it draws as effect 87: accuracy, a pass
after the hit and one at the end. The trainer's scoring estimates it at 20, as a damaging move for flags 0, 1, 5 and
7, and flag 7 skips its resisted and super-effective steps, as for effect 87 (the explainer's reading).

| Battle | Cases | Confidence |
|---|---|---|
| Doubles | `battle_doubles.py`'s sonic cases, battler 2's SonicBoom and Magnemite's beside Tackle under flags 0 and 7 (chosen 39 times in 42), with Ralts's Teleport beside Tackle: 6 cases, 42 of 42 turns | `confirmed` |
| Doubles, a battler knocked out | the boom-down cases, battler 1's SonicBoom at battlers with 20 or 11 HP: the passes after a faint as any hit's. 4 cases, 8 of 8 turns the same | `confirmed` |
| Singles | `battle_turns.py`'s sonic cases, the player's SonicBoom against the wild Starly, and the trainer's Pokémon's beside Tackle under flags 0x23 (where flag 1's −1 for the weaker Tackle made it choose SonicBoom every turn): 9 cases, 72 of 72 turns the same | `confirmed` |

**Effect 41** is the same script for 40 HP. Dragon touches every type. The AI estimates it at 40, by the move's
number, and scores it as Sonic Boom (`~/pt-explainer/out/effects-41-32-119-193-225.txt`). `confirmed`:
`battle_doubles.py`'s dragonrage cases, Dragon Rage beside Tackle and Tackle beside Dragon Rage for the player
battlers against Tackle and Growl or Leer, and for Magnemite and Ralts against Tackle, six turns at 999 HP: 72 of 72
turns the same; with 30 HP, none.

**At a type it cannot touch** (Night Shade at a Normal type, Seismic Toss at a Ghost type):

| Rule |
|---|
| Effect 87 still draws for accuracy, then has no effect, with no pass after it; the pass at the move's end follows |
| The trainer's scoring estimates it at 0, and flag 0 scores it as useless (−10), as any damaging move the chart gives no effect against the target |
| Flag 7 still makes its strongest-move draw for a move estimated at 0 |

`confirmed`:

- `battle_turns.py`'s shade-normal and toss-ghost cases, the player's Night Shade against the wild Starly and Seismic
  Toss against a Ghost-type Starly: 12 cases, 72 of 72 turns the same;
- fx-shade-normal and fx-toss-ghost, the trainer's Pokémon's Night Shade beside Tackle at a Normal-type player under
  flags 0x83, and Seismic Toss beside Tackle at a Ghost-type player, which Tackle cannot touch either, under flags
  0x83 and 0x1: 12 cases, 72 of 72 turns the same.

Whether flag 0 takes −10 once or twice for effect 87 (the explainer reads a second test in its own block) is `likely`
once: no case tells them apart, as both lose to a move that lands.

**Not measured, refused by the engine:** effect 87 at an untouchable target in a double battle, and the trainer's AI
with effect 130 on another move id.

### Teleport

Move 100, effect 153.

| Battle | Result |
|---|---|
| Trainer battle, either side | fails: no draw, the PP spent, then a miss's 2 draws in a single battle, or only the pass at the end in a double battle |
| Wild single battle, the wild Pokémon's | ends the battle as a run: no draw, and its PP shows unspent in the record taken at the end |
| Wild single battle, the wild Pokémon held by Mean Look or a hold, or kept by Shadow Tag, Arena Trap or Magnet Pull | fails; only these users fail (`~/pt-explainer/out/sonicboom-teleport.txt`, 3) |

In the trainer's scoring flag 0 takes 10 off it always; flag 5 takes its chance as on any status move (the
explainer's reading).

`confirmed`:

- `battle_turns.py`'s tele cases, the trainer's Pokémon with Tackle beside Teleport under flags 0x23 (never chosen,
  as the 10 off predicts) and the player's Teleport in the trainer battle: 9 cases, 66 of 66 turns;
- Ralts's Teleport in the doubles sonic cases (chosen 20 times in 42, under flag 7 alone);
- `battle_turns.py`'s tele-wild cases, the wild Starly with Teleport alone or beside Tackle, slower or faster than the
  player: 16 cases, 19 of 19 turns the same; with the PP spent, 4 of 19.

The player's Teleport in a wild battle, a held or kept user, and a double battle are refused, not measured.

## Multi-hit moves

**The count.** A move of effect 29 (Fury Attack, Double Slap, Pin Missile and others):

1. First draws from 0x022422D9: mod 4 below 2 gives that plus 2 strikes.
2. Otherwise a second draw from 0x022422EB gives mod 4 plus 2.

So 2-5 in all, the first draw's 0 and 1 favouring 2 and 3. `confirmed`: every count in the probes and the cases below.

A user with Skill Link (92) strikes five times with no count draw (the explainer reads the test at 0x022422B6).
`confirmed`: `battle_turns.py`'s skilllink cases, the player's Fury Attack with Skill Link, 6 cases, 30 of 30 turns
the same, five strikes at each of 27 hits; with the rule off, 0 of 6. Refused, as not measured: the trainer AI's
estimate with it.

**The strikes.**

| Strike | Draws |
|---|---|
| Each | a critical hit and the random factor, as plain damage (A move's draws) |
| The first | also accuracy; a miss there ends the move with the one pair of a miss |
| Each that leaves the target standing | followed by a pair |
| The last | one more, so a single strike's draws match a plain hit's |
| One that knocks the target out | ends the move (the draws after are not compared: a faint ends a single battle) |

`confirmed`: `battle_turns.py`'s multi cases, the player's Fury Attack against the wild Starly, the Starly's beside
Tackle, and the player's against a Starly of 10 HP: 18 cases, 108 of 108 turns the same, 179 strikes.

**Not measured, refused by the engine:** a target the move's type cannot touch and the trainer's AI with effect 29.
In a double battle see Double battles: The end.

## The enemy's choice

When the player's menu opens, the enemy chooses its move slot from the battle generator. The choice comes five frames
after `ai-trainer-interp.dst` and `ai-wild-interp.dst` (made by `tools/harness/battle_ai.py states`). The explainer
said where to look ([README.md](README.md)); everything below is what the runs show.

| Address | What | Confidence |
|---|---|---|
| 0x022BF998 | the battle's own block, 0x2448 before the generator | `likely`: its +0x30 led to the AI work area below |
| battle +0x30 (0x022BF9C8 here) | pointer to the AI work area, which starts at 0x022C2A14 here (the pointer's value: `battle_ai.py` reads the work area at the word at battle +0x30) | |

**Wild.** One draw (returns to 0x02260E1B). The slot is the draw modulo the number of usable moves, counted in slot
order. With four moves, slot = value mod 4; with slots 1 and 3 at 0 PP, slot 0 or 2 by value mod 2. `confirmed`: 800
and 400 seeds, every one as predicted, one generator step each; no kept run names these counts (O317).

**Trainer** (the first trainer battle, enemy moves written as the case needs). Every usable move starts at a score of
100, and the highest score wins. The choice draws, in this order:

1. Four values, one per slot (returns to 0x0221FC97). The AI work area keeps 100 - (value mod 16) for each slot at
   +0x36C. Nothing in these battles' choices depended on them.
2. One value for each move the trainer's scoring takes a chance on (returns to 0x022201A9): if its low byte is 100 or
   more, that move's score goes up by 2. Scores are signed bytes at work +0x358. Here these were the two
   stat-lowering moves, 43 and 45, in slot order; moves 10 and 33 took no draw.
3. One tie-break (returns to 0x0221FE13), taken even when one score is highest: among the slots sharing the highest
   score, in slot order, the one at value mod their count.

So with moves 10 and 43 (the battle as it comes), slot 1 has probability 156/256 + 100/256 × 1/2 ≈ 80.5%.

`confirmed` for these moves and this trainer; `battle_ai.py prove` runs the first three at 300 seeds, and no kept run
names these seed counts or the fourth case (O317):

| Case | Seeds | Draws each | Result |
|---|---|---|---|
| Moves 10, 43 (as the battle has them) | 3,000 | 6 | every slot as predicted; slot 0 597 times |
| Moves 10, 43, 33, 45 | 1,500 | 7 | every slot as predicted |
| The same, flags word zeroed when stored | 400 | 5 | slot = fifth value mod 4, every seed |
| Moves 10, 43 with flags zeroed | 400 | 5 | slot = fifth value mod 2, every seed |

### The flags

The trainer's flags word is stored at work +0x360 as the choice starts (0x23 for the first trainer: flags 0, 1 and 5).
Each set flag, lowest first, scores every slot in turn, so chance draws come in flag order, then slot order. Zeroed,
nothing is scored and every usable move ties.

Each flag alone, written as the word is stored (interpreter, exec hook at 0x0221FCDA), with moves 10, 43, 33 and 45
(two damaging moves of power 40 and 35, and moves lowering Defense and Attack), both sides at level 5. The explainer
predicted each row before its run; the last column says where the run differed.

| Flag | Situation | Scores of 10, 43, 33, 45 | Chance draws | Differed from the prediction |
|---|---|---|---|---|
| 0 | as the battle is | 100 each | none | |
| 0 | player's Defense stage 0 (lowest) | 43: 90 | none | |
| 0 | player's Attack stage 0 | 45: 90 | none | |
| 1 | as the battle is | 100 each | none | predicted 33 at 99: the two damaging moves do the same damage here, 4, so neither is weaker |
| 1 | player's Defense stage 0 | 33: 99 (now 16 against 14 damage: the weaker damaging move loses 1) | none | |
| 1 | player at 1 HP | 10 and 33: 104 (a move that knocks the target out gains 4) | none | |
| 2, 4, 6, 8 | as the battle is | 100 each | none | |
| 3 | as the battle is | 43, 45: +2 each on a chance | low byte ≥ 80 | |
| 5 | as the battle is | 43, 45: +2 each on a chance | low byte ≥ 100 | |
| 7 | as the battle is | 10, 33: +1 each on a chance | low byte ≥ 128 | predicted for 10 only: the same damage tie |
| 9 | as the battle is | 105 each | none | |
| 10 | as the battle is | 43, 45: +2 each on a chance | low byte ≥ 128 | |
| 29 | as the battle is | no slot written, no tie-break draw: the enemy gives up choosing (a flee, `guess`) | none | |
| 31 | player at 20 of 100 HP | as flag 29 | none | |
| 31 | player at 21 of 100 HP | 100 each | none | |

Flag 30 was not run (the explainer reads its script as a loop that never ends). Every row is `confirmed` for this
battle:

- The rows that change something: by `battle_ai.py prove` below, slot and draw count seed by seed.
- The rows with 100 each (flag 0 as the battle is; flags 2, 4, 6, 8): by the scores read at work +0x358 after the
  choice, every seed 100 each with five draws; flag 0 over 200 seeds, flags 2, 4, 6 and 8 over 60 each (scratch
  runs, not kept in the tool).

What a flag does in other situations (other moves, effects, HP, stages, weather, turns) is a `guess` from the
explainer's reading until a run shows it.

### Flags 2, 3 and 10 with stat moves

#### Flag 2

The explainer reads flag 2 as a list of effects, with no part every move passes through. Its stat-drop blocks are
below; a draw "N" adds the change when the draw's low byte is N or more, as in the table above.

| Drop | Effects | Steps |
|---|---|---|
| Attack | 18, 58 (Growl, Charm) | below |
| Defence, special defence, evasion | 19, 59; 22, 62; 24, 64 | draw 50, -2 when the AI's HP is under 70% or the target's stage is 3 or less; then -2 when the target's HP is at 70% or less |
| Speed | 20, 60 | draw 70, +2 when the target is the faster, else -3 with no draw |
| Accuracy | 23, 63 | below |

Attack down, in order:

1. With the target's attack stage not 6: -1, or -2 when the AI's HP is at 90% or less; then draw 50, -2 when that
   stage is 3 or less.
2. -2 when the target's HP is at 70% or less.
3. Draw 128, -2 when the target's last used move is special ([The last move's class](#the-last-moves-class)).

Accuracy down, in order:

1. Draw 100, -1 when the AI's HP is under 70% or the target's at 70% or less.
2. Draw 80, -2 when the AI's own accuracy stage is 4 or less.
3. With the AI's HP at 70% or less and the target's accuracy stage not 6: -2 when either HP is under 40%, else draw
   70, -2.

Other steps read conditions the engine refuses (bad poison, Leech Seed, Ingrain, Curse).

#### Flag 3

Flag 3 adds draw 80, +2, on the battle's first turn only, for the set-up effects of its list at 0x20F2
(`~/pt-explainer/out/ai-flag3-mean-look-trainers.txt`):

10-16, 18-24, 30, 35, 47, 49-56, 58-67, 79, 84, 108, 109, 118, 156, 165-167, 181, 187, 192, 199, 205, 206, 208, 211,
213, 225, 226, 240, 252, 258 and 261.

For any other effect it neither scores nor draws, so the engine counts flag 3 as measured for those. `confirmed` by
the setup cases:

| Cases | Moves | Turns the same | Changed rule | Then |
|---|---|---|---|---|
| setup, flags 0x0F | beside Tackle: Reflect, Light Screen, Smokescreen and Confuse Ray (in the list), Mean Look and Swift (not) | 72 of 72 | the draw given to the unlisted moves in place of these four | 15 of 38 |
| setup3, flags 0x0F, at full and half HP: 24 cases | the two-stat raises Calm Mind (211, listed) and Dragon Dance (212, not) beside Tackle | 72 of 72 | 212 listed in place of 211 | 0 of 24 |

#### Flag 10

Flag 10 adds draw 128, +2 for the effects of its list: 1, 18, 19, 23, 24, 49, 58, 59, 60, 62, 66 and 67, not String
Shot's 20.

#### Evidence for flags 2, 3 and 10

`confirmed`: `battle_turns.py`'s f2, f3 and f10 cases, the flags written over the trainer's at every choice (`Case`'s
`flags`): 60 cases, 360 of 360 turns the same. With the rules before these (flag 3 on every turn, flag 2 scoring
nothing, flag 10 for 18 and 19 only), 13 of the 15 kinds of case differ.

| Flags | The trainer's Pokémon's moves | Situations |
|---|---|---|
| 0 and 2 | Tackle beside Growl, Leer, Charm, String Shot or Sand Attack | at full HP and with both sides hurt; String Shot with the trainer's Pokémon the faster |
| 0 and 3 | Growl and Withdraw | |
| 0 and 10 | String Shot, Scary Face and Growl | |

### Flag 4

Flag 4 adds draw 128, +2 for the effects of its list at 0x2149 (`~/pt-explainer/out/ai-flags-4-5-sweep.txt`):

1, 7, 9, 38, 43, 49, 83, 88, 89, 98, 118, 120, 122, 140, 142, 144, 170, 185, 199, 219, 226, 227, 230, 241 and 248.

For any other effect it neither scores nor draws, so the engine counts flag 4 as measured for those. `confirmed` by
the ohko-ai cases under flags 0x11 (battle-moves.md, Horn Drill): Horn Drill (38, listed) draws and Tackle does not;
without the draw, 115 of 126. Each listed effect is measured under flag 4 only where its own section says so.

### The last move's class

The class flag 2 reads for an attack drop is that of the move the target last used, as the battle keeps it
(battle-moves-3.md, Mimic; battle-moves.md, Spite): 0 for none, whose record reads as physical.

- A special attack drop takes the same steps with stage 4 and the draw when that class is physical (the explainer's
  reading, `~/pt-explainer/out/ai-cmd94-move.txt`; no move in the ROM has those effects, so it is not run).
- Defence, special defence and evasion drops read no class.
- The engine refuses a speed drop at equal speeds.
- For flag 2's raises, see battle-moves-2.md, Flag 2's raises.

`confirmed` by `battle_turns.py`'s lastclass cases: Growl or Tail Whip beside Tackle under flags 0x07, the player
using Ember, Bubble, Tackle or Growl every turn: 39 cases, 156 of 156 turns the same, the first turn of each (no move
used yet) among them. Without the class step, Growl at Ember and Bubble differs from turn 2.

**Test.** `battle_ai.py prove ROM` runs its 18 cases (the table below) over 300 seeds each, from a fixed Python
generator. It passes when the model predicts every seed's slot and number of draws, and the slot counts pass a
chi-square goodness-of-fit test against the model's exact distribution at p ≥ 0.001. Its last run: all 18 cases, 300
seeds each, every seed's slot and draw count predicted; run under `tools/harness/run.sh`, under two minutes.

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

| Flag | Rule |
|---|---|
| 0 | takes 10 from a stat move that cannot work, with no draw: a raise with the user's stage at 12, a lower with the target's at 0, or one the target's ability keeps (Keen Eye for accuracy) |
| 1 | scores only damaging moves |
| 5 | takes its chance (low byte 100 or more: +2) on every status move, a raise too, at the limit as well |

`confirmed` by the `stat-trainer` cases: the trainer's Pokémon, flags 0x23 (0, 1, 5), with Tackle, Swords Dance, Sand
Attack and Withdraw, 60 turns the same as the game's choices and draws; and in play, the rival's Turtwig with Withdraw
(tests/play_test.cpp, opening). Refused (O90): flags 2, 3 and 10 with a stat move other than Growl and Leer; No Guard.

**Multi-hit and level damage in the trainer's scoring.** The explainer reads:

- the scripts as naming effect 29 nowhere and effect 87 only in flags 0 and 7;
- the damage estimate as one strike for a multi-hit move, and the user's level for Seismic Toss and Night Shade
  (picked by move id, not effect; 0 at a type the move cannot touch).

So both are damaging moves to flags 1, 5 and 7:

- flag 1's knock-out +4 uses one strike or the level;
- flag 7's strongest move compares the same estimates, and flag 7 skips its resisted and super-effective steps for
  effect 87;
- flag 1's −1 for a weaker move is the branch without a knock-out: a weaker move that also knocks the target out
  keeps its +4 and loses nothing.

`confirmed`: `battle_turns.py`'s fx cases, the trainer's Chimchar with Tackle beside Fury Attack or Night Shade under
flags 0x83 (0, 1, 7), at full HP and with the player at 9 HP, and Night Shade under 0x21 (0, 5): 20 cases, 93 of 93
turns the same. With the −1 taken on a knock-out too, fx-shade-low2's second turn differs: Tackle (estimated 4) and
Night Shade (5) both knock out the player at 4 HP, and the game used Tackle. The fx cases never chose Fury Attack
(Tackle's estimate is higher); the doubles other-foes-b cases did, under flags 0 and 7 (battle-doubles.md, Double
battles: other moves at one foe). At a target it cannot touch a multi-hit move is
scored as any damaging move: `confirmed` by the ghosts-ai cases (`battle_doubles.py`), 8 cases, 32 of 32 turns the same, the
move at the Ghost never chosen. Refused: a multi-hit or level-damage move at Wonder Guard, and effect 87 on
other move ids.

### Flag 1's type reading

Flag 1 reads a move's type as 40 times the same-type boost times the chart
(`~/pt-explainer/out/ai-flag1-adaptability.txt`):

- the boost is half again, or double with Adaptability;
- the result is folded back onto the chart's steps: 120 to 80, 240 to 160, 30 to 20, 15 to 10;
- so a same-type neutral move reads 60, and Adaptability lifts a same-type move one step.

The strongest move short of a knock-out that reads four times (160) takes a draw, +2 at 80 or more. `confirmed` by
`battle_turns.py`'s read and adapt cases: 111 of 111 turns the same; without the draw, 75 of 87; without the boost in
the reading, 90 of 99.

| Flags | The trainer's moves | Player | Cases |
|---|---|---|---|
| 0x03 | Ember beside Tackle | a Grass and Bug player | read-four |
| 0x03 | the same, with Adaptability | the Turtwig (Ember reads four times) | adapt-ai |
| 0x03 | the same, with Adaptability | a Normal player (twice) | read-adapt-normal |
| 0x07 | Slash beside Tackle | Fire and made Normal | read-slash-fire, read-slash-normal |

The case names and their flags are in `battle_cases_ai.py` (read) and `battle_cases_abilities.py` (adapt).

A status move that reads four times takes the same draw. The draw is `confirmed` by the `veilstone` cases of
`battle_doubles.py`: without it 21 turns fewer replay the same. Hail, Sandstorm,
Stealth Rock, Sunny Day, Rain Dance and Aqua Ring take it too: `confirmed` by `battle_turns.py`'s weakto cases, each beside Tackle under flags
0x03 and 0x07 at a player four times weak to its type: 47 cases, 188 of 188
turns the same; without the draw all 47 cases differ, and with 0 in place of its +2, 29.

Flag 2's high-critical block reads the chart alone: with the boosted reading, the same-type neutral Slash differs
(the game drew as for 40).

The other blocks that test a move's type (flag 2's "half or less" and "more than half" tests, and flag 7's steps) read
it the same way, with the boost (the explainer, same file: they share command 43). For a user without Adaptability
this gives the chart's step in every test the engine makes, so only Adaptability changes them.

- `confirmed` for flag 2's resisted-drain draw by `battle_turns.py`'s adapt-drain cases, a Grass Chimchar with
  Adaptability using Absorb beside Tackle under flags 0x07 at a Normal, a Fire and a Fire and Flying player: 13
  cases, 52 of 52 turns the same; with the chart alone there, 40 of 43.
- The adapt cases with Ember and Flare Blitz at five player types, 20 cases, are the same either way.
- The other blocks are the explainer's reading (`likely`).

## A whole turn

In a single battle where both sides use a move, the battle generator draws, in this order:

1. The enemy's choice ([below](#the-enemys-choice)): one draw wild, five or more for a trainer.
2. Four draws (returning to 0x0224C6D5) as the turn starts.
3. For each move, in turn order:
   - a damaging move draws for a critical hit (when the battle makes that draw, below), the random factor and
     accuracy;
   - a stat-lowering move draws for accuracy only;
   - then 0x0225B88F draws two pairs (6 to 8 frames apart) when the move hit, one pair when it missed or had no
     effect (a type with ×0 against the target).
4. One more pair from 0x0225B88F as the turn ends.

`confirmed` by the engine's replay below: 467 turns.

| Fact | Evidence |
|---|---|
| A move with no effect draws its random factor and accuracy, then one pair | the player's Tackle against a Gastly, in the cases with a Gastly below |
| A miss draws a single pair | the accuracy draw forced to miss the second mover and both movers, in both battles (a scratch script, not kept) |

What the 0x0224C6D5 and 0x0225B88F draws decide is not known; they are drawn and nothing seen depends on them. The
0x0225B88F pairs are passes of the switch-in ability routine, one draw per battler whose foe is alive (the explainer's
reading, `likely`). Exec hooks at its three callers (wild battle, misses forced) show (`confirmed`, one turn each:
hit, second mover missing, both missing):

| Turn | Passes |
|---|---|
| a move that hit | the pass from 0x0224FFA2 and the one from 0x02250618 |
| a miss | only the one from 0x02250618 |
| the turn's last pair | from 0x0224BAAE |

**Critical-hit draws.** The wild battle makes one for every damaging move; the first trainer battle never does, on
any turn, either side (in 106 recorded turns). Bit 0 of the word at battle +0x240C (0x022C1DE0 - 0x2448 + 0x240C)
decides it. `confirmed`, one turn each way, where to look from the explainer:

| State | Bit 0 | Written before a turn | Critical-hit draws |
|---|---|---|---|
| `battle-jit.dst` (trainer) | 1 | cleared | both moves drew for a critical hit |
| `wild-jit.dst` | 0 | set | neither did |
| either | as found | left alone | each battle as before |

The battle-type word at +0x2C is 1 in the trainer battle and 0 in the wild one. What sets the +0x240C bit when a
battle starts is not known (open-items.md, O38): the engine takes it as a property of the battle.

## The wild Pokémon

After the encounter's slot draw ([encounters.md](encounters.md)), the field generator (not the battle's) builds the
wild Pokémon, in this order:

1. One draw (returns to 0x02241B23): the nature, value / 0xA3E (0-24).
2. Pairs of draws (0x02074057, then 0x0207405D): a personality value, the first draw its low half and the second its
   high half, drawn again until the value mod 25 is the nature. This loop is why 9 to 284 draws were seen.
3. Two draws (0x02073F4D, 0x02073F8F): the IVs, 15 bits of each, 5 bits each from the lowest; kept packed at battler
   +0x14. The first holds HP, attack and defence; the second speed, special attack and special defence.
4. One more (0x02077F1F); what it decides is not known.

Stats, each step rounded down, no effort values:

    HP = (2 × base + IV) × level / 100 + level + 10
    other = (2 × base + IV) × level / 100 + 5

then × 11 / 10 for the stat the nature raises and × 9 / 10 for the one it lowers (nature / 5 and nature mod 5, over
attack, defence, speed, special attack, special defence; neither when they are the same).

| Fact | Value |
|---|---|
| Species 292's maximum HP | 1 at any level ([evolution.md](evolution.md), The copy) |
| Moves | the last four distinct moves of its learnset at or below its level, with their full PP |
| Personality | battler +0x68 |

`confirmed`: `tools/harness/battle_wild.py record` made 300 wild battles from `grass-jit.dst` (record 140: species
396 and 399, levels 2 and 3, all 25 natures); `tests/battle_party_test.cpp` (with `PT_BATTLE_WILD`) builds each again
from the generator's state after the slot draw: 300 of 300 the same personality, IVs, stats, types, ability, moves, PP
and generator state after. The moves rule is only tried on learnsets with two moves by these levels: `likely` beyond
that.

### The battle's start

The battle generator is seeded once (written from 0x0223C323), then draws 4 times (0x022542D7) and makes one ability
pass (2 draws, 0x0225B88F) before the first choice (`confirmed`, one battle).

The seed is not drawn from the field generator: every one of the 300 battles above, started on the same frame, had
seed 0x310CFF19, and starting 37 frames later gave 0x320CFF3D. It follows the clock and a frame count; the formula is
not known (O43).

## Running

The player touches Run in the bottom screen's menu (128, 178) in `wild-jit.dst`; the enemy has already chosen (its
draw comes as the menu opens). Then, in this order:

1. The turn's four opening draws (0x0224C6D5).
2. The player gets away with no draw when its ability (battler +0x27) is Run Away (0x32), or when its speed is above
   the enemy's. Otherwise one draw (returns to 0x02255E83): the player gets away when the value mod 256 is below
   (speed × 128 / the enemy's speed + 30 × tries) mod 256, divisions rounded down. The try count (one byte at
   **0x022C5B32**) goes up by one, whether or not the player got away.
3. Away: the battle ends and nothing more draws. Not away: one pair (0x0225B88F), then the enemy's move as in A whole
   turn, then the closing pair.

**Evidence** (interpreter, a scratch script in `.harness/work/`, not kept): the player's and enemy's speeds written,
the draw forced by setting the generator at the call (exec hook at 0x02255E7E).

| Setting | Gets away | Does not | Odds |
|---|---|---|---|
| speeds 50 and 100 | 0x003F and 0x013F | 0x0040 and 0x0140 (mod 256) | 64 |
| speeds 30 and 100 | 0x25 | 0x26 | 3840 / 100 = 38 |
| after a failed try (second try) | up to 0x5D | from 0x5E | 94 |
| try byte written as 1 | | | the edge moves to 94 |
| try byte written as 7 | | | the edge moves to 18 (64 + 210 = 274 kept to a byte) |
| speed 150 against 100, and 100 against 100 | with no draw | | |
| Run Away (0x32) written at battler +0x27, speeds 50 and 100 | with no draw | | |
| ability 0x31 written there | | did not | |

The byte at 0x022C5B32 reads 0, 1, 2 at the next choices; of main RAM only it and 0x022C2B64 do so, and writing
0x022C2B64 changes nothing. The pair and the enemy's move after a failed try are `confirmed` by the turn replay in The
engine's turn (31 runs, 19 of them failed).

The test reads the speeds with no stage and no paralysis (An action that is not a move). A held item that lets the
player flee, and battle types that do, are where the explainer says to look (`likely`); held items the engine does
not play are refused before this rule. A trainer battle is not tried.

**Ability.** A Pokémon's ability is its species' second (species.md, +0x16) when it has one and the personality value
is odd, else the first. `confirmed` for wild Pokémon by the wild record below (battler +0x27 compared in all 300).
The engine gives the player's party the same rule, `likely` (the save's own ability byte is not read).

## Catching

The player opens Bag in the bottom screen's menu (40, 175), the ball pocket (190, 50), touches a ball and Use
(110, 172). The battle's bag is a copy made as the battle begins: balls written to the bag's ball pocket (0x0227E7E0
+ 0x6BC, [saves.md](saves.md)) before the encounter show; written during the battle, they do not. As with Running,
the enemy has already chosen. Then, in this order (`confirmed`, the replay below):

1. The turn's four opening draws (0x0224C6D5).
2. The catch value **a**, each step rounded down:
   - the species' catch rate ([species.md](species.md)) × the ball's rate in tenths ÷ 10 (the balls' rates are
     below);
   - then × (3 × maximum HP − 2 × HP) ÷ (3 × maximum HP);
   - then × 2 when the wild Pokémon sleeps or is frozen, or × 3 ÷ 2 for poison, burn, paralysis or bad poison.
3. When a is 255 or more, the ball catches with no draw. Otherwise the shake threshold is **b** = 1048560 ÷ the
   integer square root, taken twice, of 16711680 ÷ a. One draw a shake (returns to 0x0224A939); a shake passes when
   the draw is below b, and the draws stop at the first that does not. Four passes catch.
4. A Master Ball (item 1) catches whatever its draws. It still draws shakes as in 3 with b = 0x4103 at every HP
   tried (16 and 1), stopping at the first failure.
5. Caught: the battle ends and nothing more draws. Not caught: one pair (0x0225B88F), the wild Pokémon's move as in A
   whole turn, then the closing pair, as after a failed run.

**Evidence.** A scratch script in `.harness/work/` (not kept) on a wild Starly (species 396, catch rate 255, 16 HP)
hooked the shake's call (exec 0x0224A938), where r7 holds b and r0 the draw, with the enemy's HP and the status word
(battler +0x6C) written before the throw.

| Ball and setting | b, or what happened |
|---|---|
| Poké Ball at HP 16, 15, 13, 11, 7, 5, 3 and 2 | 0xC30B, 0xCCCC, 0xD793, 0xE38D, 0xF0F0, 0xFFFF, 0xFFFF and 0xFFFF, as the rule gives |
| Great Ball at 16 | 0xD793 |
| Ultra Ball at 16 | 0xF0F0 |
| Ultra Ball at 1 HP and at 12 HP | no shake draw (a = 488 and exactly 255) |
| Poké Ball at 12 HP with sleep | draws (a = 254), which rules out applying the status before the division |
| Great Ball: Onix (rate 45) at 14 of 16 HP, Snorlax (25) at 6 of 16 | b = 0x9248 (a = 27, from 67 and 37 first); one division at the end would give a = 28 and b = 0x97B3 |
| status words 1 (sleep) and 0x20 (freeze) | b of a × 2 |
| status words 0x08, 0x10, 0x40 and 0x80 | b of a × 3 ÷ 2 |
| wild battler's species written as Onix (95), Snorlax (143), Bibarel (400) | b 0x7FFF, 0x6BC9 and 0xA3D6, as the rule gives from their catch-rate bytes 45, 25 and 127 |

- The ball's product is rounded before the HP factor; the explainer read the same order in the code (0x0224A724).
- The integer square roots are `likely`: they fit every b measured.
- The catch rate is the species record's +0x08 (the species rows above).
- The Master Ball's b of 0x4103 fits a = 1. The explainer reads a ball rate of 0 for it (the byte before the rate
  table), and the result forced to a catch after the shakes (`guess` for how 0 becomes 0x4103).

**The balls' rates**, in tenths, by item number (`confirmed`, `tools/harness/battle_balls.py`: Onix with 200 maximum
HP, the shake threshold's b against the rule's; a case's b leaves one to eight tenths open, and the values here are
inside the ranges of all of a ball's cases):

| Ball | Rate |
|---|---|
| Ultra 2; Great 3; Safari 5 | 20; 15; 15 |
| Poké 4, Luxury 11, Premier 12, Heal 14, Cherish 16 | 10 |
| Net 6 | 30 when either type of the foe is Water or Bug (once for both), else 10 |
| Dive 7 | 35 on battle terrain 7 (water), else 10 (terrains 2, 5 and 24) |
| Nest 8 | 40 − the foe's level, 10 at least (levels 1, 5, 11, 20, 27-31, 39, 40 and 60) |
| Repeat 9 | 30 when the Pokédex has the species as caught, else 10 |
| Timer 10 | 10 + the turns played, 40 at most |
| Dusk 13 | 35 from 20:00 to 3:59 by the DS's clock (3, 4, 19 and 20 tried) or on terrain 5 (cave), else 10 |
| Quick 15 | 40 on the first turn, 10 after it |

A Pokémon caught in a Heal Ball has full HP and no status (`likely`, the explainer's reading).

**The field's generator** (`confirmed`). The throw's picture draws from the field's generator (0x021BFB14,
[rng.md](rng.md)), not the battle's:

| When | Draws (return addresses) |
|---|---|
| as the throw starts | two: 0x022377A3, then 0x02236FA3 |
| a throw that does not catch, when the Pokémon breaks free | one more: 0x022377A3 |
| a turn with a move | none |

Evidence: a write hook on the field generator in six runs from `balls-wild-interp.dst`. Poké Balls caught after 4
shakes and failed after 0, 2 and 3 drew 2, 3, 3 and 3; a Master Ball (caught after failing its first shake) and an
Ultra Ball at 1 HP (no shake draw) drew 2; each draw was the generator's next value. The explainer read the same two
calls.

These draws are lost: the battle's end writes back the state its seed was taken from (The field's generator across a
battle), a catch's too. So `likely` after a failed throw, however that battle ends, and for the Great Marsh's throws,
bait and mud. The engine makes none of them. `confirmed` by `encounter_roamer.py caught`, a write hook from 400 frames
after the step to 300 frames after the player is back in the field: three Master Balls at a wild Pokémon, with no
roamer, one elsewhere and at a roamer. Each time, in order:

1. The throw's draws (0x02236FA3, 0x022377A3, 0x02236FA3).
2. Pokérus's two rolls.
3. The write from 0x0223BF7B of the battle's first state.
4. In the field, the roamers' draw ([encounters.md](encounters.md), Roaming Pokémon).
5. 29 frames on, the people's (0x02065317, 0x0206533F).

**The catch.** The game adds the wild Pokémon to the end of the party after the Pokédex page and the nickname
question (No at (128, 140)). No experience is given for a catch. In the run that caught Starly at 6 of 13 HP (after a
Tackle), the party's third entry held (`confirmed` for those fields, one run):

| Field | Value |
|---|---|
| species | 396 |
| HP | 6 of 13 |
| personality, IVs and PP | the wild battler's |
| trainer id | the player's (0xC8CE7175) |
| experience | 9 (the level-2 total of its growth table) |
| effort values | none |
| section C | its species' name |

Section D's bytes after the trainer's name differ from the player's own entry where the ball and the place met are
expected (`guess`: not decoded). With six in the party, the catch goes to a PC box ([saves.md](saves.md#boxes));
`sim::wild::catchInto` places it there, and refuses a ball when every slot is full.

**Replay** (`confirmed`). `battle_turns.py` throws a ball on every turn in 30 cases from `balls-wild-interp.dst`
(`battle_turns.py state ROM`: `two-wild-interp.dst` with 30 of each ball in the bag), the player at 200 HP:

| Cases | Ball | Setting |
|---|---|---|
| 16 | Poké Balls | full HP; 6 of them with the enemy forced to Tackle |
| 4 | Great Balls | 8 of 13 HP |
| 1 | Ultra Ball | 1 HP |
| 3 | Master Balls | |

`tests/battle_turn_record_test.cpp` plays them as in The engine's turn: **64 of 64 turns the same**, 155 shakes, 29
caught and 35 failed throws after which the wild Pokémon moved (one critical hit, two misses). The three Master Balls
each failed their first shake and caught.

**In the engine.** `battle::step` with `TurnInput::ball` plays steps 1-5 and returns the shakes in `Turn::thrown`;
`BattleState::caught` ends the battle. The throw takes the wild Pokémon's status into the catch value, and the ball's
rate from `sim/battle/balls.cpp`, one rule a ball. Refused: a ball in a trainer battle. `sim::wild::choose` with
`Choice::Kind::Item` takes the ball from the bag (`wild::usable` says why one cannot be used) and on a catch adds the
Pokémon to the party: the player's trainer id, the experience of its level, stages neutral, no nickname (the species'
name stands); the battle ends with `Outcome::Caught`.

**Distribution** (`rng`). `tests/battle_party_test.cpp` throws a Poké Ball (b = 0xC30B) from 20000 seeds and compares
the count of 0-4 shakes with stopping at the first failure, each passing with probability b ÷ 65536. Pearson's
chi-square, 4 degrees of freedom, must stay below 18.47 (p = 0.001); last run 0.13. That tests the engine's draws; the
replay above ties each draw to the game's.

## The Great Marsh's battle

A wild battle met while flag 0x967 is set (a Great Marsh visit,
[script-commands/500-599.md](script-commands/500-599.md), Commands 514 and 795) is the Marsh's: battle type bit 0x20
(`likely`). The player's Pokémon is not sent out and there are no moves or bag.

| Menu entry | Touch |
|---|---|
| Ball | (128, 90) |
| Bait | (40, 170) |
| Run | (128, 175) |
| Mud | (215, 170) |

- **Balls.** The visit's count (save section 6 + 0x98) goes to the battle system's + 0x2414 (the battle generator -
  0x34) as it starts and back as it ends (`likely`: a battle whose second ball caught left 28 of 30). A ball takes
  one before its draws.
- **Two bytes**, both 6 as the battle starts, 0 to 12, kept for the whole battle: the catch byte (context + 0x311C)
  and the flee byte (+ 0x311D). Each indexes the shares below.
- **Start.** As a wild battle's (seed, four draws, the closing pair), then the wild Pokémon's flee test.

| Byte | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 | 12 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Share | 10/40 | 10/35 | 10/30 | 10/25 | 10/20 | 10/15 | 10/10 | 15/10 | 20/10 | 25/10 | 30/10 | 35/10 | 40/10 |

A turn, in this order:

1. The turn's four opening draws (0x0224C6D5), for every action, a run's too.
2. Run: the player gets away, with no more draws.
3. Ball: the catch value is Catching's with a ball rate of 15, and the species' catch rate first × the catch byte's
   share, rounded down; then the shakes (0x0224A939). Four catch. A miss that leaves no ball ends the battle at once.
4. Bait: one draw (0x0224E07F), r % 10. The catch byte goes up by 1, and the flee byte too unless r % 10 is 0.
   Mud: one draw (0x0224E0DF); the flee byte goes down by 1, and the catch byte too unless r % 10 is 0.
5. The wild Pokémon flees if its last flee test said so, and the battle ends.
6. Else the closing pair (0x0225B88F), and the wild Pokémon's flee test for the next turn (0x02260B47): it will flee
   when r % 255 is at most the species' flee rate ([species.md](species.md), +0x18) × the flee byte's share, rounded
   down. Speed plays no part.

So bait makes the catch easier and a flight likelier; mud the other way.

**Its last line** (`confirmed` by `battle_marsh_lines.py`, three seeds each) is an entry of bank 368:

| End | Entry |
|---|---|
| after a run | 781 |
| the wild Pokémon flees (as a roamer's) | 784 |
| the last ball misses | 850 |

**A throw's lines** (`confirmed`, the same script, six seeds a throw; frames from the first line, no key pressed):

| Throw | First | Second, when both bytes move | When only one does (r % 10 is 0) | Second line at |
|---|---|---|---|---|
| Bait | 851 | 852 | 853 | 466 |
| Mud | 854 | 855 | 856 | 326 |

Then 849 if the battle goes on, a missed ball's too, and the menu 163 frames after it; else 784 or 850 in its place.
The second line of a throw whose byte is at its limit is not measured. In play: `playMarshThrow`; it draws no
animation of the throw, only waits as long.

**Evidence** (`confirmed`): `battle_marsh.py` from Route 201 with flag 0x967 set and 30 balls. Its wild Wooper
(species 194, catch rate 255, flee rate 120) made species 115 (45, 150) or 130 (45, 60) in some cases. Each case pins
the battle generator and touches the menu: balls only, bait or mud three or seven times then balls, every kind in
turn, 2 balls left, the wild Pokémon at 1 HP, and runs. Logged: every draw's return address, and the bytes and balls
as it was made. 66 cases, 249 actions: `battle_turn_test` with PT_BATTLE_MARSH plays them all the same, with 26
catches, 42 flights, 3 battles out of balls and 4 runs.

| Changed rule | Actions the same |
|---|---|
| each share at 10/10 above 6 | 238 |
| below 6 | 182 of 200 |
| a Safari Ball at 10 | 223 |
| a flight below F only | 242 |
| without the closing pair | 17 of 189 |
| bait's and mud's second byte always moving | 212 of 242 |
| no end at the last ball | 241 |
| the flee test reading the catch byte | 241 of 242 |
| a run without the opening draws | 245 of 249 |

A logged start, with and without the flag, made the same seed and four draws; with it, the pair and the flee test
followed as the menu came up, and the wild Pokémon's choice read 5 (watch).

The engine plays it in `battle::step` (TurnInput::marsh) and `sim::wild::beginMarsh` and `choose` (Ball, Bait, Mud,
Run), which put a catch in the party or a box with the Safari Ball (5). A flight and the last ball's miss end the
battle as a run; Turn::marsh says which, and gives the balls left.

**At equal speeds** of the lead and the wild Pokémon, the speed sort draws (LR 0x022535C7), as in any battle:

| When | Sort draws |
|---|---|
| the start | one before the pass pair and one after it, before the menu's flee draw, as `battle::begin` does |
| a turn | one after its four opening draws, before even a run, and one after the action |
| a turn, if the battle goes on | two more before the closing pair and one after it, before the flee draw |

`confirmed`: `battle_marsh.py`'s marsh-tie cases, the wild Pokémon's speed written to the lead's (9) after the start,
bait, mud and balls until it flees, and marsh-tierun, bait then a run: 20 of 20 actions the same. Without any one of
the four sorts in a turn, none of them. The start's draws were seen in a run that wrote the speed as the battle set
it: one sort before the pair and one after, as above.

**Not measured:**

- the Great Marsh's own encounters (the engine uses the zone's record);
- the field generator's draws for a throw's picture (the engine makes none);
- a catch or the last ball's miss at equal speeds (the battle is over, so the draws after the action change nothing
  kept);
- a flee rate of 0;
- the Safari Ball's place and terrain in the caught Pokémon's entry;
- Smoke Ball;
- what the field does after the battle (O123).

## A roamer's flight

`confirmed` by `tools/harness/battle_roamer.py` (11 cases) unless a line says otherwise; the explainer named the
tests. A battle with a roaming Pokémon ([encounters.md](encounters.md), Roaming Pokémon) is the wild one, but it
chooses otherwise.

- **Its choice,** each turn as the menu opens: four draws returning to 0x0221FC97, one a move slot. Then it flees,
  unless it is bound, under Mean Look's hold, or the player's battler has Shadow Tag, or Arena Trap and the roamer no
  Levitate. A Flying type is held by Arena Trap too. Staying, it draws once more (0x0221FE13) and takes a usable
  move, each as likely (`likely`). Not asked while a move locks it (`likely`).
- **Its flight** comes at its place in the order, not first: a faster lead's Tackle hits before it. The place is a
  move's, by slot 0's priority (`guess`), then speed. It draws nothing and the battle ends with no closing draws.
- **Held by then:** a Mean Look that lands first in the turn stops it, at a pass of two draws, and the turn ends as
  usual; a binding move the same (`likely`). Shadow Tag and Arena Trap are not asked again (`likely`).
- Sleep does not stop it; nor do paralysis, freeze, confusion or a flinch (`likely`).
- After a run that fails it flees in its turn. After a ball, an item or a switch the same (`likely`).

In play: `chooseRoamer` and `leaves` in `src/sim/battle/turn_other.cpp`.

**Its line** is entry 784 of bank 368, read at its place in the turn (`battle_roamer.py`; `quiet`: with no key
pressed the battle is over 243 frames later, whether it leaves first or after the lead's Tackle). In play
`Turn::foeFled` tells the screen, which else shows the player's own, 781.

## Healing items

The player opens Bag (40, 175), the HP/PP Restore pocket (64, 50), touches an item, Use (110, 172) and a party member
(the first at (64, 40), the second at (190, 50)). Items that only restore HP (items.md, Party use) do this
(`confirmed`, the replay below):

1. As the member is chosen, before any draw of the turn, its HP rises by the item's amount and stops at its maximum.
   For the fighter the battler's HP (+0x4C) is written at once; for another member, the battle's copy of the party
   (0x022C9A48, the second of the three copies of each party entry in RAM while a battle is on).
2. The turn then plays as after a failed ball: the four opening draws, one pair, the enemy's move, the closing pair.
   The item comes first whatever the speeds: with the enemy's speed written as 1 or 200 the heal came before its
   move and the draws were the same.
3. An item that would not help (a member at full HP, or one at 0 HP for an HP item) shows the no-effect message and
   the turn is not used.

| Item | HP given |
|---|---|
| Potion | 20 |
| Super Potion | 50 |
| Hyper Potion | 200 |
| Max Potion, Full Restore | all of it |

**Evidence.**

- A write hook on the battler's HP saw the Potion's heal at the frame after the member's touch, about 600 frames
  before the turn's opening draws.
- Party member 1, written to 5 HP in every copy of its entry, rose to 23 of 23 in the battle's copy only, and the
  turn's draws were the same in shape as for the fighter.
- `battle_turns.py` has 10 cases from `heals-wild-interp.dst` (`battle_turns.py state ROM`: balls-wild-interp.dst's
  start with 30 each of the five items). The player's Pokémon is at 10 of 250 HP (written to the battler and every
  copy of the entry); a Starly forced to Tackle with attack 70 and 200 HP. The player uses the item whenever it is
  hurt as the turn begins and fights with Tackle otherwise. Each item's amount shows on the first turns (Potion: 10,
  18, 26, …; Super Potion: 35, 73, 110; Hyper Potion 198). `tests/battle_turn_record_test.cpp` plays them as in The
  engine's turn: **80 of 80 turns the same**, 78 items used. Which bytes give the amount is `confirmed` with them
  (items.md, Party use).
- The explainer reads that the turn's item action makes no draw and that the bag's screen applies the heal
  (`likely`, it fits).

**The other parts of an item** (`confirmed`, `tools/harness/battle_items.py`, 53 cases of one item each; which bytes
ask for what: [items.md](items.md), Party use). All parts that can act do, as the member is chosen, and the item is
used when one did; else the message shows, and no turn and no draw are taken. A used item's turn has the Potion's
draws.

| Part | What it does |
|---|---|
| **Cures** | clear the status in the battler and in the party's entry: sleep, poison (bad poison and its counter too), burn, freeze or paralysis, by the item. An Antidote on a burn has no effect |
| waking | also clears condition bit 0x08000000 |
| Full Heal, Full Restore | also end the fighter's confusion (condition 0x7) and its attraction (0xF0000); a Full Restore at full HP still cures |
| **Revives** | work only on a member at 0 HP: a Revive gave 11 of 23, a Revival Herb all |
| **PP** | an Ether gives 10 to the move picked and an Elixir 10 to each, up to the move's most (3 to 13, 0 to 10, 30 to 35); the Max ones fill them. The fighter's battler and its entry both get it |
| **X items** | raise the fighter's stage by 1, up to 12: at 12 there is no effect, at 11 it goes to 12 |
| **Dire Hit** (56) | sets condition 0x00100000 |
| **Guard Spec.** (55) | guards the side; a second one has no effect |
| **Friendship** | changes with the item's bytes when another part acted: Energy Powder −5, Energy Root −10, Heal Powder −5 and Revival Herb −15 from 118; each battle item +1 |

X items, Dire Hit and Guard Spec. ask for no member. The X items' stages:

| X Attack (57) | X Defend | X Speed | X Accuracy | X Special | X Sp. Def (62) |
|---|---|---|---|---|---|
| 1 | 2 | 3 | 6 | 4 | 5 |

Guard Spec.'s effect being Mist's, for 5 turns, is `likely` (the explainer's reading); the harness saw only that a
second one is refused. A status, a condition, a stage or equal speeds do not change when the item acts. The message's
wording is not measured.

**In the engine.** `sim/battle_medicine.cpp` has one handler for each part, in the game's order. `sim::wild::choose`
with `Choice::Kind::Item` applies them to the member's entry and, for the fighter, to a copy of the battle; the turn
takes the fighter from it (`TurnInput::treated`) after the enemy has chosen against the battler as it was, and
`Turn::healed` says the HP given. `wild::usable` refuses what would have no effect. PP stops at the move's most, with
its PP Ups. Not played: PP Up, vitamins, Rare Candy, the flutes and the Poké Doll.

## Experience

When the player's side beats a Pokémon, the fighter gains, in this order (`confirmed`, 11 wins in the harness, the
player's Turtwig of `wild-jit.dst` and `battle-jit.dst`, 3 of them the traded cases below; scratch scripts in
`.harness/work/`, not kept):

1. **Experience**: the foe species' experience yield (species.md, +0x09) × the foe's level / 7, rounded down; in a
   trainer battle that × 3 / 2, rounded down again. The experience is that of the species the battle was built with:
   a species id written at battler +0x00 changed the effort values but not the experience.
2. **Traded**: when the party entry's original trainer id (saves.md) is not the player's, × 3 / 2 again, rounded
   down. Changing only the battler's copy (+0x74) changed nothing. The bonus for a Pokémon of another language is not
   tried.
3. **Effort values**: the foe's effort yield (species.md, +0x0A, two bits a stat) added to the entry's (saves.md);
   with a total of 510 nothing is added. What happens when the yield would cross 510, or one stat 255, is not seen:
   the engine adds up to the total and caps each at 255 (`guess`).
4. **Level-up**: while the total reaches the next level's in the species' growth table (species.md, Experience
   tables), the level rises. The stats are worked out again as in The wild Pokémon with each stat's effort value / 4
   added to 2 × base + IV, and HP rises by as much as its maximum did. At each level reached, a move the learnset
   gives at that level goes into an empty slot with full PP.

| Seen | Result |
|---|---|
| Starly (yield 56) at levels 3, 5, 7, 10 and 40 (written at battler +0x34) | 24, 40, 56, 80 and 320 |
| Chimchar (65) in the trainer battle at levels 3, 5 and 6 | 40, 69 and 82 (65 × 3 × 1.5 / 7 would give 41 at level 3) |
| entry's trainer id changed by one bit: Starly at levels 3 and 5 | 36 and 60 |
| the same: Chimchar at level 3 in the trainer battle | 60 (40 × 3 / 2) |
| effort totals of 510 (100, 101, 102, 200, 104, 105 or 255, 255, 0, 0, 0, 0 or 200, 200, 110, 0, 0, 0) | nothing added |
| HP at a level-up | 10 of 23 became 12 of 25 |
| move learnt | Absorb, 71, at level 9 |

`battle::gain` plays this; `sim::wild` calls it when the player wins and gives the result in `Turn::gain`.
`tests/battle_party_test.cpp` replays the 11 wins from the ROM's data (`PT_ROM`): **11 of 11 the same** experience,
level, stats, HP, effort values and learnt move.

**At a faint mid-battle.** When the first of a trainer's two Pokémon faints, the experience is given at once, before
the next comes in, as for a win. `confirmed`: 11 cases, the player's Tackle knocking out the trainer's first at 1 HP
and levels 3, 5, 6, 8, 10 and 12, with the party entry's experience and effort values read after the turn (scratch
copy of `battle_turns.py`, not kept): 40, 69, 82, 111, 138 and 166 gained, a rise to level 6 or 7 with the stats
above. `battle_party_test` has the 8, 10 and 12 as three more rows: **14 of 14 the same**. `sim::wild` gives it there
as at a win. Shared experience, and the items that change it, are in Switching. Not played (O44): the other-language
bonus.

### A fifth move

A move that a new level brings while four are known. `confirmed`: `tools/harness/battle_fifth_move.py`, 7 of 7 cases
of a wild battle: a slot picked, the new move's row, Cancel, no and give up, no twice, and an HM's move, with the
entries read and the moves, PP and PP Ups after. `likely`, the explainer's reading: several moves or members, and
Mimic.

1. At each level, after its line, the moves of exactly that level are gone through in the learnset's order.
2. A known one is passed over; one with an empty slot is learnt with entry 4 of bank 368; one that finds four known is
   asked about before the next level.
3. Then comes the next member that gains.

The entries of bank 368, with the name in buffer 0 and the move in buffer 1 (1186 and 1187 have the move in buffer
0):

| Entry | What it is | Then |
|---|---|---|
| 1178, 1179 | wants to learn it; knows four | 1180 |
| 1180 (1181 yes, 1182 no) | forget one? | yes: 1183 and the list; no: 1184 |
| the list | the four, then the new one | one of the four: 1189; the new one or Cancel: 1184 |
| 1184, 1185 (1186 yes, 1187 no) | give up? | yes: 1188, nothing changes; no: 1178 again |
| 1189, 1190, 1191, 1192 | forgotten (buffer 1 of 1190 is the old move), learnt | the next move |

- The move takes the slot with its base PP and no PP Ups, as 1192 comes up; the other three stay in their places.
- The battler that is out takes it too, but keeps a move copied by Mimic in its slot.
- The list refuses an HM's move, the new one's row included.
- No generator draws.
- An evolution's questions have entries of their own (evolution.md).

`battle::gain` stops at the first such move (`Gain::waits`), `sim::wild::State::learning` holds the members that wait
and `sim::wild::learn` takes each answer: the engine gives all the levels first and asks after them, which changes
nothing it writes. In a double battle the answer comes after the turn, not as the foe falls, so a move forgotten there
is still used if it was chosen for that turn. `tests/wild_learn_test.cpp` has the rules, `battle_screen_test` a battle
with a slot picked and one given up.

## Friendship

At each level a battle gives, the party entry's friendship (saves.md, Party entry: block A +0x0C) rises by a step set
by its value before the rise, and never past 255. There is no draw.

| Friendship before | Step |
|---|---|
| below 100 | **+5** |
| 100 to 199 | **+3** |
| from 200 | **+2** |

`confirmed`: the `friend-` cases of `tools/harness/battle_doubles.py`, the win cases with both player battlers'
entries set to 0, 99, 100, 199, 200, 254 and 255 before a level-up, read after it: 5, 104, 103, 202, 202, 255 and 255;
the older records rose 76 → 81 → 86 over two levels. `battle::gain` plays it. `battle_doubles_test` on the 14 cases:
**28 of 28 turns the same**; with the rise taken out, 17 of 28, and Barry's at Spear Pillar 38 of 48 against 48.

**A faint.** When the player's Pokémon faints, its party entry loses an amount by the foe measured, never below 0.
The battler's own copy keeps its value.

| Case | Loss |
|---|---|
| foe less than 30 levels above | 1 |
| foe 30 or more levels above | 5, or 10 from friendship 200 |

The foe measured is a fixed one: in a single battle the opponent, in a double battle battler 3 when its level is
higher than battler 1's, else battler 1, fallen or not. `confirmed` for single battles:
`tools/harness/battle_friendship.py`, the player's Pokémon at 1 HP and friendship 0, 99, 100, 199, 200 and 255 against
a wild one at level 2, 35 and 36 beside its 6: −1 at 2 and 35, −5, −5, −5, −5, −10 and −10 at 36, 0 staying 0; a hook
on the game's friendship change saw event 6 and no other. The double battle's choice of foe is `likely`, the
explainer's reading. `battle::Turn::faintFriendship` gives the value and `sim::wild` writes it into the entry;
`tests/wild_test.cpp` checks a lost wild battle.

**A leader's battle.** As a battle against a trainer of class 62, 64 to 69 or 74 to 79 starts, before the first
menu, every member of the player's party gains 3, 2 or 1 by band, an egg excepted; either of the two foes' trainers
counts. `confirmed`: `battle_friendship.py`'s `leader-` cases, the battle started by command 229 with both members at
99, 100, 200 and 255:

| Trainers | Classes | Result in the battle's copy of the party |
|---|---|---|
| 246, 250, 261, 315 and 320 | 62, 64, 65, 74 and 79 | 102, 102, 201 and 255, with one call of the game's friendship change, event 3, per member |
| 247 and 290 | 63 and 70 | nothing and no call |

The class list past those seven, and the egg, are `likely`, the explainer's reading. `sim::wild::beginTrainer`
raises the party before it builds the battlers; `tests/wild_kinds_test.cpp` checks it.

**The +1s.** The step of a rise gains 1 for each of these:

- a Pokémon in a Luxury Ball (its entry's ball, D + 0x1B, 11);
- the battle's place is its egg's place (D + 0x16, or B + 0x1C where D + 0x16 holds 3002, the copy for places
  above 2010; saves.md).

`confirmed`: `leader-246-V-lux` and `-egg1` against trainer 246, whose battle's place is 1: member 0 rose to 103 from
99 and to 202 from 200 where member 1 rose to 102 and 201; with egg place 2, to 102. `likely` (the explainer's
reading): a held Soothe Bell then multiplies the step by 3 / 2, rounded down, and losses take none of these; a Soothe
Bell is refused as a hold effect not played.

`battle::raised` plays the +1s from `Battler::ball` and `Battler::eggPlace`, at the battle's place
(`BattleState::place`, from `TrainerStart::zone` or the wild battle's zone). The play fills them: a member read from
the save takes its entry's (`apps::savedBattler`), a catch, a gift and an egg theirs, and a trainer battle a script
starts the zone the player is in.

## Switching

The player touches POKéMON (215, 175) in the bottom screen's menu, the second member (190, 40), then SHIFT (128, 90);
the enemy has already chosen. The switch comes before any move. The newcomer's stages start at 0. The generator
draws, in this order:

1. The turn's four opening draws.
2. One pair from 0x0225B88F (the newcomer's ability pass, as in A whole turn).
3. The enemy's move against the newcomer.
4. The closing pair.

`confirmed` by the turn replay in The engine's turn (6 cases, switch0 to switch5: party member 0 copied to entry 1,
both at 200 HP, a switch on the first turn, moves after). In a trainer battle it is the same: the trainer chose before
it, against the Pokémon that leaves, and its move plays against the newcomer (`confirmed`: `battle_turns.py`'s
tswitch cases, from a trainer battle with two party members, under AI flags 0, 1 and 7: 12 cases, 60 of 60 turns the
same). An item or ability that stops a switch is not tried.

## An action that is not a move

A run, a ball, an item and a switch play the same whatever the two battlers' statuses, conditions, speeds and stages:

- **The action reads no status.** The player's battler makes it asleep, frozen, paralysed, confused or infatuated,
  with none of a move's draws, and its sleep and confusion counts stay. Only the catch value reads the foe's status
  (Catching).
- **The foe's move is as ever**, with its status's draws at their usual place. A foe that raged and chose another move
  loses its condition word, as in a turn of moves (battle-moves.md, Rage).
- **The turn's end is as ever**: poison, a burn, a curse and Leech Seed act, and a battler can faint there.
- **At equal speeds** the sort after the choices compares no such action, so it draws nothing. The later sorts draw at
  a tie as in a turn of moves: one before the action, one before the foe's move and those of the turn's end. The
  sorts read the speeds with their stages.
- **A run's test** compares the speeds without stages or paralysis. At equal speeds the player gets away with no try
  draw.

`confirmed` by `battle_turns.py`, each action from the start of a wild battle. Every turn recorded is the same in the
engine. The explainer had read the rules (`~/pt-explainer/out/o44-refusals.txt`, sections 1 to 3).

| Cases | What | Turns the same |
|---|---|---|
| ailing | sleep, poison, burn, freeze, paralysis, bad poison and confusion on either battler; run, ball, Potion and switch | the runs' 76, the switches' 112, and every ball's and Potion's with an ailment |
| bound | cursed, infatuated, focused, identified, raging and Destiny Bond on either | 117 of 117 |
| speeds | equal speeds, speeds made equal by a stage, and stages that would turn a run's test | 235 of 235 |

**Refused by the engine:**

- any of these while a move holds the player's battler (Bide, a recharge, a rampage), where the game does not ask;
- a switch by a Pokémon that is kept in (below), as in the game;
- a run or a ball with the trainer's switch or item: neither can be chosen in a trainer battle.

### Both sides' actions

A trainer that switches out or uses a bag item does so in a turn in which the player switches or uses one too. Neither uses a move.

| The player | The trainer | Order |
|---|---|---|
| a switch or an item | a bag item | the player's first |
| an item | a switch | the player's first |
| a switch | a switch | the faster of the two that leave first; a draw at equal speeds |

The draws are the opening, one pair for each action, and the closing pair. At equal speeds the order draws once when both do the same
(two items, two switches) and not for an item and a switch, which are not compared; the sort before each action draws as ever.
An item makes no draw for a foe's pick here; in a double battle it makes one. A newcomer meets what lies on its side and its ability is played, as in a switch alone.

`confirmed`: the `acts-both`, `acts-healout`, `acts-item-` and `acts-items-` cases of `battle_turns.py`, 54 cases with each order of speed and
equal speeds, 162 of 162 turns the same. Cases that differ with one rule changed, of these and the 75 below:

| Engine changed | Cases of the 129 that differ |
|---|---|
| a draw for an item's foe pick | 36 |
| an item and a switch at equal speeds draw too | 7 |
| two switches, or two items, at equal speeds do not draw | 10 |

**Kept in.** What stops the player's switch by choice and its run from a wild Pokémon, each tested as it is chosen:

| What | Stops | Not |
|---|---|---|
| a foe's Shadow Tag | both | one that has Shadow Tag too |
| a foe's Arena Trap | both | a Flying type, Levitate |
| a foe's Magnet Pull | a Steel type's, both | any other type |
| Mean Look, a binding move's turns | both | |

`confirmed` by `view_battle_unsaid.py`'s nine `kept-` and eleven `run-` cases, each beside one that differs in the one value
written and is let go. Run Away runs from Shadow Tag (`run-shadow-tag-run-away`). No turn is played and nothing is
drawn: the foe's choice was drawn as the menu opened. `guess`, from the explainer's reading: Ingrain's roots stop both; Magnet
Rise frees from Arena Trap; Gravity puts a flier back within its reach. Not played: the items that free a Pokémon or put it
on the ground (hold effects 63, 106 and 123).

The members' screen says bank 3's 78 for a switch, with the name of the one that is out (seen in `kept-bound`'s picture, the
member chosen renamed). For a run, bank 368's 40 names the wild holder and its ability (39 is the
player's form), and 794 is a hold's. Engine: `mustStay` and `runBarred` (`turn_other.cpp`).

**Experience shared.** A won battle's experience is split equally between the members that were out against the foe
and can still fight, each share rounded down (`confirmed`, one win: a 16 gain became 8 and 8 after a switch on the
first turn; scratch script in `.harness/work/`, not kept). The effort values are not split: each member that gains
has the full yield (`confirmed` below for an Exp. Share's holder).

**Items that change the experience.** `confirmed` by `tools/harness/battle_exp_items.py`, 23 of 23 cases: a member
that wins alone, wild and against a trainer, with one or two others beside it, and two out in a double battle with one
on the bench (`~/pt-explainer/out/exp-share-pickup.txt` said where to look):

1. The foe's experience is its yield times its level over 7, rounded down. Of the members that can still fight, those
   that were out are one group and those that hold an Exp. Share (hold effect 0x33, item 216) another.
2. With no holder the first group splits it all. With one or more it is halved, and each group splits a half; a
   member of both has both shares. Each step is rounded down, and a share is at least 1 (`likely`).
3. Then half again, each time rounded down, for a Lucky Egg (0x42, item 231) held by the member itself, for a
   trainer's battle, and for a Pokémon of another trainer.

- A holder has the foe's effort yield in full, an egg too.
- A fallen member holding an Exp. Share is not counted.
- One at level 100 gains nothing, no effort values either, but is counted: the half it would have is lost.

In the engine: `battle::gains` and `battle::gain` with its `GainTerms`. Several members out and an Exp. Share together
are not run in a single battle (`likely`). A double battle has the same rule for each foe as it falls, with the
standing battlers as the first group; `sim::wild::chooseDouble` gives the bench its part, after the battlers' own of
that turn (the order of their lines is a `guess`). The player's bench beside a partner takes part the same way
(`likely`).

## Items found after a battle

After a won battle, wild or against a trainer, members may find an item, with nothing shown (0x022476F8 in overlay
16). `confirmed` by `tools/harness/battle_pickup.py`, 27 of 27 cases, except where it says otherwise. It sets the
battle's generator as the routine starts and reads the items held and the number of draws after
(`~/pt-explainer/out/exp-share-pickup.txt` said where to look).

- The members go in party order. An egg or a member that holds something makes no draw; one that has fainted or was
  not out takes part.
- **Pickup** (ability 0x35):
  1. One draw, going on only if it is 0 mod 10.
  2. A second draw mod 100, D, picks a column: the first of the nine bytes at 0x0226EAA8 (30, 40, 50, 60, 70, 80, 90,
     94, 98) that is above D. The row is (level - 1) / 10.
  3. The item is entry row + column of the 18 halfwords at 0x0226E66C.
  4. D of 98 or 99 instead takes entry row + 99 - D of the 11 halfwords at 0x0226E590.
- **Honey Gather** (0x76): one draw mod 100, made whether or not it succeeds. Below the row's byte of the ten at
  0x0226EAB4 (5, 10, up to 50) the member holds Honey, item 94.

The draws are the battle generator's, after all of the battle's own. None are made after a catch, an escape or a loss
(`likely`, not run). Double battles are played by the same rule (`likely`). In a Frontier facility's battle the engine
finds nothing (`guess`).

In the engine: `battle::findItems`; the tables come from the player's overlay (`readFinds`).

## Fainting

When a move brings its target to 0 HP:

1. The move draws one value after itself (0x0225B88F) in place of its two pairs or one pair.
2. The action ends with the experience a fallen foe gives, then one draw. A knock-out that ends the battle has none.
3. A second mover that fainted before acting draws one value for its lost action.
4. Where the fallen side has a member to send in, the turn's end still comes for the battler left standing: [the turn's
   end after a knock-out](#the-turns-end-after-a-knock-out), below. There is no closing pair after it.
5. When the player's Pokémon fainted and another can fight, the game asks whether to use the next Pokémon (touch
   (128, 60); Flee below it is not played). The chosen member comes in with one pair (its ability pass), and the next
   turn's choice follows.

The three draws are ability passes: each is one draw for the battler left standing, and none when both are down
(`likely`, from `~/pt-explainer/out/double-faint-draws.txt`, with none for a standing battler with ability 36, 59 or 121;
both down: Aftermath, below).

`confirmed` by the turn replay below, where the generator is compared after each send-in:

| Cases | Setting |
|---|---|
| faint0 to faint5 | the player at 1 HP, the foe at 60, so the player faints on the first turn and its second member fights on |
| faint-slow0 to faint-slow3 | the same with the foe's speed at 200, so the foe moves first and the player's action is lost |

**A faint that ends the battle** (a single battle, the fallen side with no member to send in, won or lost): the game
makes only the faint's own draw, none for a lost action and none in place of the closing pair. The explainer reads the
turn's end checks starting the battle's end before the closing pair is reached
(`~/pt-explainer/out/battle-end-draws.txt`). `confirmed`: the replay now compares the generator at a battle's end too.

| Record set | Same | With the old draws (two after a first mover's faint, one after a second mover's) |
|---|---|---|
| turns_all | 6011 of 6011 | 5925 |
| the touch cases | 912 of 912 | 850 |
| the charm cases | 200 of 200 | 192 |

A faint that leaves a member to send in keeps its draws; a record that ends there may come before the game's closing
draw, so the replay leaves the generator out of that one turn.

### The turn's end after a knock-out

A move, a recoil or a Curse's cost knocks one battler of a single battle out, and the battle goes on. The other one
then has its whole turn's end, as after any turn, before the next member comes in. The next member has no part in it:
sand and Speed Boost first touch it at the end of its own first turn.

- What it touches: poison, a burn, a curse, Leech Seed, sand, Speed Boost, Wish, Future Sight, Yawn, Perish Song, and
  the counts of the weather, the screens, Safeguard, Taunt, Encore and Disable.
- The trainer's side and the player's go by the same rule, and so does a wild foe left standing.
- The survivor may fall in it. With the player's last member gone the battle is lost, though the trainer's fell first.
- A knock-out that ends the battle has no turn's end after it.

`confirmed` by `battle_turns.py`'s cases in the turn replay; the last columns are the engine with a wrong rule:

| Cases | Same | No turn's end | Two draws for the closing one |
|---|---|---|---|
| outlast, 33: a loss on the one left standing, on either side, and the player's last falling to its poison | 103 of 103 turns | 25 of 51 | 8 of 37 |
| counts, 56: each count, over the player's knock-out by a wild foe | 490 of 490 | 423 of 438 | 195 of 244 |
| atend, 20: a bad poison, Speed Boost, and a foe that its poison takes after the player's fell | 58 of 58 | 4 of 24 | 6 of 22 |

- A case stops at a turn it cannot go on from, so a wrong rule plays fewer turns.
- Records made before these did not show the rule: in none of them did the one left standing have a loss to take.
  All of the older single-battle records were played again; five turns came out otherwise, each recorded in the middle
  of a level gained.

**Both fall in one turn**, one to a hit and the other at that turn's end. The second fall changes no draw. With a member
to come on each side both newcomers come in together, with one pair of draws for the two (`confirmed`,
atend-dies-behind: 2 cases, the fall and the two turns after it; the explainer's reading said where to look). A wild
battle ends there and draws nothing more (`likely`: the replay compares no draws in atend-dies-wild, whose number of
draws fits).

**The trainer's side.** A trainer's Pokémon that faints with one more in the party is followed by it with no prompt in
`battle-jit.dst`, and the same draws: one pair as it comes in, then the next choice (`confirmed`, 6 cases,
trainer-next0 to trainer-next5, 31 turns). The experience for the fainted one is given at once: a level-up showed
before the next came in. When the game asks whether the player will switch is open (Not known, below). Which of
several comes next: the next section.

## The trainer's next Pokémon

When a trainer's Pokémon faints in a single battle and two or more members can still fight, the game picks one in two
phases. The explainer read the rule (overlay 16, 0x0225BA88); the cases below confirm it. No draw from the battle
generator is made between the faint and the send-in.

**Phase 1, the type score.**

1. Each member that can fight gets a score: 40 × each chart factor of its first type against the opponent's types, ÷
   10 at each step, plus the same for its second type. A single-typed member counts its type twice. A single-typed
   opponent's type counts once. The sum is kept in a byte: a single-typed member at four times (320) scores 64.
2. The member with the highest score, the earlier on a tie, is sent in if one of its moves is super effective against
   the opponent.
3. Otherwise it is struck out, and the next highest is tried.

What counts as super effective: the move's type against the opponent's types, the factors multiplied. A status move
counts by its type. A move that is ×2 against one type and ×0.5 against the other does not count.

**Phase 2, the damage.** When every member is struck out, each member's best move is scored by a damage estimate, and
the highest comes in, the earlier on a tie. If every score is 0, the first in order that can fight comes in.

| Input | From |
|---|---|
| the moves | the member |
| level, Attack or Special Attack with its stage, types for the same-type bonus | the fainted Pokémon, still in its battler slot |
| Defence or Special Defence with its stage, and types | the opponent |

The steps, each with integer division:

1. stat × power × (level × 2 / 5 + 2)
2. ÷ the defence, ÷ 50, + 2
3. × 15 / 10 for the same type
4. each chart factor ÷ 10

- There is no random factor and no critical hit. A status move scores 0, and a move of power 1 is skipped.
- A Ground move at an opponent with Levitate scores 0. `confirmed`: Spear Pillar's 4 `spear-weak` turns with such a pick.
- Weather, screens, Flash Fire, Adaptability, Normalize and held items change it in the explainer's reading
  (`likely`); the engine refuses those.
- The game keeps the estimate in a byte: the damage is cut to its low 8 bits before the same-type bonus and the chart,
  and the result again after them, so a hit past 255 wraps (`~/pt-explainer/out/partner-pick-607.txt`). `confirmed`
  by Barry's picks at Spear Pillar (battle-doubles.md, Multi battles: the partner's replacement): against Stunky, Take
  Down's 294 wraps to 38 and Close Combat's 260 to 4, so Floatzel's Iron Tail (218) wins, as the game picked in 3
  cases of 3.

**Evidence** (`confirmed`): `tools/harness/battle_next.py` runs 23 cases from `ai-trainer-interp.dst`, all as the rule
says. The trainer's party is edited to copies of its first member with other species and moves. The first member is
put at 1 HP, and the player's Turtwig (grass) knocks it out.

| Case | Result |
|---|---|
| Charmander with Ember, Bulbasaur | Charmander, in either order |
| neither with a super-effective move | Bulbasaur beat Charmander |
| Mega Punch from Squirtle, Tackle, Scratch | Squirtle |
| the player's types written to ground, Rattata and Chinchou on a tie of 80 | the one that came first |
| Sunny Day | made Charmander count |
| against grass and water | Ember did not make Bulbasaur count: Rattata's Body Slam won |
| Pound from Bulbasaur, Tackle from Rattata | Bulbasaur, in either order |
| the score's byte: Kadabra with Psybeam (320, reads 64) and Rattata with Peck (80) at Fighting and Poison | Rattata, in either order; at Fighting alone (160) Kadabra |
| Charmander (320) and Rattata, both with Ember, at Grass and Bug | Rattata |
| Magcargo, both its types at four times (320), and Rattata, both with Ember, at Ice and Bug | Rattata |
| Charizard there (240, the most below the byte's end) and Rattata | Charizard |
| Bulbasaur (60) and Magcargo (64 left of 320), both with Ember, there | Magcargo |

In the last case the Chimchar had used Leer on turn 1, so the Turtwig's Defence stood at stage 5. The game's estimate,
read where it returns, was 4 for Pound and 3 for Tackle, as the steps above give (scratch script, not kept). Without
the stage, both would be 3.

`battle_ai_test` checks `battle::nextMember` on the same 23 cases with the ROM's data, and all 23 agree. Six cases with
three reserves are recorded as `tools/harness/battle_turns.py` records turns. `battle::nextMember` picks the same
member in all six, and all six match turn by turn, with the switch-out test below.

| Cases | Picked by | Member |
|---|---|---|
| trainer-pick-damage0, 1 | damage | Squirtle |
| trainer-pick-type0, 1 (Charmander, Rattata, Pidgey) | the type score | Pidgey |
| trainer-pick-tie0, 1 | the type score | the first of two Pidgeys |

**After a level-up.** When the faint raised the player's Pokémon a level, the estimate reads its new Defence and
Special Defence. `confirmed`: `battle_turns.py`'s pick-level cases, Rattata with Tackle then Squirtle with Swift
behind a first at 1 HP whose level (5 or 8), Attack and Special Attack make the estimates pick one against the
Turtwig's old 11 and the other against its new 13 (level 6) or 14 (level 7). 16 cases, all 16 as the new stats give, 8
of each member, and in format 3 64 of 64 turns the same with the level-up replayed; with no gain before the pick, 1 of
17. `battle_ai_test` checks `battle::nextMember` on the four settings with the ROM's data, 4 of 4. `sim::wild` gives
the experience, then picks.

## Battle style

With the options' battle style SHIFT (options word bit 6 clear, [options.md](options.md)), when a trainer is about to
send in its next Pokémon in a single battle, the game asks whether the player will switch. The bottom screen offers
Switch Pokémon and Keep battling. Switch Pokémon opens the party; the member picked comes in before the foe, with no
turn. With SET (bit 6 set) the game does not ask.

`confirmed` by `tools/harness/battle_style.py` (trainer 195, two Pokémon, the save's party of two Turtwigs, the
generator pinned at the trainer's first Pokémon at 1 HP):

| Style | Seen |
|---|---|
| SHIFT | command 175's routine (0x02247BD4) runs, and the question shows, 17 draws after the pin. Keep battling and Switch Pokémon with the second member both reach the command menu 7 draws later, the same draws |
| SHIFT, after the switch | the player's battler has the second member's HP (23, not 202) |
| SET | the routine does not run, and the command menu comes after 24 draws, 17 and 7 |

So the switch draws nothing, and its newcomer gets no ability pass of its own. With SHIFT, the routine at 0x02250A14
(overlay 16) queues the question's script, 231; with SET it does not run (same run).

- That the game asks only when another member can fight is a `guess` (not run with one); the engine asks only then.
- Not run: a double battle, and experience after the switch; the engine counts both members as out against the foe,
  as a switch by choice does (Switching; `guess`).

The engine: `sim::wild::TrainerStart::shift` carries the style, `State::switchOffered` holds the question, and
`sim::wild::answer` plays the answer (`battle::shiftIn`).

## The trainer's switch-out test

Before each choice of a move, a trainer's AI tests whether to switch its Pokémon out. The explainer read it (overlay
14, 0x022243BC and 0x022241A4) as a chain of tests in a fixed order, the first that decides winning; the readings
below are `likely` except where a run is named. Runs: scratch script `.harness/work/sw1.py` (not kept), and the
recorded cases at the end.

**Effectiveness flags.** The tests ask a helper for a move's flags against a battler: 2 super effective, 4 not very
effective, 8 no effect. They start at 0 and are built row by row in the chart's order:

| Chart row | Change |
|---|---|
| ×0 | sets 8 and clears 2 and 4 |
| ×0.5 | clears 2 if it is set, else sets 4 |
| ×2 | clears 4 if it is set, else sets 2 |
| Levitate against a Ground move | sets 8 |
| Wonder Guard | sets 8 unless the move is super effective |

**The last move.** Two tests read the move last used on the trainer's Pokémon (`ctx` + 0x3064 + 2 × battler) and who
used it (+0x306C). Read at each decision (`confirmed`): 0 and 0xFF when the battle starts and after a new Pokémon
comes in, then the player's move and 0 after the player used one, Tackle hit or missed. It goes back to 0 when the
trainer's Pokémon ends its own action, so the test reads a move only from a player that moved after it (`confirmed`
by the tieswitch cases below: kept over the action, the choices part).

**The chain**, in order:

1. Nothing is tested while no member could come in (not out, not fainted): `confirmed`, a lead with Peck drew twice
   before each choice with one reserve, and nothing with none. A state that keeps the Pokémon from switching (the
   battler's word +0x70 bits 0x2000, 0x4000, 0x8000, 0x04000000, or +0x80 bit 0x0400; the explainer's reading) ends
   it: `confirmed` for 0x2000, nothing drew. So do the opponent's Shadow Tag (23) or Arena Trap (71), and Magnet Pull
   (42) against a Steel type.
2. Perish Song about to end: switch, no draw.
3. Against Wonder Guard (25), when no move is super effective: switch to a reserve with one, no draw.
4. Test c: when every damaging move has no effect on the opponent and there are two or more, a reserve's move that is
   super effective draws % 3 (0 or 1 switches to it), and then one that is neutral draws % 2 (0 switches). A single
   battle reads its one opponent twice, so each such move has two draws before the next is tried. Moves without power
   are passed over. `confirmed` by the 48 `acts-c-` cases, 144 of 144
   turns the same. With one read in place of two, 26 of the 129 cases differ; with no test for a neutral move 15; with the odds of % 3
   turned round 54.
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
below, and logs of the draws in `.harness/work/sw1.py`):

1. The turn's four opening draws.
2. The newcomer's ability pass (one pair from 0x0225B88F).
3. The player's move against the newcomer.
4. The closing pair.

The explainer reads the order and the steps (the switch goes before any move, its action state 15 draws nothing, the
speeds are sorted again before each action with a draw only at equal speeds; `likely`). The newcomer's stages start
at neutral; the one that went out keeps its HP and PP. The last move used on the trainer's Pokémon goes back to 0 with
the newcomer.

**At equal speeds** the turn's opening sort draws as it does before two moves, and nothing else is added.
`confirmed`: `battle_turns.py`'s tieswitch cases, the player as fast as the lead or as the reserve (speeds 5 to 12):
22 cases, 132 of 132 turns the same.

**An opponent with Levitate**: a Ground move of the lead's or a reserve's does nothing to it in the chain's tests,
unless its user has Mold Breaker. `confirmed`: the hover cases, a lead with Earthquake and Scratch, or Mud-Slap, at a
player with Levitate and with Overgrow, and a reserve with Water Gun or Mud Shot: 20 cases, 80 of 80 turns the same.

**A reserve with Levitate** counts as not affected by a Ground last move, in test h's first pass. `confirmed`:
`battle_turns.py`'s levitate cases, a lead with Tackle and a reserve with Ember and Levitate written into its party
entry (a Rattata, Ground's neutral target, and a Gastly), and the same Rattata with Run Away, against the player's
Mud-Slap: 18 cases, 108 of 108 turns the same; with Levitate not read, 48 of 60. Before these cases a reserve copied
the lead's entry, ability included, so earlier records' Gastlys did not have Levitate.

**In the engine.** `battle::step` plays the chain for a trainer before its move choice, and a switch out it decides,
with `BattleState` holding the reserves (battlers with their HP and PP, and their places in the trainer's party) and
the last move; `battle::chooseEnemy` alone refuses a switch. Tests 2, 3 and 6 cannot apply: sleep and Wonder Guard's
battles are not played, and a switch from Perish Song about to end is refused. After a faint, `battle::sendInNext`
picks the next one with `battle::nextMember` from the reserves, with the player's Pokémon as the experience left it
(The trainer's next Pokémon). It refuses what is not measured:

- test c in a multi battle;
- a switch with a forced enemy move;
- the opponent's Shadow Tag, Arena Trap, Wonder Guard, Normalize or Magnet Pull against Steel;
- a reserve holding an item or with Wonder Guard or Normalize;
- the last move after the player's U-turn or Baton Pass, or a Roar at the player, when a test would read it.

**After the player's own switch** the last move is 0 at the next test: the trainer's Pokémon acts after it, and the end of its
action clears it. `confirmed` for a switch on the first turn, before any move; that an earlier move is forgotten too is `likely`
(the explainer's reading). In the 27 `acts-after-` cases every turn played is the same.

**Recorded cases.** `tools/harness/battle_turns.py` counts the chain's draws with the choice they come before. In all
twelve cases with a reserve with Peck, the game switched out at some turn, and the turns after the switch were
recorded too: they match turn by turn.

| Cases | Lead | Reserve |
|---|---|---|
| trainer-lead-peck0 to 2 (three) | Peck | one |
| trainer-immune0 to 5 (test h's % 2) | Scratch and Leer | a Gastly with Peck, which the player's Tackle cannot touch |
| trainer-resist0 to 5 (% 3) | Scratch and Leer | a Geodude with Peck, which resists it |

## The trainer's items

A trainer's record lists up to four bag items ([trainers.md](trainers.md), Trainer record). The explainer read the
decision (overlay 14, 0x022244B0) as running after the switch-out test and before the move's scores. The rules below
are `confirmed` by the cases `items-*` of `tools/harness/battle_turns.py`, which write the four items into the AI's
work area (its pointer + 0x39C, a u16 each) and a count (the byte at + 0x3CD), and copy the battler's HP into the
party entry the heal reads: 295 of 295 turns replay.

**Which slots.**

- Slot 0 is always looked at.
- Slot *k* (1-3) is looked at only while the trainer's Pokémon that can still fight number at most the count − *k* +
  1: with a count of one, slot 1 while one is left; with three, slot 2 while two are.
- The game sets the count to the number of items the trainer has, not to its party's size (`confirmed` for six
  trainers, `battle_doubles.py bags`: 261, five Pokémon and two Full Restores, has 2, and 319, four and two, has 2).
  So a trainer with two items keeps the second until two of its Pokémon are left.
- Slots are looked at in order, and every slot whose test passes is spent: two Potions both go on one heal, which
  gives 20 HP. When more than one passes, the last of them is the one used.

**The tests**, from the item's party-use bytes ([items.md](items.md), Party use):

| Item | Used when | Effect |
|---|---|---|
| Full Restore (item 23) | the HP is above 0 and below a quarter of the maximum | heals all of it and every status |
| an item that heals HP (byte 5's 0x04) | below a quarter, or when the HP missing exceed byte 13's amount (a Potion with 25 missing, not with 20) | heals that amount, or all for 255 |
| a cure (byte 0's bits) | the battler has the status of the lowest bit the item has: a Full Heal (0x3F) is for sleep alone, `confirmed` below | a Burn Heal cured a burn, a Full Heal sleep |
| an X item (the nibbles of bytes 1-4) | on the battler's first turn out only | raises its stat one stage |

| X item | X Attack (57) | X Defend (58) | X Speed (59) | X Accuracy (60) | X Special (61) | X Sp. Def (62) |
|---|---|---|---|---|---|---|
| Stat | Attack | Defence | Speed | accuracy | Special Attack | Special Defence |

- A Full Heal was used on a sleeping Pokémon, and not on one poisoned (at 40 and at 200 of 200 HP), burned, paralysed or
  confused, though in like runs an Antidote, a Burn Heal and a Parlyz Heal were (`foe-` cases of
  `view_battle_items.py`, one run each). Two trainers of the ROM have one.
- An X Attack in slot 0 or 1 was spent by the first Pokémon on turn 0; one in slot 2 with a count of three opened
  after the faint and went to the newcomer on its first turn.
- The X Attack also raised its battler's friendship by 1, from 70 and from 100 (`confirmed`, `pair-items-x`, a double
  battle: a single battle's records do not hold it): bytes 15-17 are the step by band.

**The turn.** The decision draws nothing. A trainer that uses an item makes no move and no draw for one: the item
takes effect, the turn's opening draws follow, then the player's move alone, as when the player uses an item.

The engine plays this in single battles and against two single trainers (`sim::battle::trainerItem`, `useItem`;
[battle-doubles.md](battle-doubles.md#the-foes-bag-items), which also has multi battles). It refuses Guard Spec. (55):
in the game it took the turn and changed no stage, so it acts on the side, not measured. The confusion cure (byte 0's
0x20) is read but not run.

## Prize money

Beating a trainer pays the class's prize rate × 4 × a level (`confirmed` for the rate, one run each, scratch scripts
`.harness/work/pz*.py`, not kept). The rates are one byte per trainer class at 0x02270B20 (overlay 16, offset
0x359E0: `kPrizeRatesOffset`).

| Run on `battle-jit.dst` | Paid |
|---|---|
| as it is: class 63's rate is 25, the Pokémon level 5 | 500 (3,000 to 3,500) |
| the rates of classes 63, 95 and 96 written as 30, 40 and 50 in RAM | 600, so the rival is class 63 |
| the beaten battler's level (+0x34) written as 10 | still 500: the level is not the battler's |

Which level it is when the trainer has more than one Pokémon is open (Not known, below).

**What multiplies it.**

| Case | Paid | |
|---|---|---|
| a double battle against one trainer (class 82, rate 18, level 6) | 864, so x 2 | `confirmed` |
| an Amulet Coin or a Luck Incense held by either of the player's battlers | 1,728, so x 2 more | `confirmed` |
| held by both | 1,728 | `confirmed` |
| its holder has Klutz | 1,728 | `confirmed` |
| knocked off before the first foe falls, in the turn that wins or three before | 864: one held as the battle or the turn began does not count | `confirmed` |
| knocked off after the first foe has fallen, before the other falls | 1,728: a coin held as any foe falls counts to the end | `confirmed`, 6 cases |
| held in a multi battle by the player's battler, by the partner's or by both | 1,760 and not 880, so x 2 | `confirmed` |

By `battle_doubles.py`'s `taken-won-coin-` and `multi-won-coin-` cases. The engine reads
the items as each foe falls and keeps the mark (`BattleState::coined`); in a single battle the same is `likely`.

## Losing

When the player's last Pokémon able to fight faints, the battle is lost (`confirmed`, scratch scripts
`.harness/work/wo*.py`, not kept; `wild-jit.dst` with the player's battler at 1 HP and the foe at 200).

**Money.** The player loses the rate of the badge count × 4 × the highest level in the party, but never more than they
have.

- The rates, by number of badges 0-8, are the bytes at 0x0226E564 (overlay 16, offset 0x33424: `kLossRatesOffset`):
  2, 4, 6, 9, 12, 16, 20, 25, 30.
- The badge count is the number of set bits in the badge byte (saves.md, 0x82).
- The level is the party entry's, fainted members included.
- The battle keeps its own copies of the party, the money and the badge byte; each was written in every copy (found by
  searching RAM for the values).

| Seen | Lost |
|---|---|
| level 6 | 48 of 3,500 |
| level 20 | 160 |
| level 20, badge byte 3 | 480 |
| level 6, badge byte 0xFF | 720 |
| level 6, 30 money | all 30 |
| a fainted level-30 second member, the fighter at 6 | 240 |

**The rival's battle** (trainers 850-852, `battle-jit.dst`) follows the same rule (`confirmed`, one run each way,
scratch script `.harness/work/rlose.py`):

| Run | Result |
|---|---|
| the player's Turtwig written to 1 HP | money from 3,000 to 2,960 (rate 2 × 4 × level 5); the player woke at home, zone 414, at frame 44,640 |
| the rival's Pokémon at 1 HP | the prize paid 500 and the player also ended in zone 414 (frame 45,420), there by the script, not by a loss |

In play, `tests/play_test.cpp` (opening) talks to Route 201's briefcase and runs the scene to its end:

| Starter | Battle |
|---|---|
| the first | beats trainer 851 (prize 500, zone 414, the starter at level 6) |
| the second | loses to trainer 852 (3,000 to 2,960, zone 414, the starter healed) |
| the third | fights trainer 850, whose Turtwig uses Withdraw (Stat-stage moves), to the end |

**Where the player wakes.** The respawn id (saves.md, 0x12E8; 1 in `wild-jit.dst`) names an entry, id - 1, of a
table of 20 16-byte entries at 0x020E97B4 (ARM9 offset 0xE97B4, `sim::kRespawns`):

| Field | Type |
|---|---|
| the inside zone, x and z | u16 each |
| the outside zone, x and z | u16 each |
| lets entering the zone make it the respawn | byte |
| fly point | byte |
| (unnamed) | u16 |

- Id 1 woke the player in zone 414 at (8, 8), a house; written to 2, in zone 420 at (8, 6), a Pokémon Center
  (`confirmed`).
- The live location becomes (inside zone, -1, x, z, 0) and the player faces up (0).
- The record at block 0 + 0x12D0 becomes (outside zone, -1, x, z, 1): (411, 116, 886) for id 1 and (418, 177, 843) for
  id 2, as the table says; what reads it is not known.
- Entering an allowed entry's inside zone makes it the respawn (`confirmed`, one run: after waking in zone 420, the id
  written to 3, the player walked out to zone 418 and back in, and the id was 2 again).

**After the warp.** A black screen shows a message and waits for A. Then a field script runs: number 0x7E4 at home and
0x7E5 at the Pokémon Center (Not known, below, for the other respawn ids).

- At the Pokémon Center the nurse speaks, and the party's HP is full about 569 frames after the A press
  (`confirmed`): the script heals, not the warp, since the party is still at 0 HP 2,000 frames after the warp while
  the message waits.
- At home (`confirmed`, wo13 and wo14 runs from `wild-jit.dst`):
  - With A held 6 frames in every 60, the player lands in zone 414 at frame 2730. Only the zone's own commands run
    there (17, 29, 32, 29, 2).
  - Without A, no other command runs for 1,270 frames.
  - With the press at frames 2880-2885, the script's first command, 96, starts at frame 2901. Then come 94, 94, 95,
    188, 189, 205 and 44.
  - `.harness/states/whiteout-home.dst` is saved one frame before that 96.

**Script state.** Flag 0x961 is cleared and variable 0x403F set to 0: written as set and 7 before the loss, both were
clear after (`confirmed`, one run).

What the battle's last screens draw, and the money message's text, are not followed here.

## A type it cannot touch

In a single and a double battle:

| Move | Draws | Then |
|---|---|---|
| A damaging move played as one hit, at a target of a type it cannot touch; a Ground move at a battler with Levitate plays the same way | its usual draws: the critical hit, the random factor and the accuracy test | nothing: no damage, no added chance and so no draw for one, no pass |
| A multi-strike move at such a target | its count's draws, then the first strike's critical hit, random factor and accuracy draw, and it stops there | Selfdestruct's moves knock their user out as against any target |

`confirmed` by `battle_turns.py`:

| Cases | What they play | Same | With a wrong rule |
|---|---|---|---|
| immune | the wild Starly's Earthquake and Mud-Slap at a Flying player and at a player with Levitate, its Lick at a Normal player, its Thunder Shock at a Ground player, and the player's Tackle at a Ghost Starly | 27 cases, 162 of 162 turns | Levitate not holding: 132 of 137; no draws at such a target: 0 of 27 |
| ghosts (`battle_doubles.py`) | in a double battle, SonicBoom and Comet Punch by battler 0, 1 or 3 at Ghosts | 12 cases, 48 of 48 turns | |
| immune2 | the player's Double Kick and Fury Attack at a Ghost Starly, and the Starly's Selfdestruct at a Ghost player | 18 cases, 81 of 81 turns | no draws at such a target: 9 of 21 |

**Not measured:** Selfdestruct's moves at such a target in a double battle, played as in a single one, and Levitate against a
user with Mold Breaker, refused.

## The engine's turn

### Where it stands

- Single battles play catching, items, held berries and 327 of 470 moves as the game does (a move counts when it
  plays in single battles). The commits kept this count; it last moved on 2026-12-11 (60288ec9), and no tool prints
  it. Move coverage below is another measure.
- Double battles play for all 28 double trainers, and Jubilife's multi battle plays to its end
  ([battle-doubles.md](battle-doubles.md)).

### Replaying every record

`tools/harness/battle_replay.py build --test build/check-sdk/battle_turn_test --at-least N` replays each record in the
current line format. It fails when one differs, when a replay prints no summary, or when fewer than N files replay.

- Before 2026-12-12 the loop used for this matched no file and replayed nothing, so the "every record agrees" checks
  for Wring Out, SolarBeam, Last Resort, Role Play, the ability refusal and Intimidate proved nothing.
- After the Memento fix (d5cf72cb: the other side's PP is spent only when the first mover fainted by Memento, not by a
  crash or recoil), all 137 records agree on 2026-12-12; each of those moves' own records is among them.

### The turn's refusals

Each refusal the recorded games meet, counted on 2026-12-11 by replaying every singles record in the current line
format (89 files under `build/`; older files in another format are left out, as the replay misreads them). The
records are built to avoid refusals, so the counts say little of what play meets.

| Refusal | Turns | Now |
|---|---|---|
| a flinch of a battler with a status | 7 | played for burn, poison and paralysis (Flinching) |
| a combined accuracy stage below 0 | 6 | played, held at 0 (Accuracy and evasion) |
| a crash that knocks its user out | 4 | played (battle-moves.md, Jump Kick) |
| a faint from poison or a burn | 7 | played (Burn and poison) |
| a move with no PP left (Struggle; a trainer's slot without PP) | 0 | played (battle-moves.md, Struggle) |
| a hit at a type it cannot touch, or a Ground move at Levitate | 5 | played (A type it cannot touch) |

After these, no record meets a refusal. The refusals play has still to meet are not counted here.

### Record formats

`battle_turns.py` writes format 3. `battle_turn_test` reads format 2 and format 3.

| Format | Each battler's line | What `battle_turn_test` does with it |
|---|---|---|
| 2 | 30 words | takes the move-effect word and the counter word from the engine; gives no experience |
| 3 | format 2's 30 words, then its personality, IVs, the party entry's experience, six effort values and original trainer's id (zeros for the foe), and its move-effect word | compares the move-effect word; takes the counter word from the engine; gives the fighter its experience as a foe faints (Experience) |
| 4 | adds the counter word, battler +0x8C | compares the counter word's bits for Magnet Rise, Mimic and Embargo |

- Format 3's experience: in full when a trainer's next comes in; only the experience and effort values at the
  battle's last faint, as the record's line is taken before the battler's level rises there.
- A case that edits the player's moves or PP writes them to its party entry too, since a level-up rebuilds the battler
  from the entry.

| Format | Confidence | Evidence |
|---|---|---|
| 3 | `confirmed` | the confko, pick-level, trainer-next and ingrain cases, 283 of 283 turns the same |
| 4 | `confirmed` | the embargo cases (battle-moves-3.md, Embargo) |

### What the engine plays

`src/sim/battle/` ([battle-engine.md](../design/battle-engine.md)) plays a single battle a turn at a time from the
rules on this page:

- the enemy's choice: wild, and the trainer flags of the table above for moves of effect 0, 18 and 19;
- `force_enemy`, an input that replaces the choice after the AI has drawn;
- turn order, damage with stages and critical hits, accuracy, PP and the draws of a turn.

Anything not measured is refused with an error that names it:

- other move effects;
- a speed tie;
- the trainer AI's flag 2 with most stat raises (Flags 2, 3 and 10 with stat moves);
- flag 7 with only status moves;
- a trainer flag not in the table;
- a fleeing trainer.

### The record test

`tools/harness/battle_turns.py compare ROM` plays 134 cases in the game: interpreter, the battle generator pinned, the
player using slot 0 every turn, the enemy forced in 20 of them.

| Cases | Count | Section |
|---|---|---|
| wild and trainer, as the battles come, with the trainer's four moves, with the player at level 30 and attack 60, and with both sides at 200 HP for long battles | | |
| wild, the player touching Run every turn: speed 50 or 30 against 100, 150 against 100, and Run Away | 12 | |
| from `two-wild-interp.dst` (a party of two, made by `battle_turns.py state ROM`): a switch on the first turn | 6 | Switching |
| from `two-wild-interp.dst`: the second member sent in after a faint | 10 | Fainting |
| trainer, with a copy of its Pokémon as a second (written into both copies of its party in RAM, 0x022A94D4 and 0x022C9FF8, the count in the word before each), its first at level 2 and 1 HP | 6 | Fainting |
| as those, with three reserves | 6 | The trainer's next Pokémon |
| trainer, one reserve and a first that tests a switch out | 15 | The trainer's switch-out test |
| a ball thrown every turn | 30 | Catching |
| healing items used | 10 | Healing items |

It records the battlers and the generator at the end of every turn. `tests/battle_turn_record_test.cpp` then plays
each case in the engine from the same start and seed and compares, turn by turn:

- both battlers: HP, PP, stages and every other field, the status word too;
- who moved first, or whether the player got away or caught the Pokémon;
- the generator (not when a faint ends the battle).

Last run, every case of the file at once (these and the stat-stage, Quick Attack, paralysis, confusion, drain, sleep
and Thunder Wave, flinch, fixed-damage, multi-hit, recoil, swift, burn, wheel, poison, stomp, wrap, drop, bide and flag
cases: 584 cases): **3930 of 3930 turns the same**; none refused. Among them:

| Event | Count |
|---|---|
| critical hits | 246 |
| misses | 479 |
| faints | 92 |
| turns forced against the AI's choice | 53 |
| runs | 31, of which 12 got away |
| switches | 6 |
| send-ins after a faint | 26 |
| trainer switches out | 11 |
| balls thrown | 64 (155 shakes, 29 caught) |
| items used | 78 |
| paralysed by Thunder Shock | 8 |
| fully paralysed | 42 |
| confused | 51 |
| self-hits | 57 |
| drains | 71 |
| statuses given by a move | 92 |
| turns asleep | 91 |
| flinch chances passed | 69 |
| strikes of multi-hit moves | 179 |
| recoils | 63 |
| losses to poison or a burn | 122 |
| losses to a hold | 67 |
| stat drops by chance | 81 |
| Bide releases | 22 |

### Stat-stage cases

`battle_turns.py record ROM --cases stat-` plays the stat-stage cases alone (Stat-stage moves): 48 cases, 18 moves used
by the player, and the wild Starly's or the trainer's stat moves (flags 0x23). Last run: **408 of 408 turns the same**.

### Move coverage

wild_test's moveSurvey (`tests/wild_items_test.cpp`, with PT_ROM) prints "single battles play N of M move records",
M the records with PP (470): N is the sum of the effect families in its own list, not every move the engine plays.
The rows below are its count of 2026-12-08 (3dee5ed3), 225. Its list (it now names Aqua Ring and Follow Me too) and
`battle::damaging`, which it counts with, have changed since, so the count today needs a build and a run:

| Moves | Count |
|---|---|
| damaging moves, among them effects 0, 103, 6, 76, 3, 31, 48, 17, 2, 4, 125, 150, 42, 68-73, 146, 274, 198, 229, 44, 45, 128, 219 and 158 | 143 |
| the stat-stage moves, Captivate among them | 35 |
| effect 49 | 3 |
| effects 1, 67 and 66 | 12 |
| effect 87 | 2 |
| effect 29 | 12 |
| effects 113, 106 and 25 | 6 |
| effect 148 (Future Sight, Doom Desire) | 2 |
| SonicBoom, Bide, Lucky Chant, Lock-On, Teleport, Focus Energy, Mud Sport, Imprison and Magnet Rise | one each |

`tests/wild_items_test.cpp` (moveSurvey, with PT_ROM) counts which effects the early game's Pokémon use: 273 wild
Pokémon (grass slots of level 15 or less, their last four moves) and 414 trainers' Pokémon (trainers whose Pokémon are
all level 22 or less). A Pokémon counts once per effect. The most used:

| Effect | Pokémon |
|---|---|
| plain damage | 430 |
| 19 (Leer, Tail Whip) | 245 |
| 103 (Quick Attack's priority) | 244 |
| 18 (Growl) | 95 |
| 3 (drain: Leech Life, Absorb) | 70 |
| 49 (Supersonic, confusion) | 59 |
| then 106, 109, 156, 100, 76, 201, 210, 31 (flinch), 6 (paralysis chance), 11 (Withdraw, Harden) | each 29 to 47 |

### Trainers

- `sim::wild::beginTrainer` begins a single battle against a trainer's first Pokémon ([trainers.md](trainers.md),
  Building a trainer's Pokémon) with the trainer's AI flags and the critical-hit draw off, as in the first trainer
  battle (O38).
- A turn with a held item the engine does not play (see battle-moves.md, Held items) on either side is refused.
- When a trainer's Pokémon faints and others are left, the experience is given (the fighter's battler takes a
  level-up, its stages kept) and the one `battle::nextMember` picks against it comes in (`battle::sendIn`, side 1;
  The trainer's next Pokémon).

### From the field

- `battle::begin` starts a battle as "The battle's start" says: the seed, then six draws (eight when the speeds are
  equal, Turn order).
- `sim::wild` ([encounters.md](encounters.md), The engine's rule) begins a wild battle after an encounter with the
  party's first member able to fight: a `guess` for parties of more than one; an egg is not able (`battle::able`),
  also a `guess`.
- It begins it with the critical-hit draw on (bit 0 of +0x240C is clear in every wild battle seen, O38).
- It plays turns with the player's move slot. When either side faints it writes the fighter's HP and PP back to its
  party entry; when the player runs away the battle ends the same way (Running, above).
- When the player's fighter faints and another member can fight, it waits for a switch (`wild::waiting`).
- A switch on a turn (`Choice::Kind::Switch`) is played as in Switching, and a win's experience is shared among the
  members that fought.
- The seed is the game's only when pinned (O43).

`tools/harness/battle_walk.py` records 24 walks into Route 201's grass and the first turn of the battle each starts;
`tests/play_test.cpp` replays them through `apps::Game` with the same pins: **24 of 24 the same**, the steps, the
battle, both battlers at the start and after the first turn, three of them speed ties.

## A scripted wild battle

**Command 701** (`701 species level`, two 2-byte operands) starts a battle with one wild Pokémon, such as the Drifloon
at the Valley Windworks. 13 uses in the ROM with species 377-493 and levels 1-80, from
`tools/re/survey_script_commands.py`.

Run: `tools/harness/battle_scripted.py` rewrites the test-bed script after its 73 to `701 425 15` with the field
generator pinned to 0x12345678, and logs the field generator's writes until the battle's generator is seeded.

| What the run shows | Confidence |
|---|---|
| The wild Pokémon takes 16 field draws, as an encounter's does after its slot draw: the nature draw (0x02241B23), personality halves (0x02074057, 0x0207405D) until the personality's nature is the drawn one (6 tries here), the two IV words (0x02073F4D, 0x02073F8F) and one more (0x02077F1F). Personality 0x768710E8 and IVs 0x1211185A, as `battle::wildPokemon` builds from the same seed | `confirmed` |
| The battle's generator is seeded from 0x0223C323 and then draws 4 times (0x022542D7), as an encounter's battle | `confirmed` |

The explainer's reading (`~/pt-explainer/out/command-701.txt`), `likely`, not run beyond the draws above:

- Each operand may be a variable.
- The battle is type 0, so the player may run and catch, and critical hits draw.
- The place and terrain come from the map and the tile as for an encounter.
- The build reads party slot 0 as the lead even when it has fainted; a Synchronize, Cute Charm or Compound Eyes lead
  changes the draws.
- The last draw (0x02077F1F) is the held item's.
- The result goes to the script's slot 0x17, which command 236 turns into 0x800C: 0 for a loss, 1 for anything else.
- A loss neither heals nor whites out; the script runs 235 itself.

`sim::wild::beginScripted` begins one:

- the Pokémon from `battle::wildPokemon`, against the party's first member able to fight;
- the place and terrain of the zone and tile, and the step counter kept;
- it refuses a slot-0 lead of those three abilities;
- the held item is not kept, as in an encounter.

**Command 793** (`793 species level`, the level in the low byte; its one use is the Distortion World's Giratina, 487 at
level 47) starts the same battle with the wild Pokémon in Giratina's Origin form (form 1); 792 gives the Altered form.

Run: `battle_scripted.py ROM 487 303 12345678 793`, and the same with 792. Both foes have personality 0x768710E8, IVs
0x1211185A (the 16 draws of 701), moves 466, 246, 337 and 467, HP 210/210, and are Ghost and Dragon.

| | 793 | 792 |
|---|---|---|
| Attack to Special Defence | 129, 90, 90, 118, 103 | 108, 108, 90, 99, 122 |
| Ability | 26 (Levitate) | 46 (Pressure) |

So the form is set after the build, as `sim::form::setForm` does (saves.md, Forms): the draws and moves are the
species', the stats and ability the form record's. `confirmed`: `wild_test` with the ROM begins it with
`beginScripted` and a `WildForm` and gets the harness's numbers; with the form not applied, 4 checks fail.

Where the form comes from (forced on the foe's first member by 793's setup) is the explainer's reading (`likely`).
Play does not pass a form to `beginScripted` yet.

## Abilities

The engine plays an ability, refuses it where it acts, or refuses a battler that has it. Before this table an ability
the engine did not play was ignored, so a battle could go out of step with the game with no refusal (a Turtwig given
Huge Power dealt the game's damage, not the engine's).

- A battler whose ability is in the table refuses the battle as an unplayed move does: at each turn's start, and at
  the turn's end for an ability that acts with a status.
- The table is in data.cpp (`abilityPlayed`).
- What each ability does is public knowledge, a `guess` for each until a harness run plays it.

| How the engine takes it | Abilities |
|---|---|
| Refused always (`kUnplayedAbilities` in data.cpp) | Wonder Guard, Forecast, Download, Iron Fist, Poison Heal, Slow Start and Bad Dreams |
| Played below | Adaptability, Marvel Scale, Dry Skin, Filter and Solid Rock, Tinted Lens, Color Change, Normalize, Rough Skin, Speed Boost, Anger Point, Scrappy, Forewarn; Huge Power with Pure Power; Poison Point and Aftermath (effects_touch.cpp) and Tangled Feet (damage.cpp) |
| Played in their own sections | Skill Link (Multi-hit moves), Compound Eyes and Truant (below); Early Bird (Sleep); Lightning Rod (battle-doubles.md, Lightning Rod) |
| Refused only where they act | Plus, Minus and Storm Drain in a double battle; Gluttony and Unburden with a held item; Aftermath as its battler faints from Counter, Metal Burst, Bide or U-turn; Shadow Tag, Arena Trap and Magnet Pull at a run or a switch |
| Played or refused where they act, by the code that reads them | the rest, among them the pinch abilities, Levitate, Synchronize and the weather abilities |
| Act once the battle is won | Pickup and Honey Gather (Items found after a battle) |
| Do nothing the battle reads (`guess`) | Stench, Illuminate and Anticipation |
| Acts only on the one-hit moves (battle-moves.md, Horn Drill) | Sturdy |

Single-battle trainers with nothing refused up front: 722 before the table, 490 with it; then, as each was played:

| Played | Trainers |
|---|---|
| Intimidate and Natural Cure | 570 |
| Static | 598 |
| Thick Fat | 616 |
| Cute Charm | 634 |
| Rivalry | 662 |
| Soundproof | 674 |
| False Swipe and Pressure | 682 |
| Hustle and Pure Power | 701 |
| Flame Body and Steadfast | 711 |
| the weather abilities | 719 |
| Water Absorb and Volt Absorb | 722 |
| Technician | 723 |

- Speed Boost, the one ability left on 2026-12-12 in the ranking by the single-battle trainers it holds up
  (`PT_RANK_MOVES`: 5 trainers, 1 alone), is played now (turn_end.cpp; Rough Skin and Speed Boost).
- Simple, Unaware and Effect Spore, played next, held up no trainer alone but wild Pokémon, Route 201's Bidoof among
  them.
- None of the recorded battles (build/*.txt) but the static, fat, charm, rival, sound, pressure, attack, flame,
  steadfast, weather, absorb, tech, unaware, simple and spore cases holds one.

### Abilities at an added chance

The draw a damaging move makes for its added effect (0x022538B3, or 0x02247E5D for the fangs) is made whatever the
abilities are:

| Ability | On | Effect |
|---|---|---|
| **Shield Dust** (19) | the target | drops what the draw gives, silently: a flinch, paralysis, burn, poison, freeze, confusion or a stat drop |
| **Inner Focus** (39) | the target | drops a flinch alone |
| **Serene Grace** (32) | the user | doubles the chance |

| Battle | Confidence | Cases | What they play | Same | With a wrong rule |
|---|---|---|---|---|---|
| single | `confirmed` | `battle_turns.py`'s dust, inner and grace cases, 300 HP | Bite, Stomp, Spark, Poison Sting, Ember, Ice Beam, Dizzy Punch, Iron Tail, Rock Tomb, Thunder Fang and Metal Claw for the player against the wild Starly, and a faster Starly's Bite at a player with Shield Dust or Inner Focus, or with Serene Grace itself | 93 cases, 558 of 558 turns | below |
| double, a flinch | `confirmed` | `battle_doubles.py`'s chance cases | Bite and Twister (both foes) at a Magnemite with Shield Dust and a Ralts with Inner Focus, the foes' Bites at player battlers with them, and Bites with Serene Grace | 16 cases, 80 of 80 turns | no draw: 24; the abilities ignored: 65; the chance not doubled: 76 |
| double, the other chances | `likely`: the engine plays them by the same code | | | | |

In the single cases each wrong rule goes out of step in the same record:

- With no draw at Shield Dust or Inner Focus, every one of their 13 groups does, most in the first turn; with the two
  ignored, all 13 do too.
- With the chance not doubled, the grace cases of a flinch, poison, freeze, confusion and a stat drop do; so do those
  of a burn, a paralysis and a rise of the user's own stats, which took nine cases each to show it.
- Rock Tomb's chance is 100 already, so its cases show only the draw.

`likely`: Shield Dust leaves a rise of the user's own stats alone (the explainer's reading, `effect-138.txt`). The
other readings: `burn-poison-swift-stomp.txt`, `stat-drop-chance.txt`, `effect-5.txt` and `effect-139.txt` in
`~/pt-explainer/out/`.

### Adaptability

**Adaptability** (91): a move of one of its holder's types does double damage in place of half again
(`~/pt-explainer/out/story-batch3-victory-road.txt`). The AI reads it in flag 1's type reading (Flag 1's type
reading).

`confirmed` by `battle_turns.py`'s adapt cases: the player's battler given it using Tackle and Razor Leaf, and the
trainer's using Ember beside Tackle under flags 0 and 0x01: 36 of 36 turns the same; with half again in place of
double, 12 of 20.

### Dry Skin

**Dry Skin** (87). No draw.

| Case | Rule |
|---|---|
| A Fire move at its holder | power × 125 / 100, truncated to 16 bits, after the Sports' halving and before the attacker's next ability |
| A Water move with power at its holder | taken as Water Absorb takes it: a quarter of the maximum HP healed (at least 1, within the maximum) and no damage |
| Mold Breaker | ignores both rows above |
| Turn's end, in sun | a standing holder not underground or under water loses an eighth of its maximum HP, at least 1 |
| Turn's end, in rain | one below its maximum heals an eighth, at least 1 |

The explainer reads the three at 0x0225A93A, in the absorb test and in command 109 (`likely`;
`~/pt-explainer/out/places-a-d-at-671eede7.txt`).

`confirmed` by `tools/harness/battle_dryskin.py`, a wild battler given Dry Skin: the player's Ember, also from a Mold
Breaker player; the player's Water Gun at 100 of 200 HP and at full; the wild one's Rain Dance or Sunny Day at 100 of
200 HP and in rain at full: 18 cases, 69 of 69 turns the same. With × 1 in place of × 1.25, 9 of 13 fire turns; with
neither the absorb nor the rain heal, 37 of 45.

Refused:
- a faint to sun's loss;
- Technician, a pinch boost and Normalize beside the Fire step (their order not measured);
- a Water move's damage at it, which only an estimate asks for.

The AI's terms for it are not played.

### Marvel Scale

**Marvel Scale** (63) (`~/pt-explainer/out/story-batch4-league-225-227.txt`):

- A holder with a status (sleep, poison, burn, freeze or paralysis) takes physical hits on its Defence × 150 / 100,
  rounded down, before the stage.
- Mold Breaker ignores it.
- Special hits are untouched.
- The AI's damage estimate takes the changed Defence: the marvel-ai cases below; ai_estimate.cpp's estimate calls
  damage.cpp's damage, which applies it.

`confirmed`:

| Cases | What they play | Same | With a wrong rule |
|---|---|---|---|
| `battle_turns.py`'s marvel | the player's Tackle at the trainer's Pokémon given it with no status, poisoned and paralysed, and from a player with Mold Breaker | 15 cases, 45 of 45 turns | without the × 1.5: 25 of 32 |
| marvel-ai | the trainer's Strength beside Swift under flags 0x03 at a Normal player given it: Strength on every turn with no status and Swift on every turn poisoned, as the engine chose | 12 cases, 36 of 36 turns | without the × 1.5: 18 of 24 |

So the AI's estimate takes the same Defence. Selfdestruct at a holder with a status is refused, not measured.

### Filter and Solid Rock

**Filter** (111) and **Solid Rock** (116): a super-effective hit's damage, when not 0, × 3 / 4 at the end, at least 1;
Mold Breaker ignores them. No draw (`~/pt-explainer/out/story-batch2-c.txt`).

- The trainer AI's damaging moves at a target with either are refused: whether its estimate counts them is not
  measured.
- `confirmed` for Filter by `battle_turns.py`'s filter cases, the wild Starly with it against the player's ThunderShock
  and Tackle: 8 cases, 32 of 32 turns the same; without the factor, 16 of 20.
- **Not measured:** Solid Rock (played as Filter).

### Tinted Lens

**Tinted Lens** (110). A hit of its holder's that the type chart makes weak, a half or a quarter, does twice the damage, after Filter's
and Solid Rock's share. No draw. A fixed damage stays as it is, and the trainer's AI estimates its own hits with it.

`confirmed`: `battle_turns.py`'s tinted cases, a holder on either side with Tackle, Water Gun, Ember, Fury Attack and Sonic Boom at a half, a
quarter, evenly and at twice, and a trainer's holder choosing under flags 0x01 and 0x07: 140 of 140 turns the same. Without it, 67 of 90;
with every hit doubled, 66 of 85.

### Color Change

**Color Change** (16). A holder that stands after a hit that dealt damage takes the move's type for both its types, and its line names it.

| Rule | Value |
|---|---|
| Draw | none; the ability's pass |
| The move's type | Hidden Power's own; Normal under its user's Normalize |
| Leaves it as it is | a move of a type it has already, Struggle, a hit a substitute takes, its own hit in confusion |
| A move of several strikes | the first strike changes it, so the next meet the new type |

`confirmed`: `battle_turns.py`'s colour cases, a holder on either side met with Water Gun, Ember, Tackle, Double Slap, Sonic Boom, Hidden Power,
Growl and Struggle, behind a substitute, confused, and a trainer's choice at one: 176 of 176 turns the same. Of 167 of these, those without
Struggle, the holder keeping its types leaves 36 of 76, one type alone changed 36 of 76, and a change to a type it has 158 of 164.

### Normalize

**Normalize** (96). Every move of its holder's is a Normal move, Hidden Power too (Struggle has no type): for the chart, the same-type boost and
what the ability of its target does with a type. No draw.

`confirmed`: `battle_turns.py`'s normalize cases, a holder's Water Gun at Fire, Ghost, Rock and Grass types, by a Normal and a Water user, its Hidden
Power at a Rock type, its Thunder Wave at a Ground and a Ghost type, and a wild holder's Ember: 54 of 54 turns the same. With the moves
keeping their types, 3 of 29.

### Rough Skin and Speed Boost

No draw for either.

| Ability | Rule | Refused |
|---|---|---|
| **Rough Skin** (24) | after a hit with a move that touches lands on its holder and deals damage, the toucher, standing and without Magic Guard, loses an eighth of its maximum HP (at least 1) (`~/pt-explainer/out/story-batch4-league-225-227.txt`) | one that falls to it at a strike of a move of several |
| **Speed Boost** (3) | at each turn's end, after Ingrain's heal, its standing holder's speed rises by 1, not past +6; not on the turn its holder is switched in, by either side (`~/pt-explainer/out/story-batch2-a.txt`) | |

`confirmed` by `battle_turns.py`'s marsh cases, the wild Starly or the player's battler with either against Tackle, and
Rough Skin against ThunderShock, which does not touch: 15 cases, 75 of 75 turns the same; without both, 24 of 35.

When its holder comes in:

| Way in | First rise | Cases |
|---|---|---|
| the player's switch by choice | at the end of the next turn, `confirmed` | boost-in, 3; trace-in-boost, 2, where Trace copies it as its holder comes in |
| the trainer's switch out | at the end of the next turn, `confirmed` | boost-trainer, 4, of which two switch |
| the trainer's next after a faint | at the end of its own first turn, `confirmed` | atend-next-boost, 2 |

The engine plays all 11 cases the same, 52 of 52 turns; with a rise on the turn of the switch, 26 of 33 (a case stops at its
first turn that differs).

### Shed Skin and Hydration

| Ability | Rule |
|---|---|
| **Shed Skin** (61) | at each turn's end, for each standing holder with a status, one draw at its own step, where Speed Boost's is: draw % 10 below 3 ends the status. It comes before the holder's poison or burn hurts, so a cure spares it that loss. No draw with no status |
| **Hydration** (93) | at the turn's end in rain, a standing holder's status ends, with no draw, before poison or a burn hurts. Without rain it does nothing |

Both end any status, the whole word with Toxic's count, and leave confusion.

`confirmed` by `battle_doubles.py`'s `shed-` and `hydrate-` cases, both foes or both the player's with the ability and a status as
the first turn begins, the six statuses: 107 of 108 turns
the same in the engine. The other's draws agree; a level gained at its end reads a maximum HP the case did not set.

| Engine changed to | Of the 108, the turns that differ |
|---|---|
| no Shed Skin | 36 |
| Shed Skin cures in 4 of 10 | 2 |
| Shed Skin always cures | 29 |
| no Hydration | 11 |
| a draw for Hydration | 11 |

**Not measured:** Hydration under Cloud Nine (no cure in the engine), and on the turn the rain ends (none).

### Aftermath

**Aftermath** (106): when its holder is knocked out by a move that touches, the mover loses a quarter of its maximum HP,
at least 1 and no more than it has.

| Point | Rule |
|---|---|
| no loss | a mover with Magic Guard; Damp on the holder's side or the mover's, on a battler still standing; a fall to poison |
| the mover falls too | after the holder; in a single battle with both down the faint's own draw is not made |
| moves of several strikes | the loss comes with the strike that knocks out, the last |
| moves with their own damage | Seismic Toss, Super Fang, Counter, Bide and U-turn bring the loss too; a U-turn's user loses it before it goes back |
| draws | none |

The explainer's reading said where to look (`~/pt-explainer/out/o44-refusals.txt`, section 9); by it, unlike the rest
here, Mold Breaker does not stop the loss (`likely`). `confirmed` for the table by the aftermath cases:

| Engine | `battle_turns.py`, 48 cases | `battle_doubles.py`, 24 cases |
|---|---|---|
| as it is | 57 of 60 | 45 of 45 |
| no loss | 16 of 51 | 41 of 45 |
| the loss from any move | 54 of 60 | 45 of 45 |
| Damp does nothing | 54 of 60 | 43 of 45 |
| Magic Guard does nothing | 54 of 60 | 45 of 45 |
| the faint's draw made with both down | 43 of 60 | 45 of 45 |

- The three turns that are not the same are aftermath-mine-0 to 2: the record was taken after the battle's memory was
  freed, so the wild foe's HP reads wrong. The draws agree, and aftermath-mine-next plays the same fall in full.
- With both down and a member to come the replay leaves the draws out, as for any such faint (Fainting).

**Not measured:** whether the faint's draw is also not made when Self-Destruct or recoil takes both (`guess`: the engine
makes none).

### The touch abilities in a double battle

The touch abilities (Static, Rough Skin, Effect Spore, Poison Point, Flame Body, Cute Charm) act as in a single battle,
on the attacker and the defender of each hit: the after-hit routine has no test of the battle's kind, and Cute Charm
compares only the holder's gender and the attacker's (`likely`, `~/pt-explainer/out/battlekind-refusals-b2483408.txt`).

`confirmed` by `battle_doubles.py`'s touch cases, each ability on both foes against the player battlers' Tackle and on
both player battlers against the foes' Tackle, at 999 HP: 48 cases, 288 of 288 turns the same.
With the touch abilities not acting in doubles, 60 of 288 (run while the next section's 39 turns were refused).

### The touch at a move of several strikes

A touch ability acts after each strike that deals damage, before that strike's pass, with its usual draw. `confirmed` for
Cute Charm in a double battle: `veilstone3` turns 5 to 8, two of them with such a strike. For the other touch abilities
and in a single battle it is `likely`, the same step. Refused: a user put to sleep between two strikes.

### Synchronize after a touch

When a touch ability gives a toucher with Synchronize poison, a burn or paralysis, the ability's holder takes the same
status, with no draw.

| Point | Confidence |
|---|---|
| The holder takes the status, no draw more or less | `confirmed`: the touch cases in which the foe Ralts, with Synchronize, touches a player battler with Static, Flame Body, Poison Point or Effect Spore; without the rule 15 of their turns differ |
| Nothing happens to a holder with a status | `likely`, `~/pt-explainer/out/spread-sync.txt` |
| The holder's type, ability, Leaf Guard in sun and Safeguard keep it off as they keep off the touch's own | `guess`: the engine plays it so |
| Effect Spore's sleep does not come back | `likely`, the same file: the statuses passed are poison, burn and paralysis |
| Synchronize is shown to the AI (The AI's memory of an ability) | `likely`: no recorded turn depends on it |
| A single battle does the same | `likely`: the same routine; no record |

### Anger Point and Scrappy

No draw for either.

| Ability | Rule | Source |
|---|---|---|
| **Anger Point** (83) | a critical hit its holder survives sets its attack stage to +6 | `~/pt-explainer/out/draws-208-215-sunyshore-tower.txt`: the critical-hit message's script, below stage 12 only |
| **Scrappy** (113) | its holder's Normal and Fighting moves reach a Ghost, as through Foresight's mark; no AI test | |

The engine plays Scrappy where it does nothing, and refuses its Normal or Fighting move beside a Ghost, and the
trainer AI with it at a Ghost.

`confirmed` by `battle_turns.py`'s r210ab cases, the wild Starly with either against the player's Slash with Focus
Energy's mark, five turns: 16 cases, 80 of 80 turns the same, 33 critical hits; without Anger Point's raise, 54 of 62.

**Not measured:** Scrappy at a Ghost (refused); Anger Point in a double battle, or on a hit that knocks its holder out
(nothing happens there in the engine).

### Forewarn

**Forewarn** (108), as its battler comes in:

1. The foes' standing Pokémon's moves are scored: a move of power 1 by its effect (one-hit knock-outs 150; Counter,
   Mirror Coat and Metal Burst 120; any other 80), any other move by its power.
2. Each move that ties the best score so far draws once; the draw picks only the move shown.
   The best begins at 0 and an empty slot scores 0 as a status move does, so every slot draws until a move scores.
3. With no move scored (status moves only), one of the foe's moves is drawn, in a double battle after a draw for the foe.

`confirmed` for the ties: `battle_turns.py`'s forewarn cases, a reserve with Forewarn coming in as Intimidate's do,
against Tackle alone, Pound and Scratch, Tackle with both, Counter and Mirror Coat after Tackle, and Horn Drill after
Tackle: 19 cases, 76 of 76 turns the same; without the draws, the 11 with a tie differ on their first turn. The rest is
`confirmed` by the forewarn cases of `battle_openings.py` ([battle-doubles.md](battle-doubles.md), The opening).

### Frisk

**Frisk** (119), as its battler comes in, shows a foe's held item. In a double battle where both foes stand and both hold
one, a draw picks which. With one item or none, and in a single battle, nothing is drawn. `confirmed` by the frisk cases
of `battle_openings.py` ([battle-doubles.md](battle-doubles.md), The opening).

### Intimidate

**Intimidate** (22):

- As its battler comes in, at the battle's start, on a switch or on a send-in after a faint, each foe standing loses
  an Attack stage, with no draw.
- Clear Body, White Smoke and Hyper Cutter keep it, and a stage at -6 stays.
- The game acts after a send-in at the next turn's start, before anything reads it (`likely`, from the explainer; a
  substitute and Mist, which would keep it too, are not played).

`confirmed`: `battle_turns.py`'s intim cases, a trainer's lead at 5 HP falling to the player's Tackle and a reserve
with Intimidate coming in, against the player as it is, with Hyper Cutter, with Clear Body and at -6: 16 cases, 80 of
80 turns the same. With no drop, 60 of 64; with nothing keeping it, 40 of 48; past -6, 76 of 80.

In a double battle each foe is taken for itself, the fastest first: one that keeps its Attack leaves the other's fall alone.
`confirmed` for the stages: `battle_doubles.py`'s `pair-swap-scare` cases, the player's second battler changing to one with
Intimidate at two trainers' Pokémon, with none and with Hyper Cutter, White Smoke or Clear Body on one of them: 15 of 15
turns the same. The order is `likely`: read from the lines of one of them.

At the battle's start it is the same rule, `confirmed` by the intimidate cases of `battle_openings.py`
([battle-doubles.md](battle-doubles.md), The opening).

### Trace

A battler with Trace (ability 36) takes a foe's ability in the ability pass, the four draws of battle-doubles.md, Double
battles: passes. The pass goes over the battlers in the order of the last sort by speed.

| Its foes that stand and can be copied | What it takes |
|---|---|
| both | by the pick's draw: odd the lower-numbered foe (0 or 1), even the other |
| one | that one, with no draw |
| none | nothing; it keeps Trace, and each later pass tries again |

- Trace, Forecast and Multitype cannot be copied. Each of the fifteen others tried was: Static, Drizzle, Sand Stream,
  Intimidate, Pressure, Forewarn, Frisk, Mold Breaker, Wonder Guard, Truant, Slow Start, Download, Flower Gift, Levitate, Speed Boost.
- As one copies, the pass stops there and begins again with the first battler, so the draws up to it are made twice. With
  Trace at both of the player's battlers it begins again twice.
- The copied ability then acts as if its holder had just come in: a copied Intimidate lowers both foes' Attack.
- The pick comes before the weather abilities and Intimidate of battlers that come in together (`likely`: the explainer's
  order of the pass's parts).
- The holder has the ability it came in with again when it comes back (`likely`: the battler is made again from its party
  entry). The same holds for Worry Seed's and Role Play's.
- A copied Truant counts from the turn after a switch by choice: the newcomer acts on its first own turn and loafs on the
  next (Truant).

`confirmed` by `battle_turns.py`'s trace cases (each ability copied by a member that comes in, and five by Trace written
at the first choice, on either side) and `battle_doubles.py`'s (the pick, by its draw, in 18 cases; one foe that can be
copied; both battlers with Trace; Intimidate and the weather). The replay: 167 of
183 single-battle turns and 70 of 78 double-battle turns are the same, the pick in every one.

| The others | Turns | Why |
|---|---|---|
| refused | 8 and 6 | the copied Wonder Guard, Slow Start or Download, a foe with Forecast, or a second Pressure in a double battle, none played |
| differ: `trace-*-intimidate`, `trace-fear`, `trace-in-forewarn` | 8 and 2 | the case (`likely`): it writes a foe's Intimidate or Forewarn at the first choice, after the opening, and the game plays that ability at its next pass; the copy itself is right. The leads' own are measured in [battle-doubles.md](battle-doubles.md), The opening |

### Natural Cure

**Natural Cure** (30): its battler's status is cleared as it leaves the battle by a switch, and as the battle ends in
a win or an escape; not at a faint (`likely`, from the explainer: the switch's and the end's scripts write 0 to the
status and the party's).

The engine clears it in the trainer's reserve swap and in every write-back of the player's members to the party
(`statusKept`). Not run in the harness.

### Static

**Static** (9) (`likely`, from the explainer; there is no Electric-type test in this game):

- When: after a hit with a move that touches (the move's flags byte has 0x01) lands on its holder and deals damage,
  with the toucher standing and free of a status.
- One draw: `draw % 10 < 3` paralyses the toucher.
- Limber, and Leaf Guard in sun, stop the paralysis after the draw.
- A toucher with a status takes no draw.
- The holder's HP is not read, so a holder the hit knocks out still takes the draw.
- The draw comes after the move's own chance and before the faint.

`confirmed`: `battle_turns.py`'s static cases, a wild Starly with Static Tackled every turn by the player as it is,
with Limber, already burned, at 5 HP and with Gust (16, no touch): 38 cases, 194 of 194 turns the same.

| Wrong rule | Turns the same |
|---|---|
| odds of 4 in 10 | 141 of 146 |
| the status test left out | 89 of 103 |
| Limber not read | 121 of 128 |
| Gust touching | 0 of 8 |

After a move with its own damage: the next section. Refused, as not measured: after Beat Up and the one-hit knock-outs. A
toucher with Synchronize: Synchronize after a touch. In a double battle: The touch abilities in a double battle.

### The touch at moves with their own damage

Counter, Bide's release, U-turn, Seismic Toss, Super Fang and Endeavor touch, and the holder's ability answers them as it does an
ordinary hit: after the damage, with its usual draw, before the faints and the pass. Metal Burst does not touch.

| Case | Rule |
|---|---|
| the mover falls to Rough Skin, after any hit | it is down as after any faint, and the holder stands. If it moved first and the battle goes on, the holder's move goes at no target: its PP is spent, with no draw |
| the holder falls with Aftermath and the loss takes the mover | both are down |
| U-turn's user falls to either | it does not go back; its trainer picks the next one as after a faint |
| Endeavor at a holder with no more HP than its user | it fails, and nothing answers |

`confirmed` by `battle_turns.py`'s `answer-` cases, each move at Aftermath, Rough Skin and Static, with HP enough and with too
little, and with the mover first and last: 112 cases, 233 of 233 turns the same. Without the touch, 128 of the first 170.
In six of them the first mover falls so, and the holder's PP is one less with no draw made.
A U-turn's user was watched frame by frame in two of them: it lost an eighth to Rough Skin and a quarter to Aftermath, and then
its place was taken.

### The touch as the holder faints

- Static, Flame Body and Poison Point give their status when the hit knocks the holder out, as at any other hit, with
  no draw more or less than after any faint.
- The experience comes later, after the status's message.

`confirmed`: `battle_turns.py`'s touchfaint cases, a wild Starly at 5 HP with each of the three, Tackled by the player,
recorded as the battle's memory is freed (`closing`): 48 cases, 51 of 51 turns the same, 15 of them with the status
given. With no status as the holder faints, 36 of 51. An earlier record taken 300 frames after the faint came before
the experience.

The replay does not compare the generator once a battle is over. Read apart, the game's generator in every won
`closing` record is 2 draws behind the engine's (the engine's two closing draws are not yet made as the memory is
freed), the same with the status given or not.

### Cute Charm

**Cute Charm** (56) (`likely`, from the explainer; the engine reads the genders from the species and personality,
battle-moves.md, Captivate):

- When: after a hit with a move that touches lands on its holder and deals damage, with the toucher standing and not
  already infatuated.
- One draw: `draw % 10 < 3` infatuates a toucher of the other gender with the holder (Infatuation).
- A toucher of the same gender, or a genderless one, takes the draw and stays free; the gender test comes after the
  draw.

`confirmed`: `battle_turns.py`'s charm cases, the player's Turtwig made male against a wild Starly made female or male:
the Starly with Cute Charm Tackled every turn, as a male, and at 5 HP, and the player with it Tackled by the Starly: 30
cases, 184 of 184 turns the same, with infatuation in 104 of them and in neither direction for the male Starly. With
the gender not read, 151 of 157; with a draw at a toucher already infatuated, 117 of 131.

As the hit knocks the holder out: no draw and no infatuation (the explainer: the holder's HP is read before the draw).
`confirmed` from the generator, read apart as for the touch as the holder faints: in the 8 charm-faint cases, recorded
as the battle's memory is freed, the game is 2 draws behind the engine as in every won record; with a draw there, 3.

Refused, as not measured: the paths Static refuses, a toucher with Oblivious.

### Thick Fat

**Thick Fat** (47) (`likely`, from the explainer):

- A Fire or Ice move's power is halved, truncated, at its holder, unless the attacker has Mold Breaker.
- It is the power that is cut, not the Attack.
- The AI's damage estimate cuts it too.

`confirmed`: `battle_turns.py`'s fat cases, a wild Starly with Thick Fat taking the player's Ember or Powder Snow, and
a trainer's Pokémon with Tackle and Ember choosing under flags 0x01 and 0x07 at a player with it: 23 cases, 103 of 103
turns the same. With the power not cut, 8 of 31 turns, and on the AI cases alone 8 of 20.

An attacker's pinch boost comes after Thick Fat's halving and before Heatproof's. `confirmed` by the pinchfat cases, a
player with Blaze at a third of its HP or above it and three Fire moves at a holder of either: 24 cases, 48 of 48 turns
the same.

Refused, as not measured: a Normalize move at a holder.

### Heatproof

**Heatproof** (85). No draw.

- A Fire move's power is halved, truncated, at its holder, unless the attacker has Mold Breaker, as Thick Fat's is.
- A burned holder's loss at the turn's end, an eighth of its maximum HP at least 1, is halved again, at least 1 (Burn
  and poison).

The explainer reads both at 0x0225A922 and in the burn's battle script, with Mold Breaker's path through a per-battler
word (`likely`).

`confirmed`: `battle_turns.py`'s heatproof cases, a wild Starly with Heatproof taking the player's Ember, also from a
Mold Breaker player, and burned under the player's Growl with 200 HP and with 15 (a loss of 1): 15 cases, 75 of 75
turns the same. Refused as Thick Fat's are.

### No Guard

**No Guard** (99):

- A move used by or at its holder hits.
- The accuracy draw is still made, and its result is not read; a protection still blocks the move (the explainer reads
  the override at 0x0224F274, after the accuracy test; `likely`).
- The defender's No Guard counts against a Mold Breaker attacker.

`confirmed`: `battle_turns.py`'s noguard cases, Mega Kick (accuracy 75) by a player with No Guard, at a Starly with it,
and from a Mold Breaker player at a Starly with it, five turns each: 15 cases, 75 of 75 turns the same, no miss. With
the rule off, 36 of 47.

- Refused, as not measured: a holder at a battler in the air or underground (the explainer reads a hit, `guess`).
- It makes a one-hit move sure, with no draw (battle-moves.md, Horn Drill).
- The trainer AI's No Guard rules are in The AI's ability guess.

### Rivalry

**Rivalry** (79). No draw, no message (`likely`, from the explainer; the engine reads the genders from the species and
personality, battle-moves.md, Captivate):

| Defender | Attacker's power |
|---|---|
| of the attacker's own gender | × 125/100, truncated |
| of the other gender | × 75/100, truncated |
| either genderless | unchanged |

- It comes after Thick Fat (40, 20, 25).
- The AI's damage estimate uses it too.

`confirmed`: `battle_turns.py`'s rival cases, the male player's Turtwig and a wild Starly made male or female, each with
Rivalry Tackling the other, and a trainer's Pokémon given it choosing under flag 0x01: 30 cases, 144 of 144 turns the
same. With Rivalry not read, 71 of 87; with the genders' factors swapped, 69 of 85. The AI's estimate without it
changed no choice in these cases.

Refused, as not measured: a pinch boost beside it, Future Sight's damage and the confusion self-hit of a holder.

### Soundproof

**Soundproof** (43):

- After the accuracy draw, a sound move at its holder fails, also when the draw already missed.
- A Mold Breaker attacker is not blocked.
- The sound moves: Growl, Roar, Sing, Supersonic, Screech, Snore, Uproar, Metal Sound, GrassWhistle, Hyper Voice, Bug
  Buzz and Chatter.
- A damaging one makes its critical and roll draws first, as they come before the accuracy draw (`likely`, from the
  explainer).
- The trainer AI under flag 0 gives -10 to a move on its own list, the same without Hyper Voice, at a target whose
  species' ability is Soundproof, unless the AI has Mold Breaker. It reads the species' ability, not the battler's.
- In a double battle each target is tested after its own accuracy draw: a move at both foes still hits the other, and
  at the same factor of 3/4 (`likely`, `~/pt-explainer/out/battlekind-refusals-b2483408.txt`).

`confirmed`:

| Cases | What they play | Same | With a wrong rule |
|---|---|---|---|
| `battle_turns.py`'s sound | a wild Starly with Soundproof taking the player's Growl, Sing, Supersonic, Screech and Hyper Voice, and Growl from a player with Mold Breaker | 22 cases, 92 of 92 turns, 79 of them blocked | nothing blocked: 18 of 37; Mold Breaker blocked too: 76 of 80 |
| the AI | a trainer's Pokémon with Tackle and Growl, or Tackle and Hyper Voice, under flag 0x01 at the player made a Whismur (Soundproof alone) | 44 of 44 played turns | without the -10: 28 of 39; Hyper Voice on the AI's list: 32 of 42 |
| `battle_doubles.py`'s sound | Soundproof on one foe against the player battlers' Hyper Voice and Growl or Supersonic | 8 cases, 48 of 48 turns | Soundproof not acting in doubles: 0 of 48 |

At a Turtwig given Soundproof the AI chose Growl, so the battler's ability is not read. The same holds for the other
abilities a load reads: where nothing is drawn the AI takes the one shown, one it always knows, else the species' one.
`confirmed` for Soundproof given to the player's battlers: `battle_doubles.py`'s sound-mine cases, all turns the same.

Refused, as not measured: Heal Bell with a holder on the user's side.

### Pressure

**Pressure** (46): as a move's PP is spent, its cost is 1 plus, by its target field:

| Target field | Added |
|---|---|
| both foes or the foes' side, or Imprison | one for each foe standing with Pressure |
| all others or the field | one for each other battler standing with it |
| the user, its side or partner | none |
| any other | one when the foe it aims at has it |

- PP stops at 0.
- A move stopped before it runs spends nothing, Struggle nothing, and the switch-in message makes no draw.

(`likely`, from the explainer.)

`confirmed`: `battle_turns.py`'s pressure cases, a wild Starly with Pressure taking the player's Tackle (2 PP), Growl
(2) and Withdraw (1), Tackle from 3 PP (3, 1, 0), and the player with it against the Starly's Tackle and Growl: 20
cases, 72 of 72 turns the same. With Pressure not read, 16 of 32; with one more at Growl, 47 of 54; with a cost of 1
always, 16 of 32.

Refused, as not measured:
- a move that picks its own target (Counter, Mirror Coat, Metronome) beside Pressure;
- two holders in a double battle (battle-doubles.md, Pressure);
- Pursuit at a switch from a holder;
- the AI's read of it for Trump Card, which is not played.

### Hustle, Pure Power and Huge Power

**Hustle** (55), **Pure Power** (74) and **Huge Power** (37):

- The attacker's Attack stat, before its stage, is multiplied by 150/100 with Hustle and by 2 with Pure Power or Huge
  Power, one branch for both (`~/pt-explainer/out/abilities-46-55-74-80-117-49.txt`), each kept to 16 bits, after
  Thick Fat's cut of the power.
- A special move's Special Attack is not touched.
- A critical hit that drops a lowered stage reads the modified Attack.
- Hustle also cuts a physical move's accuracy to 80/100, after Sand Veil's cut and before the items.
- The AI's damage estimate reads the same formula (`likely`, from the explainer).

`confirmed`:

| Cases | What they play | Same | With a wrong rule |
|---|---|---|---|
| `battle_turns.py`'s attack | the player with Hustle or Pure Power Tackling or Embering a wild Starly, and a trainer's Pokémon given either, with Tackle and Ember, under flags 0x01 and 0x03 | 38 cases, 174 of 174 turns | Hustle's Attack not read: 141 of 149; its accuracy not read: 162 of 166; its accuracy cut on special moves too: 160 of 166; Pure Power not read: 132 of 142 |
| attack-huge | Huge Power, Tackle | 6 cases, 30 of 30 turns | without its doubling: 0 of 6 turns |
| attack-ai1-huge and attack-ai3-huge | Huge Power | 8 cases, 32 of 32 turns | |

Refused, as not measured: Hustle under Gravity.

### Compound Eyes

**Compound Eyes** (14):

- The attacker's accuracy chance, after the stage's ratio, is multiplied by 130/100, truncated (the explainer reads it
  at 0x0224F084, before the weather's; one-hit moves skip it).
- No draw; the AI does not read it in flags 0-2.
- Its field effect, a lead's better odds of a wild Pokémon's held item, is not played.

`confirmed`: `battle_turns.py`'s eyes cases, the player's Mega Kick (accuracy 75) with it, at a neutral stage and at
the Starly's evasion two stages up: 12 cases, 60 of 60 turns the same; with the boost not read, 51 of 54.

Refused, as not measured: Compound Eyes under Gravity.

### Truant

**Truant** (54) (`likely`, from the explainer: the test at 0x02255EC0, third in the action's checks 0x0224E784; the
entry turn written at 0x022545F2):

- A battler with it loafs when the turn counter's parity differs from its entry turn's, so one on the field from the
  battle's start acts on turns 0, 2, 4 and loafs on 1, 3, 5.
- The test comes after the sleep and freeze checks and before the rest.
- A loaf turn makes no confusion, paralysis or infatuation draw, takes no PP, and has no pass of its own.

`confirmed`: `battle_turns.py`'s truant cases, the Starly with it, the player's battler with it, and the Starly
confused too: 18 cases, 96 of 96 turns the same; with no loaf, 18 of 36.

A battler the player switched in by choice counts from the next turn, `confirmed` by the trace-in-truant cases.

Refused, as not measured: Truant on a battler sent in otherwise during the battle; a loaf asleep, frozen or in a move's lock
(Bide, a rampage, Uproar, Rollout, a recharge); Sucker Punch at a Truant battler.

### Flame Body

**Flame Body** (49) (`likely`, from the explainer): the third row of the touch table, beside Static and Cute Charm.

- When: after a hit with a move that touches lands on its holder and deals damage, with the toucher standing and free
  of a status.
- One draw: `draw % 10 < 3` burns the toucher.
- Water Veil, Leaf Guard in sun, a Fire type and Safeguard on its side stop the burn after the draw.
- A toucher with a status takes no draw.

`confirmed`: `battle_turns.py`'s flame cases, a wild Starly with Flame Body Tackled every turn by the player as it is,
with Water Veil, already paralysed, and with Gust (no touch): 24 cases, 144 of 144 turns the same. With no burn, 123 of
128; Water Veil not read, 110 of 116; a draw at a toucher with a status, 93 of 104.

Refused, as not measured: the paths Static refuses. As the holder faints: above, the
touch as the holder faints.

### Poison Point

**Poison Point** (38) (`likely`, from the explainer): as Flame Body, the toucher poisoned in place of burned.

- Immunity, Leaf Guard in sun, a Poison or Steel type and Safeguard on its side stop the poison after the draw.
- A toucher with a status takes no draw.

`confirmed`: `battle_turns.py`'s poisonpt cases, a wild Starly with Poison Point Tackled every turn by the player as it
is, with Immunity, as a Steel type, as a Poison type, already paralysed, and with Gust (no touch): 28 cases, 138 of 138
turns the same. With no poison, 103 of 111; Immunity not read, 118 of 122; the Steel type not read, 126 of 128; the
Poison type not read, 131 of 133.

Refused, as not measured: the paths Static refuses. As the holder faints: above, the
touch as the holder faints.

### Steadfast

**Steadfast** (80): a battler that flinches gains a Speed stage, with no draw, unless at +6 (`likely`, from the
explainer). `confirmed`: `battle_turns.py`'s steadfast cases, the player with it and a faster wild Starly using
Headbutt: 8 cases, 48 of 48 turns the same; with no stage, 12 of 20.

### Drizzle, Sand Stream, Drought and Snow Warning

| Ability | Weather |
|---|---|
| **Drizzle** (2) | rain |
| **Sand Stream** (45) | sand |
| **Drought** (70) | sun |
| **Snow Warning** (117) | hail |

- As the holder comes in, at the battle's start, on a switch or a send-in after a faint, its weather replaces any
  weather, with no draw and no count.
- It lasts until another weather replaces it (a weather move's five turns, or another of these).
- Nothing happens if the same weather is already up without end.
- With both leads holding one, the faster comes first, so the slower one's weather stays; that order and a speed tie
  are `likely` from the explainer, not run.
- The engine keeps the endless count as 0xFF in the weather's turn count.

`confirmed`: `battle_turns.py`'s weather cases, a trainer's lead falling and a reserve with each ability sent in; in
sand and hail the reserve lasts 7 turn ends: 13 cases, 82 of 82 turns played the same (one refused: the player
fainting in hail). With five turns in place of no end, 60 of 68; with no weather, 13 of 26; Drizzle bringing sun, 76
of 79. Sand and hail hurt the reserve alike, so the cases do not tell them apart.

### Water Absorb and Volt Absorb

**Water Absorb** (11) and **Volt Absorb** (10) (`likely`, from the explainer: check 0x02256148, script 178):

- Which moves: a Water move with power, or any Electric move from another battler, Thunder Wave included, that hits the
  holder.
- It heals the holder a quarter of its maximum HP, truncated and at least 1, up to the maximum; the move then does
  nothing more, no damage and no status.
- The move's own draws come first: a damaging move's critical and random factor, then the accuracy draw; Thunder
  Wave's accuracy draw alone.
- The heal makes no draw, and a miss leaves the ability out.
- Mold Breaker (104) or Normalize (96) in the user leaves the move as it is.

`confirmed`: `battle_turns.py`'s absorb cases, the player's Water Gun, Thunder Shock or Thunder Wave at a wild Starly
with the ability, at 120 of 200 HP or full, and the player with Mold Breaker: 20 cases, 120 of 120 turns the same.

| Wrong rule | Turns the same |
|---|---|
| a third in place of a quarter | 72 of 80 |
| Mold Breaker not read | 96 of 100 |
| Thunder Wave not stopped | 96 of 100 |
| a damaging hit not stopped | 48 of 60 |

Not run: Normalize, a type changed by Weather Ball or Hidden Power. Dry Skin (87) takes Water moves by the same rule
(Dry Skin).

### Flash Fire

**Flash Fire** (18) takes a Fire move with power, or Will-O-Wisp, by the same rule, with no heal and no draw.

- From then on the holder's own Fire moves deal more: the damage x 15 / 10, truncated, after the weather's factor and before
  the 2 is added. Its other moves are as before. A second Fire move adds nothing.
- The engine keeps that it was lit (`Battler::kindled`, saved). It goes as the holder leaves the field or falls (`guess`).

`confirmed`: `battle_turns.py`'s lit cases, Ember or Will-O-Wisp at a wild Starly with Flash Fire that uses Ember or
Tackle, the Starly's Ember at a player with it that uses Ember, and both with it: 15 cases, 60 of 60 turns the same.
With the x 15 / 10 after the 2, 9 differ; with none, the same 9; with Will-O-Wisp not lighting it, its 3.

### Motor Drive

**Motor Drive** (78) takes an Electric move by Volt Absorb's rule (Water Absorb and Volt Absorb), Thunder Wave included,
and raises the holder's Speed one stage in place of the heal, with no draw. `confirmed` for Thunder Wave by the
untouched-wave-motor cases (What keeps a status off); with no rise, all 3 cases differ. A damaging Electric move is `likely`.

### Guts

**Guts** (62) with any status: the holder's Attack x 150 / 100, truncated, before its stage, and a burn does not halve its
damage. `confirmed`: `battle_turns.py`'s guts cases, a player with it burned, poisoned, badly poisoned or paralysed
using Tackle: 12 cases, 36 of 36 turns the same. Without the rise, all 12 cases differ; with the burn's half, the 3 burned ones differ. Asleep or frozen was not run.

### What keeps a status off

A status move at a battler whose type or ability keeps the status off does nothing: its accuracy draw is made, and no other
draw but the pass at its end.

| The move | Kept off by type | By ability | The line (bank 368, the first entry) |
|---|---|---|---|
| PoisonPowder, Toxic | Poison, Steel | Immunity (17) | 27; 650 |
| Will-O-Wisp | Fire | Water Veil (41) | 27; 686 |
| Thunder Wave, Stun Spore | a type the move cannot touch: Ground at Thunder Wave. Electric and Grass types are paralysed | Limber (7) | 27; 644 |
| Sleep Powder | | Insomnia (15), Vital Spirit (72) | 329 |
| Yawn, which makes no accuracy draw | | Insomnia, Vital Spirit | 734 |
| Confuse Ray | | Own Tempo (20) | 653 |
| Swagger | | Own Tempo: its Attack still rises, and the move then ends as a failed one, with no pass but the last | 653, after the rise's |
| DynamicPunch's chance to confuse | | Own Tempo, with no draw for the length | none seen |
| Attract | | Oblivious (12) | 647 |
| Captivate | | Oblivious | 714, which names the move |
| Horn Drill, before its draw | | Sturdy (5) | 625 |
| Will-O-Wisp, lit by it | | Flash Fire (18): 656 the first time, then 714 | 656, 714 |
| Thunder Wave, taken by it | | Motor Drive (78) | 622 |

Mold Breaker (104) in the user reads past the ability, not the type. The status then lands with its line and its draws, and as
the move is over, before the next action, the holder's ability ends it, with no draw: Limber paralysis, Insomnia and Vital
Spirit sleep, Immunity poison, Water Veil a burn, Own Tempo confusion, Oblivious love. The line is 740, with the status and the
ability. A Yawn let through makes its target drowsy, and at the turn's end where it would fall asleep Insomnia or Vital Spirit
keeps it awake (329), with no draw.

`confirmed`: `battle_turns.py`'s untouched cases, each pair of the table at a wild Starly given that type or ability, and its
breaker cases, a player with Mold Breaker: 110 cases, 316 of 316 turns the same. The lines were read from the game's message box in one case for each
ability, for a Poison and a Ground type, and in eight cases with Mold Breaker.

| Engine changed | Cases that differ |
|---|---|
| the abilities not read | 43 of 110 |
| the types not read | 17 |
| Mold Breaker not read | 18 |
| the status let through not ended | 14 of the 22 with Mold Breaker |
| a pass after Swagger's rise at Own Tempo | the 3 of Swagger there |

**Leaf Guard** (102) in sun keeps off paralysis, poison, a burn, sleep and Yawn's drowsiness, as the ability of each does and with
its line: 644, 650, 686, 329 and 734. Without sun it keeps off nothing. Who is drowsy already
stays awake at the turn's end if sun is up then, with no draw.

**By a chance.** A hit's chance to paralyse, burn or poison makes its draw and then gives nothing, with no line, to a target whose
ability in the table keeps that status off, or Leaf Guard in sun. Mold Breaker reads past them, and the ability then ends the
status as above.

**Synchronize** (28) gives the status back only to a user it can reach: not to one whose type or ability keeps it off. Nothing is
said then. Poison Fang's bad poison comes back as plain poison, as Toxic's does.

`confirmed`: the barred-chance, barred-sun and barred-sync cases, the player's moves at a wild Starly given the ability: 85 cases, 312 of 312 turns
the same. The recorded state cannot tell a chance kept off from one whose status the ability ends at once, so that part rests on the
game's message box: eight Body Slams and Sludge Bombs by a user with Serene Grace, a 60% chance each, at Limber and Immunity had
no line; with Mold Breaker Sacred Fire had the burn's line and then 740.

| Engine changed | Cases that differ |
|---|---|
| Leaf Guard not read at the chance | 1 |
| Leaf Guard not read at a status move | 6 |
| Synchronize's status given to any user | 15 |
| Poison Fang's given back as bad poison | 4 |

Not run: a double battle, an ability gained with the status already there (the engine ends it then too, `likely`), and Oblivious at Captivate by a user of the same gender.

### Liquid Ooze

**Liquid Ooze** (64): who drains its holder loses the HP it would have gained.

| Case | Result | Line |
|---|---|---|
| Absorb and the like | the user loses half the HP the target lost, at least 1, and can fall by it | 720 |
| Leech Seed at the turn's end | the seeder loses what the holder lost, and can fall by it | 720 in place of 296 |
| The one who drains has Magic Guard | it loses nothing and gains nothing | none for a move; 720, then 727 with both abilities, for Leech Seed |
| The one who drains has Mold Breaker | the same as without it | 720 |

`confirmed`: the barred-ooze cases, the player's Absorb and Leech Seed at a wild Starly with it: 19 cases, 49 of 49 turns the same. Healing the user instead,
11 differ; Leech Seed healing instead, 8; Magic Guard not read, 6.

Not run: Dream Eater (`likely` the same), and a double battle.

### Critical hits and abilities

| Ability | What it does |
|---|---|
| Super Luck (105) | the user's critical stage is one higher |
| Sniper (97) | the user's critical hit is three times the damage in place of twice |
| Battle Armor (4), Shell Armor (75) | no critical hit at their holder, the draw made; Mold Breaker reads past them |

`confirmed`: the barred-critical cases, Slash for the player, under Focus Energy but in the plain Super Luck ones, and for a wild
Starly with Sniper: 24 cases, 144 of 144 turns the same. Without the stage 4 differ; with twice, 5; with the armour not read, 6; with
Mold Breaker not reading past it, 2.

### Magic Guard

**Magic Guard** (98):

- Poison, bad poison and a burn take no HP, while bad poison's counter still rises.
- A paralysed holder always moves, with no draw.

`confirmed`: `battle_turns.py`'s calmguard cases, the player's battler with it and each status: 16 cases, 64 of 64
turns the same.

### Technician

**Technician** (101) (`likely`, from the explainer: the damage base at 0x0225A522):

- A move whose power is 60 or less, Struggle aside, has its power raised by half, truncated, before Thick Fat and the
  pinch abilities.
- No draw, no message.
- The AI's damage estimate uses it too.

`confirmed`: `battle_turns.py`'s tech cases, the player with it using Tackle (35), Bite (60) or Headbutt (70) at a wild
Starly, and a trainer's Pokémon given it with Bite and Headbutt choosing under flags 0x01 and 0x03: 22 cases, 102 of
102 turns the same. With the top at 59, 49 of 62; at 70, 48 of 61; with Technician not read, 29 of 46.

Not run:
- a power the script doubles first (the explainer reads Technician after that doubling, so a 40 doubled to 80 is not
  raised; the engine raises the power it is given);
- the variable-power moves;
- multi-hit moves' strikes;
- Struggle.

### Simple and Unaware

**Simple** (86) and **Unaware** (109), Route 201's Bidoof's (`likely`, from the explainer: the damage base 0x0225A95C
to 0x0225AA2E, accuracy 0x0224EF20). In damage and in accuracy:

1. Each side's Simple doubles its own stage's distance from neutral, held within 0-12 (the attacker's Attack or Sp. Atk
   and accuracy, the defender's Defence or Sp. Def and evasion).
2. Then the defender's Unaware sets the attacker's stage neutral and the attacker's Unaware the defender's, so Unaware
   wins over Simple.
3. A critical hit's rule comes after, on the stages so read.

- Mold Breaker (104) in the attacker leaves out the defender's Simple and Unaware in damage; the holder's own stages
  still count.
- No draw.
- The AI's damage estimate reads them too.

`confirmed`: `battle_turns.py`'s unaware and simple cases, a wild Starly and the player Tackling each other with stages
set before the battle: Unaware against +6 Attack, -6 accuracy, +6 Defence and +6 evasion, in the holder and against
it, with Mold Breaker at +6; Simple at +2 Attack, -2 accuracy, -2 Defence and against Unaware: 38 cases, 190 of 190
turns the same.

| Wrong rule | Turns the same |
|---|---|
| Simple not read | 48 of 56 |
| Mold Breaker not read | 95 of 99 |
| the attacker's Unaware not read | 65 of 76 |
| accuracy without either | 81 of 89 and 69 of 72 |

Refused, as not measured: Mold Breaker's accuracy at Simple or Unaware. Not run: Simple's stages in turn order, the
special stats, and the AI's estimate with either.

**Simple in the trainer's AI.** The AI reads Simple only in flag 0, and only for its own raises: with Simple, a stage
past +2 counts as at the limit, so the raise takes flag 0's -10 (or Calm Mind's half for the second stage). Stages are
stored undoubled: Defense Curl stores +1 and Growl -1 (`~/pt-explainer/out/simple-86.txt`). `confirmed` by
`battle_turns.py`'s new simple cases, the trainer's Pokémon with Simple and Defense Curl or Growl beside Tackle under
flags 0x07, its defence at +0, +2, +3 or +6: 24 cases, all of the file's 152 turns the same; with Simple not read
there, 143 of 146.

### Tangled Feet

**Tangled Feet** (77): a move's accuracy against a confused holder is halved, after Hustle's cut and before the draw;
Mold Breaker in the attacker ignores it (`likely`, from the explainer:
`~/pt-explainer/out/abilities-46-55-74-80-117-49.txt`).

`confirmed`: `battle_turns.py`'s tangled cases, the player Tackling a wild Starly with it, confused or not, and with
Mold Breaker, and the player with it, confused, at the Starly's Tackle: 31 cases, 93 of 93 turns the same; with the
halving not played, 62 of 76, and only the confused holders' cases differ.

Refused, as not measured: Tangled Feet under Gravity.

### Effect Spore

**Effect Spore** (27) (`likely`, from the explainer: the after-hit switch 0x022572CA):

1. When: after a hit with a move that touches lands on its holder and deals damage, with the toucher standing and free
   of a status.
2. One draw: `draw % 10 < 3` passes.
3. A second draw `% 3` picks poison (0), paralysis (1) or sleep (2).

| Status | Kept off by (after both draws, with no message) |
|---|---|
| poison | the toucher's Immunity, or a Poison or Steel type |
| paralysis | Limber |
| sleep | Insomnia or Vital Spirit |
| all three | Leaf Guard in sun |

- Safeguard does not keep it off.
- A sleep that lands draws its length as a move's does.
- Mold Breaker does not stop it.

`confirmed`: `battle_turns.py`'s spore cases, a wild Starly with it Tackled every turn by the player as it is, with
Limber, Insomnia or Immunity, already poisoned, and with Gust (no touch): 31 cases, 186 of 186 turns the same.

| Wrong rule | Turns the same |
|---|---|
| a draw at a toucher with a status | 135 of 150 |
| the pick's order changed | 130 of 145 |
| Limber not read | 180 of 181 |
| Insomnia not read | 174 of 177 |
| Immunity not read | 178 of 180 |

Refused, as not measured: the touch as the holder faints and the
paths Static refuses. In a double battle it plays (`abilityActsInDoubles` in data.cpp refuses no ability): The touch
abilities in a double battle.

## The AI's seen moves

When the trainer's AI asks whether the target "knows" a move, or a move of some effect, it reads the moves it has seen
the target use, not the target's move list; for its own battler and its partner it reads their real moves (the
explainer's reading, `~/pt-explainer/out/ai-seen-moves.txt`). The list holds 4 moves for each battler.

| When | What happens to the list |
|---|---|
| each AI decision | the target's last used move (0 when its last action ran no move) goes into the first empty place, unless it is there already or the list is full |
| a single battle | that is before the AI scores, so a move used on one turn is seen from the next turn's decision |
| a double battle | that is after the AI has picked its target, and only for a foe |
| a Pokémon comes into the slot, or one faints | emptied |

`sim::BattleState::seen` keeps it; `sim::battle::see` fills it at the decision. The engine fills it before the
trainer's switch and item tests too (`guess`: the game's order of those and the move decision is not read).

`confirmed` by `battle_turns.py`'s protect cases (battle-moves.md, Protect and Detect, The trainer's AI): with the
player's Pokémon knowing Feint or Recover beside Tackle and using only Tackle, flag 2's tests for them change nothing;
with it using Feint, Recover or Defense Curl, they do: 55 cases, 220 of 220 turns the same. With the list never filled,
157 of 178; with Feint read from the move list, 164 of 178.

Not run: the double battle's order, the clearing, a full list, and a move that did not run.

## The AI's ability guess

Flag 0's script loads the target's ability with AI command 41 (`~/pt-explainer/out/ability-guess.txt`, `likely`).

| A load of | Gives |
|---|---|
| the AI's own battler | its ability, without a draw |
| a battler whose ability the AI has seen (AI memory +0x390 plus the battler) | that ability, without a draw |
| Shadow Tag, Magnet Pull and Arena Trap | the ability, without a draw |
| otherwise, a species with two abilities | one draw (return address 0x02220F49): an odd value gives the first ability, an even one the second |

- The drawn ability is not remembered, so every load draws again.
- The memory of a shown ability is the next section's.

The tests read the drawn ability, true or not, and the first that is met ends flag 0 for the move:

1. A damaging move that cannot touch the target, by the chart or by its true Levitate, scores -10 with no load at all.
2. The first load's abilities take the move with -12: Volt Absorb and Motor Drive an Electric one, Water Absorb a
   Water one, Flash Fire a Fire one, Levitate a Ground one, and Wonder Guard one that is not super effective.
3. Soundproof scores -10 for a move on the sound list, unless the AI has Mold Breaker. So does each ability in the rows
   below for its move.

`confirmed` by `battle_turns.py`'s guess4 and guess5 cases, a trainer's move beside Tackle under flags 0x01 at a
species whose abilities no test names (24 moves) and at 18 species with one that a test does, the true ability each in
turn. Every turn the engine plays is the same, but for those after a shown ability.

For one move against one target, flag 0 loads:

| Move | Loads | Tests after the load |
|---|---|---|
| a damaging move with damage, the AI's own ability not Mold Breaker | 1 | Volt Absorb, Motor Drive, Water Absorb, Flash Fire, Wonder Guard, Levitate |
| every move | 1 | Soundproof |
| Attack down (effect 18) or Charm's (58), the target's Attack stage not at its lowest | 2 | Hyper Cutter; Clear Body, White Smoke |
| Poison Gas (effect 66), the target neither Poison nor Steel | 2 | Immunity, Magic Guard, Poison Heal, Leaf Guard; Hydration |
| Bide (26), the target not immune by type | 1 | Wonder Guard |
| Confusion (49) or Swagger (118), the target not confused; the drawn ability is the one read | 1 | Own Tempo |
| Speed down (20), the Speed stage not at its lowest, neither of the target species's abilities Speed Boost | 1 | Clear Body, White Smoke |
| Defence down (19) and the harsh drops 59, 60 and 62, the stage not at its lowest | 1 | Clear Body, White Smoke |
| Accuracy down (23) or Evasion down (24), the stage not at its lowest, the AI's own ability not No Guard | 2 | Keen Eye and No Guard (23) or No Guard (24); Clear Body, White Smoke |
| sleep (1), the target with no status and no Safeguard | 1 | Insomnia, Vital Spirit |
| paralysis (67), the target not immune by type | 1 | Limber, Magic Guard |
| Thunder Wave (move 86), past the row above, the AI's own ability not Mold Breaker | 1 | Motor Drive, Volt Absorb |
| Evasion up (16) and Minimize | 1 | No Guard |
| Yawn (187), the target with no status and no Safeguard | 1 | Insomnia, Vital Spirit |
| a fixed or variable power: 80, 87, 88, 99, 135, 144, 189, 219 and Bide's like, the target not immune by type | 1 | Wonder Guard, unless super effective or with Mold Breaker |
| Knock Off (188) | 1 | Sticky Hold |
| Roar (28), the target with a member in reserve, the AI's own ability not Mold Breaker | 1 | Suction Cups |

The rows from Speed down on are the explainer's reading (`~/pt-explainer/out/ability-guess-effects.txt`, `likely`).
Trick Room's test before Speed down's load is not played (the engine has no Trick Room).

**Effects that load as plain damage does** (the first two rows only, with no block of their own):

| Effects | Source | Evidence |
|---|---|---|
| the stat drops by chance (effects 68 to 73, Bubble's 70 among them) and the multi-hit moves (effect 29, Bone Rush); no stage or Clear Body test | `~/pt-explainer/out/stat-drop-chance.txt`; `~/pt-explainer/out/readahead-221-spear-sunyshore-iron.txt` | `confirmed` by the guess cases: a trainer's Bone Rush, Aurora Beam, Iron Tail, Bubble, Mist Ball, Psychic or Mud-Slap beside Tackle under flags 0x01, at the player made a Geodude (Rock Head or Sturdy), 60 of 60 turns the same; without the second row's load, 1 of 21 |
| Flame Wheel's burn chance (effect 125), Pursuit (128), Stomp (150), Swift (17), Close Combat (229) and recoil (48) | `~/pt-explainer/out/ability-guess-effects-2.txt` | `confirmed` by `battle_turns.py`'s guess2 cases, each beside Tackle at the same Geodude: 48 of 48 turns the same; with one load, 0 of 16 |
| poison 2, burn 4, flinch 31 and confusion 76 chances, Defence up 11 | the explainer's reading (`~/pt-explainer/out/ability-guess-effects.txt`, `likely`) | poison chance and Defence up: `confirmed` by count, below |
| Absorb (effect 3), Focus Energy (47) and Fake Out (158), as plain damage or a status move does | battle-moves-2.md, Focus Energy, Poison Gas and Fake Out; the explainer's reading | the multi cases replay with it |
| Quick Attack (103) and Spark's paralysis chance (6) | | `confirmed` by the forest-own cases, below |

- That a partner or companion loads by the same flag 0 code is `likely`.
- Speed down, poison chance and Defence up are `confirmed` by count: in the forest multi records (battle-doubles.md,
  Multi battles: a foe's replacement) every choice of Silcoon's, with String Shot, Poison Sting and Harden, draws as
  the game does.
- Bide's row and Charm's are the explainer's forest read-ahead (`~/pt-explainer/out/forest-multi-ai.txt`). `confirmed`
  by `battle_doubles.py`'s forest-own cases, where 204's Pachirisu uses all four (Quick Attack, Spark, Bide, Charm)
  against Chansey: 48 of 48 turns the same; without Bide's load, 5 of 48.
- Every other effect the engine plays has no part that loads, but the one-hit knock-outs and
  Lock-On, which it refuses here.
- Fling with nothing held adds no load of its own: `battle_cases_late.py`'s `flingguess-` cases, Fling beside Tackle under flags 0x01 and 0x07 at
  Geodude and Muk: 48 of 48 turns the same.
- Captivate loads once more, unless the AI has Mold Breaker: Oblivious, Clear Body and White Smoke give -10. Attract loads once more at a
  target not yet in love: Oblivious gives -10. `confirmed` by `battle_turns.py`'s loveguess
  cases and `battle_doubles.py`'s guess cases, a female foe with each beside Tackle under flag 0 at Swinub, Tentacool and Glameow, and with
  Mold Breaker: 56 cases, 224 of 224 turns the same; without the load for Captivate 20 of them differ, for Attract 27, with Mold Breaker not read 8,
  and with Oblivious alone for Captivate 3.

All of them come before the chance draws. `confirmed` by count: in the multi battle, the partner (flags 0x7) draws 2 per
target for Tackle and 3 for Growl against Stunky and Glameow, which have two abilities each, and the 30 turns replay
with these draws. The engine refuses what Ice Body and Magnitude's own load do when met.

### The AI's memory of an ability

One byte for each battler, at the AI's work area + 0x390 + the battler, 0 for nothing seen. A battle message that names a
battler's ability stores it there, and from the next choice on the AI's guesses at that battler make no draw. The byte is
cleared when the battler faints and when it is switched out.

| When it acts | Stored |
|---|---|
| at contact | Static, Poison Point, Effect Spore, Cute Charm, Rough Skin |
| at a move it takes or keeps off | Water Absorb, Volt Absorb, Flash Fire, Motor Drive, Soundproof, Levitate, Sturdy, Insomnia, Immunity, Limber, Water Veil, Own Tempo, Oblivious, Inner Focus, Suction Cups |
| after a move | Synchronize, Colour Change |
| as it draws a move to itself in a double battle | Lightning Rod (battle-doubles.md, Lightning Rod); Storm Drain the same way (`likely`) |
| as it comes in | Drizzle, Drought, Sand Stream, Snow Warning, Pressure, Mold Breaker, Forewarn, Anticipation; Trace stores the copied ability for both battlers |
| acts, and is not stored | Intimidate (the foe's Attack fell), Frisk (its line 1118 was read), Speed Boost (the Speed rose), Clear Body, Hyper Cutter, Keen Eye |

- A species with one ability is stored too; the AI made no draw for it before either.
- In a double battle each of the four battlers has its byte. Tackle for both foes, at two players with two abilities each:
  16 guesses in a turn, 8 once one player battler's Static has been shown.
- That the message's words fill the byte, and which scripts do, is the explainer's reading
  (`~/pt-explainer/out/ai-ability-memory-and-item-estimate.txt`, `likely`).
- Worry Seed stores the Insomnia it gives, and Role Play the ability the user takes. Skill Swap was not run.

The engine keeps the byte in its state and stores, clears and reads it as above, where it plays the ability at all.
`confirmed` by replaying `battle_turns.py`'s seen cases, two seeds each, and `battle_doubles.py`'s:

| Cases | What they run | Turns the same |
|---|---|---|
| seen- | each ability of the first three rows and those not stored, against one move of the trainer's | 172 of 172 the engine plays; without the memory, 105 of 148 |
| seen-in-, seen-out | the player's member with each ability coming in, a shown one leaving by U-turn | 106 of 106 |
| seen-down | a shown one fainting, and the member after it | 18 of 18 |
| seen-seed, seen-role | Worry Seed, Role Play | 20 of 20 |
| seen-first, seen-second, seen-none | a double battle: Rough Skin at one player battler, the other or none | 45 of 45 |
| seen-both | Rough Skin at both | 15 of 15 |

The engine refuses 28 more turns, of rules it does not play: Clear Body and Hyper Cutter at Growl, Colour Change, Flash
Fire, Motor Drive, Insomnia, Immunity, Limber, Water Veil, Own Tempo and Synchronize at a status move, Oblivious, Sturdy,
and Fake Out after the first turn. What the game stores there is `confirmed` by the draws alone.

## Not known

- What each trainer flag scores beyond this battle's situations, flag 30, and what a flee (flags 29 and 31) does to
  the turn.
- The field that says the enemy will switch.
- How the battle generator is seeded at the start of a battle.
- Whether the abilities shown by other messages than those run fill the AI's memory of a shown ability (the explainer has a
  list of the scripts, `likely`): Levitate at a move of several strikes and at a one-hit knock-out, and Skill Swap.
- Doubles: the AI's choice when Ralts was at level 1 (a scratch case): it took Leer over Tackle where the table's
  scores tie and the tie-break drew for Tackle; what scored it is not known.
- The switch-out test's steps 2, 3, 4 and 6 (not run).
- The next-Pokémon estimate with weather, screens, the abilities that change it, and held items.
- The "will you switch?" question when the trainer's next Pokémon comes in: the explainer reads it as coming only in
  the Shift style (bit 6 of the options word clear), and `battle-jit.dst` gave none (`guess`; its options not read).
- The prize's level for a party of more than one: the explainer reads the trainer data's last member (`guess`); money
  stopping at 999,999, as the engine does (`guess`).
- The white-out's field script: for respawn id 1 the game runs 0x7E4 (`confirmed`: from `whiteout-home.dst`, its 26
  commands match ours in order, `tools/harness/script_home.py`), and for id 2 the nurse's 0x7E5 (`confirmed`,
  `tools/harness/script_center.py`). That every id other than 1 runs 0x7E5 is the explainer's reading (`likely`):
  ids 3-20 are not run.
