# Battles: move effects

Each move effect the engine plays, as measured. The battle states, the battler layout, the generator and the
terms are in [battle.md](battle.md); double battles are in [battle-doubles.md](battle-doubles.md); more move effects
are in [battle-moves-2.md](battle-moves-2.md) and [battle-moves-3.md](battle-moves-3.md).

In each section, "N cases, a of b turns the same" is the run's result; "with X, c of d" is the same run replayed with
the rule changed to X.

## The refused moves by use

`battle_turn_test` with `PT_ROM` and `PT_RANK_MOVES` ranks the moves the engine refuses by the trainers whose
parties know them, from the ROM's trainer parties (921 trainers, 553 with no refused move, held items left aside).
The top 10 in single battles on 2026-12-11, by trainers held up; "Alone" counts the trainers it is the only refused
move of:

| Move | Effect | Party slots | Trainers | Alone |
|---|---|---|---|---|
| Brick Break 280 (played since) | 186 | 30 | 26 | 4 |
| Bounce 340 (played since) | 263 | 29 | 26 | 6 |
| Thunder Fang 422 (played since) | 275 | 28 | 24 | 13 |
| Ingrain 275 (played since) | 181 | 23 | 21 | 3 |
| U-turn 369 (played since) | 228 | 21 | 21 | 3 |
| Poison Fang 305 (played since) | 202 | 24 | 20 | 11 |
| Roost 355 (played since) | 214 | 21 | 19 | 7 |
| Vital Throw 233 (played since) | 78 | 19 | 18 | 14 |
| Assurance 372 (played since) | 231 | 18 | 17 | 7 |
| Fire Fang 424 (played since) | 273 | 18 | 17 | 1 |

With these moves played, 754 of 921 trainers use no refused move: Vital Throw, the four fangs, Roost, Assurance,
Brick Break, Bounce, Ingrain, U-turn, Rest, Dragon Dance, Toxic Spikes, Beat Up, Dig, Brine, Yawn, Psych Up, Fling,
Steel Wing, Recycle, Petal Dance, Memento, Whirlpool, Leaf Storm, Wring Out, SolarBeam, Last Resort, Role Play and
False Swipe.

Counting every kind refused up front (moves, held items and abilities the engine does not play, and in a party of two
or more a reserve's Wonder Guard or Normalize, or Adaptability), 719 single-battle trainers have none; the same run
lists them ranked. The count over time (battle.md, Abilities):

| When | Single-battle trainers with nothing refused |
|---|---|
| before unplayed abilities were refused | 722 |
| then | 490 |
| with Intimidate and Natural Cure played | 570 |
| with Static | 598 |
| with Thick Fat | 616 |
| with Cute Charm | 634 |
| with Rivalry | 662 |
| with Soundproof | 674 |
| with False Swipe and Pressure | 682 |
| with Hustle and Pure Power | 701 |
| with Flame Body and Steadfast | 711 |
| with the weather abilities | 719 |

A Levitate reserve held up 29 trainers alone before the switch-out test read it (battle.md, The trainer's switch-out
test).

## Recoil

**Effect 48** (Take Down, Submission).

| Rule | Confidence | Evidence |
|---|---|---|
| Damage as plain damage, with the same draws and none of its own | `confirmed` | recoil cases |
| After a hit the user loses a quarter of the HP the target lost, rounded down | `confirmed` | recoil cases; at the Starly of 6 HP the player lost 1, a quarter of the HP lost and not of the damage |
| The recoil is at least 1 | `likely` | no case dealt less than 4 |
| Rock Head (69) on the user: no recoil | `confirmed` | recoil2 rockhead cases |
| Magic Guard (98) on the user: no recoil | `likely` | `~/pt-explainer/out/story-batch3-victory-road.txt`, sub_seq 246 |
| Reckless (120) on the user raises the power of Take Down, Double-Edge, Flare Blitz and Head Smash by a fifth, truncated | `confirmed` | reckless cases |

| Cases (`battle_turns.py`) | Setup | Result |
|---|---|---|
| recoil | the player's Take Down against the wild Starly; the Starly's beside Tackle; the player's against a Starly of 6 HP, knocked out | 18 cases, 103 of 103 turns the same, 63 recoils |
| recoil2 rockhead | the trainer's Chimchar made Rock Head, with Take Down or Flare Blitz beside Tackle, flags 0x07: it used the move every turn and lost only the player's Tackle | 8 cases, all turns the same |
| reckless | each move by a player with Reckless and with Overgrow | 24 cases, 72 of 72 turns the same |

**A knock-out.** Recoil may bring its user to 0 HP: it faints as from a hit. When the first mover falls so and the
battle goes on, the other's move goes at no target: only its PP is spent. `confirmed`: `battle_turns.py`'s
recoilfaint cases, a user at 5 HP in a wild battle, on either side, and in a trainer's with a member behind: 11 cases,
32 of 32 turns the same. When the hit knocks the target out too, both fall, the user's line first, then the target's, and the battle
is lost if the player has nobody left: `confirmed` by the recoilboth cases, Double-Edge by either side with both at 1 HP, in a wild and
a trainer's battle, with a member behind and without: 24 cases, 24 of 24 turns
the same; with no recoil as the target falls, none. The order is read from the game's message box. In a double battle too, before the hit's pass: `confirmed`
by `battle_doubles.py`'s recoil-down cases, each of the four in turn at 1 HP: 8 cases, 20 of 24 turns the same, the other
4 in the HP of a level gained under a forced highest HP. With that faint left out the same four
turns also miss the experience it gives.

**The trainer's AI.** `confirmed` by `battle_turns.py`'s recoil-ai and recoil-low cases: the trainer's Pokémon with
Take Down and Tackle at full HP and at a fifth, under flags 0x01, 0x03, 0x07 and 0x87: 38 cases, 131 of 131 turns the
same; with a made-up -5 for Take Down, 73 of 84.

| Flags | Rule |
|---|---|
| 0, 1 and 7 | no block for effect 48: Take Down scores as plain damage |
| 2 | the recoil block of [Flare Blitz and Head Smash](#flare-blitz-and-head-smash), which changes nothing without Rock Head or Magic Guard |

**In a double battle** the same. `confirmed` by `battle_doubles.py`'s takedown cases, both player battlers with Take
Down against the trainer's two: 6 cases, 36 of 36 turns the same.

## Brave Bird

**Effect 198** (Brave Bird). Reckless, and recoil that knocks the user out: [Recoil](#recoil).

| Rule | Confidence | Evidence |
|---|---|---|
| Damage as plain damage, with the same draws and none of its own | `confirmed` | bbird cases |
| After a hit the user loses a third of the HP the target lost, rounded down, at least 1, also when the target faints | `confirmed` | bbird cases |
| A double battle: the same | | strong cases |
| Trainer's AI, flag 2: the recoil block of [Flare Blitz and Head Smash](#flare-blitz-and-head-smash) (`~/pt-explainer/out/ai-198-148-223.txt`); the block changes nothing else | `confirmed` | f2hit cases |

| Cases | Setup | Result |
|---|---|---|
| `battle_turns.py` bbird | the player's Brave Bird against the wild Starly; the trainer's Pokémon's beside Tackle; the player's against a Starly of 6 HP, knocked out | 18 cases, 78 of 78 turns the same |
| `battle_doubles.py` strong | Brave Bird, Close Combat and Double Hit on both sides | 6 cases, 24 of 24 turns the same |
| `battle_turns.py` f2hit | Brave Bird beside Tackle under flags 0x07, at a plain player and a Rock one | 8 cases, 32 of 32 turns the same |

**Not measured, refused by the engine:** the trainer's AI with effect 198 under flags 3, 4 and 6.

## Hammer Arm

**Effect 218** (Hammer Arm 359). The explainer: `~/pt-explainer/out/shared-effects-218-243-244-222-142.txt`.
`confirmed` by `battle_turns.py`'s harm cases (below), except the row marked `likely`.

| Rule | Confidence |
|---|---|
| Damage as plain damage, with the same draws | `confirmed` |
| After a hit the user's speed falls one stage with no draw, also when the target faints; at -6 it stays | `confirmed` |
| AI flags 0 and 1: no block; flag 0's ability guess loads as for any damaging move | `confirmed` |
| AI flag 2: -1 at a target that resists it (half or less, or immune) | `confirmed` |
| AI flag 2: else +1 when the target moves first | `confirmed` |
| AI flag 2: at equal speeds the order test draws once and reads the AI first (as for Close Combat) | `confirmed` |
| The +1 goes to a target moving first, not to the AI moving first (either gives 124 of 124) | `likely`, the explainer's reading |

| Cases (harm) | Count |
|---|---|
| the player's Hammer Arm at the wild Starly | 6 |
| the player's at a Starly of 6 HP, so the hit knocks it out (recorded as the battle closes) | 5 |
| the trainer's beside Tackle under flags 0x07, slower, as fast as and faster than the player, and faster at a Psychic player | 20 |
| all | 31 cases, 124 of 124 turns the same |

| Control | Turns the same |
|---|---|
| no fall | 24 of 50 |
| no fall as the target faints | 119 of 124 |
| without flag 2's terms | 106 of 111 |
| without the draw at equal speeds | 104 of 109 |

**Not measured, refused by the engine:** Simple on the user.

## Natural Gift

**Effect 222** (Natural Gift 363). The explainer: `~/pt-explainer/out/shared-effects-218-243-244-222-142.txt`, which
guessed the AI judged the move's own Normal type. `confirmed` by the ngift cases (below), except the rows marked
otherwise.

| Rule | Confidence |
|---|---|
| Strikes as a damaging move with the power and type of the user's held berry: item record bytes 7 and 8 bits 0-4 (items.md) | `confirmed` |
| A hit uses the berry up (Recycle gives it back) | `confirmed` |
| A miss keeps the berry | `guess` |
| With no berry held it makes its accuracy draw and fails, with a pass | `confirmed` |
| The trainer's AI reads the move with the berry's power and type, for its damage estimates and for flag 0's chart test | `confirmed` |
| Flag 0: -10 when the user's raw held item is not one of items 149-212 (the berries), or when the berry's type has no effect on the target | `confirmed` |
| Flag 0: the general -10 for a damaging move without effect is not added to it | `confirmed` |
| No other flag reads it | `confirmed` |

| Cases (`battle_turns.py` ngift; each battler's held item on a `held` line) | Result |
|---|---|
| the player's at the wild Starly holding Razz, Tamato or Pomeg Berry or nothing; holding Tamato at a Ghost Starly; the trainer's beside Tackle under flags 0x07 holding Razz Berry or nothing at a Normal or a Ghost player, and holding a berry whose type cannot touch the player (Rabuta at a Normal player, Hondew at a Flying one) | 27 cases, 89 of 89 turns the same |

The turn lines carry no held item, so the use-up shows in the next turn's failure.

| Control | Turns the same |
|---|---|
| the berry kept | 59 of 73 |
| failing before the accuracy draw | 50 of 67 |
| the AI reading power 1 Normal | 73 of 77 |
| without flag 0's -10 | 75 of 82 |
| with the general -10 added | 74 of 79 |

**Not measured, refused by the engine:** Klutz or Embargo on the user (the explainer reads both as hiding the berry,
`guess`), and Natural Gift beside Charge or a Sport.

**In a double battle** it plays as in a single battle at its chosen target, and the AI's partner reads it at its
berry's power and type too: flag 7's estimate of the partner's strongest move uses them. `confirmed`:
`battle_doubles.py`'s gift cases, Natural Gift beside Tackle holding berry 168, 172 or 177, for player battler 0 and
for Magnemite beside Ralts' Tackle and Growl, six turns: 12 cases, 72 of 72 turns the same. With the partner's move
read as Normal at power 1, 68 of 72.

## Belly Drum

**Effect 142** (Belly Drum 187) makes no draw. The explainer: `~/pt-explainer/out/present-conversion2-miracleeye.txt`
corrects the Simple rows of `~/pt-explainer/out/shared-effects-218-243-244-222-142.txt`. `confirmed` by the bdrum
cases (below), except the row marked `likely`.

| Rule | Confidence |
|---|---|
| Fails when the user's Attack is at +6, or its HP is half its maximum HP (rounded down) or less | `confirmed` |
| Else its Attack goes to +6 and it loses half its maximum HP, with a pass, then the pass at the end | `confirmed` |
| AI flag 0: -10 below 51% of its own HP, or at Attack +6 | `confirmed` |
| AI flag 0: -10 with Simple at +3 or more | `likely`, the explainer's reading |
| AI flag 2: -2 below 90% | `confirmed` |
| The AI makes no draws for it | `confirmed` |

| Cases (`battle_turns.py` bdrum) | Result |
|---|---|
| the player's at the wild Starly at 200, 101 and 100 of 200 HP and at Attack +6; the Starly's beside Tackle; the trainer's beside Tackle under flags 0x01 and 0x07 at 200, 160, 120 and 100 of 200 HP | 40 cases, 142 of 142 turns the same |

| Control | Turns the same |
|---|---|
| taking it at exactly half | 131 of 135 |
| no pass when it takes | 71 of 94 |
| without flag 0's -10 | 122 of 131 |
| without flag 2's -2 | 121 of 127 |

**Not measured, refused by the engine:** Magic Guard on the user. [A double battle](battle-doubles.md#moves-that-play-as-in-a-single-battle) plays it the same.

## Power Swap and Guard Swap

**Effects 243 and 244** (Power Swap 384, Guard Swap 385). The explainer:
`~/pt-explainer/out/shared-effects-218-243-244-222-142.txt`. `confirmed` by the swap cases (below); the rows the
cases never reach are the explainer's reading (`likely`).

| Rule |
|---|
| No draw, never fails |
| Power Swap: the user and the target swap their Attack and Special Attack stages |
| Guard Swap: the user and the target swap their Defence and Special Defence stages |
| A pass for the message and one at the end, as Psych Up |
| AI flag 0: -10 unless the target is ahead of the user in at least one of the two stages |
| No AI flag but 0 and 2 reads them |

**AI flag 2.** a is the target's lead in the first stage, s its lead in the second. The pair gives a level:

| a | s 4 or more | s 2 or 3 | s 0 | s 1 |
|---|---|---|---|---|
| 4 or more | 5 | 4 | 3 | none |
| 2 or 3 | 4 | 3 | 2 | none |
| 1 | 3 | 2 | 1 | none |
| 0 | 3 | 2 | none | 1 |
| below 0 | none | none | none | none |

Any other pair gives none. From the level down:

1. A draw at 128 that passes adds the level, and the block ends.
2. One that fails goes a level down.

| Cases (`battle_turns.py` swap) | Result |
|---|---|
| the player's at the wild Starly raising its own stages beside Tackle (Swords Dance or Nasty Plot for Power Swap, Harden or Amnesia for Guard Swap); the trainer's beside Tackle at the player's Swords Dance or Harden under flags 0x01, 0x05 and 0x07 | 45 cases, 270 of 270 turns the same |

| Control | Turns the same |
|---|---|
| no swap | 73 of 117 |
| one pass | 41 of 85 |
| without flag 0's -10 | 149 of 175 |
| without flag 2's draws | 170 of 190 |
| each level one higher | 220 of 236 |

**Not measured, refused by the engine:** either in a double battle. (Either at a substitute swaps all the same: [battle-moves-3.md](battle-moves-3.md#what-a-substitute-keeps-off).)

## Close Combat

**Effect 229** (Close Combat).

| Rule | Confidence | Evidence |
|---|---|---|
| Damage as plain damage, with the same draws | `confirmed` | ccombat cases; strong double cases ([Brave Bird](#brave-bird)) |
| After a hit the user's defence, then its special defence, fall one stage with no draw, also when the target faints | `confirmed` | as above |
| A stage at its floor stays | `confirmed` | as above |
| A stage at its floor stays while the other falls | `likely` | no case started at the floor |
| AI flag 2: -1 at a target that resists it (half or less, or immune) | `confirmed` | combat cases; the explainer's reading, `~/pt-explainer/out/ai-flag2-part2.txt` |
| AI flag 2: else -1 at 80% of its own HP or less when the target moves first, or at 60% or less when the AI does | `confirmed` | as above |
| AI flag 2: at equal speeds the order test draws once and reads the AI first (Recharge); no other draw | `confirmed` | as above |

| Cases (`battle_turns.py`) | Setup | Result |
|---|---|---|
| ccombat | as for Brave Bird | 18 cases, 78 of 78 turns the same |
| combat | the trainer's Close Combat beside Tackle under flags 0x07 at its HP 100%, 70% and 50%, slower, as fast as and faster than the player | 35 cases, 105 of 105 turns the same; with the pursuit cases, 279 of 279 |

Control: without flag 2's terms, 220 of 241 of the combat and pursuit cases.

**Not measured, refused by the engine:** Simple on the user, and the trainer's AI with effect 229 under flags 3, 4, 6
and from 8.

## Double Hit

**Effect 44** (Double Hit).

| Rule | Confidence | Evidence |
|---|---|---|
| Strikes twice, with no draw for the count | `confirmed` | dhit cases |
| Each strike draws a critical hit and a random factor; only the first draws accuracy, as for effect 29 | `confirmed` | dhit cases |
| A knock-out at the first strike ends the move | `confirmed` | dhit cases: a Starly of 6 HP falls at the first strike |
| The trainer's AI estimates it as one strike, as effect 29 | | |
| AI flag 2 names no block for effect 44 (`~/pt-explainer/out/effects-198-229-44-113-128-45-106-25.txt`) | `confirmed` | r210 cases |

| Cases | Setup | Result |
|---|---|---|
| `battle_turns.py` dhit | as for Brave Bird | 18 cases, 80 of 80 turns the same |
| `battle_doubles.py` strong | [Brave Bird](#brave-bird) | |
| `battle_turns.py` r210 | Double Hit beside Tackle under flags 0x07, with the [Ingrain](#ingrain) cases | |

**Not measured, refused by the engine:** a target the move's type cannot touch, a faint in a double battle, and the
trainer's AI with effect 44 under flags past 0, 1, 2, 5 and 7.

## Mean Look

**Effect 106** (Mean Look, Spider Web, Block) makes no draw.

| Rule | Confidence | Evidence |
|---|---|---|
| Sets bit 0x04000000 of the target's condition word, with a pass | `confirmed` | meanlook cases |
| At a target already held it fails, with only the pass at its end | `confirmed` | meanlook cases |
| A held player who chooses Run is told it cannot escape and chooses again: no turn is played and nothing is drawn past the enemy's choice | `confirmed` | meanlook-run cases, where a slower player's escape would have drawn |
| Run Away still escapes | `likely` | the explainer |

| Cases (`battle_turns.py`) | Setup | Result |
|---|---|---|
| meanlook | the player's against the wild Starly; the trainer's Pokémon's beside Tackle | 12 cases, 96 of 96 turns the same |
| meanlook-run | the slower player touching Run against the Starly's Mean Look | 6 cases, 10 of 10 turns the same |

**AI flag 2** (`~/pt-explainer/out/story-gaps-meanlook-flag2-items-doubles.txt`, block 0x10D0): at a target badly
poisoned, cursed, infatuated or with bit 0x20 of its move-effect word (`guess`: Leech Seed or Perish Song), a draw at
128 for +1; else nothing. No flag other than 0, 2 and 5 reads it. `confirmed` by the mark cases
([Double Team](#double-team)): Mean Look beside Tackle under flags 0x07, the player plain, badly poisoned, seeded or
cursed, 40 cases, 2 turns each; with flag 2's block not read, 12 cases differ.

**Not measured, refused by the engine:** a held player's switch, and the hold ending when its user leaves; the AI
under flag 2 at an infatuated target.

## Double Team

The trainer's AI under flag 2 (`~/pt-explainer/out/places-near-batch1.txt` §4, block 0xDA4), each step in turn:

1. At 90% of its own HP or more: a draw at 100 for +3.
2. Its evasion at +3 or more: a draw at 128 for -1.
3. A badly poisoned target: above half its own HP, a draw at 50 for +3; at half or less, first a draw at 80, and only
   when it passes the draw at 50.
4. A target under Leech Seed: a draw at 70 for +3.
5. Itself rooted (Ingrain) or under Aqua Ring: a draw at 128 for +2.
6. A cursed target: a draw at 70 for +3.
7. Then, above 70% of its own HP or at evasion +0: nothing more. Else at under 40% of its own HP or the target's: -2.
   Else a draw at 70 for -2.

`confirmed`: `battle_turns.py`'s mark cases, Double Team beside Tackle under flags 0x07, the trainer's Pokémon at 100%,
60% or 30% of its HP, at evasion +3, rooted, and the player badly poisoned, seeded or cursed. With the Mean Look cases:
152 turns played, 144 the same and 8 refused (infatuation). With flag 2's block not read, 31 Double Team cases differ.

## Haze

**Effect 25** (Haze, target field 0x40).

| Rule | Confidence |
|---|---|
| No draw, never fails | `confirmed` |
| Every battler's stages go back to 6 | `confirmed` |
| Bit 0x00100000 of each condition word is cleared | `confirmed`; what the bit is: `guess`, Focus Energy |
| A pass for its message and one at its end | `confirmed` |

Evidence: `battle_turns.py`'s haze cases, the player's Haze against the wild Starly using Growl and Sand Attack, and
the trainer's Pokémon's beside Tackle: 12 cases, 96 of 96 turns the same. The AI: [flag 2's choice](battle-moves-4.md#what-the-trainers-past-the-league-choose).

## Jump Kick

**Effect 45** (Jump Kick, Hi Jump Kick).

| Rule | Confidence | Evidence |
|---|---|---|
| Damage as plain damage | `confirmed` | jumpkick cases |
| On a miss the critical-hit and random-factor draws are still made | `confirmed` | jumpkick cases |
| On a miss the user loses half the damage the hit would have dealt, at most half the target's maximum HP, with no pass | `confirmed` | jumpkick cases |
| At a target its type cannot touch it crashes too, for half the target's maximum HP | `confirmed` | jumpkick cases at a Ghost-type Starly: 100 HP lost each turn, half its 200 |
| Hi Jump Kick is the same | `likely` | no case used it |
| AI flag 2 has no block for effect 45 (`~/pt-explainer/out/route221-251-45-179-wish.txt`) | | r221-jumpkick cases |

| Cases (`battle_turns.py`) | Setup | Result |
|---|---|---|
| jumpkick | the player's against the wild Starly using Double Team and Sand Attack; the trainer's Pokémon's beside Tackle; the player's at a Ghost-type Starly | 16 cases, 102 of 102 turns the same |
| r221-jumpkick | Jump Kick beside Tackle under flags 0x07, with the Aqua Ring cases ([Aqua Ring](#aqua-ring)) | |

**A crash that knocks its user out.** The user faints there, and its turn ends with the battle: the foe's move is not
made. As at any faint, its stages go back to neutral, in a single battle too. `confirmed`: the jumpkick-ghost cases,
where the second crash fells the player: 4 of 4 faint turns the same. In one, the Starly's Growl had lowered the
player's attack, which the record shows back at neutral; without that reset the turn differs.

**Not measured, refused by the engine:** Magic Guard and Reckless on the user, and the trainer's AI with effect 45
under flags past 0, 1, 2, 5 and 7.

## Pursuit

**Effect 128** (Pursuit) is plain damage as a move.

**At a switch.** When the player switches out while the enemy has chosen Pursuit, the enemy hits the battler leaving
before the newcomer comes in:

1. Its PP comes off the first slot holding the move.
2. A critical-hit and a random-factor draw, with no accuracy draw, at double power.
3. A pass.

The enemy does not act again that turn. `confirmed`: `battle_turns.py`'s pursuit cases, the player's against the wild
Starly, the trainer's Pokémon's beside Tackle, and the Starly's Pursuit at the player's switch on the first turn: 18
cases, 120 of 120 turns the same.

| At a switch in a single battle | Rule |
|---|---|
| The player's Pursuit as the trainer switches | the same |
| A pursuer asleep or frozen | does not chase: its move comes at its place, at the newcomer, and its turn of sleep is counted there |
| One paralysed, confused, burned or poisoned | chases, with no draw for full paralysis or for hitting itself |
| Pressure on the one leaving | costs 2 PP |
| One leaving from behind a substitute | the substitute takes the hit (`likely`: the records do not hold the HP of the one that left) |
| One felled as it leaves | the pass is drawn all the same, as with both standing; the member chosen comes in, and the turn closes |
| A trainer's Pokémon felled so | gives its experience at once, before the next is in; who came in is the next to share (`likely`: no case has a second member of the player's) |

`confirmed`, but for what the table calls `likely`: `battle_turns.py`'s `walllast-pursuit` cases, the wild Starly's at the player's
switch on the first turn, 39 cases, 117 of 117 turns the same; and its `walllast-chase` cases, the player's as a Perish Song at its
end brings the trainer's next in, with one reserve and with two, 42 cases, 126 of 126. A case stops at its first difference:

| Engine changed | The foe's: same, of 117 | The player's: same, of 126 |
|---|---|---|
| a sleeper chases | 99 | not recorded |
| one paralysed, burned or poisoned does not | 81 | 108 |
| a confused one does not | 99 | 108 |
| no more PP at Pressure | 108 | 108 |
| no pass after one is felled | 108 | 108 |

**AI flag 2:**

1. When its battler came in this turn, or at a Ghost or Psychic target: a draw, below 128 nothing, else +1.
2. Then at a target that knows U-turn (369): another such draw.

The explainer read the first test (command 67) as unsure; the cases settle it as the battler's arrival on the turn.
`confirmed` by `battle_turns.py`'s pursuit cases, the trainer's Pursuit beside Tackle under flags 0x07 at the player
as a Grass, Ghost and Psychic type: 36 cases, 174 of 174 turns the same.

| Control | Turns the same |
|---|---|
| without the arrival test | 261 of 267, with the combat cases |
| without flag 2's terms | 225 of 243 |

The friendship a member of the player's loses when felled so is `likely` a faint's; not recorded.

**Not measured, refused by the engine:** a trainer's Pokémon felled by Pursuit at a switch in a double battle, the trainer's AI with effect 128 under
flags 3, 4, 6 and from 8, and under flag 2 at a target that knows U-turn (the record of seen moves is not kept).

## Future Sight

**Effect 148** (Future Sight; Doom Desire is `likely` the same) works out its damage at use and deals it to the
target's slot at the end of the turn two turns later.

| Step | Rule |
|---|---|
| Use, none due on that slot | one draw, the random factor (0x0225AEC3); stores the damage: the formula with no critical hit and that factor, without the same-type boost or the type chart; a pass for its message and one at its end |
| Use, one due on the slot | fails after an accuracy draw (0x0224F231), with one pass |
| Each turn's end | the slot's countdown (3 at use) falls by one |
| Countdown at 0 | the move lands on whoever stands in the slot: one accuracy draw for the stored user, then the stored damage, with no type factor (a Psychic-type Ralts took it unhalved) |
| Order | that draw comes after the first of the turn's closing sorts (battle.md, A whole turn) |

`confirmed`: `battle_turns.py`'s future cases, the player's Future Sight every turn against the wild Starly, and the
trainer's Pokémon's beside Tackle, 12 cases, 96 of 96 turns the same; and `battle_doubles.py`'s future cases, both
player battlers' Future Sight at the same foe (the second fails) and Ralts' beside Tackle, 12 cases, 72 of 72 turns
the same.

**The AI.** It estimates Future Sight as an ordinary hit landing now. Flag 0 gives -12 while one is due on either side
(a type the move cannot touch gives -10 first). This rule and the -12 are the explainer's reading (`likely`), and the
AI's choices in the cases above agree with it. Flag 2 has no block for it (`~/pt-explainer/out/ai-198-148-223.txt`):
`battle_turns.py`'s f2hit cases, Future Sight beside Tackle under flags 0x07 at a plain player and a Dark one, 8 cases,
32 of 32 turns the same.

**The landing.** `confirmed` by `battle_turns.py`'s foreseen cases: the trainer's at a Dark, a Fighting and a Psychic
player; a landing that knocks out; and one due on a slot, or from a user, that poison emptied at the same turn's end,
wild and trainer's, both ways: 31 cases, 134 of 134 turns the same.

| Rule |
|---|
| It reads no type at all |
| It knocks out like a hit |
| It belongs to the two slots: a user that has fallen, or a newcomer in its place, still makes the accuracy draw |
| On a slot where nobody stands at that moment it is lost, with no draw |
| Once a faint has ended the battle, nothing lands |

**Not measured, refused by the engine:** two landing at one turn's end, flag 7 beside a
partner that knows Future Sight or Doom Desire, and the trainer's AI with effect 148 under flags 3, 4 and 6.

## Imprison

**Effect 192** (Imprison, move 286) makes no draw. `confirmed` by the imprison cases (below), except the AI.

| Rule |
|---|
| Every use, even one that fails, sets bit 0x40000000 of the move-effect word (+0x80) of each battler on the other side |
| Fails when the user's word already has 0x2000, or when no battler on the other side, standing or not, knows one of the user's moves |
| Else it sets 0x2000 on the user |
| A pass for its message when it works, and one at its end, as Lucky Chant |
| While the user has 0x2000, a battler on its other side cannot choose a move the user knows |
| A switch or a faint clears the word |

Evidence: `battle_doubles.py`'s imprison cases, 12 cases, 54 of 54 turns the same, the +0x80 word recorded each turn.

| Cases | Setup | Shows |
|---|---|---|
| imprison-foes | Magnemite's Imprison fails (no player battler knows Pound); Ralts' works (they know Growl) | the player battlers carry 0x40000000, Ralts 0x2000 |
| imprison-player | both player battlers use it at foes that know none of their moves | it always fails |

**The AI.** Flag 0 gives -10 when the target has 0x40000000 and the AI's own word has no 0x2000; with 0x2000 it changes
nothing. This is the explainer's reading (`likely`), and the AI's choices in the cases agree with it.

**Not measured, refused by the engine:** a battler choosing while one of its moves is blocked (the game leaves the move
out of the choice; for the player the move cannot be picked), a move blocked after it was chosen (the game shows a
message in its place), a Baton Pass, and the trainer's AI with effect 192 under flags 3, 4, 6 and from 8 (flag 2:
Flag 2's simple blocks). For all status moves, the engine also refuses flag 1 at a target the move's type hits four
times over, a term it has not measured.

## Mud Sport

**Effect 201** (Mud Sport, move 300, a field move: no target is chosen) makes no draw. The explainer's reading:
`~/pt-explainer/out/effect-201.txt`. `confirmed` by the mud cases (below).

| Rule |
|---|
| Fails while its user carries bit 0x10000 of its move-effect word (+0x80), with one pass |
| Otherwise it sets the bit, with two passes |
| Only the user's own bit counts |
| While any battler's word has the bit, fainted or not, an Electric move's power is halved, rounded down, before the damage formula |
| The halving is in the trainer AI's damage estimate too |
| Nothing counts it down |

Evidence: `battle_doubles.py`'s mud cases, 12 cases, 72 of 72 turns the same. Without the halving in the AI's estimate,
the foes' choices from the second turn on differ.

| Cases | Setup |
|---|---|
| mud-player | both player battlers use Mud Sport every turn beside Tackle (it works once each, then fails), against Magnemite's ThunderShock and Tackle and Ralts' Tackle and Growl |
| mud-foes | Magnemite has Mud Sport and ThunderShock, beside Ralts with Tackle and Mud Sport |

**The AI.** The explainer's reading; the cases' choices replay with it, but no case puts the AI under half its HP, so
flag 2's -1 there is `likely`.

| Flags | Rule |
|---|---|
| 0 | loads the target's ability once (Soundproof's load); -10 when the AI's own battler carries the bit |
| 2 | -1 when the AI's HP is under half; else +1 at an Electric target and -1 at any other |
| 1, 3 and 7 | nothing |

The engine refuses Mud Sport under flags other than 0, 1, 2, 3, 5 and 7 (flag 5: battle-moves-2.md, Feint).

**Not measured:** that the bit goes when its user leaves the field (the explainer's reading, `guess`; no case
switches).

## Water Sport

**Effect 210** (Water Sport, move 346, a field move) is Mud Sport's twin (`~/pt-explainer/out/effect-210.txt`):

| Rule |
|---|
| The mark is bit 0x20000 of the user's move-effect word |
| Fire moves' power is halved, rounded down, while any battler carries it, at the same step of the damage routine |
| The same draws (none) and passes as Mud Sport, and failure while the user carries its own bit |
| AI: flag 0's -10 when the AI's own battler carries the bit; flag 2's +1 at a Fire target, else -1, and -1 under half HP |
| A Fire move under both Sports is halved once; an Electric one too |
| Baton Pass keeps both marks (`guess` from the code; Baton Pass is not played) |

`confirmed`: `battle_doubles.py`'s water cases, the mud cases with Ember in place of ThunderShock: 12 cases, 72 of 72
turns the same. With no Fire halving, 51 of them differ.

**Not measured:** the halving in the AI's estimate (`likely`: no record's choice turned on it); flag 2 under half HP.

## AncientPower

**Effect 140** (AncientPower 246, Silver Wind 318, Ominous Wind 466; chance 10) deals damage as plain damage. After a
hit:

1. One draw from 0x022538B3, the paralysis chance's draw.
2. Below the chance mod 100, with the target standing, the user's attack, defence, speed, special attack and special
   defence each rise by 1; one at 12 stays there.
3. The raise adds no pass.

The explainer reads Serene Grace doubling the chance, and the AI scoring it as plain damage under every flag, the
chance not valued (`~/pt-explainer/out/effect-140.txt`). Serene Grace doubles the chance (battle.md, Abilities at an
added chance).

`confirmed`: `battle_doubles.py`'s ancient cases, AncientPower and Silver Wind for the player battlers against Tackle
and Growl or Leer, and for Magnemite and Ralts beside Tackle, eight turns at 300 HP: 12 cases, 96 of 96 turns the
same, 17 raises.

**Not measured, refused by the engine:** the AI with these moves under flags other than 0, 1, 2, 3 and 7.

## Low Kick and Grass Knot

**Effect 196** (Low Kick 67, Grass Knot 447; power 1 in the move record) deals damage as plain damage with a power from
the target's weight in hectograms, the Pokédex's list by species (pokedex.md). It makes the draws of plain damage and
no other. The trainer AI's estimate uses the same power, and flag 0 makes a third load of the target's ability for
Wonder Guard after the two of plain damage (`~/pt-explainer/out/effect-196.txt`).

The power is the first row of the table at 0x0226E5F0 whose limit is at least the weight:

| Weight limit | Power | Confidence |
|---|---|---|
| 100 | 20 | `confirmed` |
| 250 | 40 | `confirmed` |
| 500 | 60 | `likely`, the explainer's reading |
| 1000 | 80 | `likely`, the explainer's reading |
| 2000 | 100 | `likely`, the explainer's reading |
| else | 120 | `likely`, the explainer's reading |

`confirmed`: `battle_doubles.py`'s weight cases, Low Kick and Grass Knot beside Tackle for the player battlers against
Tackle and Growl or Leer, and for Magnemite and Ralts, six turns at 300 HP: 12 cases, 72 of 72 turns the same, every
foe choice the game's. Only the bands of 20 (Magnemite and Ralts) and 40 (Turtwig) come up.

**Not measured:** a battler whose weight the game changed in the battle (the game keeps it in the battler record at
+0x20, read at the start; the engine reads the species' list); the AI with these moves under flags other than 0, 1, 2,
3, 5 and 7, which the engine refuses.

## Metal Claw

**Effect 139** (Metal Claw 232, chance 10; Meteor Mash 309, chance 20) is AncientPower's chance with one stage: after a
hit, one draw from 0x022538B3, and below the chance mod 100 with the target standing the user's attack rises by 1, not
past 12 (`~/pt-explainer/out/effect-139.txt`). Serene Grace doubles the chance (battle.md, Abilities at an added
chance).

`confirmed`: `battle_doubles.py`'s claw cases, Metal Claw and Meteor Mash beside Tackle for the player battlers against
Tackle and Growl or Leer, and for Magnemite and Ralts, eight turns at 300 HP: 12 cases, 96 of 96 turns the same, at
least 14 raises.

**Not measured, refused by the engine:** the AI with these moves under flags other than 0, 1, 2, 3 and 7.

**Effect 276** (Charge Beam 451, Electric, special, power 50, accuracy 90, chance 70) is the same with the user's
special attack (`~/pt-explainer/out/story-batch3-victory-road.txt`). `confirmed` by `battle_turns.py`'s chargebeam
cases, the wild Starly's beside Tackle: 7 cases, 28 of 28 turns the same. Not measured: the trainer AI with it.

## Aqua Ring

**Effect 251** (Aqua Ring, move 392, on the user) makes no draw.

| Rule | Confidence | Evidence |
|---|---|---|
| Fails while its user carries bit 0x1000000 of its move-effect word (+0x80), with one pass | `confirmed` | aqua cases |
| Otherwise it sets the bit, with two passes, as Mud Sport | `confirmed` | aqua cases |
| At each turn's end a standing battler with the bit gets back a sixteenth of its maximum HP (at least 1), at most what it lacks | `confirmed` | aqua cases: each marked battler 18 HP up at each turn's end |
| The engine heals before poison, a burn or a hold takes HP | `guess` | no case has both |

Evidence: `battle_doubles.py`'s aqua cases, every battler at 150 of 300 HP: Aqua Ring beside Tackle for both player
battlers against Tackle and Growl or Leer, and for Magnemite and Ralts beside Tackle: 12 cases, 72 of 72 turns the
same.

**The AI.** The cases' choices replay with flags 0 and 7.

| Flags | Rule | Confidence | Evidence |
|---|---|---|---|
| 0 | loads the target's ability once (as Mud Sport); -10 while its own battler carries the bit (its own ring is on) | | aqua cases |
| 1 | draws only at a target four times weak to Water (battle.md, Flag 1's type reading) | | |
| 2 | at its own HP 30% or more, a draw for +1 at 128 (on a draw of 128 or more); below, nothing | `likely` (`~/pt-explainer/out/effect-251.txt`, `~/pt-explainer/out/route221-251-45-179-wish.txt`); `confirmed` for flag 2 | r221-aquaring cases |
| 3 and 7 | nothing | | |

r221-aquaring (`battle_turns.py`): Aqua Ring beside Tackle under flags 0x07 at 200, 70 and 50 of 200 HP, with the
jumpkick cases: 18 cases, 72 of 72 turns the same; without the draw, 46 of 53.

**Not measured, refused by the engine:** the AI under flags past 0, 1, 2, 3 and 7; that the bit goes when its user
leaves the field.

## Minimize

**Effect 108** (Minimize, move 107, on the user) is a stat-stage move (battle.md, Stat-stage moves): evasion one stage
up, with no draw and the passes of a stat move on the user (`~/pt-explainer/out/effect-108.txt`).

| Rule | Confidence | Evidence |
|---|---|---|
| Before the stage it sets bit 0x100 of the user's move-effect word (+0x80) | `confirmed` | minimize cases: the bit read in every record |
| The bit stays when the stage is at 12 and the move fails | `confirmed` | minimize cases: evasion at 12 in 34 turn ends |
| The bit is the mark Stomp's double power reads | `guess`, the explainer's reading | the engine refuses Stomp at a marked battler |
| AI: Double Team's scoring; flag 0 loads the target's ability twice, the second for No Guard (99), and gives -10 at evasion 12 | `confirmed` | minimize cases |
| AI flag 2: Double Team's block (`~/pt-explainer/out/flag2-stat.txt`, the evasion block for effects 16, 56 and 108) | `confirmed` | mark cases |

| Cases | Setup | Result |
|---|---|---|
| `battle_doubles.py` minimize | Minimize beside Tackle for both player battlers against Tackle and Growl or Leer, and for Magnemite and Ralts beside Tackle, eight turns at 300 HP | 12 cases, 96 of 96 turns the same |
| `battle_turns.py` mark | with Minimize (107) in Double Team's place, ten setups | 76 turns played, 72 the same and 4 refused (infatuation); with flag 2's block not read for it, 13 of 48 |

**Not measured, refused by the engine:** Stomp at a marked battler; the AI with Minimize under flag 3 (one draw on the
first turn) and past flags 0, 1, 2 and 7.

## Wake-Up Slap

**Effect 217** (Wake-Up Slap, move 358) (`~/pt-explainer/out/effect-217.txt`).

| Rule | Confidence | Evidence |
|---|---|---|
| Damage as plain damage, at double power (power x 20 / 10) when the target's status has a sleep count (0x07) | `confirmed` | slap cases |
| After the hit, a target left standing wakes: its sleep count is cleared | `confirmed` | slap cases |
| No draw and no pass beyond a plain hit's | `confirmed` | slap cases |
| AI flags 0, 1 and 7: plain damage at the move's own power | `confirmed` | slap cases, foes' choices included; slap7 cases |
| AI flag 2, with no draw: -1 at a target it does not hurt fully (immune, a quarter or a half), else +1 at a sleeping target | `likely` | no slap7 choice turns on it (with it left out, 110 of 110 too) |
| AI flag 5 (status moves) makes no draw for it: the AI estimates its damage, also at a Ghost (`~/pt-explainer/out/ai-flag5-and-232.txt`) | `confirmed` | slap21 cases |

| Cases | Setup | Result |
|---|---|---|
| `battle_doubles.py` slap | Wake-Up Slap beside Tackle for both player battlers, both foes asleep for 3 turns at the start; for Magnemite and Ralts beside Tackle with both player battlers asleep; six turns at 300 HP | 12 cases, 72 of 72 turns the same |
| `battle_turns.py` slap7 | flags 0x7, the trainer's Pokémon with Wake-Up Slap and Tackle against the player awake, asleep, a Ghost type and a Psychic type | 22 cases, 110 of 110 turns the same, the AI's choices included |
| `battle_turns.py` slap21 | the slap7 set under flags 0x21 | 19 cases, 95 of 95 turns the same; with flag 5's draw made for it, 0 of 19 |

**Not measured, refused by the engine:** the AI with Wake-Up Slap under flags past 0, 1, 2, 5 and 7.

## Follow Me

**Effect 172** (Follow Me, move 266, priority 3, on the user). The explainer's reading is
`~/pt-explainer/out/effect-172.txt` and `follow-me-wakeup.txt`. `confirmed` by the follow cases (below).

| Rule |
|---|
| No draw, cannot fail |
| Marks its user's side: bit 0x100000 of the side record at ctx+0x1C4 + 8 x side, the user in bits 21-22 |
| A second user that turn replaces the first |
| Two passes, as Aqua Ring's success |
| For the rest of the turn a move of the other side aimed at one battler goes to the marked battler while it stands, with no draw |
| Spread moves, and moves at the user or its side, are not redirected |
| The mark is cleared after the turn's end effects, at every turn's end; not at a faint or a switch |

**The AI.** Flag 0 loads the target's ability once (as Mud Sport); flags 1, 2 and 3 do nothing. Flag 7 makes one draw:
on 64 or more (of 256) the score changes by the AI's own HP and its partner's, in bands of floored percent of the HP,
strictly above 30%, 50% and 90%:

| Own HP | Partner above 90% | Partner 51-90 | Partner 31-50 | Partner at most 30 |
|---|---|---|---|---|
| above 90% | -1 | +1 | +2 | +3 |
| 51-90 | -2 | -1 | +1 | +2 |
| 31-50 | -2 | -2 | +1 | +2 |
| 30% or less | -5 | -5 | -5 | -5 |

Evidence: `battle_doubles.py`'s follow cases, 12 cases, 72 of 72 turns the same, 34 moves redirected, every foe choice
the game's:

| Cases | Setup |
|---|---|
| foes | Follow Me beside Tackle for Magnemite next to Ralts with Tackle and Growl, the two foes' HP set per case so 10 of the table's band pairs come up |
| player | Follow Me beside Tackle for both player battlers against Tackle and Growl or Leer, six turns |

**Not measured:** a move aimed at one foe at random (target kind 2, which the engine does not play), read as
redirected too without its draw; a move aimed at the user's own ally, which the engine redirects as the explainer
guesses; Lightning Rod beside it.

## Metronome

**Effect 83** (Metronome, move 118, target kind 0x01). The explainer's reading is `~/pt-explainer/out/effect-83.txt`.

1. Pick a move with one draw per try: (value mod 467) + 1, so 1 to 467.
2. Try again while the user knows the move, it is on the ROM's list of moves Metronome cannot call, or Gravity runs
   and bars it (19, 340, 26, 136, 150 and 393; `likely`: no record meets one).
3. Play the called move as if chosen, with its own draws.
4. In a double battle, a called move aimed at one battler gets its foe after the pick: the other side's Follow Me user
   while it stands, with no draw; else, with both foes standing, one draw at 0x02253BC5 picks the foe by the value's
   low bit, reversed (an even value gives the second foe of the pair); else the foe that stands.

| The list of moves it cannot call | |
|---|---|
| Place | overlay 16 at 0x33B1C |
| Entries | little-endian 16-bit move numbers |
| 0xFFFE | a gap to skip |
| 0xFFFF | the end |
| Engine | reads it at load, and refuses a list with no end within 64 entries |

The trainer AI: flag 0 loads the target's ability once, and flags 1, 2, 3 and 7 do nothing (as Mud Sport).

`confirmed`, with these cases:

| Cases | Setup | Result |
|---|---|---|
| `battle_doubles.py` metronome | Metronome for one player battler and for both foes, 8 turns each | 12 cases, 96 turns: 52 the same, 44 refused because the called move (or a later turn's state from it) is not played yet; none differs |
| `battle_turns.py` sg-metronome | Metronome beside Tackle for the player against Tackle and Growl, and for the trainer under flags 0x01 and 0x07 | 18 cases: every turn played the same, 5 refused for a called move not played |

The foe's recorded target is not compared on a Metronome turn, since the AI records the user's chosen target, not the
called move's.

**A called move that holds its user** (Petal Dance, Rollout, Uproar, Bide, a recharge, a charge) goes on in the turns after: the
user is not asked, uses the called move and not Metronome, and spends no PP. The choice ends as the move's own rules end it.
The engine keeps the move in `Battler::called` and gives Metronome, Copycat, Assist and Mirror Move the one rule.
`Action::calledBy` names the caller on each action its called move makes that turn, and is 0 in the turns after.

`confirmed` for Metronome: `battle_turns.py`'s called cases, from seeds whose draw calls Razor Wind, Skull Bash, Sky Attack, SolarBeam,
Fly, Dig, Rollout, Thrash, Petal Dance, Uproar, Hyper Beam, Bide, Bounce or Shadow Force, four turns each: 29 cases, 115 of 115
turns the same, and one refused, which called a move not played. With the move not kept, 26 of the cases differ. For the
other three it is `likely`.

**Not measured:** the extra refusals the explainer reads
under Heal Block (105 and thirteen others), which the engine does not bar for a called move; the 0xFFFE gap mark's place in the list, read but not seen to matter.

## Magnet Rise

**Effect 252** (Magnet Rise, move 393) makes no draw. `confirmed` by the rise cases (below), except the AI.

| Rule |
|---|
| Fails while the user's turns of it run (bits 13-15 of the counter word, +0x8C, not 0), or with Levitate |
| Otherwise it sets bit 0x08000000 of the move-effect word and 5 turns, with a pass for its message |
| A pass at its end either way, as Lucky Chant |
| At each turn's end the turns fall by one, with no draw; at 0 the bit goes |
| Used on turn N, it is gone at the end of turn N+4 and works again on turn N+5 |
| While the turns run, a Ground move does not touch the battler: a hit at it draws for a critical hit, the random factor and accuracy, then only the pass at the move's end, with no chance draw |
| The AI's type routine reads it the same way: a Ground move's estimate is 0 and its effectiveness score 0 |

Evidence: `battle_doubles.py`'s rise cases, 12 cases, 84 of 84 turns the same, the +0x80 and +0x8C words recorded each
turn.

| Cases | Setup |
|---|---|
| rise-foes | Magnemite uses Magnet Rise and Tackle, beside Ralts with Tackle and Leer |
| rise-player | both player battlers use it every turn against Ralts with Mud-Slap, which hit a risen player battler 3 times |

**The AI.** Flag 0 gives -10 when the AI's own bit is set, or it has Levitate or a Flying type. A Ground move at a risen
target gets flag 0's -10 for a move that cannot touch. This is the explainer's reading (`likely`), and the AI's choices
in the cases agree with it.

**Not measured, refused by the engine:** Magnet Rise by a battler rooted by Ingrain (the explainer says it fails), and
the trainer's AI with effect 252 under flags past 0, 1, 2 ([flag 2's choice](battle-moves-4.md#what-the-trainers-past-the-league-choose)), 5 and 7. A switch or a faint clears both words (`guess`: no
case switched). Gravity and Iron Ball are not played.

## Gyro Ball

**Effect 219** (Gyro Ball, move 360) is a damaging move.

| Rule | Confidence | Evidence |
|---|---|---|
| Its power is worked out at each target before the draws: 25 times the target's speed over the user's, plus 1, an integer divide, at most 150 | `confirmed` | gyro cases |
| Then it draws and hits as plain damage, with no chance | `confirmed` | gyro cases |
| The AI's estimate uses the same power from the same stored speeds | `confirmed` | gyro cases |
| The speeds are not read fresh: they are the ones the last turn-order compare stored for each slot | `likely`, the explainer's reading | every case's speeds stayed the same within a turn |
| Every speed sort stores them for every battler it compares, so the turn's first sort, before any move, stores the speeds the move then reads | `likely`, the explainer's reading | as above |
| AI flag 2's block for it is empty (`~/pt-explainer/out/places-near-batch1.txt`) | `confirmed` | gyro2 cases |

| Cases | Setup | Result |
|---|---|---|
| `battle_doubles.py` gyro-player | both player battlers use Gyro Ball at their own speed | 18 cases in all, 90 of 90 turns the same |
| `battle_doubles.py` gyro-slow | they use it at speed 20, set after the battle opened, so only the turn's compare stores it | as above |
| `battle_doubles.py` gyro-foes | Magnemite and Ralts use it beside Tackle | as above |
| `battle_turns.py` gyro2 | Gyro Ball beside Tackle under flags 0x07, the trainer's Pokémon slower, faster or as fast | 12 cases, 36 of 36 turns the same |

The gyro2 records carry the speeds the game had stored at the first choice (the `compared` line): the cases set the
speeds after the battle opened, and the AI's first estimate reads the stored ones.

**Not measured, refused by the engine:** a speed changed since the last compare (the explainer reads a second sort
after a speed change as a `guess`), a user of speed 0, and the trainer's AI with effect 219 under flags 3, 4 and 6.

## Captivate

**Effect 265** (Captivate, move 445, both foes) is a stat move.

| Rule | Confidence |
|---|---|
| At each foe in speed order: one accuracy draw, then two stages off its special attack, with a pass, as Growl's one stage off attack | `confirmed` |
| Fails at a foe of the user's own gender, or when either is genderless: no stage change and no pass for that foe | `confirmed` |
| A battler's gender is the low nibble of battler byte +0x7E: 0 male, 1 female, 2 none | `confirmed` |
| The engine works the gender out from the species' gender ratio and the personality's low byte (species.md, 0x10), as the game sets the byte when the battle opens | `likely`: the cases' unedited Ralts and Turtwigs agree |

Evidence: `battle_doubles.py`'s captivate cases, with Ralts made female (the nibble and the personality's low byte,
0x10, together): 18 cases, 84 of 84 turns the same.

| Cases | Shows |
|---|---|
| captivate-player | both player battlers' Captivate takes Ralts to -6 and never touches Magnemite |
| captivate-male | with Ralts left male, it never lands |
| captivate-foes | the female Ralts lowers the male Turtwigs; Magnemite's always fails |

## Destiny Bond

**Effect 98** (Destiny Bond, move 194, the user). The rules are the explainer's reading (the clear at 0x0224E7F4; the
take-down in the faint loop after an action, sub_seq 83). A row is `confirmed` where the dbond cases (below) play it,
as `battle_cases_moves.py` names what each case plays; the others stay `likely`.

| Rule | Confidence |
|---|---|
| Sets the user's condition bit 0x02000000 (battler +0x70), with no draw of its own and no failure, and two passes, as a status that lands | `confirmed` |
| The bit is cleared as its holder next acts | `confirmed` (the longfast cases) |
| That clear comes before the checks that can stop the move (sleep, paralysis, confusion) | `likely` |
| It is cleared with the rest of the condition word at a switch or a faint | `likely` |
| It is not cleared at the turn's end, so a bond made after the foe's hit still holds when the foe hits first next turn | `confirmed` (the longslow cases) |
| When a foe's action knocks the holder out, the foe's HP goes to 0 and it faints after the holder | `confirmed` (the fast cases) |
| A faint at the turn's end (poison, a burn) does not take the foe down | `likely` |
| No draw | `confirmed` |

| Cases (`battle_turns.py` dbond) | Result |
|---|---|
| a wild Starly with Destiny Bond and Tackle against a strong player, at 30 HP faster than the player, and at 80 HP faster and slower | 24 cases, 39 of 39 turns the same |
| the trainer's Pokémon with the two moves under flags 0x01 and 0x03 | 8 cases, 12 of 12 turns played the same |

| Control | Turns the same |
|---|---|
| no take-down | 25 of 39 |
| the bond kept past its holder's action | 37 of 39 |

- In the game's record a fallen holder keeps its bit: the game clears it later in the faint, after the battle has
  ended, and the replay leaves it out there.
- The player's fall comes after the holder's message and HP drain, past the recorder's usual 300 frames: these cases
  run 900.
- That its bond holds changes nothing in the trainer AI's choice ([flag 2's choice](battle-moves-4.md#what-the-trainers-past-the-league-choose)).

In a double battle: [battle-doubles.md](battle-doubles.md#moves-that-play-as-in-a-single-battle).

**Refused, as not measured:** a holder knocked out by a move that does not go through the hit's
faint, and the AI under flag 2 (it draws, 0x130A).

## Horn Drill

**Effect 38** (Horn Drill 32, Guillotine 12, Fissure 90) makes no critical draw and no damage roll.

| Rule | Confidence |
|---|---|
| Its one draw is its own accuracy test: a hit when the draw out of 100 is below the move's accuracy plus the user's level less the target's, and the user's level is at least the target's | `confirmed` |
| The draw is made at a higher target too, and then the move always misses | `confirmed` |
| A hit takes all the target's HP | `confirmed` |
| At a type the move cannot touch (a Ghost for Horn Drill) the draw is made and the move has no effect | `confirmed` |
| Sturdy ends the move with no draw, unless the user has Mold Breaker | `confirmed` |
| No Guard in either skips the draw, leaving the level test | `confirmed` |
| Lock-On and Mind Reader skip it too | the explainer's reading |

The explainer: `~/pt-explainer/out/effects-177-46-38-101-260-253.txt` 3, `ohko-draws.txt`.

The one-hit KO's message comes before the experience: the game gives it about 450 frames after the faint, not 300 as
after other moves, so `battle_turns.py` records these cases later (`settle`). Recorded at 300, the experience was read
before it was given, and every KO turn looked 1 or 2 draws off.

`confirmed`: `battle_turns.py`'s ohko cases, a wild Starly's Horn Drill at the player with the Starly's level above,
equal to and below the player's; the player's at the Starly, at a Ghost-type Starly, and the player's Tackle at the
Starly at 1 HP: 48 cases, 150 of 150 turns the same.

| Control | Turns the same |
|---|---|
| without the level bonus to the chance | 146 of 150 |
| without the level test | 132 of 139 |
| without the faint handled as a damaging move's | 147 of 150 |

**The trainer's AI** (the explainer, same file, 3, and `ai-flags-4-5-sweep.txt`) does not estimate these moves (power
1, outside the always-estimated list), so flag 1 gives no -1 and no knock-out term, flag 7 sends them the status moves'
way and flag 5 makes its draw.

| Flag | Rule |
|---|---|
| 0 | -10 at a type the move cannot touch (for Horn Drill and Fissure; the general -10 is not added to it) |
| 0 | -10 at Sturdy unless the AI has Mold Breaker (`likely`, the explainer's reading) |
| 0 | -10 when the AI's level is below the target's |
| 2 | a draw at 192, +1 when the draw fails |
| 4 | a draw at 128 for +2 |

`confirmed` by `battle_turns.py`'s ohko-ai cases, the trainer's Horn Drill beside Tackle under flags 0x01, 0x07, 0x11
and 0x21, the player at level 10 and the trainer's Pokémon at 15, 10 and 5, and at 15 against a Ghost player: 46
cases, 151 of 151 turns the same.

| Control | Turns the same |
|---|---|
| without flag 4's draw | 115 of 126 |
| without flag 2's | 111 of 123 |
| without the level test | 113 of 124 |
| with the general -10 added at the Ghost | 110 of 121 |
| with the move estimated | 98 of 115 |

Sturdy and No Guard: `battle_turns.py`'s untouched-drill and breaker-drill cases, 11 cases, 19 of 19 turns the same. With a draw at Sturdy, the 3 Sturdy cases differ;
with one at No Guard, the 6 with it.

**Not measured:** Lock-On and Mind Reader; the level test with No Guard; double battles; the trainer AI with Guillotine at a type
it cannot touch (flag 0 skips the immunity test for it, the explainer reads). The engine refuses them.

## Psywave

**Effect 88** (Psywave, move 149, a foe). The rules are the explainer's reading (the draw at 0x02242C91). A row is
`confirmed` where the psywave cases (below: the player at level 30, the wild Starly, at which Psywave is neutral) play
it; the others stay `likely`.

| Rule | Confidence |
|---|---|
| Fixed damage of the user's level times *n* over 10, rounded down | `confirmed` |
| At least 1 (at level 30 the least is 15) | `likely` |
| *n* is a draw modulo 11 plus 5 (5 to 15) | `confirmed` |
| No critical hit and no damage roll | `confirmed` |
| No type multiplier | `likely` |
| A type the move cannot touch takes nothing, as other fixed damage (battle.md, Fixed damage) | `likely` |
| The Psywave draw comes before the accuracy draw, and is made when the move misses | `confirmed` |

Evidence: `battle_turns.py`'s psywave cases, the player's Psywave at level 30 against the Starly: 8 cases, 40 of 40
turns the same, 5 of them misses; with the Psywave draw after the accuracy draw, 2 of 7.

The trainer AI's estimate of it draws: [battle-moves-2.md](battle-moves-2.md), Psywave's estimate.

## Attract

**Effect 120** (Attract, move 213). `confirmed` by the attract cases (below), except the rows marked otherwise.

| Rule | Confidence |
|---|---|
| One accuracy draw; no draw of its own | `confirmed` |
| A target of the user's other gender (Captivate) that is not already infatuated is infatuated with the user (battle.md, Infatuation), with a pass; the move ends with a pass | `confirmed` |
| Fails at a target of the user's own gender, when either is genderless, and at an infatuated target | `confirmed` |
| Oblivious fails it after the accuracy draw (battle.md, What keeps a status off) | `confirmed` |
| A Destiny Knot passes it back (refused) | `likely`, the explainer's reading |
| AI flag 0: -10 at a target already infatuated, with Oblivious, or of the user's gender or none | `confirmed` |
| AI flag 2 | not measured, refused |

| Cases (`battle_turns.py` attract) | Result |
|---|---|
| a male Turtwig's Attract at a female wild Starly and at a male one; a female Starly's beside Tackle at the Turtwig; a female trainer's Pokémon with Tackle and Attract under flags 0x01 and 0x03 | 23 cases, 122 of 122 turns the same |

| Control | Turns the same |
|---|---|
| the infatuation never set | 26 of 37 wild turns |
| flag 0's -10 always | 6 of 14 trainer turns |

**The AI.** Flag 0 gives -10 at a target with Oblivious, or when the two are not of opposite genders; the stat rules of
Stat-stage moves (Clear Body, White Smoke, special attack at -6) follow. Only the first -10 counts: each ends flag 0 for
the move. This is the explainer's reading (`likely`), and the AI's choices in the cases agree with it.


## Swift

**Effect 17** (Swift, Faint Attack, Aerial Ace and others; the moves have accuracy 0) deals damage as plain damage but
makes no accuracy draw: the critical-hit and random-factor draws, then the after-move draws, and the move always hits,
whatever the stages. The trainer's AI scores it as a damaging move under flags 0, 1, 5 and 7. `confirmed`:

| Cases | Setup | Result |
|---|---|---|
| `battle_turns.py` swift | the player's Swift against the wild Starly using Double Team and Sand Attack (its evasion up to +6, the player's accuracy down to -5, every Swift a hit); the Starly's Swift beside Double Team; the trainer's beside Tackle (flags 0x23, chosen 48 times of 48) | 18 cases, 144 of 144 turns the same |
| `battle_doubles.py` sure | Faint Attack (one target) for both player battlers against foes with Double Team or Sand Attack beside Tackle, and for the foes beside Tackle (flags 0x81) | 12 cases, 72 of 72 turns the same |

**AI flag 2** adds to it by the stages. The explainer read it first.

| Stages | Score |
|---|---|
| the target's evasion above +4 (stage 10), or the AI's own accuracy below -4 | +1, then a draw: below 100 nothing, else +1 more |
| evasion above +2, or accuracy below -2 | the draw alone |
| otherwise | nothing |

`confirmed`: `battle_turns.py`'s swift-even, -near, -far and -blind cases, the trainer's Swift beside Tackle under
flags 0x07, at the player's evasion stage 6, 9 and 11 and at the trainer's Pokémon's accuracy 1: 32 cases with the
older swift ones, 232 of 232 turns the same; without flag 2's terms, 160 of 184.

**Not measured, refused by the engine:** the trainer's AI with effect 17 under flags 3, 4, 6 and from 8; a
semi-invulnerable target. Swift in a double battle aims at both foes (battle-doubles.md, Double battles: spread moves).

## Vital Throw

**Effect 78** (Vital Throw; accuracy 0, priority -1 in the move data) is a hit with no accuracy draw, as Swift: the
critical-hit and random-factor draws, then the after-move draws, and it moves after the other battler as its priority
says. The AI scores it as a damaging move, measured under flags 0 and 1.

`confirmed`: `battle_turns.py`'s vital cases, Vital Throw beside Tackle for the trainer's lead, forced or chosen by its
AI under flags 0x01 and 0x03, both sides at 200 HP: 12 cases, 60 of 60 turns the same, 42 Vital Throws, every one a
hit. With the accuracy draw of other moves, 2 of 14 turns the same.

**Not measured:** a double battle, where the engine plays it as Swift's single target; flags 5 and 7, which it plays
as for Swift; flags 2 and 3, which it refuses.

## Poison Fang

**Effect 202** (Poison Fang 305, chance 30) is the poison chance with a bad poison: after a hit, one draw below the
chance mod 100 sets status bit 0x80 with the counter at 0, as Toxic, on a standing target with no status and not of
type Poison or Steel. `confirmed`: `battle_turns.py`'s pfang cases, the player's Poison Fang against the wild Starly
and the trainer's beside Tackle, both sides at 999 HP: 15 cases, 112 of 112 turns the same, 11 bad poisonings, 7 of
them to a faint at the turn's end.

Synchronize on the target: [battle.md](battle.md#what-keeps-a-status-off). A double battle plays it as the poison chance, `likely`.

## Struggle

**Move 165**, used by a battler with no move that has PP. `confirmed` by the struggle cases (below).

| Rule |
|---|
| The player's: whatever it chose (FIGHT gives no move menu) |
| The wild Pokémon's: with no pick draw |
| The trainer's: with no AI at all: no setup draws, no script, no pick |
| A hit with no accuracy draw and no type, so no type factor and no same-type bonus |
| The critical-hit and random-factor draws, the damage, then its user loses a quarter of its maximum HP, at least 1 |
| The cost is paid before the hit's pass, and may knock the user out, after the target. In a double battle that pass is then a fallen battler's |
| No PP is spent |

Evidence: `battle_turns.py`'s struggle cases, the player's, the wild Starly's and the trainer's battler with no PP,
200 HP each: 17 cases, 68 of 68 turns the same, the struggler fainting from the cost in each.

| Control | Result |
|---|---|
| the cost a quarter of the damage | 0 of 17 |
| Normal type | 44 of 50 |
| an accuracy draw | 0 of 17 |
| the trainer's AI drawing as for a move | the generator 5 draws ahead on every first turn |

**A trainer's slot with no PP** beside one with PP is passed over: its script does not run and it cannot be picked.
`confirmed`: the barred cases, the trainer's first slot at 0 PP beside its second at 30, under flags 0x01 and 0x07:
12 cases, 60 of 60 turns the same; scored as a usable slot, 14 of 26, 12 refused. The struggle and barred cases find
the first mover by the first HP to fall when a side has no PP, as Struggle spends none.

**In a double battle** its user hits a foe drawn as it moves, as Petal Dance's, at the start of its action, though
move 165's record names one chosen foe. `confirmed` by
`battle_doubles.py`'s `struggle-` cases, one of the four battlers with no PP and all at 200 HP: 12 cases, 49 of
60 turns the same. The other 11 differ only in the HP of a battler that gained a level under the case's forced highest HP
([battle-doubles.md](battle-doubles.md#the-old-records-what-still-differs)). With the target not
drawn, 95 turns of the file's 148 are the same and not 137; with no cost, 95; with the cost's faint left out, 133.

| Rule |
|---|
| The player's: FIGHT asks for no move and no target |
| A trainer's: nothing is drawn as it chooses, not even the first pick; the recorded target is 0 |
| Then the critical hit, the random factor, the damage and the quarter of the user's maximum HP, with no accuracy draw |

Not measured there: a user with one foe left (the engine draws nothing then, as for Petal Dance) and a wild one's.

**Not measured, refused by the engine:** Struggle under Encore. `likely`, from the explainer's
reading: a semi-invulnerable target still dodges it, Protect stops it with no cost, and Encore, Disable, Mimic and
Sketch refuse it.

## U-turn

**Effect 228** (U-turn 369). `confirmed` by the uturn and uturn-mine cases (below).

1. It hits as a plain damaging move: accuracy, critical hit and random factor, and no chance draw.
2. If it hit, its user still stands and a member of its side can fight: the user goes back and another comes in, with
   no draw and no pass of its own.
3. The move's end follows.

| Rule |
|---|
| A trainer's newcomer comes in by the pick after a faint (battle.md, The trainer's next Pokémon), read with the U-turn's user in its battler slot |
| The player's is picked on the party screen, as after Baton Pass, with no draw |
| Play asks for the player's as the move is chosen, as for Baton Pass; the game asks after the hit |
| With no member to send, the move is a plain hit |
| The trainer's AI under flags 0x01 and 0x03 scores it as plain damage |

| Cases (`battle_turns.py`) | Setup | Result |
|---|---|---|
| uturn | the player's and the wild Starly's U-turn with no member to send; the trainer's beside Tackle with Rattata (Tackle) behind it, or Rattata and a copy with U-turn, under flags 0x01 and 0x03, against the player's Growl | 26 cases, 156 of 156 turns the same, with 36 switches |
| uturn-mine | the player's U-turn to a Chimchar with Tackle, against the trainer's lead at 200 HP under flags 0 and 0x03 | 12 cases, 60 of 60 |

| Control | Turns the same |
|---|---|
| the first member always sent | 117 of 124 |
| a pass for the newcomer | 78 of 92 |

**In a double battle** the first foe's U-turn sends it back for the member its trainer picks as after Baton Pass in a
double battle: one draw for the player battler it weighs the members against (Baton Pass). `confirmed`:
`battle_doubles.py`'s forest-uturn cases, Eterna Forest's foe 1 (trainer 201, three Pokémon) with U-turn alone or
beside Tackle against the player's Tackle, four turns: 8 cases, 32 of 32 turns the same, with 7 switches. With no
switch in a double battle, 24 of 32. The player's, by either battler, brings the member picked with no draw more, and so does its
Baton Pass: `battle_doubles.py`'s mine cases, 16 cases, 24 of 24 turns the same.

**A knock-out.** `confirmed`: `battle_turns.py`'s uturnko cases, the player's at a wild foe of 1 HP and of 200, and at a
trainer's with one more; the trainer's, with one or two behind it, at a player of 1 HP with a second member: 18 cases,
53 of 53 turns the same. The experience was seen on the screen in one of them.

| Rule |
|---|
| When the hit knocks the target out the switch still comes, and first: a trainer picks against the fallen one |
| Then the faint is shown, and its side sends its next, picked against the newcomer |
| The experience is the U-turn's user's, not the newcomer's |
| A wild foe's faint ends the battle, and nobody goes back |

**Not measured, refused by the engine:** U-turn in a double battle by the second foe or a multi battle's partner,
flag 2's block in a double battle, and flag 2 beside Psywave or Magnitude, or with a reserve's Gyro Ball (their
estimates draw or read speeds not compared). In the cases, a trainer's Pokémon that comes back keeps the HP of its
party entry: a case's edit to the battler's HP is not kept when it goes back.

**Flag 2** (`~/pt-explainer/out/ai-uturn-1b37.txt`, block 0x1B37), in order:
1. At a target the move hurts half or less: -1, and nothing more.
2. With no member of the AI's side able to come in: nothing more.
3. When a move of the target's (any of its four, a status move too) is super effective on the AI's battler by type:
   one draw, -2 at a low byte of 64 or more.
4. Unless a member able to come in has a best estimate at the target above the battler's own (each its strongest
   damaging move, estimated as in the AI's damage estimate, a member's with the lead's types for the same-type boost:
   [Healing Wish](battle-moves-4.md#healing-wish)): one draw, and at 64 or more -2 and nothing more.
5. The target's HP above 70%: a draw for +1 at 64 or more, then one for +1 at 128 or more. Above 30%: one draw for +1
   at 128 or more. At 30% or less: a draw at 128 or more leads to a second, +1 at 128 or more.
6. The order test of [Payback](#payback): the AI first, or the tie's draw even, +1; else one draw for +1 at 128 or
   more.

`confirmed` by `battle_turns.py`'s uturn2 cases, the trainer's Chimchar with U-turn beside Tackle under flags 0x07
against the Turtwig (whose Withdraw is Water, super effective on the Chimchar), at 200 HP and at 50, with a Chimchar
behind it: the lead's partner from the case alone, one with Tackle, and one with Flamethrower, stronger than the lead's
U-turn: 35 cases, 102 of 102 turns the same.

| Control | Turns the same |
|---|---|
| without the block | 0 of 32 |
| no member ever stronger | 1 of 13 of the Flamethrower cases |

## Ingrain

**Effect 181** (Ingrain 275). `confirmed` by the ingrain cases (below). Flag 2 has no term for it
(`~/pt-explainer/out/effects-186-263-273-181-228.txt`): `confirmed` by the r210 cases.

| Rule |
|---|
| Roots its user: no draw, a pass for its message, then the move's end, and the move-effect word's bit 0x0400 set |
| Used again while rooted, it fails with its PP spent and no pass for the message |
| At each turn's end a rooted battler below its maximum HP regains a sixteenth of it, at least 1, with no draw, after Aqua Ring's heal |
| The trainer's AI under flags 0x01 and 0x03 scores it as Aqua Ring: a fail-when test on the roots |

| Cases (`battle_turns.py`) | Setup | Result |
|---|---|---|
| ingrain | the player's Ingrain at 100 of 200 HP against the wild Starly's Tackle and Growl; the wild Starly's beside Tackle; the trainer's beside Tackle under flags 0x01 and 0x03; six turns each | 24 cases, 144 of 144 turns the same; in format 3, which records the move-effect word, 138 of 138 turns the same with bit 0x0400 set from the first use (battle.md, The engine's turn: Record formats) |
| r210 | Ingrain beside Tackle under flags 0x07, four turns | with the Double Hit cases, 13 cases, 52 of 52 turns the same |

| Control | Turns the same |
|---|---|
| an eighth healed | 7 of 31 |
| the AI blind to the roots | 111 of 120 |

**Not measured, refused by the engine:** running or switching while rooted (the explainer reads both as refused by the
menu); Magnet Rise while rooted; Heal Block; the order beside Aqua Ring, Leech Seed and the held items when more than
one acts in a turn; the AI's flags past 0, 1, 2, 3 and 7. Roar and Whirlwind at a rooted target fail with no draw, as
at Suction Cups (Roar and Whirlwind).

## Bounce

**Effect 263** (Bounce 340) takes two turns:

1. The first turn: the user goes up, with no draw and two passes. It spends the PP and holds the condition word's lock
   0x1000 (the bit Bide's lock uses), which takes its next choice from it.
2. The second turn: it comes down with no PP spent and the lock gone, and strikes as a move with a chance to paralyse.
   Draws: accuracy, critical hit, random factor, then the chance's draw (30). A miss passes once more.

| A foe's move while it is up | Result |
|---|---|
| Gust, Twister | strikes it at double power |
| any other | misses after its accuracy draw |

`confirmed` for the steps and the table: `battle_turns.py`'s bounce cases, the player's Bounce against the wild
Starly's Tackle and against its Gust and Twister, the Starly's beside Tackle, and the trainer's beside Tackle under
flags 0x01 and 0x03: 35 cases, 232 of 232 turns the same.

| Engine changed | Result |
|---|---|
| no accuracy draw at a battler up | 59 of 82 |
| Gust not doubled | 184 of 190 |
| PP spent as it comes down | 34 of 63 |
| one pass on the way up | the generator 2 draws behind |
| no extra pass for a miss coming down | the generator 2 draws behind |

**Where it is up** the engine reads from the lock, with Bounce as the locked move.

- The engine keeps the move-effect word's bit 0x40 set between the turns, as Dig keeps 0x80: the explainer's reading.
  Format 2's bounce records do not hold the word, so 0x40 is `likely` (Dig's 0x80 is `confirmed`, see Dig).
- The trainer's AI under flags 0x01 and 0x03 scores it as a damaging move, and is not asked while the lock holds.
- Holding a Power Herb it strikes on the first turn (Held items).

In a double battle (battle-doubles.md, Bounce and Dig) the second turn strikes the target chosen on the first, a
stat-lowering move misses a battler up, and full paralysis brings it down.

**Not measured, refused by the engine:**
- what battle-moves-2.md (What misses a hidden battler) leaves out;
- a battler up kept from coming down by a flinch or infatuation;
- Gravity beside a battler up;
- the AI's flag 2 rules holding a Power Herb, and in sand or hail (Dig, The trainer's AI).

## Dig

**Effect 256** (Dig 91) is Bounce's two turns with the user underground in place of up:

| Rule | Value |
|---|---|
| Lock, passes and PP | the same as Bounce's |
| Move-effect word | bit 0x80 set from the first turn to the strike |
| The second turn | a plain hit (accuracy, critical hit, random factor) |
| A foe's move while it is underground | misses after its accuracy draw |
| Earthquake while it is underground | strikes it at double power |
| Magnitude while it is underground | refused, as a move of its own handler |
| Its strike, and Bounce's, at a target its type cannot touch (Dig at a Flying type) | makes its draws and passes once more, as after a miss |

`confirmed`: `battle_turns.py`'s dig cases, the player's Dig against the wild Starly's Tackle and against its
Earthquake, the Starly's beside Tackle against the player's Tackle, and the trainer's beside Tackle under flags 0x01
and 0x03: 30 cases, 240 of 240 turns the same.

| Engine changed | Turns the same |
|---|---|
| Tackle reaching underground | 119 of 137 |
| Earthquake not doubled | 192 of 198 |
| no pass at the Flying target | 156 of 168 |

**Not measured, refused by the engine:** as for Bounce. The explainer reads Future Sight, Doom Desire, Memento and
Helping Hand reaching it too (`likely`).

### The trainer's AI

Flag 2 scores Dig and Bounce with one block (`~/pt-explainer/out/dig-256.txt`, 4), in this order:

1. Holding a Power Herb: +2 and nothing more (refused: not measured).
2. At a target seen using Protect (battle.md, The AI's seen moves): -1 and nothing more.
3. When the move hurts the target half or less (or not at all): +1 and nothing more.
4. At a target badly poisoned, cursed or seeded: a draw, +1 at 80 or more.
5. Otherwise, in no weather, rain or sun: nothing when the target moves first or its last move was Lock-On; else the
   same draw. In sand or hail the AI's own type decides first (refused: the list of types is not read).

`confirmed` by `battle_turns.py`'s charge cases, Dig or Bounce beside Tackle under flags 0x07, four turns: the
trainer's Pokémon slower or faster, the player using Protect, of a type that resists the move, or badly poisoned: 156
of 156 turns played the same (47 cases); without the block, 49 of 89.

At equal speeds the order test draws once and reads the AI first ([below](#the-order-test-at-equal-speeds)). The record once
showed one draw more there: the next turn's order draws before its opening when no choice comes before it, and the recorder
counted that draw to the turn before. It now puts it where it belongs.

## Brine

**Effect 221** (Brine 362) is a plain hit (accuracy, critical hit, random factor). Its power doubles, 65 to 130 before
every other factor, at a target whose HP is at most half its maximum, the half rounded down:

| Target's HP | Power |
|---|---|
| 100 of 200, 100 of 201 | doubles |
| 101 of 200, 101 of 201 | does not double |

`confirmed`: `battle_turns.py`'s brine cases, the player's Brine at the wild Starly at 99, 100, 101 and 200 of 200 and
100 and 101 of 201: 18 cases, 102 of 102 turns the same.

| Engine changed | Turns the same |
|---|---|
| doubling only below half | 84 of 90 |
| the half rounded up | 93 of 96 |
| never doubling | 63 of 78 |

**The trainer's AI:**

| Flag | Rule |
|---|---|
| 0 and 1 | scores it as a damaging move, its estimate at power 65 whatever the target's HP |
| 2 | -1 at a target it hurts at half or less (immune or resisting) |
| 2 | else, at a target at 50% of its HP or less (`hpPercent`): +1, and a draw at 128 for another +1 |

`confirmed`: the brine-ai and brine-x cases, the trainer's Brine beside Tackle under flags 0x01, 0x03, 0x04 and 0x07
at a Normal player at 100, 101, 102 and 200 of 200 and a Water player: 50 cases, 200 of 200 turns the same.

| Engine changed | Turns the same |
|---|---|
| no draw | 74 of 97 |
| the test below 50% | 96 of 111 |
| no +1 | 132 of 140 |
| no -1 | 146 of 149 |

## Perish Song

**Effect 114** (Perish Song 195, accuracy 0) has no draw of its own.

| Rule | Value |
|---|---|
| Who gets it | every standing battler, the user too, unless it has a count already or Soundproof |
| What it gets | the mark 0x20 in its move-effect word and a count of 3 (battler +0x88 bits 13-14) |
| Fails | when none gets one |
| Passes | the pass when it takes and one at the end, as Yawn |
| At each turn's end | in the turn's order, a battler with a count above 0 loses 1, with no draw |
| At 0 | the battler loses the mark and faints, at the fourth turn's end from the use, its experience given as after a hit |
| Two at 0 together | both faint, one after the other: both marks go first, and the second faint comes some 700 to 800 frames after the first |
| The player's Pokémon down | the experience step finds no living participant, so none is given |
| The AI, flag 0 | -10 at a target with a count, with no draw |
| The AI, other flags | none reads it, so flag 5's status rule applies |

A switch ends the count; Baton Pass hands on the mark and the count (`likely`; the explainer:
`~/pt-explainer/out/perish-song-114.txt`, `open-guesses-ranked.txt` A2).

`confirmed` by `battle_turns.py`'s perish cases: the wild Starly's beside Tackle at the player's Tackle, and with the
player's Soundproof; the player's own at the Starly's Tackle; the trainer's beside Tackle under flags 0x01 and 0x05: 25
cases, 89 of 100 turns the same, and 11 refused: the fourth turns where both faint. The 2 lone faints, the Starly's
beside the player's Soundproof, end the battle with the experience given.

| Engine changed | Turns the same |
|---|---|
| without the pass when it takes | 17 of 42 |
| without flag 0's -10 | 77 of 83 |

Both faints, and no experience after them: the perish-trainer, perish-wild and perish-two cases run with exec watches
on the game's faint and experience steps (the explainer's `~/pt-explainer/out/perish-faint-experience-O238.txt`):

- the faint step runs twice, for the faster battler and then the other;
- the experience step runs once each, and for the first finds no living member to pay;
- the records are taken between the two faints, so they show the second battler standing.

**To its end against a trainer**, `confirmed` by `battle_turns.py`'s song- cases, the player's Perish Song on turn 1: 35 cases, 164 of
164 turns the same.

| Cases | What happens |
|---|---|
| song-out | with its own count at 0 the trainer switches out instead of moving, with no draw, to the one its pick after a faint gives (battle.md, The trainer's next Pokémon) |
| song-held, song-rooted | held by Mean Look's bit, or rooted by Ingrain, it stays and falls at the turn's end; the next comes in as after any faint |
| song-mine | the player's alone falls, and the next is sent in |
| song-both | both fall at that turn's end, with a member left on neither side, on one or on both: battle.md, A faint at the turn's end |

| Engine changed | Turns the same |
|---|---|
| it stays in at 0 | 24 of 32 |
| its first member comes in, not the pick | 32 of 36 |
| a rooted one switches out | 140 of 152 |
| a held one switches out | 132 of 152 |

**Not measured:**
- the trainer AI's switch from Perish Song about to end in a multi battle (refused);
- the player's last member falling together with a wild Pokémon (`likely`: as in a trainer battle);
- a trainer's member left as it ends in a double battle ([the rest](battle-doubles.md#moves-that-play-as-in-a-single-battle) plays);
- the user's Mold Breaker beside Soundproof (refused);
- where among the turn's end steps the count falls (nothing draws or faints there).

## Yawn

**Effect 187** (Yawn 281) makes no draw.

| Rule | Value |
|---|---|
| Fails | at a target with a status or already drowsy |
| Else | the target's move-effect word takes the count 0x1000, with a pass, and a pass at the end |
| Each turn's end | takes 0x800 off, after the losses (poison, Leech Seed, a hold) and before Future Sight's landing |
| At 0 | a target with no status falls asleep, one draw for 2 to 5 turns as any sleep |

So it sleeps at the end of the turn after the move. `confirmed`: `battle_turns.py`'s yawn cases, the player's Yawn
alone and beside Tackle at the wild Starly, the Starly's at the player, and the trainer's beside Tackle under flags
0x01, 0x03 and 0x07: 29 cases, 232 of 232 turns the same.

| Engine changed | Turns the same |
|---|---|
| asleep a turn early | 18 of 47 |
| no draw for its length | 47 of 76 |

Its place: the yawn-future cases, the player's Yawn at the wild Starly with Future Sight, where a sleep and a landing
meet at one end: 12 cases, 120 of 120 turns the same; with the sleep after the landing, 5 cases differ.

**The trainer's AI:**

| Rule | Evidence |
|---|---|
| Flag 0 gives -10 at a target with a status | with it not, 176 of 188 |
| Flag 0 also gives -10 at Safeguard or Insomnia and Vital Spirit | the explainer's reading |
| Flags 1 and 2 add nothing | |
| Switching out clears the count | the explainer's reading, `likely` |

**Not measured, refused by the engine:**
- Yawn at Leaf Guard or under Safeguard (Insomnia and Vital Spirit: battle.md, What keeps a status off);
- the AI's flags past 0, 1, 2 and 7;
- two battlers falling asleep at one turn's end;
- a drowsy battler in Bounce or Dig.

## Psych Up

**Effect 143** (Psych Up 244) makes no draw and never fails: the user takes all eight of the target's stages, and Focus
Energy if the target has it (the user's own is kept), with a pass and one at the end. `confirmed`:
`battle_turns.py`'s psych cases, the player's Psych Up at the wild Starly with Swords Dance or Focus Energy beside
Tackle, and the trainer's beside Tackle at the player's Swords Dance under flags 0x01, 0x03, 0x04 and 0x07: 29 cases,
174 of 174 turns the same.

| Engine changed | Turns the same |
|---|---|
| no stages taken | 80 of 103 |
| no Focus Energy | 152 of 157 |

**The trainer's AI.** Flag 0 gives -10 when none of its own stages (Attack to Evasion) is below neutral and none of the
target's is above (with it not, 150 of 154). Flag 1 adds nothing.

Flag 2 reads Attack, Defence, Sp. Atk, Sp. Def and Evasion, in this order:

| Step | Score | Evidence |
|---|---|---|
| 1 | -2 with no target stage past +2 | with it not, 142 of 148 |
| 2 | else +1 with one of its own first four at neutral or lower | with it not, 146 of 156 |
| 3 | else +2 with its own evasion at neutral or lower | `likely`, from the explainer: the cases never reach it |
| 4 | else a draw at 50 for -2 | `likely`, from the explainer: the cases never reach it |

Flag 5 draws once at 100 for +2, as for any status move ([battle.md](battle.md), Flag 5): the psych5 cases, Psych Up
beside Tackle under flags 0x21 with all stages neutral and with the player at Attack +2, 21 of 21 turns the same;
without the draw, 0 of 7. Flags past 0, 1, 2, 5 and 7 are refused.

## Fling

**Effect 233** (Fling 374) with no held item fails after its accuracy draw, as Feint does, with a pass at the end.
`confirmed`: `battle_turns.py`'s fling cases, the player's Fling at the wild Starly, the Starly's beside Tackle, and the
trainer's beside Tackle under flags 0x01, 0x03, 0x04 and 0x07, none holding an item: 26 cases, 104 of 104 turns the
same. With no draw (the explainer's guess), the generator was 1 draw behind at the first Fling.

**The trainer's AI:**

| Flag | Rule | Evidence |
|---|---|---|
| 0 | -10 with nothing to throw | with it not, 78 of 86 |
| 2 | -2 | with it not, 91 of 95 |
| 2 | -1 at a target that resists Dark | `likely`, from the explainer; not reached by the cases |
| past 0, 1, 2 and 7 | refused | |

**Not measured, refused by the engine:** Fling with a held item (the engine refuses held items it does not play). The
explainer reads its power from the item's fling power, an added effect by its fling effect, and the item used up.

## Steel Wing

**Effect 138** (Steel Wing 211) is Metal Claw's (battle.md, Metal Claw) with Defence in place of Attack: a hit, then a
10% chance's draw to raise the user's Defence one stage, the draw made at the limit too (the explainer's reading).
`confirmed`: `battle_turns.py`'s steelwing cases, the player's Steel Wing at the wild Starly's Tackle, the Starly's
beside Tackle, and the trainer's beside Tackle under flags 0x01, 0x03, 0x04 and 0x07: 28 cases, 152 of 152 turns the
same; raising Attack in its place, 126 of 136. The AI scores it as Metal Claw, under the same flags.

## Recycle

**Effect 184** (Recycle 278) makes no draw.

| Case | Result | Confidence |
|---|---|---|
| The user holds an item or has used none up | fails, with a pass at the end | `confirmed` |
| Else | the item it used up comes back, with a pass, and the record is cleared | `likely`: the explainer's reading; no case eats a berry before it |

The engine keeps the record by battler in `BattleState::usedItem`, set when a berry is eaten (Held items). Evidence for
the failure: `battle_turns.py`'s recycle cases, the player's Recycle at the wild Starly, the Starly's beside Tackle,
and the trainer's beside Tackle under flags 0x01, 0x03, 0x04 and 0x07, none having used an item: 28 cases, 152 of 152
turns the same.

**The trainer's AI:**

| Flag | Rule | Evidence |
|---|---|---|
| 0 | -10 when its Pokémon has used nothing up, whatever it holds | with it not, 118 of 126 |
| 2 | -2 | with it not, 135 of 139 |
| 2 | after items 150, 157 or 207 were used up, a draw at 50 gives +1 in place of the -2 | `likely` |
| past 0, 1, 2 and 7 | refused | |

## Roost

**Effect 214** (Roost) makes no draw.

| Rule | Value |
|---|---|
| Heal | half its maximum HP, at least 1 |
| Passes | one if it heals, and one at the end |
| At full HP | fails |
| After a heal | its Flying type is gone for the rest of the turn: the other type stands alone |
| A battler of Flying alone, after a heal | has no type, so a Ghost move touches it |
| The trainer's AI | scores it as Recover's, lower at full HP; under flag 2 too ([flag 2's choice](battle-moves-4.md#what-the-trainers-past-the-league-choose)) |

`confirmed`: `battle_turns.py`'s roost cases, the player's Roost at 100 of 200 HP, Flying alone or Fire and Flying,
before the wild Starly's Earthquake and Lick, and the trainer's at 100 of 200 HP beside Tackle: 23 cases, 121 of 121
turns the same.

| Engine changed | Turns the same |
|---|---|
| Flying kept | 78 of 89 |
| Flying alone left Normal | 104 of 112 |
| a third healed | 4 of 27 |

**When Flying comes back** is not measured apart: the engine gives it back as the step ends, or as the battler is
switched out. The explainer's reading has it cleared at the next turn's start (`guess`); nothing at a turn's end in a
single battle reads a type that Roost changes.

| Case | Confidence | Evidence |
|---|---|---|
| Roost at full HP leaves Flying, so a recorded Earthquake then does nothing (battle.md, A type it cannot touch) | | 138 of 138 turns the same |
| A double battle plays it the same | `confirmed` | `battle_doubles.py`'s `wings-` cases, both sides' Roost before an Earthquake, beside Tackle and at full HP: 80 of 80 turns |

Not measured, refused: the AI's flag 0x04 rules (`likely` from the explainer: draws at 70% HP and above).

## Rest

**Effect 37** (Rest 156) makes no draw.

| Case | Result |
|---|---|
| At full HP | fails, with its PP spent |
| Otherwise | every status bit but the sleep counter is cleared (poison too), the counter is set to 3 and the HP to the maximum, with a pass for the heal and one at the end |

The counter counts down as any sleep's (battle.md, Sleep): asleep on two tries, awake and moving on the third.
`confirmed`: `battle_turns.py`'s rest cases, the player's Rest at 100 of 200 HP, then again once awake, against the wild
Starly's Tackle and Growl; the same poisoned; at full HP; the wild Starly's Rest below its maximum beside Tackle; the
trainer's beside Tackle under flags 0x01 and 0x03: 36 cases, 288 of 288 turns the same, in format 3.

| Engine changed | Turns the same |
|---|---|
| no pass for the heal | 16 of 52 |
| a counter of 2 | 16 of 52 |
| the poison kept | 240 of 246 |

The AI under flags 0 and 1 has no test of its own for Rest (the explainer reads none, `likely`). The explainer reads
its failures, in order, as Insomnia or Vital Spirit, already asleep, an uproar unless the user has Soundproof, and full
HP (`likely`); the engine refuses the first two, not measured. The uproar: battle-moves-3.md, Uproar.

Flag 2 (`~/pt-explainer/out/rest-37.txt`, block 0x108D) reads the order test of [Payback](#payback) with operand 1
(the target first; at equal speeds a draw, read as the AI first), then the AI's own HP:

| Order | The AI's HP | Score |
|---|---|---|
| the AI first | full | -8 |
| the AI first | above 50% | -3 |
| the AI first | from 40% to 50% | one draw, -3 and nothing more at 70 or more |
| the AI first | below 40% | the tail |
| the target first | above 70% | -3 |
| the target first | from 60% to 70% | one draw, -3 and nothing more at 50 or more |
| the target first | below 60% | the tail |

The tail:
1. When the target was seen using a move of effect 195 (Snatch), one draw that ends it below 50.
2. Then one draw, +3 at 10 or more.

`confirmed` by `battle_turns.py`'s rest2 cases, the trainer's Chimchar with Rest beside Tackle under flags 0x07, at
100%, 75%, 65%, 45%, 35% and 30% of its HP, faster and slower than the player: 36 cases, 108 of 108 turns the same, Rest
used on 19; with the two orders' bands swapped, 67 of 84. The Snatch draw is `likely`: no case saw one.

## Assurance

**Effect 231** (Assurance) is plain damage at power 50, doubled to 100 at a target that has lost HP this turn, from any
source; every other factor applies to the doubled power. In a single battle the target can lose HP before Assurance
only by its own action (recoil, a crash, Struggle, hurting itself). In a double battle a hit counts though the target has
healed since. The engine looks for a hit in the turn so far, or HP below what it was as the turn's moves began. `confirmed`: `battle_turns.py`'s assure cases,
the player's Assurance slower and faster than the wild Starly's Take Down and Tackle, and the trainer's beside Tackle
under flags 0x01 and 0x03: 24 cases, 144 of 144 turns the same.

| Engine changed | Turns the same |
|---|---|
| never doubled | 111 of 117 |
| always doubled | 10 of 34 |

Flag 2 (`~/pt-explainer/out/effects-214-231.txt`):

| Case | Score |
|---|---|
| a target the move hits at half or less | -1 |
| else, when the order test with 0 jumps (as Payback's) | a draw at 128 that, below it, leads to a second at 128 for +1 |
| with Rough Skin on the AI's battler (or, `likely`, a held item of effect 211 or 212) | only the second draw |

`confirmed`: `battle_turns.py`'s assure2 cases, Assurance beside Tackle under flags 0x07, slower, faster or at equal
speeds, at a plain player or a Fighting one, and with Rough Skin, three turns: 36 cases, 108 of 108 turns the same.

| Engine changed | Turns the same |
|---|---|
| the order test read the other way | 36 of 60 |
| no block | 60 of 76 |

**Not measured, refused:**
- flag 2 with a held item;
- the AI's flag 0x04 rules (`likely` from the explainer: lower at a resisting target, then a draw).

## Reflect and Light Screen

**Effects 65 and 35** (Reflect 115 and Light Screen 113, on the user's side) make no draw.

| Rule | Value |
|---|---|
| Side word | ctx+0x1BC + 4 x side: 0x01 Reflect, 0x02 Light Screen |
| Turns | five, in the side record (ctx+0x1C4 + 8 x side, bits 2-4 and 7-9) |
| Fails | while the bit is set |
| Light Clay (item 269, hold effect 0x61, parameter 3) | makes eight turns (Held items) |
| Passes (the engine) | one when it takes and one at the end, as Lucky Chant |

**The damage.** In the damage routine (0x0225A280), the defender's side word cuts a physical move by Reflect and a
special one by Light Screen:

| Rule | Value |
|---|---|
| Place | after the burn's half and before the spread 3/4 |
| Cut | by 2/3 in a double battle while both battlers of the defender's side stand, else by half, rounded down |
| A critical hit | skips it |
| A confusion self-hit | meets none |
| Effect 0xBA (battle-moves-2.md, Brick Break) | skips it too (the explainer's reading) |

**The countdown.** Phase 9 of the turn's end lowers Reflect's count for side 0 then side 1, then Light Screen's, then
Mist's, Safeguard's, Tailwind's and Lucky Chant's, with no draw; at 0 the bit goes. All of it comes before the weather's
step and the losses: `confirmed` by the order of the lines in `view_battle_unsaid.py`'s `both-` cases, of two begun in one
turn with both battlers poisoned (Reflect then Safeguard, Light Screen then Mist, Mist then Safeguard, Mist then Lucky
Chant, Reflect then the sand's end, each before poison; Reflect of both sides, the player's first); the rest `likely`. A faint or a switch leaves the
screen (`guess`: no clear but the countdown was found).

**The AI:**

| Flag | Rule |
|---|---|
| 1 and 7 | the damage estimates meet the target's side's screens as a hit does (with them, 152 of the 152 turns below give the game's choices; without, 104) |
| 0 | -8 while the AI's own side has the screen, after the sound load |
| 2 | draws by the AI's HP and the class of the target's last move (command 94; battle-moves-2.md, Flag 2's raises) |
| 3 | draws once on the first turn, which the engine refuses |

The explainer's readings are `~/pt-explainer/out/effect-35.txt`, `effect-65.txt` and `screens-damage.txt`.

`confirmed`: `battle_doubles.py`'s screen cases: 16 cases, 152 of 152 turns the same, the screens set, failing while
up, cut and run out, with critical hits among them:
- Reflect and Light Screen for the player battlers against Thunder Shock and Tackle and against Tackle and Growl, ten
  turns at 300 HP;
- the same for Magnemite and Ralts against Tackle and Thunder Shock;
- Light Screen and Reflect for Magnemite at 300 HP beside Ralts at 8, so after Ralts faints its screens halve, eight
  turns.

The replay carries the screens' turns from the engine's last turn, as the record does not hold them.

**Not measured:** Jump Kick's crash and Future Sight at a side with a screen, which the engine refuses; a
move at the user's own ally meeting its side's screen.

## Morning Sun

**Effect 132** (Morning Sun 234, Synthesis 235, Moonlight 236, on the user) makes no draw.

| Weather | Heal | Confidence |
|---|---|---|
| none | half its maximum HP, rounded down, not past the maximum; at full HP it fails | |
| sand | a quarter, at least 1 (Sandstorm) | |
| sun | 2/3 | `guess`: the explainer's reading; the engine plays no sun |
| Cloud Nine or Air Lock | counts as no weather | the explainer's reading |

The engine plays a pass when it heals and one at the end.

The AI (`~/pt-explainer/out/effect-132.txt`, `refusals-batch1.txt` 5):

| Flag | Rule |
|---|---|
| 0 | -8 at full HP, after the sound load |
| 2 | -2 in rain, sand or hail, then scores as Recover's (Recover) |

`confirmed`: `battle_doubles.py`'s sun cases, Morning Sun and Synthesis for the player battlers against Tackle and
Growl or Leer, Moonlight and Morning Sun for Magnemite and Ralts, every battler at 150 of 300 HP, eight turns: 12 cases,
96 of 96 turns the same, 43 heals, every foe choice the game's.

Flag 2 by `battle_turns.py`'s sun-ai cases, a trainer's Pokémon with Morning Sun and Tackle under flags 0x07 at 50%,
75% or 95%, slower than the player, who uses Rain Dance, Sandstorm, Hail, Sunny Day or Tackle: 45 cases, 180 of 180
turns the same; without the weather's -2, 150 of 161.

**Not measured:** Cloud Nine and Air Lock; the AI with these moves under flag 3, which the engine refuses.

## Gravity

**Effect 215** (Gravity 356, on the field) makes no draw and fails while its turns run. It sets five turns (field word
ctx+0x180 bits 12-14); the explainer reads it clearing the battlers' airborne states.

While it runs:
- each accuracy is x 10 / 6, rounded down, after the stages (so 100 hits always);
- Fly, Bounce, Jump Kick, Hi Jump Kick, Splash and Magnet Rise (19, 340, 26, 136, 150, 393) cannot be chosen, and fail
  if chosen before;
- Ground moves reach the Flying type and Levitate;
- Metronome's pick refuses the six moves too.

The count falls at the turn's end after the screens and with no draw.

The engine refuses:
- a barred move;
- a Ground move of several strikes at a Flying or Levitate battler;
- an AI battler holding a barred move;
- Gravity beside Magnet Rise.

**The AI.** Flag 0 scores -10 while Gravity runs, after its sound load, and its script for the move ends there. Flag 1
has no term.

Flag 2 loads the target's ability again (a draw for a species with two; one with Levitate as one of two is refused),
then, with no test for Gravity already up:

| Target | Score |
|---|---|
| floats (Levitate, the Flying type or Magnet Rise's bit) | one draw, +1 on 64 or more |
| grounded, with the AI's own HP below 60% (floored percent) | nothing, no draw |
| else | a first draw; below 128 it leads to the same draw for +1, so +1 with 3/8 in one or two draws |

Source: `~/pt-explainer/out/gravity-0x7-chlorophyll-cloudnine.txt`.

Flag 7 has a block of its own, reached for status moves by the move's number:
1. With Gravity up: -30, and nothing else.
2. Else, for the AI's battler and then its partner: -5 if it floats (Levitate, the Flying type or Magnet Rise's bit),
   with no draw.
3. Then for the target and the target's partner: if it floats, one draw, and +3 on 64 or more.

**What floats, to the AI.** A foe's Levitate counts through the AI's ability test:

| A foe's ability | Counts as |
|---|---|
| seen by the AI | the real ability |
| not seen, the species has one ability | that ability |
| not seen, a species with Levitate as one of two | "maybe", which is not a float |

The engine counts a foe's Levitate only when its species has Levitate alone, and refuses one with Levitate as one of
two, shown or not (not run). No test reads HP: a fainted or empty slot counts with what it holds. The engine
refuses one, as it does not keep a fainted battler's values as the game does (`~/pt-explainer/out/effect-215.txt`,
`mimic-gravity.txt`, `gravity-ai.txt`).

`confirmed`: `battle_doubles.py`'s gravity cases, ten turns at 300 HP:
- Gravity beside Tackle and Tackle beside Sand Attack, for the player battlers against Tackle and Growl or Leer, and
  for Magnemite and Ralts: 12 cases, 120 of 120 turns the same, Gravity set, failing and run out.
- `gravity-air`, Magnemite's Gravity with a player battler made Flying (one draw a walk), both of them (two), or
  Ralts made Flying (-5): 6 cases of six turns, 36 of 36 the same.

`confirmed` for flag 2: `battle_turns.py`'s grav7 cases, Veilstone's flags 0x7, the trainer's Pokémon with Gravity and
Tackle against a grounded player, one made Flying, and one as Bidoof (two abilities, so the load draws), at 100% and
50% of its HP: 36 cases, 216 of 216 turns the same, the AI's choices included.

| Engine changed | Turns the same |
|---|---|
| no flag 2 term | 36 of 66 |
| no load | 144 of 156 |
| a grounded target taken as floating | 78 of 102 |
| no HP test | 144 of 156 |

**Not measured:**
- the grounding and the barred moves (refused);
- flags 0 and 2 at a foe that may have Levitate;
- flag 7 beside a fainted slot or at a foe that may have Levitate.

## Surf

**Effect 257** (Surf 57, Water, special, power 95) hits every other battler, the user's partner too, and doubles its
power at a battler under water from Dive (`~/pt-explainer/out/story-batch4-league-225-227.txt`; battle-moves-2.md, Dive).
In a single battle it is else plain damage, with its accuracy, critical hit and damage roll and no draw of its own. The
AI has no block for it under flags 0, 1 and 2.

`confirmed` by `battle_turns.py`'s surf cases, the player's against the wild Starly, and the trainer's beside Tackle
under flags 0x07 at the Turtwig and at a Fire one: 15 cases, 49 of 49 turns the same, the trainer's Surf used on 25 of
33.

In a double battle: [battle-doubles.md](battle-doubles.md), Surf.

## Earthquake

**Effect 147** (Earthquake 89, target field 0x08). Source: `~/pt-explainer/out/effect-147.txt`.

| Rule | Value |
|---|---|
| Targets | every other battler in the speed order, the user's partner too |
| Spread | the double battle's 3/4 at each hit while at least 2 battlers other than the defender stand (see Discharge) |
| Draws per target | the usual ones: accuracy, critical hit, random factor |
| A battler underground from Dig (the defender's +0x80 bit 0x80) | doubles its power; the engine never holds the bit: it is refused as a battler's state |
| Levitate's hold against Ground moves | battle.md, A type it cannot touch; in a double battle [battle-doubles.md](battle-doubles.md), Ground moves |
| By a user with Mold Breaker, beside a battler with Levitate | refused |

The AI:

| Flag | Rule |
|---|---|
| 0 | no entry for 147, only the start every damaging move gets (the absorb and sound loads) |
| 7 | the move list sends 89 to a term for the AI's partner, with no draw: +2 if it floats (Magnet Rise, Levitate or Flying), -10 if it is Fire, Electric, Poison or Rock, else -3 |
| 1 and 7 | in a double battle the damage estimate takes the spread 3/4 for a move at both foes or at every other battler |

Without the spread in the estimate, every foe case differs from its first turn (the bonus for the strongest move falls
on another move); with it, none.

`confirmed`: `battle_doubles.py`'s quake cases, Earthquake beside Tackle for the player battlers against Tackle and
Growl or Leer, and for Magnemite and Ralts, six turns at 300 HP: 12 cases, 72 of 72 turns the same.

**Not measured:** Dig's underground state.

## Held items

An item's hold effect and parameter are bytes 2 and 3 of its record (items.md). The engine plays these hold effects:

| Hold effect | Parameter | Items | Effect | Confidence |
|---|---|---|---|---|
| 0 | | 310 of the 468 items, among them every medicine, Repel, Escape Rope, the balls, the mail and the key items | nothing in battle: a party member given one fights as if it held nothing | `confirmed` for item 50, held by 2 trainer Pokémon; `likely` for the others, which no battle reads by its number |
| 0x0D, a share | 25 | item 158 (Sitrus Berry, 52 trainers' Pokémon) | max HP x 25 / 100, at least 1 | |
| 0x01, flat | 10 | item 155 (Oran Berry) | 10 HP | |
| 0x05, 0x06, 0x07, 0x08, 0x09 | | items 149-153 | end paralysis, sleep, poison (Toxic's too), a burn, a freeze | (below) |
| 0x0B | | item 156 | ends confusion | |
| 0x0C | | item 157 | ends any of these, a status and confusion at once | |
| 0x33 (Exp. Share), 0x42 (Lucky Egg) | | | act on the experience of a win (battle.md, Experience shared) and on nothing in a turn | `likely`: only turns that won were run |

A berry heals at half the maximum HP or less (HP <= max / 2) and is used up; there is no draw. It is checked:
- after a move: the user's, then the target's (0x0224FFD0, 0x0224FFE8); the engine checks every battler the move
  reached, in the order it reached them (`guess` for a move at more than one battler);
- at the turn's end, for each battler after Aqua Ring and before poison, a burn and a hold.

| Rule | Value |
|---|---|
| Klutz and Embargo | stop every hold effect but the experience ones: Klutz `confirmed` (a berry, Leftovers, a type booster, a resisting berry and a Choice item's lock do nothing), Embargo `likely` |
| The trainer AI | flags 0, 1 and 7 do not read these items, and its damage estimate has no term for them; flag 2's Thief block does (not played) |
| After the battle | a berry used up by the player's Pokémon stays gone |
| The battle screen | shows the heal ([battle-view.md](../design/battle-view.md), Held items) |

Source: `~/pt-explainer/out/item-158.txt`.

`confirmed`: `battle_doubles.py`'s berry cases, Magnemite and Ralts holding items 158 and 155 at 150 or 160 of 300 HP,
and a player battler holding 158 at 152, against or with Tackle and Growl or Leer, six turns: 12 cases, 72 of 72 turns
the same, 16 berries used up, after a hit and at the turn's end. The record holds the battler's item at +0x78
(`confirmed` by these heals).

`confirmed`: `battle_doubles.py`'s berry-won cases, the battle won in a turn against foes at 1 HP, the player's battler
0 holding 158 at 152 or 300 HP. After the battle the harness reads the item in the field party's entry (`held` lines):

| Case | Item after the battle |
|---|---|
| a foe's Tackle brought it to half (1 case) | 0 |
| not hit, or stayed above half (3 cases) | 158 |

**A berry that cures a status** (`eatCures`) has another check: after every action of the turn, a switch and a sleeping battler's
lost turn too, each battler standing eats the one that cures what it has, with no draw. So a battler with a status as the turn
begins has it still if it acts first, and is well when anyone acted before it. It is used up as the others are. Two berries
eaten after one action: their order on the screen is a `guess` (by place).

`confirmed` by `battle_doubles.py`'s `cure-` cases: the status given by a move, by either side, or there as the first turn
begins, and a switch before the holders act: 141
of 145 turns the same in the engine. The two `cure-swap-` cases stop at the player's switch, which the replay does not take
(O335).

| Engine changed to | Of the 141, the turns that differ |
|---|---|
| no such berry | 35 |
| the check after the turn's last action alone | 21 |
| a draw for each berry eaten | 29 |

### Items that act in a turn

p is the item's parameter. A division drops its remainder.

| Hold effect | Items | What it does |
|---|---|---|
| 57, 68, 72-86, 126-141 | the type boosters and the plates | the power of a move of its type x (100 + p) / 100 |
| 94, 95 | Muscle Band, Wise Glasses | the same for a physical, a special move |
| 55, 125, 115 | Choice Band, Specs, Scarf | Attack, Sp. Atk, Speed x 150 / 100, and the lock (below) |
| 96 | Expert Belt | a super-effective hit x (100 + p) / 100 |
| 98 | Life Orb | the damage x (100 + p) / 100; its holder loses a tenth of its maximum HP after a move that dealt damage, at a target that fell too; not at a substitute, and not with Magic Guard |
| 88 | Shell Bell | after such a move its holder gains the damage / p, at least 1 |
| 67 | Scope Lens, Razor Claw | one critical stage more |
| 93, 104 | Wide Lens, Zoom Lens | accuracy x (100 + p) / 100; the Zoom Lens only once the target has moved |
| 48 | BrightPowder, Lax Incense | accuracy of a move at the holder x (100 - p) / 100 |
| 52 | Quick Claw | the holder goes first among moves of one priority (below) |
| 50, 106, 117-122 | Macho Brace, Iron Ball, the Power items | Speed / 2; of a fallen foe's effort values, the brace gives twice as many, a Power item p more in its stat |
| 56 | King's Rock, Razor Fang | after each strike that deals damage a draw: below p of 100 the target flinches, if the move has flag 0x20 |
| 65 | Focus Band | a draw at each strike that deals damage: below p of 100 a hit that would fell the holder leaves it 1 HP |
| 103 | Focus Sash | the same with no draw, from full HP, through every strike of the move; then it is gone |
| 69 | Leftovers | at the turn's end a sixteenth of the maximum HP, under Heal Block too |
| 109 | Black Sludge | the same for a Poison type; another loses an eighth, but not with Magic Guard |
| 116 | Sticky Barb | its holder loses an eighth at the turn's end, but not with Magic Guard |
| 100, 101 | Toxic Orb, Flame Orb | at the turn's end, after the losses, bad poison or a burn, if the holder can have it; Safeguard keeps it off |
| 19-35 | the berries against a type | halve a super-effective hit of the type, and the Normal one any Normal hit, once; then gone |
| 36-40 | Liechi to Apicot | one stage more at max / p HP or less |
| 41 | Lansat | the critical stages of Focus Energy, at the same HP |
| 42 | Starf | two stages in a stat not yet at its highest, by one draw |
| 14-18 | Figy to Iapapa | max / p HP at half HP or less; a holder whose nature lowers the berry's stat is confused, its length by one draw |
| 10 | Leppa | 10 PP for the first move with none |
| 49 | White Herb | every lowered stage is 0 again |
| 2, 3, 4 | Griseous, Adamant, Lustrous Orb | for Giratina, Dialga and Palkia: the power of a move of their two types x (100 + p) / 100 |
| 71, 91 | Light Ball; Thick Club | Pikachu's power x 2; Cubone's and Marowak's Attack x 2 |
| 60, 61, 62 | Soul Dew; DeepSeaTooth; DeepSeaScale | Latias's and Latios's Sp. Atk and Sp. Def x 150 / 100; Clamperl's Sp. Atk, Sp. Def x 2 |
| 90, 102 | Metal Powder, Quick Powder | Ditto's Defence, Speed x 2 |
| 89, 92 | Lucky Punch, Stick | Chansey's, Farfetch'd's critical stages + 2 |
| 97, 110-113 | Light Clay, the weather rocks | the holder's screens, or the rock's own weather, last 8 turn ends, not 5 |
| 114 | Grip Claw | the holder's hold lasts the longest it can; the length is drawn all the same |
| 124 | Big Root | what Absorb's kind, Leech Seed, Ingrain and Aqua Ring (`likely`, not run) give x (100 + p) / 100; Liquid Ooze takes as much more |
| 43 | Enigma | max / p HP after a super-effective hit that leaves the holder standing |
| 46, 47 | Jaboca, Rowap | whoever lands a physical (46) or special (47) hit loses a p-th of its maximum HP, as the holder falls too; not with Magic Guard; once a move |
| 44 | Micle | at max / p HP, the accuracy of the holder's next move x 120 / 100 (battler +0x8C bit 27); a move whose accuracy is not tested leaves the mark |
| 45 | Custap | at max / p HP the holder goes first in its priority, and the berry goes, also if it was the faster |
| 54 | Mental Herb | ends an infatuation after the move that gave it |
| 108 | Destiny Knot | who makes the holder fall in love falls in love with it, by Attract's rules |
| 99 | Power Herb | a move of two turns strikes on its first; then gone. Not used for SolarBeam in sun |
| 105 | Metronome | the damage x (10 + n) / 10, n up to 10 (the cap `likely`) the uses in a row after the first (battler +0x8C bits 23-26); a miss leaves n, another move makes it 0 |
| 107 | Lagging Tail, Full Incense | the holder goes last in its priority (below) |
| 63 | Smoke Ball | a run always succeeds, from a trap too |
| 123 | Shed Shell | the holder can switch out though trapped; it cannot run |
| 58 | Amulet Coin, Luck Incense | a won battle pays twice ([battle.md](battle.md#prize-money)) |
| 53, 59, 64, 70, 87, 142-146 | Soothe Bell, Cleanse Tag, Everstone, the evolution items | nothing in a battle (`likely`) |

- **Felled by its Life Orb.** In a single battle the holder's fall leaves out the move's last pass and the faint's own draw. If it
  moved first and the battle goes on, the other's move spends its PP at nobody; one that needs no target (Splash) is played,
  with one draw more. In a double battle the draws after it are a `guess`: as for any faint.
- The berries and White Herb are checked where the healing berries are (above). Their draw comes before the move's last pass.
- **Quick Claw.** Each turn's opening draws one value a battler (ctx + 0x3CC + 4 x battler; the engine's `BattleState::claw`).
  The holder goes first when the value % (100 / p) is 0. The order of the moves reads the values of the turn before, as the new ones
  come after it; every later sort of the turn reads the new ones. Where one of two goes first by its claw, a tie makes no draw.
- **Last in the order.** After priority and the two that go first, a Lagging Tail holder goes after the others, and one with Stall before that holder but
  after the rest. Of two holders, or of two with Stall, the slower goes first; at equal speeds the draw decides.
- **Gluttony** makes every berry that waits for a quarter of the HP act at half.
- **The Choice lock.** A holder that ends its move with the item has that move only, until it leaves or loses the item
  (`BattleState::chosen`): a miss counts, Metronome is the move and not what it called, and a turn it sleeps through does not
  count. Given the item after its move, it is free for the next. With no PP left for the move it struggles. The AI and a
  wild Pokémon choose under the lock too.

`confirmed` by `battle_cases_held.py`, each item by either side in a wild battle and some in a trainer's: 545 cases, 1,479 of 1,479 turns played the
same; 9 more hold an item not played. The
lock in the menu: `view_battle_held.py`'s `lock-` cases.

| Engine changed to | Turns no longer the same |
|---|---|
| no type booster, plate, Muscle Band or Wise Glasses | 119 of 1360 |
| no Choice Band or Specs | 37 of 1360 |
| no change of Speed | 80 of 1360 |
| no Quick Claw | 46 of 1360 |
| no Choice lock | 30 of 1360 |
| no Shell Bell or Life Orb loss | 75 of 1360 |
| no stat, flavour, PP berry or White Herb | 101 of 1360 |
| no Leftovers or Black Sludge | 35 of 1360 |
| no Toxic or Flame Orb, or Sticky Barb | 20 of 1360 |
| no berry against a type | 52 of 1360 |
| no Focus Band | 56 of 1360 |
| neither Focus item holds | 17 of 1360 |
| no King's Rock | 175 of 1360 |
| the draws of any faint after a Life Orb fells its holder | 21 of 1360 |
| a berry's draw after the move's last pass | 12 of 1360 |
| no change of accuracy | 15 of 1360 |
| the Zoom Lens before the target has moved, not after | 3 of 1360 |
| no change of the effort values | 8 of 1360 |
| no Scope Lens | 13 of 119 (`holds-sharp`) |

A case stops at its first turn that differs, so the later ones of it count too.

The second half of the items (effects 2-4, 43-47, 54, 60-63, 71, 89-92, 97, 99, 102, 105, 107, 108, 110-114, 123 and 124), Stall and
Gluttony: `confirmed` by `battle_cases_holds.py`, each in a wild battle: 413 cases, 1,557 of 1,560 turns the same. In the
other 3 (`love-knot-`) neither side moves for love in one turn, which the recorder joins with the next. Cases that differ with
one item made to do nothing: Griseous Orb 4, Adamant Orb 4, Lustrous Orb 4, Enigma 2, Micle 26, Custap 10, Jaboca 9 and Rowap 2, Mental Herb 4,
Soul Dew 8, DeepSeaTooth 2, DeepSeaScale 2, Smoke Ball 3, Light Ball 4, Lucky Punch 5, Metal Powder 2, Thick Club 4, Stick 3, Light Clay 6,
Power Herb 14, Quick Powder 4, Metronome 24, Lagging Tail 16, Destiny Knot 3, Icy Rock 2, Smooth Rock 2, Heat Rock 2, Damp Rock 4, Grip Claw 7,
Big Root 10;
Shed Shell 2, where the switch is refused. The Amulet Coin is in [battle.md](battle.md#prize-money).

| Engine changed to | Cases that differ |
|---|---|
| a miss counts for a Metronome | 3 |
| a Micle Berry's mark goes with any move | 4 |
| no Stall | 6 |
| of two that go last, the faster first | 6 |
| no Gluttony | 4 |

An Iron Ball does not ground its holder yet.

## Revenge and Avalanche

**Effect 185** (Revenge 279, Avalanche 419, priority -4) doubles its power (ctx+0x2158 at 20 tenths) when its target
dealt the user damage earlier this turn. There is no extra draw. Source: `~/pt-explainer/out/effect-185.txt`.

The game keeps, per battler, the damage each battler dealt it this turn:

| Rule | Value |
|---|---|
| Physical | ctx+0x1D8 + 0x40 x battler + 4 x hitter |
| Special | +0x1F0 |
| Hitter masks | +0x1EC and +0x204 |
| Written | only for damage above 0 |
| Cleared | at the turn's end |
| Does not count | a status move, a miss, and a hit from the user's partner while Revenge aims at a foe |

The engine reads the turn's actions for a hit from the target with damage.

The AI (`~/pt-explainer/out/effect-185.txt`):

| Flag | Rule |
|---|---|
| 0, 1 and 7 | its estimate does not double; scores it as any damaging move |
| 2 | -2 at a target asleep, infatuated or confused, with no draw |
| 2 | otherwise a draw, +2 at 180 or more, else -2 |

`confirmed`: `battle_doubles.py`'s revenge cases, Revenge beside Tackle and Tackle beside Avalanche for the player
battlers against Tackle and Growl or Leer, and for Magnemite and Ralts, six turns at 300 HP: 12 cases, 72 of 72 turns
the same. Without the doubling, 46 of them differ.

Flag 2: `battle_turns.py`'s revenge cases, Revenge beside Tackle under flags 0x07 at a player's Pokémon plain, asleep
or confused, three turns: 21 cases, 63 of 63 turns the same.

| Engine changed | Turns the same |
|---|---|
| without the block | 0 of 21 |
| without its no-draw branch | 21 of 35 |

Flag 5 has no draw for it, as for any estimated move: the revenge5 cases, the same under flags 0x21 and 0x27, 15 cases,
45 of 45 turns the same.

**Not measured:** flag 2 at an infatuated target (read, not run).

## Cosmic Power

**Effect 206** (Cosmic Power 322) raises the user's Defence and Sp. Def one stage each, with no draw, as Calm Mind
raises its two; it fails only when both are at +6 (`~/pt-explainer/out/refusals-psywave-healbell-cosmic-mist.txt`).

Flag 0 scores it as Calm Mind:

| Stage | Score |
|---|---|
| Defence at +6 | -10 |
| else Sp. Def at +6 | -8 |
| with Simple | the same, past +2 |

The explainer's reading of -10 at either stage past +2 without Simple does not match the game: the cases at +3 play as
the general rule.

`confirmed`: `battle_turns.py`'s cosmic cases, the player's Cosmic Power against the wild Starly using Tackle with its
defences at +0 or +6, and the trainer's beside Tackle under flag 0 with its Defence and Sp. Def at +0, +3 or +6: 25
cases, 83 of 83 turns the same. With the Sp. Def not raised, 29 of 48.

Flag 2 scores it with the Sp. Def raise's block, as Calm Mind (`~/pt-explainer/out/flag2-stat.txt`, 0xD56).
`confirmed` by `battle_turns.py`'s cosmic2 cases, the trainer's beside Tackle under flags 0x07 at full HP, 60% and 30%,
its Sp. Def at +0 or +2: 21 cases, 63 of 63 turns the same; scored with the Defence raise's block, 42 of 53.

## Tri Attack

**Effect 36** (Tri Attack 161, Normal, special, power 80, chance 20) makes one draw before the accuracy draw, the draw
modulo 3 picking the chance it carries:

| Draw modulo 3 | Chance |
|---|---|
| 0 | a burn |
| 1 | a freeze |
| 2 | paralysis |

It is drawn even when the move then misses. Then it plays as plain damage with that chance, as Ember, Ice Beam or
ThunderShock would, at the move's 20% (`~/pt-explainer/out/story-batch2-c.txt`, which reads the index as 3 to 5 in the
game's table). The trainer's AI has no block for it in flags 0 to 2 and scores it as plain damage.

`confirmed`: `battle_turns.py`'s tri cases, the player's Tri Attack against the wild Starly using Tackle, five turns,
and the trainer's beside Tackle under flags 0x07, four turns: 24 cases, 112 of 112 turns the same.

| Engine changed | Turns the same |
|---|---|
| the chances in the order paralysis, burn, freeze | 65 of 79 |
| no draw for the pick | 0 of 24 |

**Not measured:** a frozen target's thaw by the burn chance (refused, as for Ember).

## Rapid Spin

**Effect 129** (Rapid Spin 229, Normal, physical, power 20) deals damage as plain damage, with the same draws and none
of its own. After a hit, while the user stands, its bind ends (Wrap and the like, with the binder's hold), and so does
Leech Seed on it (`~/pt-explainer/out/story-batch6-tail.txt`). `confirmed` by `battle_turns.py`'s spin cases, the
player's Rapid Spin every turn against the wild Starly using Tackle, Wrap, or Leech Seed at a Normal player, six turns:
12 cases, 72 of 72 turns the same; with nothing cleared, 36 of 44.

It also clears Spikes and Toxic Spikes, every layer, and Stealth Rock from its user's side. `confirmed`: the barred-spin cases, a faster wild
Starly laying them each turn: 4 cases, 12 of 12 turns the same; with the side not cleared all 4 differ; the game's message box says each. The lines: 459 for a hold, with who held it and by
which move; 466 for Leech Seed, Spikes, Toxic Spikes and Stealth Rock, each by its name. The order of several at once is a `guess`: hold,
seed, Spikes, Toxic Spikes, rocks.

The trainer's AI scores it as plain damage; no case has a trainer use it.

## Mist

**Effect 46** (Mist 54, status, accuracy 0). Source: `~/pt-explainer/out/mist-blocks.txt`.

| Rule | Value |
|---|---|
| Effect | Mist on the user's side for five turns: the turn of use and the next four |
| Countdown | at each turn's end, after Reflect and Light Screen and before Safeguard |
| Draws | none |
| Fails | while the side has it |
| Switching and fainting | keep it |

While it is up, a stage drop by a foe on that side is kept, before Clear Body and the other abilities are read:

| Drop | Result |
|---|---|
| a stat move | still lands, with its accuracy draw, and leaves the stage |
| a drop by chance | makes its draw and does nothing |
| Intimidate | lowers nothing |
| a battler's own drops (Superpower, Close Combat) | not blocked |

The AI: flag 0 gives -8 when the AI's own side has Mist; flags 1 and 2 have no block. No flag reads the player's Mist
when scoring its drops.

`confirmed` by `battle_turns.py`'s mist cases: the trainer's Mist beside Tackle under flags 0x07 and 0x27, eight turns,
at a player using Tackle, Growl or Bubble, and the player's Mist at the wild Starly's Growl: 22 cases, 136 of 136 turns
the same.

| Engine changed | Turns the same |
|---|---|
| Mist failing the drop as a miss does | 86 of 93 |
| without flag 0's -8 | 64 of 77 |

**Not measured:** Memento, Captivate and Tickle into Mist (the engine keeps them the same way, not run); a double
battle's ally; Defog.

## Toxic

**Effect 33** (Toxic 92, accuracy 85) badly poisons. Source: `~/pt-explainer/out/effect-33.txt`.

| Rule | Value |
|---|---|
| Effect | sets status bit 0x80, with the counter in bits 8-11 at 0 |
| Draws | accuracy only |
| Fails | at a battler with a status |
| A Poison or Steel type, or Immunity | does nothing (battle.md, What keeps a status off) |
| Safeguard | blocks it (see Safeguard) |
| Leaf Guard in sun | not played |
| At each turn's end | the counter rises by 1 (at most 15) before the loss |
| The loss | max HP / 16 (at least 1) times the counter: 1/16, 2/16, ... |
| A switch-out and the battle's end | keep bit 0x80 and clear the counter (the party copy is written with it masked), so a Pokémon comes back counting from 1 |
| Synchronize | passes the poison back to Toxic's user as plain poison (0x08); the engine does the same for Poison Powder |

The AI:

| Flag | Rule |
|---|---|
| 0 | scores Toxic as Poison Powder (-10 at a Poison or Steel type or a target with a status, and the same ability loads) |
| 1 | nothing for it |
| 2 | draws for it and is refused |
| 7 | a term only against its own partner with Poison Heal, which it never aims at |

`confirmed`: `battle_doubles.py`'s toxic cases: 12 cases, 66 of 66 turns the same: the counter's losses (18, 36, 54,
... at 300 HP) and Synchronize's plain poison on the user (1/8 a turn):
- Toxic beside Tackle for the player battlers against Magnemite made Electric only and Ralts at 600 HP, five turns;
- Toxic beside Tackle for Magnemite and Ralts, six turns at 300 HP.

A level-up after a foe fainted from Toxic, in a case whose battle HP was set apart from the battler's stats, gave the
game's HP + the new maximum - the party's old one: not compared, as play never has it.

The trainer's AI under flag 2, for Toxic and Leech Seed alike (block 0x1045, the explainer's reading,
`~/pt-explainer/out/ai-flag2-part2.txt`):
1. When it knows a damaging move: at its own HP at half or less a draw, below 50 nothing, else -3; and at the target's
   HP at half or less another such draw.
2. Then, knowing a move of effect 14 or Protect's: a draw, below 60 nothing, else +2.

`confirmed` by `battle_turns.py`'s drain cases, the trainer's Toxic or Leech Seed beside Tackle under flags 0x07 at its
HP and the player's at 100% or 40%: 20 cases, 60 of 60 turns the same; without flag 2's terms, 18 of 32.

**Not measured:**
- Safeguard, Leaf Guard, Magic Guard and Poison Heal (refused);
- flag 2 beside a move of effect 14, by itself (beside Protect: [flag 2's choice](battle-moves-4.md#what-the-trainers-past-the-league-choose)).

## Sucker Punch

**Effect 248** (Sucker Punch 389, power 80, priority +1) is checked as it is used
(`~/pt-explainer/out/effect-248-118.txt`):

| Case | Result |
|---|---|
| its target has chosen a move with power above 0 and has not used it yet this turn | strikes, as plain damage |
| otherwise | fails after its accuracy draw, with no critical or damage-roll draw, as Feint's failure does |

The engine keeps each battler's chosen move until the battler acts.

**The AI.** Its damage estimate of Sucker Punch is 0, so under flag 7 it is never the strongest move, and beside Tackle
the foe takes Tackle about 3 times in 4. Why the estimate is 0 is not known (`guess`: a list of effects the estimate
skips, as it skips the recharge moves too: see Recharge).

| Flag | Rule |
|---|---|
| 1 | as the estimate is never a knock-out: a draw for -2 at 51, then at a four-times target a draw for +2 at 80 |
| 2 | -1 at a target it hurts half or less, else a draw for +1 at 64 |
| 5 | draws for it as for a status move: the move counts as not estimated (`~/pt-explainer/out/effect-248-118.txt`) |

`confirmed`: `battle_doubles.py`'s sucker cases, Sucker Punch beside Tackle and Tackle beside Sucker Punch for the
player battlers against Tackle and Growl or Leer, and for Magnemite and Ralts, six turns at 300 HP: 12 cases, 72 of 72
turns the same. With the AI estimating it as plain damage, the foes take Sucker Punch where the game takes Tackle on
most turns.

Flags 1, 2 and 5: `battle_turns.py`'s sucker2 cases, Sucker Punch beside Tackle under flags 0x07 and 0x27, at a plain,
Dark and Ghost player: 18 cases, 54 of 54 turns the same; without flag 5's draw, 45 of 54.

**Not measured:** a target's chosen move with variable power; flag 1 at a four-times target (no case reaches it).

## Recharge

**Effect 80** (Hyper Beam 63, Blast Burn 307, Hydro Cannon 308, Frenzy Plant 338, Giga Impact 416, Rock Wrecker 439,
Roar of Time 459) is plain damage, with the same draws, and then marks its user: bit 0x00400000 of the battler's word
at +0x70. Source: `~/pt-explainer/out/effect-80.txt`.

| Rule | Value |
|---|---|
| Sets the mark | a hit, a knock-out too |
| Does not set it | a miss, no effect or a failure |
| The next turn | the battler is not asked: no menu and no AI draw |
| Its action | keeps its place in the turn order, and ends after the sleep and freeze checks with the bit cleared, a message, no PP used and no draw |
| The game also clears the bit | at the end of the turn after the one that set it, so a battler kept from acting does not carry it on |

The game's record keeps the recharging battler's old target; the replay does not compare it.

**The AI.** Its damage estimate of a recharge move is 0, as for Sucker Punch, so under flag 7 it is never the
strongest, and beside Tackle the foe takes Tackle about 3 times in 4. Flag 0 scores it as any damaging move; flag 1 as
plain damage (`likely`, from the explainer).

Flag 2, in this order, with no other draw:
1. -1 at a target that resists it (half or less, or immune).
2. Else, with the AI's own Truant: a draw, below 80 nothing, else +1.
3. Else, when the target moves first, -1 at 60% of the AI's HP or more; when the AI moves first, -1 above 40%.

`confirmed` by `battle_turns.py`'s beam cases, the trainer's Hyper Beam beside Tackle under flags 0x07, at 80%, 50%
and 30% of its HP and slower and faster than the player: 29 cases, 87 of 87 turns the same.

| Engine changed | Turns the same |
|---|---|
| the speed test the other way round | 66 of 75 |
| without flag 2's terms | 54 of 68 |

This settles the AI's speed-order test (command 36 with 1): the target moving first. At equal speeds the test draws
once (0x022535C7, the turn order's tie routine) and never reads the target first, whatever the draw (the explainer's
reading, `~/pt-explainer/out/ai-cmd36-tie.txt`), so the AI takes its own side's branch. `confirmed` by the beam cases
at speed 100 against the player's 100: 47 cases, 141 of 141 turns the same. A foe that recharges
makes no choice, so the record ends the turn before at the next one's four opening draws, past the tie draw of that
turn's order; the replay counts that draw, and without it 4 of the turns differ.

`confirmed`: `battle_doubles.py`'s recharge cases, Hyper Beam beside Tackle and Tackle beside Hyper Beam for the player
battlers against Tackle and Growl or Leer, and for Magnemite or Ralts beside the other with Tackle and Growl or Leer,
six turns at 300 HP: 12 cases, 72 of 72 turns the same, 22 of them with the mark set at the turn's end. With the AI
estimating it as plain damage, 36 of them differ. Two foes recharging together make no AI draw, which is the harness's
mark of a turn's start, so each foe case has one Hyper Beam user.

**Not measured:**
- a recharging battler asleep or frozen (refused);
- flag 2 with Truant (Truant's draw is the explainer's reading);
- flags 3, 4, 6 and from 8;
- a substitute;
- a switch or faint between the hit and the recharge.

## Swagger

**Effect 118** (Swagger 207, accuracy 90) raises the target's Attack two stages (at most +6), then confuses it for 2-5
turns (`~/pt-explainer/out/effect-248-118.txt`):

| Target | Result |
|---|---|
| at +6 | only confuses |
| confused | only raises |
| at +6 and confused | fails |

Its draws: accuracy, then the confusion length when it confuses, then one pass for the whole effect and the usual end
pass.

**The AI** scores it as Confuse Ray (effect 49). Flag 0: -5 at a confused target; else it loads the target's ability
(battle.md, The AI's ability guess) and gives -10 when that is Own Tempo, and -10 under Safeguard. For a species with
two abilities the drawn one decides, not the true one.

Flag 2, the explainer's reading (`~/pt-explainer/out/ai-flag2-part1.txt`):
1. For Swagger first a draw, below 128 nothing, else +1.
2. Then for both, at the target's HP at 70% or less a draw, below 128 nothing, else -1, and -1 more at 50% or less and
   again at 30% or less.

`confirmed` by `battle_turns.py`'s confuse, swagger and tempo cases, the trainer's Confuse Ray or Swagger beside Tackle
under flags 0x07 at the player's HP 100%, 60%, 40% and 20%, and Confuse Ray at a Slowpoke (Oblivious or Own Tempo)
under flags 0x01 and 0x07: 55 cases, 157 of 161 turns the same and none different (the 4 refused confuse Own Tempo).

| Engine changed | Turns the same |
|---|---|
| without flag 2's terms | 55 of 93 |
| the guess's draw the other way round | 22 of 34 of the tempo cases |

`confirmed`: `battle_doubles.py`'s swagger cases, Swagger beside Tackle and Tackle beside Swagger for the player
battlers against Tackle and Growl or Leer, and for Magnemite and Ralts, six turns at 300 HP: 12 cases, 72 of 72 turns
the same. With a pass for each part, 13 of them differ.

**Not measured:**
- Safeguard and a substitute, which block the confusion or the whole move (`likely`, from the explainer; Own Tempo: battle.md, What
  keeps a status off);
- flag 2 when the AI also knows Psych Up (refused);
- flags 3, 4, 6, 8 and from 9.

## Will-O-Wisp

**Effect 167** (Will-O-Wisp 261, Fire, accuracy 75) burns its target (status bit 0x10). Source:
`~/pt-explainer/out/effect-167-124.txt`.

| Rule | Value |
|---|---|
| Draws | accuracy only |
| A battler already with a status | after a hit it fails with no change |
| A Fire type, Water Veil (41), Flash Fire (18, which absorbs it) | does nothing (battle.md, What keeps a status off; Flash Fire) |
| Safeguard | blocks it (see Safeguard) |
| Leaf Guard in sun, a substitute | cannot come up |
| Synchronize (28) | passes the burn back to a user with no status, as it does poison |

The AI:

| Flag | Rule |
|---|---|
| 0 | a load of the target's ability (Water Veil or Magic Guard -10, refused), then -10 at a target with a status or of a Fire type, the first of these ending the script |
| 1 | draws at a target 4 times weak to Fire, and is refused there |
| 2 and 7 | add nothing at a foe |

`confirmed`: `battle_doubles.py`'s wisp cases, Will-O-Wisp beside Tackle and Tackle beside Will-O-Wisp for the player
battlers against Tackle and Growl or Leer (Ralts has Synchronize), and for Magnemite and Ralts, six turns at 300 HP: 12
cases, 72 of 72 turns the same, 11 burns given and 91 losses at the turn's end, with burns passed back by Ralts.

**Not measured:** Magic Guard and Leaf Guard; flag 1 at a 4 times weakness; flag 7 at an ally.

## Punishment

**Punishment** (386, effect 245) is a plain hit whose power is 60 and 20 more for each stage the target's stages are
raised above neutral in all (lowered ones count 0), at most 200 (`~/pt-explainer/out/story-batch3-victory-road.txt`).

The trainer's AI does not estimate it: its table power is 1, so the estimate is 0 and flag 1 never counts it as the
strongest.

| Flag | Rule |
|---|---|
| 0 | Super Fang's block (the immune test, then the target's ability loaded for Wonder Guard) |
| 2 | nothing at a target it is half effective at or less |
| 2 | else, by the target's raise sum: see below (`~/pt-explainer/out/punishment-ai-245.txt`) |
| 5 | draws for it as for a status move (battle-moves-2.md) |

| Raise sum | Flag 2's draws at 128 |
|---|---|
| 7 or more | four, for +4, +3, +2 and +1 |
| 6 | three (+3 to +1) |
| 5 | two |
| 3 or 4 | one (+1) |
| 2 or less | none |

The engine refuses it at a type it cannot touch or Wonder Guard, and under flags past 0, 1, 2, 5 and 7.

`confirmed`: the punish cases, the player's Punishment at a wild Pokémon raised by 0, 3 and 8 in all, and the
trainer's beside Tackle under flags 0x07 at the player raised by 0, 2, 3, 5, 6 and 8: 75 of 75 turns the same; with 10
a stage and no flag 2 draws, 22 of 40.

## Camouflage

**Camouflage** (293, effect 213) sets both the user's types to the type the battle's terrain gives, from a table of 13
bytes in the type table's overlay at +0x33980 (`kCamouflageOffset`):

| Terrain | Type |
|---|---|
| 0, 1 | Ground |
| 2, 3 | Grass |
| 4, 5 | Rock |
| 6 | Ice |
| 7 | Water |
| 8 | Ice |
| 9 | Normal |
| 10 | Ground |
| 11 | Flying |
| 12, and a terrain past 12 (takes 12's) | Normal |

| Rule | Value |
|---|---|
| Fails | for Multitype, or when the user has that type already |
| On success | the user's move-effect word gains 0x10000000 (`kTypeChanged`), which nothing the engine plays reads; what reads it is not known |
| Draws | none, but one more pass on success |
| The terrain | the word at battle +0x2400 (`~/pt-explainer/out/story-batch6-tail.txt`, `~/pt-explainer/out/met-terrain-seen.txt`) |

That the terrain is the number a caught Pokémon's entry keeps ([saves.md](saves.md)), which a wild battle carries in,
is `likely` from the reading. A trainer battle's terrain is not kept, and Camouflage there is refused.

`confirmed`: `battle_turns.py`'s camo cases, the player's Camouflage with the battle's terrain word written 0-13 and 24,
and at terrain 0 when the player is Ground already: 90 of 90 turns the same, the types and the bit among them; with
terrain 0's type at every terrain, 21 of 44.

## Wish

**Wish** (273, effect 179). Source: `~/pt-explainer/out/route221-251-45-179-wish.txt`, the field phase's step 6, after
the side counts and before the weathers.

| Rule | Value |
|---|---|
| Effect | sets a count of 2 in the user's place, with no draw |
| Fails | while the place has one |
| Passes | one when it takes and one at the end, as Safeguard |
| At each turn's end | before the weather's step, the count goes down by 1 |
| At 0 | the battler in that place now heals half its own maximum HP, at least 1, if it stands, with no draw |

So the heal comes at the end of the turn after the one it was used in. No AI flag 0, 1 or 2 has a block for it; flag
0 loads the target's ability once, as a status move does.

`confirmed`: `battle_turns.py`'s wish cases, the player's Wish every turn at a wild Pokemon from 60 and 200 of 200 HP,
and a trainer's Pokemon with Wish and Tackle at 60 of 200 HP under flags 0x01 and 0x07: 14 cases, 84 of 84 turns the
same; with a quarter's heal, 36 of 47.

Not measured: a switch before the heal (the heal goes to the newcomer).

## Safeguard

**Effect 124** (Safeguard 219, the user's side). Source: `~/pt-explainer/out/effect-167-124.txt`.

| Rule | Value |
|---|---|
| Effect | sets the side's mark for 5 turns, the turn of use counted |
| Countdown | at each turn's end, after Reflect, Light Screen and Mist; the mark goes at 0 |
| Fails | while the side has it, with the count unchanged |
| Passes | no draw: a pass when it takes and one at the end, as Lucky Chant |
| A switch or a faint | keeps it |

It covers every battler on the side, whoever uses the move:

| Against the side | Result | Confidence |
|---|---|---|
| a status move (sleep, poison, Toxic, paralysis, burn) or confusion (Confuse Ray, Supersonic, Swagger's confusion) | fails after its accuracy draw, with no other draw | |
| a secondary chance of a status or confusion | makes its draw and gives nothing | |
| Swagger's Attack raise | still rises | |
| abilities: Synchronize's pass-back, Static, Flame Body | get through it | `likely`, from the explainer |
| Rest, and a Yawn that lands | not stopped | `likely`; the engine plays neither |

The AI, flag 0: Safeguard on its own side -8; confusion and Will-O-Wisp at a side under it -10. Flags 1, 2 and 7 add
nothing at a foe (flag 7's -30 at an ally is not played). Sleep, poison, Toxic and Thunder Wave at a side under it are
refused: whether flag 0 reads it for them is not measured.

`confirmed`: `battle_doubles.py`'s safeguard cases, Safeguard beside Tackle and Tackle beside Safeguard for the player
battlers against Magnemite with Tackle and Supersonic and Ralts with Tackle and Confuse Ray, and for the foes against
Confuse Ray and Tackle, eight turns at 300 HP so the mark runs out: 12 cases, 96 of 96 turns the same. With Safeguard
blocking nothing, 24 of them differ. The count at each turn's end is the engine's (the record does not hold it).

**Not measured:** the AI's status moves other than confusion and Will-O-Wisp at a side under it; Defog.

## Flail and Reversal

**Effect 99** (Flail 175, Normal; Reversal 179, Fighting; power 1 in the record) takes its power from the user's HP as
it is used (`~/pt-explainer/out/effect-99-111.txt`):

    r = HP x 64 / maximum HP, rounded down, at least 1 while it stands

The power is that of the first band r does not pass:

| r up to | Power |
|---|---|
| 1 | 200 |
| 5 | 150 |
| 12 | 100 |
| 21 | 80 |
| 42 | 40 |
| 64 | 20 |

Its draws are plain damage's: accuracy, critical, random factor.

**The AI.** Its damage estimate is 0, as for Sucker Punch, so flags 0, 1 and 7 score it as a status move: no strongest
bonus, no knock-out gain, and flag 7's effectiveness draws do not come. This also holds for Sucker Punch and the
recharge moves (`likely`: the records hold no resisted or super-effective case for those). Flag 0 still takes -10 at a
type it cannot touch. Flag 1's draw for Reversal at a target 4 times weak to it is refused.

Flag 2, by the user's HP as a whole percent (the order test of Payback):

| Order | The user's HP | Score |
|---|---|---|
| the target first | above 60% | −1 |
| the target first | above 40% | nothing |
| the target first | else | a draw at 100 for +1 |
| the user first | above 33% | −1 |
| the user first | above 20% | nothing |
| the user first | else | that draw, with +1 before it below 8% |

The explainer read a +1 before the draw in the first case too (`~/pt-explainer/out/flag2-batch-247.txt`); the records
say no. `confirmed`: `battle_turns.py`'s flail7 cases, the trainer's Flail beside Tackle under flags 0x07, faster or
slower than the player, at 200 to 10 of its 200 HP: 42 cases, 156 of 156 turns the same.

| Engine changed | Turns the same |
|---|---|
| without the block | 33 of 71 |
| the +1 before the draw when the target is first | 142 of 148 |
| the two orders swapped | 77 of 102 |
| without the +1 below 8% | 155 of 156 |

`confirmed`: `battle_doubles.py`'s flail cases, Flail beside Tackle and Tackle beside Reversal for the player battlers
against Tackle and Growl or Leer, and for Magnemite and Ralts against Growl, with the user's HP from 300 of 300 down to
12 across the cases, four turns: 12 cases, 48 of 48 turns the same. With the record's power of 1, 26 of them differ;
with the AI estimating it as plain damage, 18.

Flag 5 takes it as a status move too, with its one draw (+2 at a low byte of 100 or more; battle.md, Flag 5).
`confirmed` by `battle_turns.py`'s blk450-flail cases, the trainer's Chimchar with Flail beside Tackle under flags 0x21,
at full HP and at a quarter: 12 cases, 48 of 48 turns the same, Flail used on 41.

**Not measured:** flag 2; flag 1 at a 4 times weakness.

## Protect and Detect

**Effect 111** (Protect 182, Normal; Detect 197, Fighting; priority +3, at the user) protects the user for the rest of
the turn. Each battler has a counter of uses in a row, 0-3 (`guess` from the code: bits 11-12 of the battler's word
+0x88; the engine keeps it in `BattleState::protects`). As the move is used:

1. The counter is cleared unless the user's last used move was Protect, Detect or Endure (203).
2. One 16-bit draw is made (LR 0x02244A71), always.
3. It works when the draw is at most the counter's limit below, and the user is not the last battler to act this turn
   (the battlers standing as the turn's moves start, each counted until its turn comes). A run, a ball, an item and a
   switch come before the moves, so in a single battle the other side is the last to act after one.
4. On success the user is protected and the counter goes up, at most 3, with a pass; on failure the counter is cleared.
   The pass at the end comes either way.

| Counter | Works when the draw is at most |
|---|---|
| 0 | 0xFFFF |
| 1 | 0x7FFF |
| 2 | 0x3FFF |
| 3 | 0x1FFF |

| Rule | Value |
|---|---|
| A move with bit 0x02 of its flag byte (Tackle, Growl, Flail and others) | misses a protected battler other than its user after its accuracy draw, as a miss: Swift, which draws none, misses too |
| Feint (flags 0) | is not stopped and lifts the protection (see battle-moves-2.md, Feint) |
| The protection | ends with the turn |
| A battler that comes in | starts with the counter at 0 (`guess`) |
| The AI | scores it as a status move: the sound load under flag 0, nothing under flags 1 and 7 |

Source: `~/pt-explainer/out/effect-99-111.txt`.

`confirmed`: `battle_doubles.py`'s protect cases: 168 of 168 turns the same, Feint lifting a protection 6 times:
- Protect beside Tackle and Tackle beside Detect for the player battlers against Tackle and Growl or Leer, and for
  Magnemite and Ralts against Growl; Feint beside Growl for the player battlers against them; eight turns at 300 HP,
  18 cases;
- Protect or Detect alone for all four battlers, six turns, 4 cases.

| Engine changed | Turns that differ |
|---|---|
| without the halving | 28 |
| without the last-to-act failure | 13 |

The last to act after an action that is not a move: `confirmed` by `battle_turns.py`'s lastact cases, Protect, Detect,
Endure and Magic Coat by the wild foe after the player's failed run, ball, potion or switch, and by the player as the
trainer uses an X Defend: 40 cases, 126 of 126 turns the same. With the user not counted as the last, 36 of the 40
cases differ.

**Not measured:**
- the counter after a switch, a turn without a move or a move called by Metronome;
- a move that respects protection but does not draw for accuracy through the common test (refused);
- Future Sight landing on a protected battler (refused);
- flag 1's draw for Detect at a target 4 times weak to it (refused).

### The trainer's AI

Flag 2 (Expert) scores Protect and Detect (effect 111) in this order (the explainer's reading,
`~/pt-explainer/out/ai-flag2-part3.txt` item 13; flag 6 has a rule of its own, not played):

1. The chain: when the AI's battler last used Protect, Detect or Endure, its uses in a row; else 0. Above 1, -2 and
   nothing more.
2. When the AI's own battler is badly poisoned, cursed, infatuated, seeded or drowsy, or has bit 0x20 of its
   move-effect word: -2 unless its move-effect word has a bit of 0x18, and nothing more.
3. Then +2 when the target has one of those marks or the AI's word has a bit of 0x18; else a draw, +2 when it is below
   85 (the opposite sense to the other draws).
4. Then a draw for -1 at 128; then with a chain of 1, -1 and a draw for another -1 at 128.

Before all of these, with the target seen using Feint or Shadow Force (battle.md, The AI's seen moves), a draw for -2
at 128; and a target seen using a move of effect 32 or 156 (Recover, Defense Curl) counts as the AI's own stalling
mark.

`confirmed` by `battle_turns.py`'s protect cases: Protect beside Tackle under flags 0x07 for four turns, plain or with
either side badly poisoned, and with the player using Feint, Recover or Defense Curl: 55 cases, 220 of 220 turns the
same; without the block, 6 of 41. The engine refuses flag 2's Protect in a double battle (the block reads a battle
word, +0x2C, the explainer did not place).

## Curse

**Effect 109** (Curse 174, type ???, accuracy 0, target one chosen battler, flags 0x40) makes no draw.

| User | Rule |
|---|---|
| not a Ghost type | the target becomes the user as the move is chosen, and the records show it so, the trainer AI's choice too |
| not a Ghost type | its Speed stage falls by 1, then its Attack and Defence stages rise by 1; a stage at its limit stays, with no failure; a pass, then the pass at the end |
| a Ghost type (either type) | fails at a target already cursed or protected (Protect stops only a Ghost's Curse) |
| a Ghost type | else the target is cursed (bit 0x10000000 of the condition word +0x70) and the user loses its maximum HP / 2, rounded down, at least 1; a pass, then the pass at the end |
| a Ghost type | with no more than that left it loses what it has and faints; the target is cursed all the same |
| a Ghost type | when it moved first and fainted so, the target's move is not made; its PP is spent if the battle goes on, and kept if it ends |

At each turn's end a cursed battler loses its maximum HP / 4, at least 1, after poison and a burn and before a hold;
Magic Guard keeps it off. No draw. A loss may knock it out (battle.md, A faint at the turn's end). The curse lasts until the battler
leaves (`guess` from the code: a Baton Pass keeps it).

The AI (`~/pt-explainer/out/effect-109.txt`):

| Flag | Rule |
|---|---|
| 0 | loads the target's ability (the sound load), and for a Ghost again unless the target is already cursed (Magic Guard's load) |
| 0 | a Ghost: -10 at a target already cursed or at Magic Guard |
| 0 | another user: -10 with its Attack stage at +6, else -8 with its Defence at +6 |
| 1 and 7 | nothing |
| 2 | 1-4 draws |

`confirmed`: `battle_doubles.py`'s curse cases: Curse beside Tackle for a player battler, and for one made a Ghost at
999 HP, against Growl and Leer; for Magnemite made a Ghost at 999 HP and Ralts with Curse beside Tackle, against Growl;
three turns: 16 cases, 48 of 48 turns the same.

| Engine changed | Turns that differ |
|---|---|
| no turn-end loss | 31 |
| no stage change | 29 |
| without the pass when a Ghost's Curse takes | 11 |

`confirmed` for a cost that knocks the user out: the cursefaint cases, half of the maximum HP left or 1 HP, by either
side, moving first or last, with a member to come or none.

| Cases | Same |
|---|---|
| `battle_turns.py`, 48 cases | 120 of 120 turns |
| the same with the target's PP kept when the battle goes on | 72 of 84 |
| `battle_doubles.py`, 20 cases: each of the four, and the player's with a third member to come | 52 of 52 turns |

With a member to come the target takes the curse's loss at that same turn's end, before the next one is in (battle.md,
The turn's end after a knock-out).

Flag 2 (`~/pt-explainer/out/effect-109.txt`, no draws for a Ghost):
- a Ghost: -1 at its own HP of 80% or less, else nothing;
- another, at Defense +4 or more: nothing; else, when it knows Gyro Ball (360) or Trick Room (433), a draw at 32 for +1
  (`likely`: no case holds either, as the AI refuses Gyro Ball at a speed of 0); then a draw at 128 for +1; at Defense
  +2 or more, stop; else a draw at 128 for +1; above +0, stop; else a draw at 128 for +1.

`confirmed` for flag 2: `battle_turns.py`'s curse2 cases, Curse beside Tackle under flags 0x07, a Normal user at
Defense +0, +2 or +4, or a Ghost at 100% or 60% of its HP, three turns: 20 cases, 60 of 60 turns the same; with the
block not read, 33 of 46.

**Not measured:**
- a stage at its limit;
- a cursed battler switching out or Baton Pass;
- the AI's -10 at a target already cursed (`likely`: no record's choice turned on it);
- Simple and Magic Guard (refused), and flag 3.

## Spite

**Effect 100** (Spite 180, Ghost, accuracy 100, flags 0x12 so Protect stops it) takes PP from the target's last move.
Source of this table: `~/pt-explainer/out/effect-100.txt`.

| Point | Rule |
|---|---|
| Effect | after the accuracy draw, the first slot holding that move loses 4 PP, or what it has left |
| Draws | none of its own |
| Fails | the target has no last move, no longer holds it, or has no PP left for it |
| Passes | a pass if it takes, then the pass at the end |
| The last move | the one Mimic reads (ctx+0x307C + 2 x battler) |
| Last move 0 | after a battler comes in, and after an action that ran no move (asleep, frozen, flinched, fully paralysed, recharging), which the engine plays (`likely`: no record turned on it) |
| After the battle | the lost PP stays |
| The target's move, chosen before Spite took its last PP | does not run: no PP, no accuracy or damage draw, one pass; the last move becomes 0 |
| AI | scores it as a status move: the sound load under flag 0, nothing under flags 1, 2 and 7 |

`confirmed`:

| Cases | Set-up | Result |
|---|---|---|
| `battle_doubles.py`'s spite | Spite beside Tackle and Tackle beside Spite for the player battlers against Tackle and Growl or Leer, and for Magnemite and Ralts with the same against Tackle in both slots, eight turns at 300 HP | 12 cases, 96 of 96 turns the same, two of them with a move that lost its last PP before it ran |
| `battle_turns.py`'s spite2 | flag 2 has no block for it (`~/pt-explainer/out/effect-100.txt`): Spite beside Tackle under flags 0x07, four turns | 7 cases, 28 of 28 turns the same |

| The spite cases with the engine changed | Turns |
|---|---|
| 3 PP taken | 52 of them differ |
| without the pass when it takes | 50 differ |

**Not measured:** the last move after an action that ran no move; in a single battle a move that lost its last PP before
it ran (refused), the rest of which plays the same way (`likely`); the AI under flag 3 and past flags 0, 1, 2 and 7 (refused).

## Taunt

**Effect 175** (Taunt 269, Dark, accuracy 100, flags 0x52 so Protect stops it) bars the target's moves of power 0 for
3 to 5 turns.

| Point | Rule |
|---|---|
| The count | bits 8-10 of the battler's word +0x88 (`guess` from the code); the engine keeps it in `BattleState::taunted` |
| Fails | after the accuracy draw, at a target already taunted |
| Takes | one draw (LR 0x02242C91) sets the count to 3 + draw % 3, with a pass |
| Pass at the end | either way |
| Stopped by | no ability or type |
| Countdown | at each turn's end every standing taunted battler's count goes down by 1, the turn of the use too, so a count of 3 bars the rest of that turn and the next two turns |
| A battler that comes in | starts with none (`guess`; the code clears it on every switch, Baton Pass too) |
| AI scoring Taunt | as a status move: the sound load under flag 0, nothing under flags 1, 2 and 7 (`~/pt-explainer/out/effect-175.txt`) |

A taunted battler:

| Case | What happens |
|---|---|
| it chooses a move of power 0 | it cannot: the engine refuses that choice (the game asks again) |
| its move of power 0 comes after the Taunt landed that turn | it does not move, with no draw and no PP spent, after the flinch and sleep tests and before confusion's |
| it is under the trainer AI | each barred slot's score starts at 0 in place of 100, and no flag reads it; the draws are the same |

`confirmed`:

| Cases | Set-up | Result |
|---|---|---|
| `battle_doubles.py`'s taunt | Taunt beside Tackle and Tackle beside Taunt for the player battlers against Tackle and Growl or Leer, and for Magnemite and Ralts against Tackle beside Growl, eight turns at 300 HP | 12 cases, 96 of 96 turns the same |
| `battle_turns.py`'s taunt2 | flag 2's lack of a block: a trainer's Pokémon with Taunt and Tackle under flags 0x07 against Tackle | 8 cases, 32 of 32 turns the same |
| taunt5 | flag 5 has no block either (`~/pt-explainer/out/effect-175.txt`): the same under flags 0x21 | 8 cases, 32 of 32 turns the same |

| The taunt cases with the engine changed | Turns |
|---|---|
| the count always 3 | 10 of them differ |
| no countdown | 9 |
| the AI scoring barred slots as usable | 8 (and 5 refused) |
| no bar as the move comes | 1 |

With every move of the player's barred it struggles ([battle-view.md](../design/battle-view.md), A barred move).

**Not measured:** an AI's taunted battler with every move barred; a taunted wild Pokémon's
choice (refused); the count after a switch; the AI under flags past 0, 1, 2 and 7 (refused).

## Torment

Torment (259, effect 165), at the chosen foe.

| Point | Rule |
|---|---|
| Fails | after the accuracy draw, at a target already tormented |
| Takes | sets the target's bit 0x80000000 in the condition word (+0x70), with no draw of its own |
| Passes | a pass when it takes and one at the end, as Taunt |
| The bar | a tormented battler cannot choose the move it used last (`BattleState::used`) |
| Switch | ends the mark; Baton Pass does not hand it on (the bit is not in the passed condition word) |
| Double battle | nothing changes but the target: each foe's mark is its own, and the AI scores Torment at each foe apart (`~/pt-explainer/out/torment-doubles.txt`) |

The AI:

| Flag or step | Term |
|---|---|
| flag 0 | -10 at a target already tormented, with no draw |
| other flags | none reads it, so flag 5's status rule applies |
| flag 7 at its own partner | -30 (the explainer: `~/pt-explainer/out/torment-partner-guess.txt`, story-batch2-c, `likely`) |
| the barred move | scored as any, with its draws, and left out after, as for Disable |
| flag 0's ability guess | loads the target's ability once for Torment, at the Soundproof test, as for a status move with no block of its own |

`confirmed`:

| Cases | Set-up | Result |
|---|---|---|
| `battle_turns.py`'s torment | the player's Torment at the trainer's Tackle and Growl under flags 0x01 and 0x07, and at the wild Starly's Tackle | 15 cases, 63 of 63 turns the same, the trainer kept each turn from the move it used last |
| `battle_doubles.py`'s torment-player and multi-torment | torment-player: the player battlers' Torment at Magnemite and Ralts, each with Tackle beside Growl or Leer; multi-torment: the partner's Torment beside Tackle, under its own AI, at two foes with two abilities | 12 cases, 96 of 96 turns the same |

| With the engine changed | Turns |
|---|---|
| torment cases without the pass when it takes | 0 of 15 |
| torment cases with the trainer free to choose its last move | 23 of 35 |
| double battle, with the barred move left out before scoring | 68 of 96 |
| double battle, without the guess's load for Torment | the partner's choice is refused |

**Not measured:** flag 0's -10: without it the cases give 96 of 96 too. A foe's Torment at the player in a double
battle: the recorder's A keeps picking the barred move. A tormented wild Pokémon's choice (refused); a tormented
battler with no other move (Struggle, refused as it chooses).

## Charge

**Effect 174** (Charge 268, Electric, status, at the user).

| Point | Rule |
|---|---|
| Draws and failure | no draw; it never fails |
| Takes | sets bit 0x200 of the user's move-effect word (+0x80) and a count of 2, again at each use |
| The count | bits 6-7 of the word +0x88 (`guess` from the code); the engine keeps it in `BattleState::charged` |
| Then | raises the user's sp. def by 1 with a pass, with no pass at stage 12 |
| Pass at the end | either way |
| Boost | while the bit is set, the user's Electric moves have double power (cut to 16 bits), before Mud Sport's and Water Sport's halving |
| Countdown | at each turn's end a standing battler's count goes down by 1, and at 0 the bit goes, so the boost lasts the rest of the turn of the use and all of the next one |
| Switch | clears both, Baton Pass too (`likely`, from the explainer: `~/pt-explainer/out/effect-174.txt`) |

The AI scores Charge as a status move: the sound load under flag 0, flag 1's draw at a target 4 times weak to
Electric (refused), and flag 7's Electric block (battle-doubles.md, Lightning Rod). Its damage estimate for a charged
battler's Electric moves takes the double power, as the battle's routine reads the bit.

`confirmed`: `battle_doubles.py`'s charge cases, Charge beside ThunderShock and ThunderShock beside Charge for the
player battlers against Tackle and Growl or Leer, and for Magnemite and Ralts against Tackle, five turns at 999 HP: 12
cases, 60 of 60 turns the same.

| With the engine changed | Turns that differ |
|---|---|
| no double power | 15 |
| a count of 1 | all 60 |
| a count of 3 | 10 |
| no pass after the stage | 51 |
| the AI's estimate at the move's own power | 9 |

**Not measured:** Charge at sp. def stage 12 (`likely`); a switch or Baton Pass while charged; the AI under flags
past 0, 1 and 7 (refused).

## Magnitude

**Effect 126** (Magnitude 222, Ground, power 1 in the record, at every other battler as Earthquake). Source:
`~/pt-explainer/out/effect-126.txt`.

1. One draw per use (LR 0x022457A1), before the targets' draws (the records match with it there).
2. The power for every target is that of the first band the draw mod 100 is below (table).
3. Then it plays as Earthquake: accuracy, critical hit and random factor per target, the spread 3/4, and double
   power at a battler underground, which the engine never holds.

| Draw mod 100 below | Power |
|---|---|
| 5 | 10 (magnitude 4) |
| 15 | 30 |
| 35 | 50 |
| 65 | 70 |
| 85 | 90 |
| 95 | 110 |
| 100 | 150 (magnitude 10) |

The AI:

| Flag or step | Term |
|---|---|
| estimate | 0 (power 1), as for Flail, so flags 1 and 7 score it as a status move |
| flag 7 | the move list still gives Earthquake's term for the AI's partner |
| flag 0 | loads the target's ability up to three times: the sound load, a load for Levitate (-10) after a Mold Breaker test, and one for Wonder Guard (-10 unless super effective); -10 also at a type it cannot touch |
| flag 2 | no block for it |
| flag 1 | no -1 for a weaker move to a move estimated at 0, Flail's and Sucker Punch's too (`likely`, from the explainer: every record plays the same either way) |

`confirmed`: `battle_doubles.py`'s magnitude cases, as the gust cases with Magnitude: 12 cases, 60 of 60 turns the
same.

| With the engine changed | Turns that differ |
|---|---|
| no draw | 30 |
| every band off by one | 2 |
| the power always 70 | 20 |
| without the partner term | 4 |
| the AI estimating it as plain damage | 30 |

**Not measured:** Dig; flag 0's Levitate and Wonder Guard loads (`likely`: no record's target has two abilities with
one of them; Wonder Guard is refused); the AI under flag 3 (refused).

## Pain Split

**Effect 91** (Pain Split 220, status, accuracy 0, at one chosen battler). Source:
`~/pt-explainer/out/refusals-embargo-painsplit-snore.txt`; the explainer's reading has an accuracy draw, which the
records rule out.

| Point | Rule |
|---|---|
| Draws | none |
| Effect | unless a protection stops it, the user and the target each get the average of their HP, rounded down, with a pass |
| Pass at the end | either way |

The AI's flag 2 has Endeavor's shape with its own lines; flags 0, 1 and 7 have nothing for it.

| Case | Term |
|---|---|
| target below 80% | -1 |
| else, its own HP above 60% when the target moves first | -1 |
| else, its own HP above 40% when not | -1 |
| else (at or below) | +1 |

`confirmed`: `battle_turns.py`'s painsplit cases, Pain Split beside Tackle under flags 0x07 by the order, the player
at 100% or 70%, the trainer's Pokémon at 100%, 50% or 35%, and the wild Starly's at 30% against Tackle: 39 cases,
129 of 129 turns the same.

| With the engine changed | Result |
|---|---|
| an accuracy draw | 2 draws apart |
| one pass | 2 draws short |
| flag 2's block not read | 56 of 87 |
| the order lines swapped | 111 of 117 |
| the target's HP kept | 78 of 92 |

**Not measured, refused by the engine:** flag 3. [A double battle](battle-doubles.md#moves-that-play-as-in-a-single-battle) plays it the same.

## Eruption and Water Spout

**Eruption** (284) and **Water Spout** (323), effect 190.

| Point | Rule |
|---|---|
| Power | before the damage, command 136 sets the power to the move's times the user's HP over its maximum, rounded down, at least 1 |
| Then | a plain hit: a critical-hit draw and the damage draws |
| Draws of their own | none (`~/pt-explainer/out/frontier-moves-2.txt`, point 2) |
| Flag 2's block | 0x1914, reads the effectiveness, the order and the target's HP with no draw (`~/pt-explainer/out/frontier-refusals-batch3.txt`) |
| Trainer AI | no estimate under flag 1; [flag 2's choice](battle-moves-4.md#what-the-trainers-past-the-league-choose) |

`confirmed`: `battle_turns.py`'s spout cases, the player's Water Spout at a wild Pokemon at 200, 120 and 3 of 200 HP:
7 cases, 25 of 25 turns the same; at the move's full power, 11 of 16.

## Endeavor

**Effect 189** (Endeavor 283, Normal, physical, power 1, at one chosen battler) leaves the target with the user's HP.
Source: `~/pt-explainer/out/effect-189.txt`.

| Point | Rule |
|---|---|
| Accuracy draw | comes either way |
| Damage | the target's HP less the user's, as fixed damage |
| Fails | with no pass when the target has no more HP than the user |
| Other draws | no critical-hit or random-factor draw |
| Passes | a hit takes a pass, and the pass at the end comes either way, as for Night Shade |
| A Ghost target | not touched |

The AI does not estimate it (power 1), so it scores as a status move: the sound load and -10 at a type it cannot touch
under flag 0, nothing under flags 1 and 7. Flag 0 does not compare the HPs.

Flag 2 (`~/pt-explainer/out/effect-189.txt`), no draws past the order test. The line is 50% when the target moves
first, 40% when it does not (the order test as for Payback, operand 1).

| Case | Term |
|---|---|
| target below 70% of its HP | -1 |
| otherwise, the AI's own HP above the line | -1 |
| else | +1 |

`confirmed`:

| Cases | Set-up | Result |
|---|---|---|
| `battle_doubles.py`'s endeavor | Endeavor beside Tackle and Tackle beside Endeavor for the player battlers, the user's HP from 300 of 300 down to 12, against Tackle and Growl or Leer; and for Magnemite and Ralts against Growl, four turns at 300 HP | 12 cases, 47 of 48 turns the same; without the accuracy draw on a failure, 13 differ |
| `battle_turns.py`'s endeavor (flag 2) | Endeavor beside Tackle under flags 0x07, by the order, the player at 100% or 60% and the trainer's Pokémon at 100%, 45% or 30% | 35 cases, 70 of 70 turns the same; without the block, 22 of 50 |

The one doubles turn that differs follows a level-up from the case's made-up maximum HP (300 at level 6): the game
keeps the HP as it was, even above the new maximum, which the engine does not play.

**Not measured:** a Ghost target (refused in a double battle); Wonder Guard (refused).

## Rage

**Effect 81** (Rage 99, Normal, physical, power 20, at one chosen battler). Source: `~/pt-explainer/out/effect-81.txt`.

| Point | Rule |
|---|---|
| Damage | plain: accuracy, critical hit and random factor |
| A hit | sets bit 0x800000 of the user's condition word (+0x70), the rage mark |
| A miss | clears it (`likely`: no record has a Rage miss) |
| Attack rise | each damaging hit a marked battler takes while it still stands raises its attack stage by 1, up to 12, with no draw and no pass, from any attacker |
| Another move chosen | the game's start-of-turn clear ANDs its condition word with 0x800000: the rage bit stays and every other bit of the word goes (confusion, Defense Curl, a curse, a hold and the rest), a bug in the game |
| After that | the rage bit goes as the battler acts, so hits it takes before then still raise its attack |
| Switch | clears it, Baton Pass too |

The AI scores it as plain damage of power 20: no flag reads the mark.

`confirmed`:

| Cases | Set-up | Result |
|---|---|---|
| `battle_doubles.py`'s rage | Rage beside Tackle and Tackle beside Rage for the player battlers against Tackle and Growl or Leer, and for Magnemite and Ralts against Tackle, six turns at 300 HP | 12 cases, 72 of 72 turns the same |
| rage-curled | the foe cases with Defense Curl's bit set on both foes | 6 cases, 36 of 36 turns the same; with the other bits kept, 5 differ |

| The rage cases with the engine changed | Turns that differ |
|---|---|
| no attack raise | 26 |
| the mark kept after another move | 8 |
| the mark cleared as the turn starts in place of as its battler acts | 2 |

**Not measured:** a Rage miss; a switch while raging; the wipe in a single battle.

## Hidden Power

**Effect 135** (Hidden Power 237, special, power 1 and Normal in the record, at one chosen battler) takes its type and
power from the user's IV word (+0x14, five bits each, HP first). Source: `~/pt-explainer/out/effect-135.txt`.

From each IV it takes a bit, weighted 1 for HP, 2 attack, 4 defence, 8 speed, 16 sp. atk and 32 sp. def, summed to
0-63:

    power = 30 + (the sum of the second-lowest bits) x 40 / 63, rounded down, so 30 to 70
    type = 1 + (the sum of the lowest bits) x 15 / 63, rounded down, plus 1 from 9 on, so 1 to 17

The type is never Normal or type 9.

Then it plays as plain damage: accuracy, critical hit and random factor. The engine works the type and power out as
the move is used, before Charge and the Sports.

The AI estimates it at its real type and power, and scores its effectiveness by that type. Flag 0 gives -10 at a type
it cannot touch a second time, from its own block. Flag 2 has no block for it.

`confirmed`: `battle_doubles.py`'s hidden cases, Hidden Power beside Tackle and Tackle beside Hidden Power for the
player battlers at six IV words (0, all 31, and four patterns), against Tackle and Growl or Leer; and for Magnemite and
Ralts against Growl, four turns at 300 HP: 12 cases, 48 of 48 turns the same.

| With the engine changed | Turns that differ |
|---|---|
| the type Normal | 44 |
| without the skip past type 9 | 16 |
| the power always 30 | 44 |
| the AI reading the record's type and power | 24 |

**Not measured:** flag 0's second -10 (no record's target is untouched); Wonder Guard (refused); flag 7's type test,
which reads the record's Normal (`likely`).

## Encore

**Effect 90** (Encore 227, Normal, status, at one chosen battler) holds the target to its last used move. Source:
`~/pt-explainer/out/effect-90.txt`.

After the accuracy draw it fails, with no further draw and no pass, at a target:
- already encored;
- that has not moved since it came in;
- whose last move is no longer in its slots or has no PP;
- whose last move has the effect of Transform, Mimic, Sketch, Mirror Move, Encore or Struggle.

| Point | Rule |
|---|---|
| Takes | stores the move and its slot (battler +0xAC and +0xAE, `guess` from the code; the engine keeps them in `BattleState::encored` and `encoreSlot`), and one draw (LR 0x022442A7) sets a count of 3 + draw % 5, with a pass |
| Pass at the end | either way |
| Switch | clears it |
| AI scoring Encore | as a status move: the sound load and -8 at a target whose count is above 0 under flag 0, nothing under flags 1 and 7 |

While it lasts:

| When | Rule |
|---|---|
| choosing | the battler is not asked: the trainer AI makes no draw for it, and the player's choice is held to the slot. Its choice keeps the target of its last one (the engine keeps it in `BattleState::aimedAt`) |
| acting | even on the turn the Encore landed, it uses the held slot, and a move at one chosen battler takes a foe drawn then (LR 0x02253BC5), as Metronome's pick does |
| each turn's end | before Charge's and Taunt's counts, the steps below |

1. The count goes to 0 if the move left its slot or has no PP.
2. A count above 0 goes down by 1.
3. At 0 the Encore ends.

So a count of 3 holds it for the rest of the turn of the use and the next three.

`confirmed`:

| Cases | Set-up | Result |
|---|---|---|
| `battle_doubles.py`'s encore | Encore beside Tackle and Tackle beside Encore for the player battlers against Tackle and Growl or Leer, and for Magnemite and Ralts against Tackle, six turns at 300 HP | 12 cases, 72 of 72 turns the same |
| `battle_turns.py`'s sg-encore | in a single battle the encored trainer's Pokémon is not asked either: Encore beside Tackle for the player against Tackle and Growl, and the trainer's under flag 0x01 | 12 cases, every turn the same; with the trainer's AI asked under Encore, 3 differ and 3 are refused |

| The encore cases with the engine changed | Turns that differ |
|---|---|
| a count of 2 to 6 | 12 |
| 4 to 8 | 7 |
| without the drawn foe | 32 |
| the AI asked under Encore | 26 (and 9 refused) |
| without flag 0's -8 | 3 |

**Not measured:** an Encore on a move with no PP left or a barred effect; a switch. The AI: [flag 2's choice](battle-moves-4.md#what-the-trainers-past-the-league-choose).

## Stockpile, Spit Up and Swallow

**Effects 160, 161 and 162** (Stockpile 254 and Swallow 256, status, at the user; Spit Up 255, Normal, special,
power 1, accuracy 100, at one chosen battler) share a count and the stages Stockpile added. A switch clears them
(`~/pt-explainer/out/effect-160-161-162.txt`). Places `guess` from the code:

| Value | Place | Engine |
|---|---|---|
| the count, 0 to 3 | battler +0x88 bits 21-23 | `BattleState::stockpile` |
| the Defense stages Stockpile added | bits 24-26 | `piledDefence` |
| the Sp. Def stages Stockpile added | bits 27-29 | `piledSpDefence` |

| Move | Fails | Else |
|---|---|---|
| Stockpile | at a count of 3 | the count rises, with a pass, and Defense and Sp. Def each rise a stage where not at +6, with no pass of their own; only the stages it added are counted. A pass at the end |
| Spit Up | at a count of 0, after the accuracy draw | the count and the stages it added go (each stage at least 0) before the hit, and it strikes at 100 power for each count, with no random factor and so no draw for it |
| Swallow | at a count of 0 | the count and its stages go, and it heals the maximum HP shifted right by 3 less the count (a quarter, a half, all; at least 1), failing at full HP with the count already gone |

The AI estimates Spit Up at 0, as for Sucker Punch, so it is never the strongest move.

| Flag | Move | Term |
|---|---|---|
| 0 | Stockpile | -10 at a count of 3 |
| 0 | Spit Up and Swallow | -10 at 0 and at a type they cannot touch |
| 0 | Swallow | -8 at full HP |
| 2 | Spit Up | at a count of 2 or more, a draw at 80 for +2, else nothing (`~/pt-explainer/out/effect-160-161-162.txt`) |
| 2 | Stockpile | no block |
| 2 | Swallow | Recover's block (Recover), the count not read |

`confirmed`:

| Cases | Set-up | Result |
|---|---|---|
| `battle_doubles.py`'s stockpile | Stockpile beside Tackle and Tackle beside Stockpile for the player battlers against Tackle and Growl or Leer (6 cases); the three moves and Tackle for Magnemite and Ralts at 500 of 999 HP against Tackle (12 cases); Magnemite with Stockpile and Spit Up and Ralts with Stockpile and Swallow, eight turns (8 cases) | 172 of 172 turns the same |
| `battle_turns.py`'s spit2 | Stockpile, Spit Up and Tackle under flags 0x07 and 0x05, six turns | 12 cases, 72 of 72 turns the same; with Spit Up's draw not made, 55 of 60 |
| `battle_turns.py`'s swallow2 | Stockpile, Swallow and Tackle under flags 0x07 at 100% or 50% of the trainer's Pokémon's HP, slower or faster, six turns | 11 cases, 66 of 66 turns the same; with Swallow not scored as Recover, 21 of 31 |

| The stockpile cases with the engine changed | Turns that differ |
|---|---|
| with the stages' passes | the player's 18 turns |
| Spit Up's random factor drawn | 1 of the 108 |
| Spit Up at 100 power whatever the count | 5 of the 64 |
| Spit Up estimated | all 64 |
| without flag 0's -10 at a count of 0 | 8 of the 108 |
| without flag 0's -10 at a count of 3 | 7 of the 64 |

**Not measured:** Swallow's heal at a count above 1 (`likely`: no record heals past it); Spit Up or Swallow at a Ghost;
Stockpile at +6; Baton Pass; Swallow under flag 2 at equal speeds (played as Recover, `likely`).

## Frustration and Return

**Effects 123 and 121** (Frustration 218 and Return 216, Normal, physical, power 1) take their power from the user's
friendship F, the battler's byte at +0x35, rounding down; a power of 0 keeps the record's 1. The damage is otherwise
plain (`~/pt-explainer/out/effect-123.txt`).

    Return: F x 10 / 25
    Frustration: (255 - F) x 10 / 25

| Point | Rule |
|---|---|
| Engine friendship | the battler's comes from the party entry; the doubles records carry the byte after the held item |
| A trainer's Pokémon | has its species' friendship: the game sets none of its own (`likely`, `~/pt-explainer/out/o232-o233-frustration-psywave.txt`), and the engine builds it so |
| AI estimate | at that power |
| Flag 0 | loads the target's ability for Wonder Guard, as for Low Kick |
| Flag 2 | no block for effects 121 and 123, so it scores them as flag 0 does |

`confirmed`:

| Cases | Set-up | Result |
|---|---|---|
| `battle_doubles.py`'s frustration | Frustration beside Tackle and Return beside Tackle for the player battlers, and Magnemite with Frustration and Ralts with Return, each against Tackle, at friendship 0, 100 and 255, five turns at 999 HP | 60 of 60 turns the same |
| `battle_turns.py`'s blk450-frust | the trainer's Chimchar with Frustration beside Tackle under flags 0x05 and 0x01, at full HP and at a quarter | 22 cases, every turn the same; replayed with a friendship of 0 in place of the species' own, 14 of 23 |

The singles replay gives the foe its species' friendship, which the records do not carry.

| The frustration cases with the engine changed | Turns the same |
|---|---|
| the two rules swapped | 15 |
| the AI estimating power 1 | 30 |
| a power of 0 kept | 20 (and 40 refused) |

**Not measured:** a Wonder Guard target (refused); whether the battler's byte follows the party's mid-battle; Return
under flag 2 (refused).

## Thunder and Blizzard

| Effect | Move | Type | Power | Accuracy | Chance | Target |
|---|---|---|---|---|---|---|
| **effect 152** | Thunder 87 | Electric, special | 120 | 70 | 30, paralysis | |
| **effect 260** | Blizzard 59 | Ice, special | 120 | 70 | 10, freeze | both foes |

| Point | Rule |
|---|---|
| Draws | the same draws in the same order: accuracy, critical hit, roll, then the chance |
| Accuracy draw | always made |
| Weather | then Thunder in rain and Blizzard in hail hit whatever it gave, unless Cloud Nine or Air Lock is out |
| Sun | Thunder's accuracy is 50 in place of 70, before the stages |
| In the air | Thunder reaches a target in the air from Fly or Bounce (`likely`; the explainer: `~/pt-explainer/out/blizzard-thunder-weather.txt`) |

`confirmed` by `battle_turns.py`'s blizz and thunder cases:

| Move | Set-up | Result |
|---|---|---|
| Blizzard | the wild Starly's and the trainer's (flags 0x07) beside Tackle, the player using Hail or Tackle; and the player's at the Starly using Hail or Tackle | 35 cases, 175 of 175 turns the same |
| Thunder | the wild Starly's beside Tackle with the player using Rain Dance, Sunny Day or Tackle, and the trainer's under flags 0x07 in rain or none | 23 cases, 115 of 115 turns the same |

| With the engine changed | Turns |
|---|---|
| without the sure hit in weather | 149 of 157 and 96 of 103 |
| without Thunder's 50 in sun | 109 of 111 |

A knock-out by Blizzard is recorded 500 frames after it: at the usual 300, the experience was not yet given.

The AI (`likely`): Thunder has no term of its own; flags 0, 1 and 7 score both as hits. Flag 2 has a Blizzard
block: at a target that resists it or is immune, a draw at 50 for -3; else +1 in hail. The cases' choices were the
same without the +1, so it is not shown.

**Not measured:** Blizzard in a double battle (refused); Thunder at a target in the air (refused); either move
beside Cloud Nine or Air Lock; the resisted Blizzard's draw under flag 2.

## Copycat

**Effect 242** (Copycat 383, Normal, status, target 0x01). Source: `~/pt-explainer/out/effect-242.txt`.

| Point | Rule |
|---|---|
| Plays | the last move any battler used in the battle (ctx +0x3048, `guess` from the code; the engine keeps it in `BattleState::battleLast`, set as each move ends, so Copycat's own use counts as the last after it) |
| Fails | with no move used yet, or a move on the ROM's list Metronome reads: no draw and a pass |
| Else | the move plays as if chosen, Copycat's PP spent, the called move's not |
| A move at one chosen battler | takes a foe drawn then (LR 0x02253BC5), as Metronome's pick does, and the game writes that target into the user's chosen-target slot |
| Single battle | it plays the same |

The AI's flag 0 gives -10 when no move has been used yet and the AI's battler is faster by its own compare of speeds
(not the last turn order's, which is not there on the first turn). Flag 5 draws for it as for a status move.

`confirmed`:

| Cases | Set-up | Result |
|---|---|---|
| `battle_turns.py`'s copycat | the trainer's Copycat beside Tackle under flags 0x21 and 0x23, faster, and under 0x21 slower | 22 cases, 110 of 110 turns the same; with the last turn order's speeds, 50 of 62; without flag 5's draw, 0 of 22 |
| `battle_doubles.py`'s copycat | Copycat beside Tackle and Tackle beside Copycat for the player battlers against Tackle and Growl or Leer, and for Magnemite and Ralts against Tackle, six turns at 999 HP | 72 of 72 turns the same; with the last move taken before Copycat's own use, 29 of them are the same; without the drawn foe, 35 |
| `battle_turns.py`'s sg-copycat | Copycat beside Tackle for the player against Tackle and Growl and for the trainer under flag 0x01 | 12 cases, every turn the same |

**Not measured:** a copied move on Metronome's list other than Copycat itself (`likely`); a copied move the engine
does not play (refused); flag 2's block (refused).

## Mirror Move

**Effect 9** (Mirror Move 119, Flying, status, target 0x01).

| Point | Rule |
|---|---|
| Plays | the last move aimed at the user that has bit 0x10 of its flags byte (the mirror flag), whether it hit or missed (`~/pt-explainer/out/effects-28-127-181-9.txt`, part 4) |
| The mirror flag | Tackle, Growl and Leer have it; Mirror Move, Assist, Copycat, Mimic and Swords Dance do not |
| Where the game keeps it | ctx+0x3084 + 2 x battler, `likely` |
| Where the engine keeps it | `BattleState::mirrored`, set after each move for every battler the move was aimed at, and cleared as a battler comes in |
| Fails | with no move, or one whose effect is the effect of a move on the ROM's list Encore reads (Transform, Mimic, Sketch, Mirror Move, Encore, Struggle): with a pass |
| Else | the move plays as if chosen; a move at one chosen battler takes a foe drawn then, as Copycat's does, and the game writes that target into the user's chosen-target slot |
| AI | terms only under flag 2: [battle-moves-2.md](battle-moves-2.md), Mirror Move under flag 2 |

In a double battle with no move kept, the explainer reads a second table, the last move each battler used at the
user, and draws a battler from it until one has a move (LR 0x02242FE7). In the records it never draws: the two are
written together, so the table has a move only when the first does. It could differ for a battler that came in
during the battle, which the engine refuses.

`confirmed`:

| Cases | Set-up | Result |
|---|---|---|
| `battle_doubles.py`'s mirror | in trainer 368's double, eight turns at 999 HP: Mirror Move beside Tackle for player battler 0 against Tackle and Growl or Leer, and against them at accuracy stage 0, so they often miss; for Magnemite beside Ralts's Tackle and Growl; and for player battler 0 against Magnemite's Mimic | 256 of 256 turns the same |
| `battle_turns.py`'s mirror | in a single battle: Mirror Move for the player against the wild Starly and against the trainer's Pokémon with Scratch, Leer, Tackle and Growl, and for the wild Starly beside Tackle, eight turns at 200 HP | 120 of 120 turns the same, and 14 of 29 when it always fails. A single battle has no foe to draw |

| The doubles mirror cases with the engine changed | Turns the same |
|---|---|
| only a move that hit kept | 102 of the 128 turns at accuracy stage 0 |
| without the flag test | 127 |
| without the drawn foe | 83 of the other 128 |

**Not measured:** the second table's draws (refused: a battler that came in); a move on Encore's list kept.

## Leech Seed

**Effect 84** (Leech Seed 73, Grass, status, accuracy 90, at one chosen battler) seeds the target. Source:
`~/pt-explainer/out/effect-84.txt`.

| Point | Rule |
|---|---|
| Fails | after the accuracy draw, at a Grass target or one already seeded |
| Takes | sets the target's mark (battler +0x80 bit 0x04) and the user's battler number in bits 0-1, with a pass |
| Pass at the end | either way |
| Each turn's end | after the held items' check and before poison, a seeded battler still standing loses an eighth of its maximum HP (at least 1), and the battler in the stored slot, while it stands, gains the same, up to its maximum |
| Magic Guard | keeps the loss off |
| Switch | clears the mark |

The AI's flag 0 gives -10 at a target already seeded or Grass; past those tests it loads the target's ability, and
Magic Guard gives -10. The trainer's AI under flag 2 scores it as Toxic's (Toxic).

`confirmed`: `battle_doubles.py`'s leech cases, Leech Seed beside Tackle and Tackle beside Leech Seed for the player
battlers against Tackle and Growl or Leer, and for Magnemite and Ralts against Tackle (the Turtwigs are Grass), six
turns at 999 HP: 72 of 72 turns the same.

| With the engine changed | Turns the same |
|---|---|
| without the loss | 36 |
| without the gain | 54 |
| no failure at a Grass target | 66 |
| a seeded target seeded again | 50 |
| without flag 0's tests | 68 |

**Not measured:** a seeded battler that faints from the loss in a double battle (refused); Liquid Ooze there; Magic Guard on either
side (refused for the AI); Big Root and Heal Block; the seeder switched out
(`guess`: whoever stands in its slot gains); Baton Pass; flag 2's block (refused).

## Payback

**Effect 230** (Payback 371, Dark, physical, power 50).

| Point | Rule |
|---|---|
| Power | double when its target has already had its action this turn; 50 when the target is still to act |
| The test | per target as the move plays, with no draw (`~/pt-explainer/out/effect-230.txt`) |
| Engine | counts a battler as having acted once its place in the turn's order has come, whether or not it moved (`Turn::pending` is 0) |

The AI estimates it at 50 (`likely`); flags 0, 1 and 7 have no rule of their own for it.

Flag 2 (`~/pt-explainer/out/effect-230.txt`):
1. -1 when the move hurts the target half or less (or not at all).
2. Otherwise nothing when the AI's battler moves first, or below 30% of its own HP.
3. Else a draw, +1 at 64 or more.

### The order test at equal speeds

The order test (command 36) at equal speeds draws once (`~/pt-explainer/out/ai-cmd36-tie-2.txt`):

| Asked | Draw | Answer |
|---|---|---|
| whether the AI moves first (operand 0, as here) | odd | no |
| whether the AI moves first (operand 0, as here) | even | yes |
| whether the target moves first (operand 1: Recharge, Agility, Dig, Recover, Wring Out, Memento, Leaf Storm) | any | no |

`confirmed` by `battle_cases_late.py`'s `even-` and `evenly-` cases and the older `charge-dig-tie` and `charge-bounce-tie`: Soft-Boiled, Wring Out,
Memento, Leaf Storm, Dig, Bounce, Metal Burst and Scary Face beside Tackle under flags 0x07 at four places of the trainer's HP, and Dig and Bounce
alone: 120 cases, 384 of 384 turns the same. With no draw, 69 cases differ; with the target read as first, 46.

`confirmed`:

| Cases | Set-up | Result |
|---|---|---|
| `battle_doubles.py`'s payback | Payback beside Tackle and Tackle beside Payback for the player battlers against Tackle and Growl or Leer, and for Magnemite and Ralts against Tackle, six turns | 72 of 72 turns the same; without the doubling, 40 of them are the same |
| `battle_turns.py`'s payback | Payback beside Tackle under flags 0x07, the trainer's Pokémon slower, faster or as fast, at HP 100% or 20% | 23 cases, 69 of 69 turns the same; without the block, 36 of 47; with the tie read as the AI first, 57 of 61 (and as the target first, 61 of 65) |

**Not measured:** a target that switched or used an item this turn (`guess`: it counts as having acted).

## Tickle

**Effect 205** (Tickle 321, Normal, status, accuracy 100, at one chosen battler).

| Point | Rule |
|---|---|
| Effect | lowers the target's Attack and then its Defense one stage each |
| Fails | with a miss's draws, only when both are at -6; with one at -6 the other still drops |
| Draws | none beyond the accuracy draw (`~/pt-explainer/out/effect-205.txt`) |
| Engine | plays it as a stat-stage move with a second stage, as Calm Mind |

Flag 0, `likely` from the explainer (no record's choice turns on it):
1. Unless the AI's battler has Mold Breaker it loads the target's ability, and Clear Body or White Smoke give -10.
2. Then -10 with the target's Attack at -6, else -8 with its Defense at -6.

Flag 2 scores Tickle as a Defense drop (`~/pt-explainer/out/effect-205.txt`):
1. With the AI's own HP below 70% or the target's Defense at -3 or lower, a draw for -2 at 50.
2. Then -2 at a target at 70% of its HP or less.

`confirmed`:

| Cases | Set-up | Result |
|---|---|---|
| `battle_doubles.py`'s tickle | the same shape as Payback's | 72 of 72 turns the same; with Attack alone lowered, 30 of them are the same |
| `battle_turns.py`'s tickle2 | Tickle beside Tackle under flags 0x07, the AI at 100% or 50%, the player's Defense at +0 or -3 and its HP at 100% or 60% | 16 cases, 32 of 32 turns the same; scored as an Attack drop, 7 of 18 |

**Not measured:** Clear Body, White Smoke and Hyper Cutter (each stage kept or lowered on its own); Mist; a substitute; flags 3 and 5 (refused).

## Disable

**Effect 86** (Disable 50, Normal, status, accuracy 80, at one chosen battler) bars the target's last move. Source:
`~/pt-explainer/out/effect-86.txt`; the engine keeps the move and count in `BattleState::disabled` and `disableLeft`.

| Point | Rule |
|---|---|
| Fails | after the accuracy draw, at a target with a move already disabled, or whose last move is none, no longer in its slots, or out of PP |
| Takes | stores the move (battler +0xA8) and one draw (LR 0x02243FCF) sets a count of 3 + draw % 4 in battler +0x88 bits 0-2, with a pass |
| Pass at the end | either way |
| Switch | clears it (`guess`) |

While it lasts:

| Who | Rule |
|---|---|
| the player | cannot choose the move |
| the trainer AI | scores the move's slot as any other, with its draws, and then leaves it out of the choice |
| a battler that chose it before Disable landed | does not move, after the flinch and sleep checks and before Taunt's |

At each turn's end:
1. The count goes to 0 if the move left the battler's slots.
2. A count above 0 goes down by 1.
3. At 0 the bar goes.

So a count of 3 bars the move for the next three turns.

The AI:

| Flag | Term |
|---|---|
| 0 | -8 at a target whose count is above 0 (`likely`: no foe in the records knows Disable) |
| 2 | nothing when the target moves first (the order test, operand 1); otherwise, at a target whose last move has no power, or none, a draw for -1 at 100; at one whose last move has power, +1 (`~/pt-explainer/out/effect-86.txt`) |

`confirmed`:

| Cases | Set-up | Result |
|---|---|---|
| `battle_doubles.py`'s disable | Disable beside Tackle and Tackle beside Disable for the player battlers against Tackle and Growl or Leer, six turns | 36 of 36 turns the same |
| `battle_turns.py`'s disable (flag 2) | Disable beside Tackle under flags 0x07, by the order, at a player using Tackle or Growl | 23 cases, 45 of 45 turns the same; without the block, 11 of 26 |

| The doubles disable cases with the engine changed | Turns the same |
|---|---|
| a count of 3 to 5 | 33 |
| the bar lifted as the count reaches 0 | 35 |
| the AI not scoring the barred slot | 22 |

**Not measured:** a foe's Disable and flag 0's -8; a wild Pokémon's choice while disabled (refused); a switch.

## Helping Hand

**Effect 176** (Helping Hand 270, Normal, status, priority +5, target 0x100: the user's partner) makes no draw.
Source: `~/pt-explainer/out/effect-176.txt`.

| Point | Rule |
|---|---|
| Fails | outside a double battle, at a partner down or that has had its turn, or when the user or the partner is already helped this turn |
| Takes | marks the partner for the turn (its turn record, bit 0x08), with a pass; the engine keeps the mark in `Turn::helped` |
| Pass at the end | either way |
| Boost | the partner's moves that turn strike at their power times 15 / 10, rounded down, after the power is chosen |

The AI (`~/pt-explainer/out/flag7-helpinghand.txt`):

| Case | Term |
|---|---|
| flag 7, at a foe, beside a partner that knows Helping Hand | a move with a damage estimate gains 1 after the damage part, with no draw; Sonic Boom and the level-damage moves do not; status moves, Helping Hand among them, get nothing; nor does a move with a test of its own in flag 7: an Electric, Fire or Water one, Earthquake or Magnitude |
| at its own partner | the double battle's AI scores every move as at a foe: flag 7 gives Helping Hand, with the partner above half its HP, one draw (0x022201A9's kind, threshold 64): +2 at 64 or more, else -1; every other move -30 |
| the partner as a target | a candidate target if its best is 100 or more, and the move goes to the partner whatever target the AI recorded |
| flag 0 | -10 in a single battle (`confirmed`, battle-moves-2.md); with the partner down, `guess` |
| flag 5 (flags 0x21) | Helping Hand is a status move: flag 5's draw for it, as for any status move |

`confirmed`:

| Cases | Set-up | Result |
|---|---|---|
| `battle_doubles.py`'s helpinghand | Helping Hand beside Tackle and Tackle beside Helping Hand for the player battlers against Tackle and Growl or Leer, and for Magnemite and Ralts against Tackle, six turns | 72 of 72 turns the same |
| `battle_turns.py`'s hhand21 | flag 5, and its failure in a single battle: Helping Hand beside Tackle for the trainer's Pokémon, five turns | 35 of 35 turns the same; without flag 5's draw for it, 0 of 7 |
| `battle_doubles.py`'s helped | Ember, ThunderShock, Water Gun, Earthquake or Magnitude beside Tackle, by a foe whose partner knows Helping Hand, five turns | 75 of 75 turns the same; with flag 7's +1 for them too, 67, by Ember's and ThunderShock's cases: the other three stay `likely` |

| The helpinghand cases with the engine changed | Turns the same |
|---|---|
| without the boost | 23 |
| without the pass on success | 13 |
| without flag 7's +1 | 53 |
| Helping Hand at the partner always below 100 | 42 |
| without its draw | 37 |

**Not measured:** a partner at half its HP or less (refused: AI command 95 is not known), or at 0; flags past 0 and 7
at the partner (refused); Future Sight's own boost; Mud Sport or Water Sport with it (the engine halves the power
before the boost).

## Recover

**Effect 32** (Recover 105, Soft-Boiled 135, Milk Drink 208, Slack Off 303 and Heal Order 456; status, at the user).
Source: `~/pt-explainer/out/effects-41-32-119-193-225.txt`.

| Point | Rule |
|---|---|
| Heal | half the maximum HP, rounded down and at least 1, up to the maximum |
| Fails | at full HP |
| Draws and passes | no draw; a pass if it heals and one at the end, as Morning Sun with no weather, whose handler the engine plays it with |
| Flag 0 | -8 at the AI's own full HP (`likely`: no record's choice turns on it) |

Flag 2, by the harness's draws, not as the explainer read it:
1. -3 at full HP.
2. -8 when the AI's battler is faster than the target.
3. When it is slower, at 70% of its HP or more, a draw that gives -3 and ends at 30 or more.
4. Then (below 70% at once) a draw that gives +2 at 20 or more.

The explainer read a draw out of 100 before the last; the records show none (`guess`: its skip, a target seen using
an effect-195 move, held). The trace that settled it: the draws at 0x022201A9 per choice, one or two by the HP and the
first draw.

`confirmed`:

| Cases | Set-up | Result |
|---|---|---|
| `battle_doubles.py`'s softboiled | Soft-Boiled beside Tackle and Tackle beside Soft-Boiled for the player battlers against Tackle and Growl or Leer, and for Magnemite and Ralts against Tackle, six turns from 500 of 999 HP | 72 of 72 turns the same; with a third healed, 60 of them are the same |
| `battle_turns.py`'s heal-ai (flag 2) | a trainer's Pokémon with Soft-Boiled and Tackle under flags 0x07, at full HP, at 85% and 50% faster than the player, and at 50%, 65%, 75% and 95% slower | 38 cases, 152 of 152 turns the same; as the explainer read it (-8 when slower, the HP test the other way, the draw out of 100), 6 of 44 |

At equal speeds the order test draws once and reads the AI first ([below](#the-order-test-at-equal-speeds)). A target
seen using an effect-195 move: [flag 2's choice](battle-moves-4.md#what-the-trainers-past-the-league-choose).

**Not measured:** Heal Block.

## Sections in battle-moves-3.md

These sections moved to [battle-moves-3.md](battle-moves-3.md) on 2026-12-25, with their headings unchanged. A
pointer "battle-moves.md, X" to one of them means that page's section X (O319).

| Section |
|---|
| [Heal Bell](battle-moves-3.md#heal-bell) |
| [Embargo](battle-moves-3.md#embargo) |
| [Substitute](battle-moves-3.md#substitute) |
| [Refresh](battle-moves-3.md#refresh) |
| [Acupressure](battle-moves-3.md#acupressure) |
| [Tailwind](battle-moves-3.md#tailwind) |
| [Sandstorm](battle-moves-3.md#sandstorm) |
| [Sunny Day](battle-moves-3.md#sunny-day) |
| [Rain Dance and Hail](battle-moves-3.md#rain-dance-and-hail) |
| [Roar and Whirlwind](battle-moves-3.md#roar-and-whirlwind) |
| [Baton Pass](battle-moves-3.md#baton-pass) |
| [Stealth Rock](battle-moves-3.md#stealth-rock) |
| [Beat Up](battle-moves-3.md#beat-up) |
| [Toxic Spikes](battle-moves-3.md#toxic-spikes) |
| [Bug Bite and Pluck](battle-moves-3.md#bug-bite-and-pluck) |
| [Knock Off](battle-moves-3.md#knock-off) |
| [Chatter](battle-moves-3.md#chatter) |
| [Whirlpool](battle-moves-3.md#whirlpool) |
| [Leaf Storm](battle-moves-3.md#leaf-storm) |
| [Wring Out](battle-moves-3.md#wring-out) |
| [Memento](battle-moves-3.md#memento) |
| [Petal Dance](battle-moves-3.md#petal-dance) |
| [Uproar](battle-moves-3.md#uproar) |
| [False Swipe](battle-moves-3.md#false-swipe) |
| [Endure](battle-moves-3.md#endure) |
| [Rollout](battle-moves-3.md#rollout) |
| [Snore](battle-moves-3.md#snore) |
| [Sketch](battle-moves-3.md#sketch) |
| [Self-Destruct](battle-moves-3.md#self-destruct) |
| [SolarBeam](battle-moves-3.md#solarbeam) |
| [Last Resort](battle-moves-3.md#last-resort) |
| [Role Play](battle-moves-3.md#role-play) |
| [Mimic](battle-moves-3.md#mimic) |
| [Lucky Chant](battle-moves-3.md#lucky-chant) |
| [Lock-On](battle-moves-3.md#lock-on) |
| [Bide](battle-moves-3.md#bide) |
| [Counter and Mirror Coat](battle-moves-3.md#counter-and-mirror-coat) |
| [Wrap and Bind](battle-moves-3.md#wrap-and-bind) |
| [Flag 2's simple blocks](battle-moves-3.md#flag-2s-simple-blocks) |
