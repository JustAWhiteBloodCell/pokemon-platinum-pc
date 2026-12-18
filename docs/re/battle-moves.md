# Battles: move effects

Each move effect the engine plays, as measured. The battle states, the battler layout, the generator and the
terms are in [battle.md](battle.md); double battles are in [battle-doubles.md](battle-doubles.md); more move effects
are in [battle-moves-2.md](battle-moves-2.md).

## The refused moves by use

`battle_turn_test` with `PT_ROM` and `PT_RANK_MOVES` ranks the moves the engine refuses by the trainers whose
parties know them, from the ROM's trainer parties (921 trainers, 553 with no refused move, held items left
aside). The top 10 in single battles on 2026-12-11, by trainers held up; "alone" counts the trainers it is the
only refused move of:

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

With Vital Throw, the four fangs, Roost, Assurance, Brick Break, Bounce, Ingrain, U-turn, Rest, Dragon Dance,
Toxic Spikes, Beat Up, Dig, Brine, Yawn, Psych Up, Fling, Steel Wing, Recycle, Petal Dance, Memento,
Whirlpool, Leaf Storm, Wring Out, SolarBeam, Last Resort, Role Play and False Swipe played, 754 of 921
trainers use no refused move. Counting every kind refused up front (moves, held items and abilities the engine
does not play, and in a party of two or more a reserve's Wonder Guard or Normalize, or Adaptability), 719
single-battle trainers have none (battle.md, Abilities: 722 before unplayed abilities were refused, 490 then,
570 with Intimidate and Natural Cure played, 598 with Static, 616 with Thick Fat, 634 with Cute Charm, 662
with Rivalry, 674 with Soundproof, 682 with False Swipe and Pressure, 701 with Hustle and Pure Power, 711 with
Flame Body and Steadfast, 719 with the weather abilities); the same run lists them ranked. A Levitate reserve
held up 29 trainers alone before the switch-out test read it (battle.md, The trainer's switch-out test).

## Recoil

**Effect 48** (Take Down, Submission) deals damage as plain damage, with the same draws and none of its own. After a
hit the user loses a quarter of the HP the target lost, rounded down, at least 1. `confirmed`: `battle_turns.py`'s
recoil cases, the player's Take Down against the wild Starly, the Starly's beside Tackle, and the player's against a
Starly of 6 HP, knocked out, where the player lost 1, a quarter of the HP lost and not of the damage: 18 cases, 103 of
103 turns the same, 63 recoils. The minimum of 1 is `likely`: no case dealt less than 4.

With Rock Head (69) on the user there is no recoil. `confirmed` by `battle_turns.py`'s recoil2 rockhead cases, the
trainer's Chimchar made Rock Head with Take Down or Flare Blitz beside Tackle under flags 0x07: it used the move every
turn and lost only the player's Tackle, 8 cases, all turns the same. Magic Guard (98) the same, `likely`
(`~/pt-explainer/out/story-batch3-victory-road.txt`, sub_seq 246).

**Not measured, refused by the engine:** Reckless (120) on the user, recoil that knocks the user out.

The trainer's AI has no block for effect 48 under flags 0, 1 and 7: Take Down scores as plain damage. Flag 2 has the
recoil block of [Flare Blitz and Head Smash](#flare-blitz-and-head-smash), which changes nothing without Rock Head or
Magic Guard. `confirmed`
by `battle_turns.py`'s recoil-ai and recoil-low cases, the trainer's Pokémon with Take Down and Tackle at full HP and
at a fifth, under flags 0x01, 0x03, 0x07 and 0x87: 38 cases, 131 of 131 turns the same; with a made-up -5 for
Take Down, 73 of 84.

In a double battle the same: `confirmed` by `battle_doubles.py`'s takedown cases, both player battlers with Take Down
against the trainer's two: 6 cases, 36 of 36 turns the same.

## Brave Bird

**Effect 198** (Brave Bird) deals damage as plain damage, with the same draws and none of its own. After a hit the user
loses a third of the HP the target lost, rounded down, at least 1, also when the target faints. `confirmed`:
`battle_turns.py`'s bbird cases, the player's Brave Bird against the wild Starly, the trainer's Pokémon's beside
Tackle, and the player's against a Starly of 6 HP, knocked out: 18 cases, 78 of 78 turns the same. In a double battle
the same: `battle_doubles.py`'s strong cases (Brave Bird, Close Combat and Double Hit on both sides), 6 cases, 24 of 24
turns the same.

The trainer's AI under flag 2 (`~/pt-explainer/out/ai-198-148-223.txt`): the recoil block of [Flare Blitz and Head
Smash](#flare-blitz-and-head-smash). `confirmed` that the block changes nothing else by `battle_turns.py`'s f2hit cases, Brave Bird beside
Tackle under flags 0x07 at a plain player and a Rock one: 8 cases, 32 of 32 turns the same.

**Not measured, refused by the engine:** Reckless (120: the power times 1.2, `likely`) on the user, recoil that knocks
the user out, and the trainer's AI with effect 198 under flags 3, 4 and 6.

## Flare Blitz and Head Smash

**Effect 253** (Flare Blitz) deals damage as plain damage. After a hit the user loses a third of the HP the target
lost, as Brave Bird, then the burn chance of [Burn and poison](battle.md#burn-and-poison) (10%) with its one draw; a
frozen user thaws to use it (battle.md, Freeze). **Effect 269** (Head Smash) loses half instead, with no chance. Neither
recoils with Rock Head or Magic Guard (`~/pt-explainer/out/story-batch4-league-225-227.txt`,
`story-batch3-victory-road.txt`).

Flag 2 has one block for effects 48, 198, 253, 262 and 269 (`~/pt-explainer/out/ai-flag2-part1.txt`, block 0x2056): at
a target the move hurts half or less, nothing; otherwise +1 when the AI's own ability is Rock Head or Magic Guard, with
no draw. The +1 is `likely`: no case has had it decide a choice. Flags 0, 1 and 7 have no block for them. The AI
never estimates Head Smash's damage (`~/pt-explainer/out/ai-head-smash-269.txt`: overlay 14's list at 0x0222EE90), so
it is never the strongest move and a weaker move beside it takes no -1.

`confirmed` by `battle_turns.py`'s recoil2 cases, the trainer's Chimchar with Flare Blitz, Head Smash or Take Down
beside Tackle under flags 0x07, at a plain Turtwig, one of a type that resists the move, and with the Chimchar made
Rock Head: Flare Blitz 12 cases and Take Down 12, 103 turns played, all the same, with the burns and the recoils; Head
Smash 34 cases, 136 of 136 turns the same, Head Smash used on 90 and Tackle on the rest by the pick draw of the tie.
Head Smash estimated as Flare Blitz (Tackle at -1), 4 of 4 first turns differed.

**Not measured, refused by the engine:** Reckless on the user.

## Hammer Arm

**Effect 218** (Hammer Arm 359) deals damage as plain damage, with the same draws. After a hit the user's speed falls
one stage with no draw, also when the target faints; at -6 it stays (the explainer:
`~/pt-explainer/out/shared-effects-218-243-244-222-142.txt`). The trainer's AI: no flag 0 or flag 1 block; flag 0's
ability guess loads as for any damaging move. Flag 2: -1 at a target that resists it (half or less, or immune); else
+1 when the target moves first. At equal speeds the order test draws once and reads the AI first (as for Close Combat).
`confirmed` by `battle_turns.py`'s harm cases: the player's Hammer Arm at the wild Starly (6 cases) and at a Starly of
6 HP, so the hit knocks it out (5 cases, recorded as the battle closes); the trainer's beside Tackle under flags 0x07,
slower, as fast as and faster than the player, and faster at a Psychic player: 20 cases. 31 cases, 124 of 124 turns
the same. With no fall, 24 of 50; with no fall as the target faints, 119 of 124; without flag 2's terms, 106 of 111;
without the draw at equal speeds, 104 of 109. That the +1 goes to a target moving first, not to the AI moving first, is
the explainer's reading (`likely`): either gives 124 of 124.

**Not measured, refused by the engine:** Simple on the user.

## Natural Gift

**Effect 222** (Natural Gift 363) strikes as a damaging move with the power and type of the user's held berry, item
record bytes 7 and 8 bits 0-4 (items.md), and a hit uses the berry up (Recycle gives it back; a miss keeping it is a
`guess`). With no berry held it
makes its accuracy draw and fails, with a pass. The trainer's AI reads the move with the berry's power and type, both
for its damage estimates and for flag 0's chart test. Flag 0 gives -10 when the user's raw held item is not one of
items 149-212 (the berries), or when the berry's type has no effect on the target; the general -10 for a damaging
move without effect is not added to it. No other flag reads it (the explainer:
`~/pt-explainer/out/shared-effects-218-243-244-222-142.txt`, which guessed the AI judged the move's own Normal type).

`confirmed` by `battle_turns.py`'s ngift cases, which record each battler's held item on a `held` line: the
player's at the wild Starly holding Razz, Tamato or Pomeg Berry or nothing, and holding Tamato at a Ghost Starly; the
trainer's beside Tackle under flags 0x07 holding Razz Berry or nothing at a Normal or a Ghost player, and holding a
berry whose type cannot touch the player (Rabuta at a Normal player, Hondew at a Flying one): 27 cases, 89 of 89
turns the same. With the berry kept, 59 of 73; failing before the accuracy draw, 50 of 67; the AI reading power 1
Normal, 73 of 77; without flag 0's -10, 75 of 82; with the general -10 added, 74 of 79. The turn lines carry no held
item, so the use-up shows in the next turn's failure.

**Not measured, refused by the engine:** Klutz or Embargo on the user (the explainer reads both as hiding the
berry, `guess`), and Natural Gift beside Charge or a Sport.

**In a double battle** it plays as in a single battle at its chosen target, and the AI's partner reads it at its
berry's power and type too: flag 7's estimate of the partner's strongest move uses them. `confirmed`:
`battle_doubles.py`'s gift cases, Natural Gift beside Tackle holding berry 168, 172 or 177, for player battler 0 and
for Magnemite beside Ralts' Tackle and Growl, six turns: 12 cases, 72 of 72 turns the same. With the partner's move
read as Normal at power 1, 68 of 72.

## Belly Drum

**Effect 142** (Belly Drum 187) makes no draw. It fails when the user's Attack is at +6 or its HP is half its maximum
HP (rounded down) or less; else its Attack goes to +6 and it loses half its maximum HP, with a pass, then the pass at
the end. The trainer's AI under flag 0 gives -10 below 51% of its own HP, at Attack +6, or with Simple at +3 or more
(the Simple row is the explainer's reading, `likely`); flag 2 gives -2 below 90%; no draws
(`~/pt-explainer/out/present-conversion2-miracleeye.txt` corrects the Simple rows of
`~/pt-explainer/out/shared-effects-218-243-244-222-142.txt`). `confirmed` by `battle_turns.py`'s bdrum cases: the
player's at the wild Starly at 200, 101 and 100 of 200 HP and at Attack +6, the Starly's beside Tackle, and the
trainer's beside Tackle under flags 0x01 and 0x07 at 200, 160, 120 and 100 of 200 HP: 40 cases, 142 of 142 turns the
same. Taking it at exactly half, 131 of 135; with no pass when it takes, 71 of 94; without flag 0's -10, 122 of 131;
without flag 2's -2, 121 of 127.

**Not measured, refused by the engine:** Magic Guard on the user, and Belly Drum in a double battle.

## Power Swap and Guard Swap

**Effects 243 and 244** (Power Swap 384, Guard Swap 385) make no draw and never fail: the user and the target swap
their Attack and Special Attack stages (Power Swap) or their Defence and Special Defence (Guard Swap), with a pass for
the message and one at the end, as Psych Up. The trainer's AI under flag 0 gives -10 unless the target is ahead of the
user in at least one of the two stages. Flag 2 starts from a level set by the target's lead in the first stage (a) and
the second (s): a of 4 or more gives 5, 4 and 3 for s of 4 or more, 2 or 3, and 0; a of 2 or 3 gives 4, 3 and 2; a of
1 gives 3, 2 and 1; a of 0 gives 3, 2 and 1 for s of 4 or more, 2 or 3, and 1; any other pair, and any a below 0, gives
none. From the level down, a draw at 128 that passes adds the level and ends; one that fails goes a level down. No
other flag reads them (the explainer: `~/pt-explainer/out/shared-effects-218-243-244-222-142.txt`).

`confirmed` by `battle_turns.py`'s swap cases: the player's at the wild Starly raising its own stages beside Tackle
(Swords Dance or Nasty Plot for Power Swap, Harden or Amnesia for Guard Swap), and the trainer's beside Tackle at the
player's Swords Dance or Harden under flags 0x01, 0x05 and 0x07: 45 cases, 270 of 270 turns the same. With no swap,
73 of 117; with one pass, 41 of 85; without flag 0's -10, 149 of 175; without flag 2's draws, 170 of 190; with each
level one higher, 220 of 236. The rows the cases never reach are the explainer's reading (`likely`).

**Not measured, refused by the engine:** either at a substitute (the explainer reads it as swapping anyway, `guess`),
and either in a double battle.

## Close Combat

**Effect 229** (Close Combat) deals damage as plain damage, with the same draws. After a hit the user's defence, then
its special defence, fall one stage with no draw, also when the target faints; a stage at its floor stays. `confirmed`:
`battle_turns.py`'s ccombat cases, as for Brave Bird: 18 cases, 78 of 78 turns the same, and the strong double cases.
That a stage at its floor stays while the other falls is `likely`: no case started at the floor.

The trainer's AI under flag 2: -1 at a target that resists it (half or less, or immune); else -1 at 80% of its own HP
or less when the target moves first, or at 60% or less when the AI does. At equal speeds the order test draws once and
reads the AI first (Recharge). No other draw (the explainer's reading, `~/pt-explainer/out/ai-flag2-part2.txt`).
`confirmed` by `battle_turns.py`'s combat cases, the trainer's Close Combat beside Tackle under flags 0x07 at its HP
100%, 70% and 50%, slower, as fast as and faster than the player: 35 cases, 105 of 105 turns the same (with the
pursuit cases, 279 of 279); without flag 2's terms, 220 of 241 of the two sets.

**Not measured, refused by the engine:** Simple on the user, and the trainer's AI with effect 229 under flags 3, 4, 6
and from 8.

## Double Hit

**Effect 44** (Double Hit) strikes twice with no draw for the count. Each strike draws a critical hit and a random
factor; only the first draws accuracy, as for effect 29. A knock-out at the first strike ends the move. `confirmed`:
`battle_turns.py`'s dhit cases, as for Brave Bird, where a Starly of 6 HP falls at the first strike: 18 cases, 80 of
80 turns the same, and the strong double cases. The trainer's AI estimates it as one strike, as effect 29.

Flag 2 names no block for effect 44 (`~/pt-explainer/out/effects-198-229-44-113-128-45-106-25.txt`). `confirmed`:
`battle_turns.py`'s r210 cases with Double Hit beside Tackle under flags 0x07, with the Ingrain cases above.

**Not measured, refused by the engine:** a target the move's type cannot touch, a faint in a double battle, and the
trainer's AI with effect 44 under flags past 0, 1, 2, 5 and 7.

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

Flag 2 (`~/pt-explainer/out/story-gaps-meanlook-flag2-items-doubles.txt`, block 0x10D0): at a target badly
poisoned, cursed, infatuated or with bit 0x20 of its move-effect word (`guess`: Leech Seed or Perish Song), a draw
at 128 for +1; else nothing. No flag other than 0, 2 and 5 reads it. `confirmed` by the mark cases (Double Team,
below): Mean Look beside Tackle under flags 0x07, the player plain, badly poisoned, seeded or cursed, 40 cases, 2
turns each; with flag 2's block not read, 12 cases differ.

**Not measured, refused by the engine:** a held player's switch, and the hold ending when its user leaves; the AI
under flag 2 at an infatuated target (the engine refuses flag 2 beside infatuation).

## Double Team

The trainer's AI under flag 2 (`~/pt-explainer/out/places-near-batch1.txt` §4, block 0xDA4), each step in turn:
- at 90% of its own HP or more, a draw at 100 for +3;
- its evasion at +3 or more, a draw at 128 for -1;
- a badly poisoned target: above half its own HP a draw at 50 for +3; at half or less first a draw at 80, and only
  when it passes the draw at 50;
- a target under Leech Seed, a draw at 70 for +3;
- itself rooted (Ingrain) or under Aqua Ring, a draw at 128 for +2;
- a cursed target, a draw at 70 for +3;
- then, above 70% of its own HP or at evasion +0, nothing more; else at under 40% of its own HP or the target's,
  -2; else a draw at 70 for -2.

`confirmed`: `battle_turns.py`'s mark cases, Double Team beside Tackle under flags 0x07, the trainer's Pokémon at
100%, 60% or 30% of its HP, at evasion +3, rooted, and the player badly poisoned, seeded or cursed: with the Mean
Look cases, 152 turns played, 144 the same and 8 refused (infatuation); with flag 2's block not read, 31 Double
Team cases differ.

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

**A crash that knocks its user out.** The user faints there, and its turn ends with the battle: the foe's move
is not made. As at any faint, its stages go back to neutral, in a single battle too. `confirmed`: the
jumpkick-ghost cases, where the second crash fells the player: 4 of 4 faint turns the same; in one the
Starly's Growl had lowered the player's attack, which the record shows back at neutral, and without that reset
the turn differs.

**Not measured, refused by the engine:** Magic Guard and Reckless on the user, and the trainer's AI with
effect 45 under flags past 0, 1, 2, 5 and 7.

Flag 2 has no block for effect 45 (`~/pt-explainer/out/route221-251-45-179-wish.txt`): `battle_turns.py`'s
r221-jumpkick cases, Jump Kick beside Tackle under flags 0x07, with the Aqua Ring cases (Aqua Ring).

## Pursuit

**Effect 128** (Pursuit) is plain damage as a move. When the player switches out while the enemy has chosen Pursuit,
the enemy hits the battler leaving before the newcomer comes in: its PP comes off the first slot holding the move, then
a critical-hit and a random-factor draw with no accuracy draw, at double power, and a pass. The enemy does not act
again that turn. `confirmed`: `battle_turns.py`'s pursuit cases, the player's against the wild Starly, the trainer's
Pokémon's beside Tackle, and the Starly's Pursuit at the player's switch on the first turn: 18 cases, 120 of 120 turns
the same.

**Not measured, refused by the engine:** a pursuer with a status or condition, Pressure on the battler leaving, a
knock-out by Pursuit at a switch, the player's Pursuit at the trainer's switch, the trainer's AI with effect 128 under
flags 3, 4, 6 and from 8, and under flag 2 at a target that knows U-turn (the record of seen moves is not kept).

The trainer's AI under flag 2: when its battler came in this turn, or at a Ghost or Psychic target, a draw, below 128
nothing, else +1; then at a target that knows U-turn (369) another such draw. The explainer read the first test
(command 67) as unsure; the cases settle it as the battler's arrival on the turn. `confirmed` by `battle_turns.py`'s
pursuit cases, the trainer's Pursuit beside Tackle under flags 0x07 at the player as a Grass, Ghost and Psychic type:
36 cases, 174 of 174 turns the same; without the arrival test, 261 of 267 with the combat cases; without flag 2's
terms, 225 of 243.

## Future Sight

**Effect 148** (Future Sight; Doom Desire is `likely` the same) works out its damage at use and deals it to the
target's slot at the end of the turn two turns later. At use, while none is due on that slot, it makes one draw, the
random factor (0x0225AEC3), and stores the damage: the formula with no critical hit and that factor, without the
same-type boost or the type chart. It passes for its message and at its end. While one is due on the slot it fails
after an accuracy draw (0x0224F231), with one pass. At each turn's end the slot's countdown (3 at use) falls by one;
at 0 the move lands on whoever stands in the slot: one accuracy draw for the stored user, then the stored damage, with
no type factor (a Psychic-type Ralts took it unhalved). That draw comes after the first of the turn's closing sorts
(battle.md, A whole turn). `confirmed`: `battle_turns.py`'s future cases, the player's Future Sight every turn against
the wild Starly, and the trainer's Pokémon's beside Tackle, 12 cases, 96 of 96 turns the same; and
`battle_doubles.py`'s future cases, both player battlers' Future Sight at the same foe (the second fails) and Ralts'
beside Tackle, 12 cases, 72 of 72 turns the same.

**The AI.** It estimates Future Sight as an ordinary hit landing now. Flag 0 gives -12 while one is due on either
side (a type the move cannot touch gives -10 first). This rule and the -12 are the explainer's reading (`likely`), and
the AI's choices in the cases above agree with it.

**Not measured, refused by the engine:** a landing on a type immune to the move or weak to it, a landing that knocks
the target out, a Future Sight due on a slot or from a user that is down, two landing at one turn's end, flag 7 beside
a partner that knows Future Sight or Doom Desire, and the trainer's AI with effect 148 under flags 3, 4 and 6. Flag 2
has no block for it (`~/pt-explainer/out/ai-198-148-223.txt`): `battle_turns.py`'s f2hit cases, Future Sight beside
Tackle under flags 0x07 at a plain player and a Dark one, 8 cases, 32 of 32 turns the same.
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
a message in its place), a Baton Pass, and the trainer's AI with effect 192 under flags 3, 4, 6 and from 8 (flag 2: Flag 2's simple blocks). For all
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
half its HP, so flag 2's -1 there is `likely`. The engine refuses Mud Sport under flags other than 0, 1, 2, 3, 5 and 7 (flag 5: Feint).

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
3, 5 and 7, which the engine refuses.

## Metal Claw

**Effect 139** (Metal Claw 232, chance 10; Meteor Mash 309, chance 20) is AncientPower's chance with one stage: after a
hit, one draw from 0x022538B3, and below the chance mod 100 with the target standing the user's attack rises by 1, not
past 12 (`~/pt-explainer/out/effect-139.txt`).

`confirmed`: `battle_doubles.py`'s claw cases, Metal Claw and Meteor Mash beside Tackle for the player battlers against
Tackle and Growl or Leer, and for Magnemite and Ralts, eight turns at 300 HP: 12 cases, 96 of 96 turns the same, at
least 14 raises.

**Not measured, refused by the engine:** Serene Grace on the user; the AI with these moves under flags other than 0,
1, 2, 3 and 7.

**Effect 276** (Charge Beam 451, Electric, special, power 50, accuracy 90, chance 70) is the same with the user's
special attack (`~/pt-explainer/out/story-batch3-victory-road.txt`). `confirmed` by `battle_turns.py`'s chargebeam
cases, the wild Starly's beside Tackle: 7 cases, 28 of 28 turns the same. Not measured: the trainer AI with it.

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

Flag 2 (`~/pt-explainer/out/route221-251-45-179-wish.txt`, `likely`): at its own HP 30% or more, a draw for +1 at
128; below, nothing. Flag 0 scores it -10 while its own ring is on. Flag 1 draws only at a target four times weak to
Water, which the engine refuses. `confirmed` for flag 2: `battle_turns.py`'s r221-aquaring cases, Aqua Ring beside
Tackle under flags 0x07 at 200, 70 and 50 of 200 HP, with the jumpkick cases: 18 cases, 72 of 72 turns the same;
without the draw, 46 of 53.

## Minimize

**Effect 108** (Minimize, move 107, on the user) is a stat-stage move (battle.md, Stat-stage moves): evasion one stage
up, with no draw and the passes of a stat move on the user. Before the stage it sets bit 0x100 of the user's move-effect
word (+0x80), which stays when the stage is at 12 and the move fails. The explainer reads the bit as the mark Stomp's
double power reads (`guess`); the engine refuses Stomp at a marked battler. In the trainer's scoring it is Double
Team's: flag 0 loads the target's ability twice, the second for No Guard (99), and gives -10 at evasion 12
(`~/pt-explainer/out/effect-108.txt`).

`confirmed`: `battle_doubles.py`'s minimize cases, Minimize beside Tackle for both player battlers against Tackle and
Growl or Leer, and for Magnemite and Ralts beside Tackle, eight turns at 300 HP: 12 cases, 96 of 96 turns the same,
the bit read in every record and evasion at 12 in 34 turn ends.

Flag 2 scores it with Double Team's block (`~/pt-explainer/out/flag2-stat.txt`, the evasion block for effects 16, 56
and 108). `confirmed`: `battle_turns.py`'s mark cases with Minimize (107) in Double Team's place, ten setups: 76
turns played, 72 the same and 4 refused (infatuation); with flag 2's block not read for it, 13 of 48.

**Not measured, refused by the engine:** Stomp at a marked battler; the AI with Minimize under flag 3 (one draw on
the first turn) and past flags 0, 1, 2 and 7.

## Wake-Up Slap

**Effect 217** (Wake-Up Slap, move 358) deals damage as plain damage, at double power (power x 20 / 10) when the
target's status has a sleep count (0x07). After the hit, a target left standing wakes: its sleep count is cleared. No
draw and no pass beyond a plain hit's. The trainer's scoring takes it as plain damage at the move's own power, under
flags 0, 1 and 7 (`~/pt-explainer/out/effect-217.txt`). Flag 2, with no draw: -1 at a target it does not hurt fully
(immune, a quarter or a half), else +1 at a sleeping target (`likely`).

`confirmed`: `battle_doubles.py`'s slap cases, Wake-Up Slap beside Tackle for both player battlers with both foes
asleep for 3 turns at the start, and for Magnemite and Ralts beside Tackle with both player battlers asleep, six turns
at 300 HP: 12 cases, 72 of 72 turns the same, foes' choices included.

`battle_turns.py`'s slap7 cases, flags 0x7, the trainer's Pokémon with Wake-Up Slap and Tackle against the player
awake, asleep, a Ghost type and a Psychic type: 22 cases, 110 of 110 turns the same, the AI's choices included; no
choice turns on flag 2's term (with it left out, 110 of 110 too).

Flag 5 (status moves) makes no draw for it: the AI estimates its damage, also at a Ghost (the explainer:
`~/pt-explainer/out/ai-flag5-and-232.txt`). `confirmed` by `battle_turns.py`'s slap21 cases, the slap7 set under
flags 0x21: 19 cases, 95 of 95 turns the same; with flag 5's draw made for it, 0 of 19.

**Not measured, refused by the engine:** the AI with Wake-Up Slap under flags past 0, 1, 2, 5 and 7.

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

In a single battle, `battle_turns.py`'s sg-metronome cases, Metronome beside Tackle for the player against Tackle and
Growl and for the trainer under flags 0x01 and 0x07, 18 cases: every turn played the same, 5 refused for a called
move not played. A called move that locks the user's later turns (Petal Dance, Rollout, Uproar, Bide, a recharge, a
charge) is refused, for Metronome, Copycat, Assist and Mirror Move alike: the game goes on with the called move, which
is not in the user's slots (in sg-metronome-player-1, Thrash went on without PP, where the engine chose Metronome
again).

**Not measured:** a called move that locks the user's later turns (refused); the extra refusals the explainer reads
under Gravity and Heal Block (moves 19, 340, 26, 136, 150 and 393; 105 and thirteen others), which the engine does
not play; the 0xFFFE gap mark's place in the list, read but not seen to matter.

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

**Not measured, refused by the engine:** Magnet Rise by a battler rooted by Ingrain (the explainer says it
fails), and the trainer's AI with effect 252 under
flags past 0, 1, 5 and 7. A switch or a faint clears both words (`guess`: no case switched). Gravity and Iron
Ball are not played.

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

Flag 2's block for it is empty (`~/pt-explainer/out/places-near-batch1.txt`). `confirmed` by `battle_turns.py`'s
gyro2 cases, Gyro Ball beside Tackle under flags 0x07, the trainer's Pokémon slower, faster or as fast: 12 cases, 36
of 36 turns the same. Their records carry the speeds the game had stored at the first choice (the `compared` line):
the cases set the speeds after the battle opened, and the AI's first estimate reads the stored ones.

**Not measured, refused by the engine:** a speed changed since the last compare (the explainer reads a second sort
after a speed change as a `guess`), a user of speed 0, and the trainer's AI with effect 219 under flags 3, 4 and 6.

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

## Destiny Bond

**Effect 98** (Destiny Bond, move 194, the user): sets the user's condition bit 0x02000000 (battler +0x70), with no
draw of its own and no failure, and two passes, as a status that lands. The bit is cleared as its holder next acts,
before the checks that can stop the move (sleep, paralysis, confusion), and with the rest of the condition word at a
switch or a faint; not at the turn's end, so a bond made after the foe's hit still holds when the foe hits first next
turn. When a foe's action knocks the holder out, the foe's HP goes to 0 and it faints after the holder; a faint at
the turn's end (poison, a burn) does not. No draw. (`likely`, from the explainer: the clear at 0x0224E7F4, the take-down
in the faint loop after an action, sub_seq 83.) `confirmed`: `battle_turns.py`'s dbond cases, a wild Starly with
Destiny Bond and Tackle against a strong player, at 30 HP faster than the player, and at 80 HP faster and slower:
24 cases, 39 of 39 turns the same; with no take-down, 25 of 39; with the bond kept past its holder's action, 37 of
39. In the game's record a fallen holder keeps its bit: the game clears it later in the faint, after the battle has
ended, and the replay leaves it out there. The player's fall comes after the holder's message and HP drain, past the
recorder's usual 300 frames: these cases run 900. Trainer's Pokémon with the two moves under flags 0x01 and 0x03:
8 cases, 12 of 12 turns played the same. The AI there turned from Destiny Bond while its bond held, by a rule not
read; the engine refuses that choice (5 turns). Refused, as not measured: a double battle, a holder knocked out by a
move that does not go through the hit's faint, and the AI under flag 2 (it draws, 0x130A).

## Horn Drill

**Effect 38** (Horn Drill 32, Guillotine 12, Fissure 90) makes no critical draw and no damage roll. Its one
draw is its own accuracy test: a hit when the draw out of 100 is below the move's accuracy plus the user's
level less the target's, and the user's level is at least the target's; the draw is made at a higher target
too, and then the move always misses. A hit takes all the target's HP. At a type the move cannot touch (a
Ghost for Horn Drill) the draw is made and the move has no effect. The explainer's reading
(`~/pt-explainer/out/effects-177-46-38-101-260-253.txt` 3, `ohko-draws.txt`): Sturdy ends the move with no
draw, and Lock-On, Mind Reader and No Guard skip the draw, leaving the level test.

The one-hit KO's message comes before the experience: the game gives it about 450 frames after the faint, not
300 as after other moves, so `battle_turns.py` records these cases later (`settle`). Recorded at 300, the
experience read before it was given and every KO turn looked 1 or 2 draws off.

`confirmed`: `battle_turns.py`'s ohko cases, a wild Starly's Horn Drill at the player with the Starly's level
above, equal to and below the player's; the player's at the Starly, at a Ghost-type Starly, and the player's
Tackle at the Starly at 1 HP: 48 cases, 150 of 150 turns the same. Without the level bonus to the chance, 146
of 150; without the level test, 132 of 139; without the faint handled as a damaging move's, 147 of 150.

The trainer's AI (the explainer, same file, 3, and `ai-flags-4-5-sweep.txt`) does not estimate these moves (power
1, outside the always-estimated list), so flag 1 gives no -1 and no knock-out term, flag 7 sends them the status
moves' way and flag 5 makes its draw. Flag 0 gives -10 at a type the move cannot touch (for Horn Drill and Fissure;
the general -10 is not added to it), at Sturdy unless the AI has Mold Breaker, and when the AI's level is below the
target's. Flag 2 draws at 192 and gives +1 when the draw fails. Flag 4 draws at 128 for +2.

`confirmed` by `battle_turns.py`'s ohko-ai cases, the trainer's Horn Drill beside Tackle under flags 0x01, 0x07, 0x11
and 0x21, the player at level 10 and the trainer's Pokémon at 15, 10 and 5, and at 15 against a Ghost player: 46
cases, 151 of 151 turns the same. Without flag 4's draw, 115 of 126; without flag 2's, 111 of 123; without the level
test, 113 of 124; with the general -10 added at the Ghost, 110 of 121; with the move estimated, 98 of 115. The Sturdy
term is the explainer's reading (`likely`).

**Not measured:** Sturdy, No Guard, Lock-On and Mind Reader; double battles; the trainer AI with Guillotine at a
type it cannot touch (flag 0 skips the immunity test for it, the explainer reads). The engine refuses them.

## Psywave

**Effect 88** (Psywave, move 149, a foe): fixed damage of the user's level times *n* over 10, rounded down and at
least 1, where *n* is a draw modulo 11 plus 5 (5 to 15). No critical hit, damage roll or type multiplier, but a
type the move cannot touch takes nothing, as other fixed damage (battle.md, Fixed damage). The Psywave draw comes
before the accuracy draw, and is made when the move misses. (`likely`, from the explainer: the draw at 0x02242C91.)
`confirmed`: `battle_turns.py`'s psywave cases, the player's Psywave at level 30 against
the Starly: 8 cases, 40 of 40 turns the same, 5 of them misses; with the Psywave draw after the accuracy draw, 2 of
7. Refused, as not measured: the trainer AI with Psywave, whose estimate draws at each compare (O233).

## Attract

**Effect 120** (Attract, move 213): one accuracy draw; a target of the user's other gender (Captivate) that is not
already infatuated is infatuated with the user (battle.md, Infatuation), with a pass, and the move ends with a pass.
It fails at a target of the user's own gender, when either is genderless, and at an infatuated target. No draw of its
own. The explainer reads Oblivious failing it first, and a Destiny Knot passing it back (`likely`); both are refused.
The trainer AI's flag 0 scores it -10 at a target already infatuated, with Oblivious, or of the user's gender or
none; its flag 2 is not measured and is refused. `confirmed`: `battle_turns.py`'s attract cases, a male Turtwig's
Attract at a female wild Starly and at a male one, a female Starly's beside Tackle at the Turtwig, and a female
trainer's Pokémon with Tackle and Attract under flags 0x01 and 0x03: 23 cases, 122 of 122 turns the same. With the
infatuation never set, 26 of 37 wild turns; with flag 0's -10 always, 6 of 14 trainer turns.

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
critical-hit draw is made either way. The trainer's AI under flag 2 has no block for it, nor do flags 3, 4, 6, 8 and
9 (the explainer's scan, `likely`): `battle_turns.py`'s focus2 cases, Focus Energy beside Tackle under flags 0x07,
10 cases, 30 of 30 turns the same.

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
  (battle.md, The AI's ability guess).
- Flags 1 and 7 score Fake Out as any damaging move.
- Flag 5 makes no draw for Fake Out, as for any damaging move with a damage estimate. `confirmed`: `battle_turns.py`'s
  fakeout21 cases, Fake Out beside Tackle under flags 0x21, five turns: 35 of 35 turns the same; with flag 5's draw
  for it, 0 of 7.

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

Flag 2 adds to it by the stages: at the target's evasion above +4 (stage 10) or the AI's own accuracy below -4, +1 and
then a draw, below 100 nothing, else +1 more; at evasion above +2 or accuracy below -2, the draw alone; otherwise
nothing. `confirmed`: `battle_turns.py`'s swift-even, -near, -far and -blind cases, the trainer's Swift beside Tackle
under flags 0x07, at the player's evasion stage 6, 9 and 11 and at the trainer's Pokémon's accuracy 1: 32 cases with
the older swift ones, 232 of 232 turns the same; without flag 2's terms, 160 of 184. The explainer read it first.

**Not measured, refused by the engine:** the trainer's AI with effect 17 under flags 3, 4, 6 and from 8; a semi-invulnerable
target. Swift in a double battle aims at both foes (battle-doubles.md, Double battles: spread moves).

## Vital Throw

**Effect 78** (Vital Throw; accuracy 0, priority -1 in the move data) is a hit with no accuracy draw, as
Swift: the critical-hit and random-factor draws, then the after-move draws, and it moves after the other
battler as its priority says. `confirmed`: `battle_turns.py`'s vital cases, Vital Throw beside Tackle for the
trainer's lead, forced or chosen by its AI under flags 0x01 and 0x03, both sides at 200 HP: 12 cases, 60 of 60
turns the same, 42 Vital Throws, every one a hit. With the accuracy draw of other moves, 2 of 14 turns the
same. The AI scores it as a damaging move, measured under flags 0 and 1.

**Not measured:** a double battle, where the engine plays it as Swift's single target; flags 5 and 7, which it
plays as for Swift; flags 2 and 3, which it refuses.

## Poison Fang

**Effect 202** (Poison Fang 305, chance 30) is the poison chance with a bad poison: after a hit, one draw
below the chance mod 100 sets status bit 0x80 with the counter at 0, as Toxic, on a standing target with no
status and not of type Poison or Steel. `confirmed`: `battle_turns.py`'s pfang cases, the player's Poison Fang
against the wild Starly and the trainer's beside Tackle, both sides at 999 HP: 15 cases, 112 of 112 turns the
same, 11 bad poisonings, 7 of them to a faint at the turn's end.

**Not measured, refused by the engine:** Synchronize on the target; Serene Grace on the user. A double battle
plays it as the poison chance.

## Struggle

**Move 165**, used by a battler with no move that has PP: the player's whatever it chose (FIGHT gives no move
menu), the wild Pokémon's with no pick draw, and the trainer's with no AI at all: no setup draws, no script,
no pick. It is a hit with no accuracy draw and no type, so no type factor and no same-type bonus: the
critical-hit and random-factor draws, the damage, then its user loses a quarter of its maximum HP, at least 1,
which may knock it out after the target; no PP is spent. `confirmed`: `battle_turns.py`'s struggle cases, the
player's, the wild Starly's and the trainer's battler with no PP, 200 HP each: 17 cases, 68 of 68 turns the
same, the struggler fainting from the cost in each. With the cost a quarter of the damage, 0 of 17; with
Normal type, 44 of 50; with an accuracy draw, 0 of 17; with the trainer's AI drawing as for a move, the
generator 5 draws ahead on every first turn.

**A trainer's slot with no PP** beside one with PP is passed over: its script does not run and it cannot be
picked. `confirmed`: the barred cases, the trainer's first slot at 0 PP beside its second at 30, under flags
0x01 and 0x07: 12 cases, 60 of 60 turns the same; scored as a usable slot, 14 of 26, 12 refused. The struggle
and barred cases find the first mover by the first HP to fall when a side has no PP, as Struggle spends none.

**Not measured, refused by the engine:** Struggle in a double battle and under Encore. `likely` from the
explainer's reading: a semi-invulnerable target still dodges it, Protect stops it with no cost, and Encore,
Disable, Mimic and Sketch refuse it.

## U-turn

**Effect 228** (U-turn 369) hits as a plain damaging move: accuracy, critical hit and random factor, and no
chance draw. Then, if it hit, its user still stands and a member of its side can fight, the user goes back and
another comes in, with no draw and no pass of its own; the move's end follows. A trainer's comes in by the
pick after a faint (battle.md, The trainer's next Pokémon), read with the U-turn's user in its battler slot;
the player's is picked on the party screen, as after Baton Pass, with no draw. Play asks for it as the move is
chosen, as for Baton Pass; the game asks after the hit. With no member to send, the move is a plain hit. The
trainer's AI under flags 0x01 and 0x03 scores it as plain damage. `confirmed`: `battle_turns.py`'s uturn
cases, the player's and the wild Starly's U-turn with no member to send, and the trainer's beside Tackle with
Rattata (Tackle) behind it, or Rattata and a copy with U-turn, under flags 0x01 and 0x03, against the player's
Growl: 26 cases, 156 of 156 turns the same, with 36 switches; and the uturn-mine cases, the player's U-turn to
a Chimchar with Tackle against the trainer's lead at 200 HP under flags 0 and 0x03: 12 cases, 60 of 60. With
the first member always sent, 117 of 124; with a pass for the newcomer, 78 of 92.

In a double battle the first foe's U-turn sends it back for the member its trainer picks as after Baton Pass in a
double battle: one draw for the player battler it weighs the members against (Baton Pass). `confirmed`:
`battle_doubles.py`'s forest-uturn cases, Eterna Forest's foe 1 (trainer 201, three Pokémon) with U-turn alone or
beside Tackle against the player's Tackle, four turns: 8 cases, 32 of 32 turns the same, with 7 switches. With no
switch in a double battle, 24 of 32.

**Not measured, refused by the engine:** a U-turn that knocks its target out with a member to send (the explainer reads
both the replacement and the switch as coming, in an order not traced); U-turn onto Stealth Rock, in a double battle by
a battler but the first foe, flag 2's block in a double battle, and flag 2 beside Psywave or Magnitude, or with a
reserve's Gyro Ball (their estimates draw or read speeds not compared). In the cases, a trainer's Pokémon that comes
back keeps the HP of its party entry: a case's edit to the battler's HP is not kept when it goes back.

**Flag 2** (`~/pt-explainer/out/ai-uturn-1b37.txt`, block 0x1B37), in order:
1. At a target the move hurts half or less: -1, and nothing more.
2. With no member of the AI's side able to come in: nothing more.
3. When a move of the target's (any of its four, a status move too) is super effective on the AI's battler by type:
   one draw, -2 at a low byte of 64 or more.
4. Unless a member able to come in has a best estimate at the target above the battler's own (each its strongest
   damaging move, estimated as in the AI's damage estimate): one draw, and at 64 or more -2 and nothing more.
5. The target's HP above 70%: a draw for +1 at 64 or more, then one for +1 at 128 or more. Above 30%: one draw for +1
   at 128 or more. At 30% or less: a draw at 128 or more leads to a second, +1 at 128 or more.
6. The order test of [Payback](#payback): the AI first, or the tie's draw even, +1; else one draw for +1 at 128 or
   more.

`confirmed` by `battle_turns.py`'s uturn2 cases, the trainer's Chimchar with U-turn beside Tackle under flags 0x07
against the Turtwig (whose Withdraw is Water, super effective on the Chimchar), at 200 HP and at 50, with a Chimchar
behind it: the lead's partner from the case alone, one with Tackle, and one with Flamethrower, stronger than the lead's
U-turn: 35 cases, 102 of 102 turns the same. Without the block, 0 of 32 turns the same; with no member ever stronger,
1 of 13 of the Flamethrower cases.

## Ingrain

**Effect 181** (Ingrain 275) roots its user: no draw, a pass for its message, then the move's end, and the
move-effect word's bit 0x0400 set. Used again while rooted, it fails with its PP spent and no pass for the
message. At each turn's end a rooted battler below its maximum HP regains a sixteenth of it, at least 1, with
no draw, after Aqua Ring's heal. The trainer's AI under flags 0x01 and 0x03 scores it as Aqua Ring: a
fail-when test on the roots. `confirmed`: `battle_turns.py`'s ingrain cases, the player's Ingrain at 100 of
200 HP against the wild Starly's Tackle and Growl, the wild Starly's beside Tackle, and the trainer's beside
Tackle under flags 0x01 and 0x03, six turns each: 24 cases, 144 of 144 turns the same. With an eighth healed,
7 of 31; with the AI blind to the roots, 111 of 120. In format 3, which records the move-effect word, 138 of 138
turns the same with bit 0x0400 set from the first use (battle.md, The engine's turn: Record formats).

**Not measured, refused by the engine:** running or switching while rooted (the explainer reads both as
refused by the menu); Magnet Rise while rooted; Heal Block; the order beside Aqua Ring, Leech Seed and the
held items when more than one acts in a turn; the AI's flags past 0, 1, 2, 3 and 7. Roar and Whirlwind at a rooted
target fail with no draw, as at Suction Cups (Roar and Whirlwind).

Flag 2 has no term for it (`~/pt-explainer/out/effects-186-263-273-181-228.txt`). `confirmed`: `battle_turns.py`'s
r210 cases with Ingrain beside Tackle under flags 0x07, four turns: with the Double Hit cases, 13 cases, 52 of 52
turns the same.

## Bounce

**Effect 263** (Bounce 340) takes two turns. On the first its user goes up, with no draw and two passes,
spends the PP, and holds the condition word's lock 0x1000 (the bit Bide's lock uses), which takes its next
choice from it. On the second it comes down with no PP spent, the lock gone, and strikes as a move with a
chance to paralyse: accuracy, critical hit, random factor, then the chance's draw (30); a miss passes once
more. While it is up, a foe's move misses after its accuracy draw, except Gust and Twister, which strike it at
double power. `confirmed`: `battle_turns.py`'s bounce cases, the player's Bounce against the wild Starly's
Tackle and against its Gust and Twister, the Starly's beside Tackle, and the trainer's beside Tackle under
flags 0x01 and 0x03: 35 cases, 232 of 232 turns the same. With no accuracy draw at a battler up, 59 of 82;
with Gust not doubled, 184 of 190; with PP spent as it comes down, 34 of 63. With one pass on the way up, the
generator was 2 draws behind; with no extra pass for a miss coming down, 2 behind.

**Where it is up** the engine reads from the lock with Bounce as the locked move, and it keeps the move-effect
word's bit 0x40 set between the turns as Dig keeps 0x80 (the explainer's reading; format 2's bounce records do
not hold the word, so 0x40 is `likely`, and Dig's 0x80 `confirmed` below). The trainer's AI under flags 0x01
and 0x03 scores it as a damaging move, and is not asked while the lock holds. Power Herb, which the explainer
reads as striking on the first turn, is a held item the engine does not play, so a holder is refused.

In a double battle (battle-doubles.md, Bounce and Dig) the second turn strikes the target chosen on the first, a
stat-lowering move misses a battler up, and full paralysis brings it down.

**Not measured, refused by the engine:** another status move, or a move of another handler (multi-hit, Selfdestruct), at
a battler up; a battler up kept from coming down (asleep, flinched, confused); Gravity beside a battler up; the AI's
flag 2 rules holding a Power Herb, in sand or hail, and at equal speeds (Dig, The trainer's AI).

## Dig

**Effect 256** (Dig 91) is Bounce's two turns with the user underground in place of up: the same lock, passes
and PP, the move-effect word's bit 0x80 set from the first turn to the strike, and on the second turn a plain
hit (accuracy, critical hit, random factor). While it is underground a foe's move misses after its accuracy
draw, except Earthquake, which strikes it at double power, and Magnitude (refused, as a move of its own
handler). Its strike, and Bounce's, at a target its type cannot touch (Dig at a Flying type) makes its draws
and passes once more, as after a miss. `confirmed`: `battle_turns.py`'s dig cases, the player's Dig against
the wild Starly's Tackle and against its Earthquake, the Starly's beside Tackle against the player's Tackle,
and the trainer's beside Tackle under flags 0x01 and 0x03: 30 cases, 240 of 240 turns the same. With Tackle
reaching underground, 119 of 137; with Earthquake not doubled, 192 of 198; with no pass at the Flying target,
156 of 168.

**Not measured, refused by the engine:** as for Bounce, and a status move at a battler underground. The
explainer reads Future Sight, Doom Desire, Memento and Helping Hand reaching it too (`likely`).

### The trainer's AI

Flag 2 scores Dig and Bounce with one block (`~/pt-explainer/out/dig-256.txt`, 4), in this order:

- Holding a Power Herb, +2 and nothing more (refused: the engine plays no held items in a turn).
- At a target seen using Protect (battle.md, The AI's seen moves), -1 and nothing more.
- When the move hurts the target half or less (or not at all), +1 and nothing more.
- At a target badly poisoned, cursed or seeded: a draw, +1 at 80 or more.
- Otherwise, in no weather, rain or sun: nothing when the target moves first or its last move was Lock-On; else the
  same draw. In sand or hail the AI's own type decides first (refused: the list of types is not read).

`confirmed` by `battle_turns.py`'s charge cases, Dig or Bounce beside Tackle under flags 0x07, four turns: the trainer's
Pokémon slower or faster, the player using Protect, of a type that resists the move, or badly poisoned: 156 of 156
turns played the same (47 cases); without the block, 49 of 89. At equal speeds the game's turns differ from every
reading of the order test (Payback), from the first turn, so the engine refuses flag 2's Dig and Bounce there.

## Brine

**Effect 221** (Brine 362) is a plain hit (accuracy, critical hit, random factor) whose power doubles, 65 to
130 before every other factor, at a target whose HP is at most half its maximum, the half rounded down: 100 of
200 and 100 of 201 double, 101 of either does not. `confirmed`: `battle_turns.py`'s brine cases, the player's
Brine at the wild Starly at 99, 100, 101 and 200 of 200 and 100 and 101 of 201: 18 cases, 102 of 102 turns the
same. Doubling only below half, 84 of 90; with the half rounded up, 93 of 96; never doubling, 63 of 78.

**The trainer's AI** scores it as a damaging move under flags 0 and 1, its estimate at power 65 whatever the
target's HP. Flag 2 gives -1 at a target it hurts at half or less (immune or resisting); else, at a target at
50% of its HP or less (`hpPercent`), +1 and a draw at 128 for another +1. `confirmed`: the brine-ai and
brine-x cases, the trainer's Brine beside Tackle under flags 0x01, 0x03, 0x04 and 0x07 at a Normal player at
100, 101, 102 and 200 of 200 and a Water player: 50 cases, 200 of 200 turns the same. With no draw, 74 of 97;
with the test below 50%, 96 of 111; with no +1, 132 of 140; with no -1, 146 of 149.

## Perish Song

**Effect 114** (Perish Song 195, accuracy 0) has no draw of its own. Every standing battler, the user too, gets the
mark 0x20 in its move-effect word and a count of 3 (battler +0x88 bits 13-14), unless it has a count already or
Soundproof; when none gets one, the move fails. Then the pass when it takes and one at the end, as Yawn. At each
turn's end, in the turn's order, a battler with a count above 0 loses 1, with no draw; one at 0 loses the mark and
faints, at the fourth turn's end from the use, its experience given as after a hit. Two at 0 together both faint,
one after the other: both marks go first, and the second faint comes some 700 to 800 frames after the first. With
the player's Pokémon down the experience step finds no living participant, so none is given. A switch ends the
count; Baton Pass hands on the mark and the count (`likely`; the explainer:
`~/pt-explainer/out/perish-song-114.txt`, `open-guesses-ranked.txt` A2). The AI: flag 0 gives -10 at a target with a
count, with no draw; no other flag reads it, so flag 5's status rule applies.

`confirmed` by `battle_turns.py`'s perish cases: the wild Starly's beside Tackle at the player's Tackle, and with
the player's Soundproof; the player's own at the Starly's Tackle; the trainer's beside Tackle under flags 0x01 and
0x05: 25 cases, 89 of 100 turns the same, and 11 refused: the fourth turns where both faint. The 2 lone faints, the
Starly's beside the player's Soundproof, end the battle with the experience given. Without the pass when it takes,
17 of 42; without flag 0's -10, 77 of 83. Both faints, and no experience after them: the perish-trainer, perish-wild
and perish-two cases run with exec watches on the game's faint and experience steps (the explainer's
`~/pt-explainer/out/perish-faint-experience-O238.txt`): the faint step runs twice, for the faster battler and then
the other; the experience step runs once each, and for the first finds no living member to pay. The records are
taken between the two faints, so they show the second battler standing.

**Not measured:** both battlers at 0 together in a single battle (O238): which side wins, and what follows; refused.
The player's lone faint with a member left waits for it, as after a poison faint (battle.md, A faint at the turn's
end; `likely`, no case). A faint from the count with a member left on the trainer's side: the perish-reserve cases
show the trainer switching out first, which play refuses. The trainer AI's switch from Perish Song about to end
(battle.md, The enemy's switch; refused). As these come up in nearly every trainer battle with the move, pt_story
counts Perish Song as refused up front until they play. Perish Song in a double battle (refused); the user's Mold
Breaker beside Soundproof (refused); where among the turn's end steps the count falls (nothing draws or faints
there).

## Yawn

**Effect 187** (Yawn 281) makes no draw. It fails at a target with a status or already drowsy; else the
target's move-effect word takes the count 0x1000, with a pass, and a pass at the end. Each turn's end takes
0x800 off, after the losses (poison, Leech Seed, a hold) and before Future Sight's landing; at 0 a target with
no status falls asleep, one draw for 2 to 5 turns as any sleep. So it sleeps at the end of the turn after the
move. `confirmed`: `battle_turns.py`'s yawn cases, the player's Yawn alone and beside Tackle at the wild
Starly, the Starly's at the player, and the trainer's beside Tackle under flags 0x01, 0x03 and 0x07: 29 cases,
232 of 232 turns the same. Asleep a turn early, 18 of 47; with no draw for its length, 47 of 76. Its place:
the yawn-future cases, the player's Yawn at the wild Starly with Future Sight, where a sleep and a landing
meet at one end: 12 cases, 120 of 120 turns the same; with the sleep after the landing, 5 cases differ.

**The trainer's AI** under flag 0 gives -10 at a target with a status (with it not, 176 of 188), and in the
explainer's reading at Safeguard or Insomnia and Vital Spirit; flags 1 and 2 add nothing. Switching out clears
the count (the explainer's reading, `likely`).

**Not measured, refused by the engine:** Yawn at Insomnia, Vital Spirit or Leaf Guard, under Safeguard or in
an uproar, and the AI's flags past 0, 1, 2 and 7; two battlers falling asleep at one turn's end; a drowsy
battler in Bounce or Dig.

## Psych Up

**Effect 143** (Psych Up 244) makes no draw and never fails: the user takes all eight of the target's stages,
and Focus Energy if the target has it (the user's own is kept), with a pass and one at the end. `confirmed`:
`battle_turns.py`'s psych cases, the player's Psych Up at the wild Starly with Swords Dance or Focus Energy
beside Tackle, and the trainer's beside Tackle at the player's Swords Dance under flags 0x01, 0x03, 0x04 and
0x07: 29 cases, 174 of 174 turns the same. With no stages taken, 80 of 103; with no Focus Energy, 152 of 157.

**The trainer's AI** under flag 0 gives -10 when none of its own stages (Attack to Evasion) is below neutral
and none of the target's is above (with it not, 150 of 154). Flag 2 reads Attack, Defence, Sp. Atk, Sp. Def
and Evasion: -2 with no target stage past +2 (with it not, 142 of 148); else +1 with one of its own first four
at neutral or lower (with it not, 146 of 156); else +2 with its own evasion at neutral or lower, else a draw
at 50 for -2 (these two `likely`, from the explainer: the cases never reach them). Flag 1 adds nothing. Flag 5
draws once at 100 for +2, as for any status move ([battle.md](battle.md), Flag 5): the psych5 cases, Psych Up beside
Tackle under flags 0x21 with all stages neutral and with the player at Attack +2, 21 of 21 turns the same; without
the draw, 0 of 7. Flags past 0, 1, 2, 5 and 7 are refused.

## Fling

**Effect 233** (Fling 374) with no held item fails after its accuracy draw, as Feint does, with a pass at the
end. `confirmed`: `battle_turns.py`'s fling cases, the player's Fling at the wild Starly, the Starly's beside
Tackle, and the trainer's beside Tackle under flags 0x01, 0x03, 0x04 and 0x07, none holding an item: 26 cases,
104 of 104 turns the same. With no draw (the explainer's guess), the generator was 1 draw behind at the first
Fling.

**The trainer's AI** under flag 0 gives -10 with nothing to throw (with it not, 78 of 86); flag 2 gives -2
(with it not, 91 of 95), or -1 at a target that resists Dark (`likely`, from the explainer; not reached by the
cases). Flags past 0, 1, 2 and 7 are refused.

**Not measured, refused by the engine:** Fling with a held item (the engine refuses held items it does not
play); the explainer reads its power from the item's fling power, an added effect by its fling effect, and the
item used up.

## Steel Wing

**Effect 138** (Steel Wing 211) is Metal Claw's (battle.md, Metal Claw) with Defence in place of Attack: a
hit, then a 10% chance's draw to raise the user's Defence one stage, the draw made at the limit too (the
explainer's reading). `confirmed`: `battle_turns.py`'s steelwing cases, the player's Steel Wing at the wild
Starly's Tackle, the Starly's beside Tackle, and the trainer's beside Tackle under flags 0x01, 0x03, 0x04 and
0x07: 28 cases, 152 of 152 turns the same; raising Attack in its place, 126 of 136. The AI scores it as Metal
Claw, under the same flags.

## Recycle

**Effect 184** (Recycle 278) makes no draw. It fails while the user holds an item or has used none up, with a
pass at the end; else the item it used up comes back, with a pass, and the record is cleared. The engine keeps
the record by battler in `BattleState::usedItem`, set when a berry is eaten (Held items). `confirmed` for the
failure: `battle_turns.py`'s recycle cases, the player's Recycle at the wild Starly, the Starly's beside
Tackle, and the trainer's beside Tackle under flags 0x01, 0x03, 0x04 and 0x07, none having used an item: 28
cases, 152 of 152 turns the same. Its success is the explainer's reading (`likely`): no case eats a berry
before it.

**The trainer's AI** under flag 0 gives -10 when its Pokémon has used nothing up, whatever it holds (with it
not, 118 of 126); flag 2 gives -2 (with it not, 135 of 139), except after items 150, 157 or 207 were used up,
where a draw at 50 gives +1 (`likely`). Flags past 0, 1, 2 and 7 are refused.

## Brick Break

**Effect 186** (Brick Break) is plain damage with the usual draws. Once its accuracy test passes at a standing
target, before the damage, the target side's Reflect and Light Screen both end, with no draw; so the screens
never lower its damage. A target of a type it cannot touch still loses them; a miss leaves them. `confirmed`:
`battle_turns.py`'s brick cases, the trainer's Brick Break against the player's Reflect, forced or chosen
under flags 0x01 and 0x07, at a Ghost player, at a player with evasion +6, and the player's against the
trainer's Reflect: 24 cases, 144 of 144 turns the same. With a pass at the break, the generator 2 draws ahead
at the break; with no break, 29 of 53; with a miss breaking them, 2 draws ahead after a miss; with a
Ghost keeping them, 2 draws behind. The explainer's reading had a miss break them and a Ghost keep them
(`guess`); the records show the reverse.

**The AI's flag 2** adds 1 to Brick Break at a target side with Reflect or Light Screen up, with no draw.
`confirmed`: the brick-strength cases, the trainer's Brick Break beside Strength under flags 0x07 against the
player's Reflect: 6 cases, 36 of 36 turns the same; without the term, 10 of 16. Flags 0x01 and 0x07 have no
other term for it. In a double battle with no screen up at the target's side it is plain damage: `confirmed` by
Barry's Heracross and Floatzel in the barry cases (battle-doubles.md, Multi battles): the turns with it replay
the same but for battler 0's friendship, which the engine does not raise at a level-up.
Not measured, refused: Brick Break at a screen in a double battle.

## Roost

**Effect 214** (Roost) makes no draw: its user heals half its maximum HP, at least 1, with a pass if it heals
and one at the end; at full HP it fails. After a heal its Flying type is gone for the rest of the turn: the
other type stands alone, and a battler of Flying alone has no type, so a Ghost move touches it. The trainer's
AI under flags 0x01 and 0x03 scores it as Recover's, lower at full HP. `confirmed`: `battle_turns.py`'s roost
cases, the player's Roost at 100 of 200 HP, Flying alone or Fire and Flying, before the wild Starly's
Earthquake and Lick, and the trainer's at 100 of 200 HP beside Tackle: 23 cases, 121 of 121 turns the same.
With Flying kept, 78 of 89; with Flying alone left Normal, 104 of 112; with a third healed, 4 of 27.

**When Flying comes back** is not measured apart: the engine gives it back as the step ends, or as the battler
is switched out. The explainer's reading has it cleared at the next turn's start (`guess`); nothing at a
turn's end in a single battle reads a type that Roost changes. Roost at full HP leaves Flying, so a recorded
Earthquake then does nothing (battle.md, A type it cannot touch): 138 of 138 turns the same. Not measured, refused:
Roost in a double battle, and the AI's flag 0x04 rules (`likely` from the explainer: draws at 70% HP and
above).

## Rest

**Effect 37** (Rest 156) makes no draw. At full HP it fails, with its PP spent. Otherwise every status bit but the
sleep counter is cleared (poison too), the counter is set to 3 and the HP to the maximum, with a pass for the heal and
one at the end. The counter counts down as any sleep's (battle.md, Sleep): asleep on two tries, awake and moving on
the third. `confirmed`: `battle_turns.py`'s rest cases, the player's Rest at 100 of 200 HP, then again once awake,
against the wild Starly's Tackle and Growl; the same poisoned; at full HP; the wild Starly's Rest below its maximum
beside Tackle; the trainer's beside Tackle under flags 0x01 and 0x03: 36 cases, 288 of 288 turns the same, in format
3. With no pass for the heal, 16 of 52; with a counter of 2, 16 of 52; with the poison kept, 240 of 246.

The AI under flags 0 and 1 has no test of its own for Rest (the explainer reads none, `likely`). The explainer reads
its failures, in order, as Insomnia or Vital Spirit, already asleep, an uproar unless the user has Soundproof, and full
HP (`likely`); the engine refuses the first three, not measured.

Flag 2 (`~/pt-explainer/out/rest-37.txt`, block 0x108D) reads the order test of [Payback](#payback) with operand 1
(the target first; at equal speeds a draw, read as the AI first), then the AI's own HP:
- the AI first: at full HP -8; above 50% -3; from 40% to 50% one draw, -3 and nothing more at 70 or more; below 40%
  the tail;
- the target first: above 70% -3; from 60% to 70% one draw, -3 and nothing more at 50 or more; below 60% the tail;
- the tail: when the target was seen using a move of effect 195 (Snatch), one draw that ends it below 50; then one
  draw, +3 at 10 or more.

`confirmed` by `battle_turns.py`'s rest2 cases, the trainer's Chimchar with Rest beside Tackle under flags 0x07, at
100%, 75%, 65%, 45%, 35% and 30% of its HP, faster and slower than the player: 36 cases, 108 of 108 turns the same,
Rest used on 19; with the two orders' bands swapped, 67 of 84. The Snatch draw is `likely`: no case saw one.

## Assurance

**Effect 231** (Assurance) is plain damage at power 50, doubled to 100 at a target that has lost HP this turn,
from any source; every other factor applies to the doubled power. In a single battle the target can lose HP
before Assurance only by its own action (recoil, a crash, Struggle, hurting itself), and cannot lose and
regain HP in one action, so the engine compares the target's HP with its HP as the turn's moves began.
`confirmed`: `battle_turns.py`'s assure cases, the player's Assurance slower and faster than the wild Starly's
Take Down and Tackle, and the trainer's beside Tackle under flags 0x01 and 0x03: 24 cases, 144 of 144 turns
the same. Never doubled, 111 of 117; always doubled, 10 of 34.

Flag 2 (`~/pt-explainer/out/effects-214-231.txt`): -1 at a target the move hits at half or less; else, when the
order test with 0 jumps (as Payback's), a draw at 128 that, below it, leads to a second at 128 for +1. With Rough
Skin on the AI's battler (or, `likely`, a held item of effect 211 or 212) only the second draw. `confirmed`:
`battle_turns.py`'s assure2 cases, Assurance beside Tackle under flags 0x07, slower, faster or at equal speeds, at
a plain player or a Fighting one, and with Rough Skin, three turns: 36 cases, 108 of 108 turns the same. With the
order test read the other way, 36 of 60; with no block, 60 of 76.

**Not measured, refused:** Assurance in a double battle, where a partner's hit and a heal after it make the HP
compare wrong; flag 2 with a held item; and the AI's flag 0x04 rules (`likely` from the explainer: lower at a
resisting target, then a draw).

## Stat drops by chance

**Effects 68-73** (Aurora Beam; Iron Tail; Bubble, Bubble Beam, Rock Tomb, Mud Shot; Mist Ball; Psychic, Acid, Shadow
Ball; Mud-Slap, Muddy Water, Octazooka) deal damage as plain damage. After a hit, one draw from 0x022538B3, the
paralysis chance's draw, even at chance 100: below the chance mod 100, with the target standing, its attack, defence,
speed, special attack, special defence or accuracy stage (68 to 73 in that order) falls by 1. At stage 0, or with Keen
Eye (51) against an accuracy drop, nothing changes and nothing shows. A move aimed at both foes (Bubble, Acid, Muddy
Water) makes the draw for each foe after its damage draws, in the speed order (battle-doubles.md, Double battles: spread
moves). The explainer reads Mist, Clear Body, White Smoke, Hyper Cutter (attack), Shield Dust and a substitute blocking
it silently, Serene Grace doubling the chance, and no AI flag naming these effects except flag 2 with effect 70 (Icy
Wind, Rock Tomb and Mud Shot), which draws when the target would move first.

`confirmed`: `battle_turns.py`'s drop cases, Rock Tomb (chance 100), Acid (10) and Iron Tail (30) for the player
against the wild Starly with Tackle in both slots, Mud-Slap (100) for the Starly beside Tackle, eight turns, to the
player's accuracy stage 0, and Mud-Slap and Rock Tomb for the trainer's Pokémon beside Tackle (flags 0x23), 300 HP:
32 cases, 204 of 204 turns the same, 81 drops. `battle_doubles.py`'s drop cases, Muddy Water (both foes, 30) and Rock
Tomb for the player battlers against the foes with Tackle and Growl or Leer, and Mud-Slap and Bubble (both foes, 10)
for the foes beside Tackle (flag 7): 12 cases, 60 of 60 turns the same, 38 drops, among them speed stages in a
double battle's turn order. The synthetic tests cover Keen Eye and a fallen target.

Flag 2's block for effect 70 (`~/pt-explainer/out/ai-flag2-part3.txt`): nothing at a target the move hurts half or
less, and nothing for a move other than Icy Wind, Rock Tomb and Mud Shot; for those three, with the target moving
first (the order test, operand 1, as Agility's) a draw for +2 at 70, else -3. `confirmed` by `battle_turns.py`'s slow2
cases, each of the three and Bubble beside Tackle under flags 0x07, by the order: 34 cases, 102 of 102 turns the
same; without the block, 48 of 66.

**Not measured, refused by the engine:** Serene Grace on the user, Shield Dust, Clear Body, White Smoke and Hyper
Cutter (attack) on the target.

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
the sound load. Flag 2 draws by the AI's HP and the class of the target's last move (command 94; Flag 2's raises);
flag 3 draws once on the first turn, which the engine refuses. The explainer's readings are `~/pt-explainer/out/effect-35.txt`, `effect-65.txt` and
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
flag 0 scores -8 at full HP after the sound load. Flag 2 gives -2 in rain, sand or hail, then scores as Recover's
(Recover; `~/pt-explainer/out/effect-132.txt`, `refusals-batch1.txt` 5).

`confirmed`: `battle_doubles.py`'s sun cases, Morning Sun and Synthesis for the player battlers against Tackle
and Growl or Leer, Moonlight and Morning Sun for Magnemite and Ralts, every battler at 150 of 300 HP, eight
turns: 12 cases, 96 of 96 turns the same, 43 heals, every foe choice the game's. Flag 2 by `battle_turns.py`'s
sun-ai cases, a trainer's Pokémon with Morning Sun and Tackle under flags 0x07 at 50%, 75% or 95%, slower than the
player, who uses Rain Dance, Sandstorm, Hail, Sunny Day or Tackle: 45 cases, 180 of 180 turns the same; without
the weather's -2, 150 of 161.

**Not measured:** Cloud Nine and Air Lock; the AI with these moves under flag 3, which the engine refuses.

## Feint

**Effect 223** (Feint 364, power 50, priority 2) deals damage only at a target that protected itself this turn (bit
0x04 of the target's word at ctx+0x1D4 + 0x40 x target), lifting the protection, and then is plain damage. At any
other target it fails: one draw at 0x0224F231, the accuracy draw, then the pass at the end. The AI scores it as plain damage:
two loads under flag 0, its estimate under flags 1 and 7 (`~/pt-explainer/out/effect-223.txt`).

`confirmed`: `battle_doubles.py`'s feint cases, Feint beside Tackle for the player battlers against Tackle and Growl or
Leer, and for Magnemite and Ralts, six turns at 300 HP: 12 cases, 72 of 72 turns the same, every foe choice the game's.

Feint at a protected target is measured with Protect (see Protect and Detect).

**The trainer's AI under flag 2** (`~/pt-explainer/out/ai-198-148-223.txt`), in order:
- unless the AI has seen the target use a move of Protect's effect, a draw: 64 or more ends the block;
- when the AI's own battler wears a stalling mark (as for Protect: bad poison, Curse, infatuation, Leech Seed, Yawn),
  a draw for +1 at 128;
- then by the target's Protect uses in a row, counted only when its last move was Protect, Detect or Endure: 0 or 2
  draw for +1 at 128; 1 draws for +1 at 192; 3 gives -2.
- At a target below full HP the game first reads the item the AI has recorded for it (Leftovers and Black Sludge
  take the draw at 128); the engine refuses a hurt target holding an item.

`confirmed` by `battle_turns.py`'s feint cases, Feint beside Tackle under flags 0x07, at a player using Tackle or
Protect, and with the trainer's Pokémon badly poisoned: 16 cases, 64 of 64 turns the same; without the block, 0 of
16. With the stalling draw ending the block, as the explainer first read it, 63 of 69 in five-turn cases.

Flag 5 makes no draw for Feint, which the AI estimates as a damaging move; for a status move, and for a damaging
move the AI estimates at 0 (Magnitude, Sucker Punch, Self-Destruct, Low Kick, Grass Knot), it makes its one draw,
+2 at 100 or more (`~/pt-explainer/out/ai-flag5-and-232.txt`). `confirmed` by `battle_turns.py`'s chant5 cases, Mud Sport, Feint,
Protect, Sandstorm or Magnitude beside Tackle under flags 0x21, Feint at a player using Tackle or Protect: 36 cases,
144 of 144 turns the same; without flag 5's draw, 48 of 54 for Mud Sport and Feint; with Magnitude taken as
estimated (no draw), 0 of its 6 cases. The same for Self-Destruct (its user at level 2, its copy sent in after),
Low Kick and Grass Knot: 18 cases, 72 of 72 turns the same.

**Not measured:** flag 3's draw for it (refused); the recorded item.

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

**The AI's flag 2** scores effect 43 by its effectiveness on the target: nothing when the target resists it or is
immune; when it is super effective, a chance draw for +1 (low byte 128 or more); when neutral, a first draw that must
pass at 128 before that one, so 1 or 2 draws. The explainer's reading (`~/pt-explainer/out/partner-pick-607.txt`).
`confirmed` by count and choice in the barry cases (battle-doubles.md, Multi battles: the partner's replacement):
Barry's Heracross, flags 0x07, with Night Slash against Glameow takes its two draws before flag 7's, and the turns
replay with them; without the term, the partner's choice and the foes' targets differ.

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
Flag 1 has no term. Flag 2 loads the target's ability again (a draw for a species with two; one with Levitate as one
of two is refused), then, with no test for Gravity already up:
- at a target that floats (Levitate, the Flying type or Magnet Rise's bit): one draw, +1 on 64 or more;
- at a grounded one, with the AI's own HP below 60% (floored percent): nothing, no draw;
- else a first draw; below 128 it leads to the same draw for +1, so +1 with 3/8 in one or two draws
(`~/pt-explainer/out/gravity-0x7-chlorophyll-cloudnine.txt`).

Flag 7 has a block of its own, reached for status moves by the move's number:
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

`confirmed` for flag 2: `battle_turns.py`'s grav7 cases, Veilstone's flags 0x7, the trainer's Pokémon with Gravity and
Tackle against a grounded player, one made Flying, and one as Bidoof (two abilities, so the load draws), at 100% and
50% of its HP: 36 cases, 216 of 216 turns the same, the AI's choices included. With no flag 2 term, 36 of 66; with no
load, 144 of 156; a grounded target taken as floating, 78 of 102; with no HP test, 144 of 156.

**Not measured:** the grounding and the barred moves (refused); flags 0 and 2 at a foe that may have Levitate; flag 7
beside a fainted slot or at a foe that may have Levitate.

## Surf

**Effect 257** (Surf 57, Water, special, power 95) hits every other battler, the user's partner too, and doubles its
power at a battler under water from Dive (`~/pt-explainer/out/story-batch4-league-225-227.txt`). Dive is not played,
so in a single battle it is plain damage, with its accuracy, critical hit and damage roll and no draw of its own. The
AI has no block for it under flags 0, 1 and 2. `confirmed` by `battle_turns.py`'s surf cases, the player's against the
wild Starly, and the trainer's beside Tackle under flags 0x07 at the Turtwig and at a Fire one: 15 cases, 49 of 49 turns
the same, the trainer's Surf used on 25 of 33.

**Not measured, refused by the engine:** Surf in a double battle (its hits on three battlers, and flag 7's terms).

## Earthquake

**Effect 147** (Earthquake 89, target field 0x08) hits every other battler in the speed order, the user's partner
too, with the double battle's 3/4 at each hit while at least 2 battlers other than the defender stand (see
Discharge). Its draws per target are the usual ones: accuracy, critical hit, random factor. It doubles its power at a
battler underground from Dig (the defender's +0x80 bit 0x80), which the engine never holds: that bit is refused as a
battler's state. Levitate's hold against Ground moves is played in a single battle (battle.md, A type it cannot
touch); in a double battle a Ground move beside a battler with Levitate is refused, as is one beside a Flying or
Levitate battler under Gravity (`~/pt-explainer/out/effect-147.txt`).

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

The AI: its estimate does not double; flags 0, 1 and 7 score it as any damaging move. Flag 2: -2 at a target asleep,
infatuated or confused, with no draw; otherwise a draw, +2 at 180 or more, else -2 (`~/pt-explainer/out/effect-185.txt`).

`confirmed`: `battle_doubles.py`'s revenge cases, Revenge beside Tackle and Tackle beside Avalanche for the player
battlers against Tackle and Growl or Leer, and for Magnemite and Ralts, six turns at 300 HP: 12 cases, 72 of 72 turns
the same. Without the doubling, 46 of them differ. Flag 2: `battle_turns.py`'s revenge cases, Revenge beside Tackle
under flags 0x07 at a player's Pokémon plain, asleep or confused, three turns: 21 cases, 63 of 63 turns the same;
without the block, 0 of 21; without its no-draw branch, 21 of 35. Flag 5 has no draw for it, as for any estimated
move: the revenge5 cases, the same under flags 0x21 and 0x27, 15 cases, 45 of 45 turns the same.

**Not measured:** flag 2 at an infatuated target (read, not run).

## Cosmic Power

**Effect 206** (Cosmic Power 322) raises the user's Defence and Sp. Def one stage each, with no draw, as Calm Mind
raises its two; it fails only when both are at +6 (`~/pt-explainer/out/refusals-psywave-healbell-cosmic-mist.txt`).
Flag 0 scores it as Calm Mind: -10 with the Defence at +6, else -8 with the Sp. Def at +6 (Simple: past +2). The
explainer's reading of -10 at either stage past +2 without Simple does not match the game: the cases at +3 play as
the general rule.

`confirmed`: `battle_turns.py`'s cosmic cases, the player's Cosmic Power against the wild Starly using Tackle with
its defences at +0 or +6, and the trainer's beside Tackle under flag 0 with its Defence and Sp. Def at +0, +3 or +6:
25 cases, 83 of 83 turns the same. With the Sp. Def not raised, 29 of 48.

Flag 2 scores it with the Sp. Def raise's block, as Calm Mind (`~/pt-explainer/out/flag2-stat.txt`, 0xD56).
`confirmed` by `battle_turns.py`'s cosmic2 cases, the trainer's beside Tackle under flags 0x07 at full HP, 60% and 30%,
its Sp. Def at +0 or +2: 21 cases, 63 of 63 turns the same; scored with the Defence raise's block, 42 of 53.

## Tri Attack

**Effect 36** (Tri Attack 161, Normal, special, power 80, chance 20) makes one draw before the accuracy draw, the
draw modulo 3 picking the chance it carries: 0 a burn, 1 a freeze, 2 paralysis. It is drawn even when the move then
misses. Then it plays as plain damage with that chance, as Ember, Ice Beam or ThunderShock would, at the move's 20%
(`~/pt-explainer/out/story-batch2-c.txt`, which reads the index as 3 to 5 in the game's table). The trainer's AI has
no block for it in flags 0 to 2 and scores it as plain damage.

`confirmed`: `battle_turns.py`'s tri cases, the player's Tri Attack against the wild Starly using Tackle, five turns,
and the trainer's beside Tackle under flags 0x07, four turns: 24 cases, 112 of 112 turns the same. With the chances
in the order paralysis, burn, freeze, 65 of 79; with no draw for the pick, 0 of 24.

**Not measured:** a frozen target's thaw by the burn chance (refused, as for Ember).

## Cross Poison

**Effect 209** (Cross Poison 440, Poison Tail 342) deals damage as plain damage with a critical hit one stage likelier,
as Slash, and then a chance to poison, as Poison Sting: the move's 10% draw, after the hit. The explainer reads it
in `~/pt-explainer/out/story-batch2-d.txt`. The trainer's AI scores it as plain damage under flags 0 and 1. Flag 2
(`~/pt-explainer/out/places-near-batch1.txt` §5, block 0x10E8) gives nothing at a target it is not very effective
on; at a target it is super effective on a draw at 128 for +1; at an even target a draw at 128, and only when it
passes a second draw at 128 for +1.

`confirmed`: `battle_turns.py`'s cross cases, the player's Cross Poison against the wild Starly using Tackle, four
turns, and the trainer's beside Tackle under flags 0x07 at a Grass, Normal or Rock player: 32 cases, 104 of 104
turns the same, 12 of them critical hits. With the critical stage not raised, 92 of 97; with a burn in place of the
poison, 77 of 88; without flag 2's block, 16 cases differ.

**Not measured:** Poison Tail itself (`likely` the same); the AI's term for a user that knows move 244 (`guess` from
the explainer); Synchronize at a target, refused as for the other chances.

## Rapid Spin

**Effect 129** (Rapid Spin 229, Normal, physical, power 20) deals damage as plain damage, with the same draws and none
of its own. After a hit, while the user stands, its bind ends (Wrap and the like, with the binder's hold), and so does
Leech Seed on it (`~/pt-explainer/out/story-batch6-tail.txt`). `confirmed` by `battle_turns.py`'s spin cases, the
player's Rapid Spin every turn against the wild Starly using Tackle, Wrap, or Leech Seed at a Normal player, six
turns: 12 cases, 72 of 72 turns the same; with nothing cleared, 36 of 44.

**Not measured, refused by the engine:** Rapid Spin with Stealth Rock or Toxic Spikes on the user's side (`guess`:
it clears them too). The trainer's AI scores it as plain damage; no case has a trainer use it.

## Mist

**Effect 46** (Mist 54, status, accuracy 0) puts Mist on the user's side for five turns: the turn of use and the
next four, counted down at each turn's end after Reflect and Light Screen and before Safeguard. It makes no draw and
fails while the side has it; switching and fainting keep it. While it is up, a stage drop by a foe on that side is
kept, before Clear Body and the other abilities are read: a stat move still lands, with its accuracy draw, and leaves
the stage; a drop by chance makes its draw and does nothing; Intimidate lowers nothing. A battler's own drops
(Superpower, Close Combat) are not blocked (`~/pt-explainer/out/mist-blocks.txt`).

The AI: flag 0 gives -8 when the AI's own side has Mist; flags 1 and 2 have no block. No flag reads the player's Mist
when scoring its drops.

`confirmed` by `battle_turns.py`'s mist cases: the trainer's Mist beside Tackle under flags 0x07 and 0x27, eight
turns, at a player using Tackle, Growl or Bubble, and the player's Mist at the wild Starly's Growl: 22 cases, 136 of
136 turns the same. With Mist failing the drop as a miss does, 86 of 93; without flag 0's -8, 64 of 77.

**Not measured:** Memento, Captivate and Tickle into Mist (the engine keeps them the same way, not run); a double
battle's ally; Defog.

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

The trainer's AI under flag 2, for Toxic and Leech Seed alike (block 0x1045, the explainer's reading,
`~/pt-explainer/out/ai-flag2-part2.txt`): when it knows a damaging move, at its own HP at half or less a draw, below
50 nothing, else -3, and at the target's HP at half or less another such draw; then, knowing a move of effect 14 or
Protect's, a draw, below 60 nothing, else +2. `confirmed` by `battle_turns.py`'s drain cases, the trainer's Toxic or
Leech Seed beside Tackle under flags 0x07 at its HP and the player's at 100% or 40%: 20 cases, 60 of 60 turns the same;
without flag 2's terms, 18 of 32.

**Not measured:** Safeguard, Leaf Guard, Magic Guard and Poison Heal (refused); flag 2 beside a move of effect 14 or
Protect (refused: Protect under flag 2 is refused, so the +2 draw is not seen).

## Sucker Punch

**Effect 248** (Sucker Punch 389, power 80, priority +1) is checked as it is used: it strikes only when its target
has chosen a move with power above 0 and has not used it yet this turn. Otherwise it fails after its accuracy draw,
with no critical or damage-roll draw, as Feint's failure does. When it works it is plain damage. The engine keeps
each battler's chosen move until the battler acts (`~/pt-explainer/out/effect-248-118.txt`).

The AI: its damage estimate of Sucker Punch is 0, so under flag 7 it is never the strongest move, and beside Tackle
the foe takes Tackle about 3 times in 4. Why the estimate is 0 is not known (`guess`: a list of effects the
estimate skips, as it skips the recharge moves too: see Recharge). Flag 1, as the estimate is never a knock-out: a draw
for -2 at 51, then at a four-times target a draw for +2 at 80. Flag 2: -1 at a target it hurts half or less, else a
draw for +1 at 64. Flag 5 draws for it as for a status move: the move counts as not estimated
(`~/pt-explainer/out/effect-248-118.txt`).

`confirmed`: `battle_doubles.py`'s sucker cases, Sucker Punch beside Tackle and Tackle beside Sucker Punch for the
player battlers against Tackle and Growl or Leer, and for Magnemite and Ralts, six turns at 300 HP: 12 cases, 72 of
72 turns the same. With the AI estimating it as plain damage, the foes take Sucker Punch where the game takes Tackle
on most turns.

Flags 1, 2 and 5: `battle_turns.py`'s sucker2 cases, Sucker Punch beside Tackle under flags 0x07 and 0x27, at a plain,
Dark and Ghost player: 18 cases, 54 of 54 turns the same; without flag 5's draw, 45 of 54.

**Not measured:** a target's chosen move with variable power; flag 1 at a four-times target (no case reaches it).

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
damage (`likely`, from the explainer). Flag 2: -1 at a target that resists it (half or less, or immune); else, with
the AI's own Truant, a draw, below 80 nothing, else +1; else, when the target moves first, -1 at 60% of the AI's HP
or more, and when the AI moves first, -1 above 40%. No other draw. `confirmed` by `battle_turns.py`'s beam cases, the
trainer's Hyper Beam beside Tackle under flags 0x07, at 80%, 50% and 30% of its HP and slower and faster than the
player: 29 cases, 87 of 87 turns the same; with the speed test the other way round, 66 of 75; without flag 2's terms,
54 of 68. This settles the AI's speed-order test (command 36 with 1): the target moving first. At equal speeds the
test draws once (0x022535C7, the turn order's tie routine) and never reads the target first, whatever the draw (the
explainer's reading, `~/pt-explainer/out/ai-cmd36-tie.txt`), so the AI takes its own side's branch. `confirmed` by
the beam cases at speed 100 against the player's 100: 18 cases, 43 turns the same and none different; the other 5
are refused, where the trainer uses Hyper Beam at the tie (below).

`confirmed`: `battle_doubles.py`'s recharge cases, Hyper Beam beside Tackle and Tackle beside Hyper Beam for the
player battlers against Tackle and Growl or Leer, and for Magnemite or Ralts beside the other with Tackle and Growl or
Leer, six turns at 300 HP: 12 cases, 72 of 72 turns the same, 22 of them with the mark set at the turn's end. With
the AI estimating it as plain damage, 36 of them differ. Two foes recharging together make no AI draw, which is the
harness's mark of a turn's start, so each foe case has one Hyper Beam user.

**Not measured:** a recharging battler asleep or frozen (refused); a recharge move chosen at a speed tie (refused: the
generator parts from the game's in the turn it is used or the next, in 4 of the beam cases at speed 100); flag 2 with
Truant (Truant's draw is the explainer's reading); flags 3, 4, 6 and from 8; a substitute; a switch or faint between
the hit and the recharge.

## Swagger

**Effect 118** (Swagger 207, accuracy 90) raises the target's Attack two stages (at most +6), then confuses it
for 2-5 turns. At +6 it only confuses; at a confused target it only raises; at +6 on a confused target it fails. Its
draws: accuracy, then the confusion length when it confuses, then one pass for the whole effect and the usual end
pass (`~/pt-explainer/out/effect-248-118.txt`).

The AI scores it as Confuse Ray (effect 49). Flag 0: -5 at a confused target; else it loads the target's ability
(battle.md, The AI's ability guess) and gives -10 when that is Own Tempo, and -10 under Safeguard. For a species with
two abilities the drawn one decides, not the true one. Flag 2, the explainer's reading (`~/pt-explainer/out/
ai-flag2-part1.txt`): for Swagger first a draw, below 128 nothing, else +1; then for both, at the target's HP at 70% or
less a draw, below 128 nothing, else -1, and -1 more at 50% or less and again at 30% or less. `confirmed` by
`battle_turns.py`'s confuse, swagger and tempo cases, the trainer's Confuse Ray or Swagger beside Tackle under flags
0x07 at the player's HP 100%, 60%, 40% and 20%, and Confuse Ray at a Slowpoke (Oblivious or Own Tempo) under flags
0x01 and 0x07: 55 cases, 157 of 161 turns the same and none different (the 4 refused confuse Own Tempo); without
flag 2's terms, 55 of 93; with the guess's draw the other way round, 22 of 34 of the tempo cases.

`confirmed`: `battle_doubles.py`'s swagger cases, Swagger beside Tackle and Tackle beside Swagger for the player
battlers against Tackle and Growl or Leer, and for Magnemite and Ralts, six turns at 300 HP: 12 cases, 72 of 72 turns
the same. With a pass for each part, 13 of them differ.

**Not measured:** Own Tempo, Safeguard and a substitute, which block the confusion or the whole move (`likely`, from
the explainer); flag 2 when the AI also knows Psych Up (refused); flags 3, 4, 6, 8 and from 9.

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

## Punishment

**Punishment** (386, effect 245) is a plain hit whose power is 60 and 20 more for each stage the target's stages are
raised above neutral in all (lowered ones count 0), at most 200 (`~/pt-explainer/out/story-batch3-victory-road.txt`).
The trainer's AI does not estimate it: its table power is 1, so the estimate is 0 and flag 1 never counts it as the
strongest. Flag 0 scores it with Super Fang's block (the immune test, then the target's ability loaded for Wonder
Guard). Flag 2: nothing at a target it is half effective at or less; else, by the target's raise sum, 7 or more gives
four draws at 128 for +4, +3, +2 and +1, 6 three (+3 to +1), 5 two, 3 or 4 one (+1), and 2 or less none
(`~/pt-explainer/out/punishment-ai-245.txt`). The engine refuses it at a type it cannot touch or Wonder Guard, and
under flags past 0, 1, 2 and 7. `confirmed`: the punish cases, the player's Punishment at a wild Pokémon raised by
0, 3 and 8 in all, and the trainer's beside Tackle under flags 0x07 at the player raised by 0, 2, 3, 5, 6 and 8: 75
of 75 turns the same; with 10 a stage and no flag 2 draws, 22 of 40.

## Camouflage

**Camouflage** (293, effect 213) sets both the user's types to the type the battle's terrain gives, from a table of
13 bytes in the type table's overlay at +0x33980 (`kCamouflageOffset`): terrains 0-12 give Ground, Ground, Grass,
Grass, Rock, Rock, Ice, Water, Ice, Normal, Ground, Flying, Normal, and a terrain past 12 takes 12's. It fails for
Multitype, or when the user has that type already. On success the user's move-effect word gains 0x10000000
(`kTypeChanged`), which nothing the engine plays reads; what reads it is not known. No draws but one more pass on
success. The terrain is the word at battle +0x2400 (`~/pt-explainer/out/story-batch6-tail.txt`,
`~/pt-explainer/out/met-terrain-seen.txt`). That it is the number a caught Pokémon's entry keeps
([saves.md](saves.md)), which a wild battle carries in, is `likely` from the reading. A trainer battle's terrain is not
kept, and Camouflage there is refused. `confirmed`: `battle_turns.py`'s camo cases, the player's Camouflage with the
battle's terrain word written 0-13 and 24, and at terrain 0 when the player is Ground already: 90 of 90 turns the same,
the types and the bit among them; with terrain 0's type at every terrain, 21 of 44.

## Wish

**Wish** (273, effect 179) sets a count of 2 in the user's place, with no draw; it fails while the place has one.
A pass when it takes and one at the end, as Safeguard. At each turn's end, before the weather's step, the count goes
down by 1; at 0 the battler in that place now heals half its own maximum HP, at least 1, if it stands, with no draw:
the heal comes at the end of the turn after the one it was used in (`~/pt-explainer/out/route221-251-45-179-wish.txt`,
the field phase's step 6, after the side counts and before the weathers). No AI flag 0, 1 or 2 has a block for it; flag
0 loads the target's ability once, as a status move does. `confirmed`: `battle_turns.py`'s wish cases, the player's
Wish every turn at a wild Pokemon from 60 and 200 of 200 HP, and a trainer's Pokemon with Wish and Tackle at 60 of 200
HP under flags 0x01 and 0x07: 14 cases, 84 of 84 turns the same; with a quarter's heal, 36 of 47. Not measured: a
switch before the heal (the heal goes to the newcomer).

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

Flag 5 takes it as a status move too, with its one draw (+2 at a low byte of 100 or more; battle.md, Flag 5).
`confirmed` by `battle_turns.py`'s blk450-flail cases, the trainer's Chimchar with Flail beside Tackle under flags
0x21, at full HP and at a quarter: 12 cases, 48 of 48 turns the same, Flail used on 41.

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
protected battler (refused); flag 1's draw for Detect at a target 4 times weak to it (refused).

### The trainer's AI

Flag 2 (Expert) scores Protect and Detect (effect 111) in this order (the explainer's reading,
`~/pt-explainer/out/ai-flag2-part3.txt` item 13; flag 6 has a rule of its own, not played):

- The chain: when the AI's battler last used Protect, Detect or Endure, its uses in a row; else 0. Above 1, -2 and
  nothing more.
- When the AI's own battler is badly poisoned, cursed, infatuated, seeded or drowsy, or has bit 0x20 of its move-effect
  word: -2 unless its move-effect word has a bit of 0x18, and nothing more.
- Then +2 when the target has one of those marks or the AI's word has a bit of 0x18; else a draw, +2 when it is
  below 85 (the opposite sense to the other draws).
- Then a draw for -1 at 128; then with a chain of 1, -1 and a draw for another -1 at 128.

Before all of these, with the target seen using Feint or Shadow Force (battle.md, The AI's seen moves), a draw for -2
at 128; and a target seen using a move of effect 32 or 156 (Recover, Defense Curl) counts as the AI's own stalling
mark.

`confirmed` by `battle_turns.py`'s protect cases: Protect beside Tackle under flags 0x07 for four turns, plain or
with either side badly poisoned, and with the player using Feint, Recover or Defense Curl: 55 cases, 220 of 220 turns
the same; without the block, 6 of 41. The engine refuses flag 2's Protect in a double battle (the block reads a battle
word, +0x2C, the explainer did not place).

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

Flag 2 (`~/pt-explainer/out/effect-109.txt`, no draws for a Ghost):
- a Ghost: -1 at its own HP of 80% or less, else nothing;
- another, at Defense +4 or more: nothing; else, when it knows Gyro Ball (360) or Trick Room (433), a draw at 32
  for +1 (`likely`: no case holds either, as the AI refuses Gyro Ball at a speed of 0); then a draw at 128 for +1;
  at Defense +2 or more, stop; else a draw at 128 for +1; above +0, stop; else a draw at 128 for +1.

`confirmed` for flag 2: `battle_turns.py`'s curse2 cases, Curse beside Tackle under flags 0x07, a Normal user at
Defense +0, +2 or +4, or a Ghost at 100% or 60% of its HP, three turns: 20 cases, 60 of 60 turns the same; with the
block not read, 33 of 46.

**Not measured:** a stage at its limit; Curse knocking out its user or a cursed battler (refused); a cursed battler
switching out or Baton Pass; the AI's -10 at a target already cursed (`likely`: no record's choice turned on it),
Simple and Magic Guard (refused), and flag 3.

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

Flag 2 has no block for it (`~/pt-explainer/out/effect-100.txt`). `confirmed`: `battle_turns.py`'s spite2 cases,
Spite beside Tackle under flags 0x07, four turns: 7 cases, 28 of 28 turns the same.

**Not measured:** the last move after an action that ran no move; a single battle, which plays it the same way
(`likely`); the AI under flag 3 and past flags 0, 1, 2 and 7 (refused).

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
Taunt as a status move: the sound load under flag 0, nothing under flags 1, 2 and 7 (`~/pt-explainer/out/effect-175.txt`).

`confirmed`: `battle_doubles.py`'s taunt cases, Taunt beside Tackle and Tackle beside Taunt for the player battlers
against Tackle and Growl or Leer, and for Magnemite and Ralts against Tackle beside Growl, eight turns at 300 HP: 12
cases, 96 of 96 turns the same. With the count always 3, 10 of them differ; with no countdown, 9; with the AI scoring
barred slots as usable, 8 (and 5 refused); with no bar as the move comes, 1. Flag 2's lack of a block by
`battle_turns.py`'s taunt2 cases, a trainer's Pokémon with Taunt and Tackle under flags 0x07 against Tackle: 8 cases,
32 of 32 turns the same. Flag 5 has none either (`~/pt-explainer/out/effect-175.txt`): the taunt5 cases, the same
under flags 0x21, 8 cases, 32 of 32 turns the same.

**Not measured:** a taunted battler with every move barred (Struggle, not played; refused); a taunted wild Pokémon's
choice (refused); the count after a switch; the AI under flags past 0, 1, 2 and 7 (refused).

## Torment

Torment (259, effect 165), at the chosen foe. After the accuracy draw it fails at a target already tormented; else
it sets the target's bit 0x80000000 in the condition word (+0x70), with no draw of its own; a pass when it takes and
one at the end, as Taunt. A tormented battler cannot choose the move it used last (`BattleState::used`); a switch ends
the mark, and Baton Pass does not hand it on (the bit is not in the passed condition word). The AI: flag 0 gives -10
at a target already tormented, with no draw; no other flag reads it, so flag 5's status rule applies; flag 7 at its own
partner gives -30 (the explainer: `~/pt-explainer/out/torment-partner-guess.txt`, story-batch2-c, `likely`). The
AI scores the barred move as any, with its draws, and leaves it out after, as for Disable. Flag 0's ability guess
loads the target's ability once for Torment, at the Soundproof test, as for a status move with no block of its own.
In a double battle nothing changes but the target: each foe's mark is its own, and the AI scores Torment at each
foe apart (`~/pt-explainer/out/torment-doubles.txt`).

`confirmed` by `battle_turns.py`'s torment cases: the player's Torment at the trainer's Tackle and Growl under flags
0x01 and 0x07, and at the wild Starly's Tackle: 15 cases, 63 of 63 turns the same, the trainer kept each turn from the
move it used last. Without the pass when it takes, 0 of 15; with the trainer free to choose its last move, 23 of 35.
In a double battle, `battle_doubles.py`'s torment-player cases (the player battlers' Torment at Magnemite and Ralts,
each with Tackle beside Growl or Leer) and multi-torment cases (the partner's Torment beside Tackle, under its own AI,
at two foes with two abilities): 12 cases, 96 of 96 turns the same. With the barred move left out before scoring,
68 of 96; without the guess's load for Torment, the partner's choice is refused.

**Not measured:** flag 0's -10: without it the cases give 96 of 96 too. A foe's Torment at the player in a double
battle: the recorder's A keeps picking the barred move. A tormented wild Pokémon's choice (refused); a tormented
battler with no other move (Struggle, refused as it chooses).

## Charge

**Effect 174** (Charge 268, Electric, status, at the user) makes no draw and never fails. It sets bit 0x200 of the
user's move-effect word (+0x80) and a count of 2 (`guess` from the code: bits 6-7 of the word +0x88; the engine keeps
it in `BattleState::charged`), again at each use, then raises the user's sp. def by 1 with a pass, with no pass at
stage 12. The pass at the end comes either way. While the bit is set, the user's Electric moves have double power
(cut to 16 bits), before Mud Sport's and Water Sport's halving. At each turn's end a standing battler's count goes
down by 1, and at 0 the bit goes, so the boost lasts the rest of the turn of the use and all of the next one. A
switch clears both, Baton Pass too (`likely`, from the explainer: `~/pt-explainer/out/effect-174.txt`).

The AI scores Charge as a status move: the sound load under flag 0, flag 1's draw at a target 4 times weak to
Electric (refused), and flag 7's Electric block (battle-doubles.md, Lightning Rod). Its damage estimate for a charged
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

## Pain Split

**Effect 91** (Pain Split 220, status, accuracy 0, at one chosen battler) makes no draw. Unless a protection stops
it, the user and the target each get the average of their HP, rounded down, with a pass; then a pass either way
(`~/pt-explainer/out/refusals-embargo-painsplit-snore.txt`; the explainer's reading has an accuracy draw, which the
records rule out). The AI's flag 2 has Endeavor's shape with its own lines: -1 at a target below 80%; else by its
own HP, -1 above 60% when the target moves first, above 40% when not, +1 at or below. Flags 0, 1 and 7 have nothing
for it.

`confirmed`: `battle_turns.py`'s painsplit cases, Pain Split beside Tackle under flags 0x07 by the order, the player
at 100% or 70%, the trainer's Pokémon at 100%, 50% or 35%, and the wild Starly's at 30% against Tackle: 39 cases,
129 of 129 turns the same. With an accuracy draw, 2 draws apart; with one pass, 2 draws short; with flag 2's block
not read, 56 of 87; with the order lines swapped, 111 of 117; with the target's HP kept, 78 of 92.

**Not measured, refused by the engine:** Pain Split in a double battle or at a substitute; flag 3.

## Super Fang

**Super Fang** (162, effect 40) takes half the target's HP, rounded down, at least 1, as the fixed-damage moves do:
one accuracy draw, no critical-hit or damage draws, and a pass after a hit
(`~/pt-explainer/out/draws-208-215-sunyshore-tower.txt`). Flag 0 scores it with Bide's block, 0x450: the immune test,
then the target's ability loaded for Wonder Guard (`~/pt-explainer/out/ai-flag2-part1.txt`, point 3). The engine
refuses it at a type it cannot touch or at Wonder Guard, and under any flag past 0 and 2. `confirmed`:
`battle_turns.py`'s fang cases, the player's Super Fang at a wild Pokemon at 200, 51 and 1 HP, and a trainer's
Pokemon with Super Fang and Tackle under flags 0x01 against the player at 200 or 3 HP: 150 of 150 turns the same
(with the cases the prefix also picks); a third of the HP instead, 119 of 127.

Flag 2 (block 0x10C9, which Horn Drill's tail shares): −1 at a target at half its HP or less, and nothing else. Above
half, a target badly poisoned (status 0x80), cursed (+0x70 0x10000000), infatuated (+0x70 0xF0000) or with +0x80
0x20 gets a draw: 128 or more gives +1 (`~/pt-explainer/out/story-batch2-d.txt`, `likely`); the engine refuses that
branch. `confirmed`: the fang2 cases, Super Fang and Tackle under flags 0x05 against the player at 200 and at 100 of
200 HP: 28 of 28 turns the same; without the −1, 14 of 18.

## Eruption and Water Spout

**Eruption** (284) and **Water Spout** (323), effect 190: before the damage, command 136 sets the power to the move's
times the user's HP over its maximum, rounded down, at least 1. Then a plain hit: a critical-hit draw and the damage
draws. No draw of their own (`~/pt-explainer/out/frontier-moves-2.txt`, point 2). Flag 2's block, 0x1914, reads the
effectiveness, the order and the target's HP with no draw (`~/pt-explainer/out/frontier-refusals-batch3.txt`); the
engine refuses the trainer AI with either, since its estimate's power is not walked. `confirmed`: `battle_turns.py`'s
spout cases, the player's Water Spout at a wild Pokemon at 200, 120 and 3 of 200 HP: 7 cases, 25 of 25 turns the
same; at the move's full power, 11 of 16.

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

Flag 2 (`~/pt-explainer/out/effect-189.txt`), no draws past the order test: -1 at a target below 70% of its HP;
otherwise -1 when the AI's own HP is above a line, else +1. The line is 50% when the target moves first, 40% when
it does not (the order test as for Payback, operand 1). `confirmed` by `battle_turns.py`'s endeavor cases, Endeavor
beside Tackle under flags 0x07, by the order, the player at 100% or 60% and the trainer's Pokémon at 100%, 45% or
30%: 35 cases, 70 of 70 turns the same; without the block, 22 of 50.

**Not measured:** a Ghost target (refused in a double battle); Wonder Guard (refused).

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

In a single battle the encored trainer's Pokémon is not asked either. `confirmed` by `battle_turns.py`'s sg-encore
cases, Encore beside Tackle for the player against Tackle and Growl, and the trainer's under flag 0x01: 12 cases, every
turn the same; with the trainer's AI asked under Encore, 3 differ and 3 are refused.

**Not measured:** an Encore on a move with no PP left or a barred effect; a switch; flag 2's block (refused).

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

Flag 2 (`~/pt-explainer/out/effect-160-161-162.txt`): Spit Up at a count of 2 or more, a draw at 80 for +2, else
nothing; Stockpile has no block. `confirmed`: `battle_turns.py`'s spit2 cases, Stockpile, Spit Up and Tackle under
flags 0x07 and 0x05, six turns: 12 cases, 72 of 72 turns the same; with Spit Up's draw not made, 55 of 60. Swallow
goes to Recover's block (Recover), the count not read. `confirmed`: `battle_turns.py`'s swallow2 cases, Stockpile,
Swallow and Tackle under flags 0x07 at 100% or 50% of the trainer's Pokémon's HP, slower or faster, six turns: 11
cases, 66 of 66 turns the same; with Swallow not scored as Recover, 21 of 31.

**Not measured:** Swallow's heal at a count above 1 (`likely`: no record heals past it); Spit Up or Swallow at a Ghost;
Stockpile at +6; Baton Pass; Swallow under flag 2 at equal speeds (refused, as Recover).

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

A trainer's Pokémon has its species' friendship: the game sets none of its own (`likely`,
`~/pt-explainer/out/o232-o233-frustration-psywave.txt`), and the engine builds it so. Flag 2 has no block for effects 121
and 123, so it scores them as flag 0 does. `confirmed` by `battle_turns.py`'s blk450-frust cases, the trainer's Chimchar
with Frustration beside Tackle under flags 0x05 and 0x01, at full HP and at a quarter: 22 cases, every turn the same;
replayed with a friendship of 0 in place of the species' own, 14 of 23. The singles replay gives the foe its species'
friendship, which the records do not carry.

**Not measured:** a Wonder Guard target (refused); whether the battler's byte follows the party's mid-battle; Return
under flag 2 (refused).

## Thunder and Blizzard

**Effect 152** (Thunder 87, Electric, special, 120, accuracy 70, chance 30) is the paralysis chance's hit, and
**effect 260** (Blizzard 59, Ice, special, 120, accuracy 70, chance 10, at both foes) the freeze chance's: the same
draws in the same order (accuracy, critical hit, roll, then the chance). The accuracy draw is always made. Then
Thunder in rain and Blizzard in hail hit whatever it gave, unless Cloud Nine or Air Lock is out. In sun Thunder's
accuracy is 50 in place of 70, before the stages. Thunder reaches a target in the air from Fly or Bounce
(`likely`; the explainer: `~/pt-explainer/out/blizzard-thunder-weather.txt`).

`confirmed` by `battle_turns.py`'s blizz and thunder cases:
- Blizzard: the wild Starly's and the trainer's (flags 0x07) beside Tackle, the player using Hail or Tackle; and the
  player's at the Starly using Hail or Tackle. 35 cases, 175 of 175 turns the same.
- Thunder: the wild Starly's beside Tackle with the player using Rain Dance, Sunny Day or Tackle, and the
  trainer's under flags 0x07 in rain or none. 23 cases, 115 of 115 turns the same.
- Without the sure hit in weather, 149 of 157 and 96 of 103; without Thunder's 50 in sun, 109 of 111.

A knock-out by Blizzard is recorded 500 frames after it: at the usual 300, the experience was not yet given.

The AI (`likely`): Thunder has no term of its own; flags 0, 1 and 7 score both as hits. Flag 2 has a Blizzard
block: at a target that resists it or is immune, a draw at 50 for -3; else +1 in hail. The cases' choices were the
same without the +1, so it is not shown.

**Not measured:** Blizzard in a double battle (refused); Thunder at a target in the air (refused); either move
beside Cloud Nine or Air Lock; the resisted Blizzard's draw under flag 2.

## Thief and Covet

**Effect 105** (Thief 168, Covet 343) is a hit with no draw of its own: accuracy, critical hit and roll as for any
hit. Then the user takes its target's held item, but never on the foes' side in a story battle: the steal command
refuses a side-1 attacker unless the battle type has 0x04 or 0x80 (`likely`, from the explainer:
`~/pt-explainer/out/thief-covet-105.txt`). On the player's side it takes nothing when the user holds an item or the
target holds none, Mail, or the Griseous Orb, or has Sticky Hold or Multitype (the explainer's reading). The AI scores
it as a hit under flags 0, 1 and 7; flag 2 has a block of its own (a draw at 50 for +1, or -2), refused.

`confirmed` for the foes' side and the player's taking nothing: `battle_turns.py`'s thief cases, the wild Starly's
Covet beside Tackle and the trainer's Thief beside Tackle under flag 0x01, the player holding Soothe Bell (at battler
+0x78) or nothing, and the player's Thief at the Starly, holding Soothe Bell: 20 cases, 80 of 80 turns the same. The
singles record does not carry held items, so that nothing moved is the explainer's reading, not compared.

**Not measured:** the player's side at a target with an item, where it would take it (refused); flag 2 (refused);
the Frontier and link battles, where the foes' side steals.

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
does not play (refused); flag 2's block (refused).

In a single battle it plays the same. `confirmed` by `battle_turns.py`'s sg-copycat cases, Copycat beside Tackle for
the player against Tackle and Growl and for the trainer under flag 0x01: 12 cases, every turn the same.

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

The trainer's AI under flag 2 scores it as Toxic's (Toxic).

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

Flag 2 (`~/pt-explainer/out/effect-230.txt`): -1 when the move hurts the target half or less (or not at all);
otherwise nothing when the AI's battler moves first, or below 30% of its own HP; else a draw, +1 at 64 or more.

The order test (command 36) at equal speeds draws once (`~/pt-explainer/out/ai-cmd36-tie-2.txt`): asked whether the
AI moves first (operand 0, as here), an odd draw says no and an even one yes; asked whether the target moves first
(operand 1: Recharge, Agility, Dig), it says no whatever the draw.

`confirmed` by `battle_turns.py`'s payback cases, Payback beside Tackle under flags 0x07, the trainer's Pokémon slower,
faster or as fast, at HP 100% or 20%: 23 cases, 69 of 69 turns the same; without the block, 36 of 47; with the tie
read as the AI first, 57 of 61 (and as the target first, 61 of 65).

**Not measured:** a target that switched or used an item this turn (`guess`: it counts as having acted).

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

Flag 2 scores Tickle as a Defense drop (`~/pt-explainer/out/effect-205.txt`): with the AI's own HP below 70% or the
target's Defense at -3 or lower, a draw for -2 at 50; then -2 at a target at 70% of its HP or less. `confirmed` by
`battle_turns.py`'s tickle2 cases, Tickle beside Tackle under flags 0x07, the AI at 100% or 50%, the player's Defense
at +0 or -3 and its HP at 100% or 60%: 16 cases, 32 of 32 turns the same; scored as an Attack drop, 7 of 18.

**Not measured:** Clear Body, White Smoke and Hyper Cutter (refused); Mist; a substitute; flags 3 and 5 (refused).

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

Flag 2 (`~/pt-explainer/out/effect-86.txt`): nothing when the target moves first (the order test, operand 1);
otherwise, at a target whose last move has no power, or none, a draw for -1 at 100; at one whose last move has
power, +1. `confirmed` by `battle_turns.py`'s disable cases, Disable beside Tackle under flags 0x07, by the order,
at a player using Tackle or Growl: 23 cases, 45 of 45 turns the same; without the block, 11 of 26.

**Not measured:** a foe's Disable and flag 0's -8; a wild Pokémon's choice while disabled (refused); a switch.

## Worry Seed

**Effect 247** (Worry Seed 388, Grass, status, accuracy 100, at one chosen battler) makes the target's ability
Insomnia. After the accuracy draw it fails at Truant, Multitype or a target holding the Griseous Orb (item 112); a
target that already has Insomnia takes it again. A pass if it takes, and one at the end; no draw
(`~/pt-explainer/out/effect-247.txt`). The ability stays until the battler leaves (`guess`).

Flag 0, `likely` from the explainer (no record's choice turns on it): it loads the target's ability, and Truant,
Insomnia, Vital Spirit or Multitype give -10; so does a sleeping target not seen using Sleep Talk or Snore
(battle.md, The AI's seen moves).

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

Under flag 5 (flags 0x21) Helping Hand is a status move: flag 5's draw for it, as for any status move. In a single
battle it fails. `confirmed`: `battle_turns.py`'s hhand21 cases, Helping Hand beside Tackle for the trainer's
Pokémon, five turns: 35 of 35 turns the same; without flag 5's draw for it, 0 of 7.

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

Flag 2, by the harness's draws, not as the explainer read it: -3 at full HP; -8 when the AI's battler is faster
than the target; when it is slower, at 70% of its HP or more, a draw that gives -3 and ends at 30 or more; then
(below 70% at once) a draw that gives +2 at 20 or more. The explainer read a draw out of 100 before the last; the
records show none (guess: its skip, a target seen using an effect-195 move, held). `confirmed`: `battle_turns.py`'s
heal-ai cases, a trainer's Pokémon with Soft-Boiled and Tackle under flags 0x07, at full HP, at 85% and 50% faster
than the player, and at 50%, 65%, 75% and 95% slower: 38 cases, 152 of 152 turns the same. As the explainer read it
(-8 when slower, the HP test the other way, the draw out of 100), 6 of 44. The trace that settled it: the draws at
0x022201A9 per choice, one or two by the HP and the first draw. Refused, as not measured: equal speeds, and a target
that knows an effect-195 move.

**Not measured:** Heal Block.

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

## Heal Bell

**Effect 102** (Heal Bell 215, Normal, status, accuracy 0, at the user's side; Aromatherapy 312) has no test that it
fails and makes no draw of its own: the user's status word is cleared (Nightmare's bit with it), then each member of
its party off the field (`~/pt-explainer/out/moves-149-215-322-373-54.txt`). A Soundproof user, or partner, keeps its
status with a message. In a single battle it makes two passes, with a status to cure or none, as Refresh when it
cures. The AI has no flag 0 block for it; flag 2 gives -5 when neither the AI's battler nor its party has a status
(`likely`, not measured).

`confirmed`: `battle_turns.py`'s healbell cases, the wild Starly with Heal Bell beside Tackle, poisoned, badly
poisoned, burned, paralysed or well, against the player's Tackle: 14 cases, 56 of 56 turns the same. With one pass,
11 of 24; with the status kept, 19 of 29.

**Not measured:** the player's Heal Bell (refused: the battle does not hold the player's bench); a trainer's (its AI
is refused); a double battle; Soundproof; Nightmare (refused); a benched Soundproof member (`guess`: cured).

## Embargo

**Effect 232** (Embargo 373, Dark, status, accuracy 100, PP 15) makes the accuracy draw, then fails at a target
already under it (its count not 0), with Multitype, or behind a substitute; else sets the move-effect word's bit
0x04000000 and a count of 5 in the counter word's bits 19-21 (battler +0x8C), with no draw of its own. Each turn's
end takes 1 off the count; at 0 the bit goes, so it lasts the turn it is used and four more. While it lasts the
target's held items and the bag's items used on it do nothing (`~/pt-explainer/out/moves-149-215-322-373-54.txt`).
The engine refuses an item used on a battler under it, by the player or the trainer.

Flag 0: -10 at a target already under it (a known held item in a facility's battle gives -10 too; the engine refuses
held items). Flag 2: a draw for +1 at 128.

`confirmed`: `battle_turns.py`'s embargo cases in format 4, a trainer's Pokémon with Embargo and Tackle under flags
0x01 and 0x07, and the player's Embargo at a trainer's Tackle, eight turns so the count runs out and it is used again:
12 cases, 96 of 96 turns the same. Without flag 0's -10, 52 of 60; without flag 2's draw, 0 of 4.

**Not measured:** a substitute (refused); Multitype; Fling and held berries under it (refused as held items); the
bag's items on a battler under it (refused); a switch (`guess`: the count goes, as Magnet Rise's).

## Substitute

**Effect 79** (Substitute 164, Normal, status, accuracy 0) makes no draw and no accuracy draw. It fails with a
substitute already up (the condition word's bit 0x01000000), or with HP no more than the cost, a quarter of the maximum
(at least 1); else the user loses the cost, the bit is set, and the substitute has the cost as its HP (battler +0xA0)
(`~/pt-explainer/out/story-batch2-c.txt`). Two passes when it is made, one when it fails. A hit at a battler behind it
goes to the substitute: its HP falls by the damage, at most what it has, and at 0 the bit goes; the battler keeps its
HP, and no touch ability or after-hit effect follows. The engine keeps the substitute's HP in the battle state.

`confirmed`: `battle_turns.py`'s substitute cases, the wild Starly with Substitute beside Tackle at full HP, at 40 of
200 (no more than the cost) and at 24 of 24 so its substitute of 6 breaks, against the player's Tackle, and the
player's Substitute at a Starly with Tackle alone, six turns: 15 cases, 82 of 82 turns the same. With the hit on the
battler behind it, 33 of 44; with one pass when it is made, 25 of 36.

**Not measured, refused by the engine:** any move at a battler behind a substitute but a plain hit (status moves,
secondary chances, drains, recoil, multi-hit moves); Baton Pass passing it; Substitute in a hold; the trainer AI beside a
substitute (flag 0 gives -10 with one up or below 26% of HP, flag 2 draws by HP: `likely`); a sound move through it;
the hit that breaks it with a touch.

## Refresh

**Effect 193** (Refresh 287, status, at the user) fails unless the user is poisoned, badly poisoned, burned or
paralysed (status mask 0xD8); asleep or frozen it fails too. Else the whole status word is cleared, the Toxic counter
with it. No draw; a pass if it cures and one at the end. Flag 0 gives -10 with none of those statuses (`likely`: no
record's choice turns on it) (`~/pt-explainer/out/effects-41-32-119-193-225.txt`).

`confirmed`: `battle_doubles.py`'s refresh cases, the same shape as Dragon Rage's with the player battlers burned and
the foes poisoned: 72 of 72 turns the same. With a burn left, 66 of them are the same.

Flag 2 gives -1 at a target below half its HP, with no draw. `confirmed`: `battle_turns.py`'s refresh-ai cases, a
trainer's poisoned Pokémon with Refresh and Tackle under flags 0x07, the player at 40% and 75%: 10 cases, 35 of 35
turns the same; without the -1, 22 of 27.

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
The engine refuses Leaf Guard, Dry Skin, Solar Power and Flower Gift on any battler while sun is up: what each
does in it is not measured.

Chlorophyll (34) doubles its holder's speed in the turn order while sun is up; the trainer AI under flags 0 and
1 has no term for it with Sunny Day (`likely`, from the explainer: flag 0 skips to its sun test for Flower Gift,
Leaf Guard and Solar Power only). `confirmed`: `battle_turns.py`'s chloro cases, the player at speed 100 using
Sunny Day at a wild Starly with Chlorophyll at speed 60 or 40 or without it at 60, and a trainer's Pokémon
with Chlorophyll, Sunny Day and Tackle at speed 60 under flags 0 and 1: 30 cases, 150 of 150 turns the same,
the AI's choices included. With the speed not doubled, 54 of 58 wild turns and 24 of 40 trainer turns. Taken as
stopped by Cloud Nine and Air Lock, like the sun's other effects (`guess`). Refused, as not measured: flag 2's
speed compares beside Chlorophyll in sun, and Gyro Ball's recorded speeds are taken to include the doubling
(`guess`).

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
  it, neither the pass nor the turn's end (`confirmed` in a single battle, used by either side);
- in a trainer battle it fails unless the target's trainer has more members able to fight than places out: in
  a double both places count, so the move fails with one reserve and a fainted partner. Then the level test,
  and the member that comes in is drawn: r % party count, fainted members counted, drawn again until it lands
  on one able to fight that is not out. No one is asked. The newcomer comes in as on the trainer's own
  switch-out, then its ability pass and the pass at the end; in a single battle no sort (`confirmed` in a
  single battle at either side);
- the level test: no draw when the user's level is at least the target's; else one draw, passing when ((r &
  0xFF) x (the two levels' sum)) >> 8, plus 1, is greater than the target's level / 4 (`confirmed`).

A failure has the pass at the end only. The engine plays the failure, and in a single battle the switch at
either side and the wild battle's end, whoever uses it. The player's members able to fight come in from the
battle's copy of the party, which the wild layer makes before each turn. It refuses the switch in a double
battle, a wild double battle, a multi battle's split parties, a target with Soundproof, Stealth Rock on the
target's side, and a Roar before its target moved in the turn. That the player's last move is unknown to the
foe after the switch is a `guess`, as after the player's own switch (no record changes with it).

The AI (`likely` where marked):
- flag 0: -10 with no member on the target's side to come in, or at Suction Cups; Roar's -10 at Soundproof is
  refused with the sound load. With a member to come in there is no term (`confirmed`, the roar-ai cases
  below); flag 5 adds the status moves' draw;
- flag 2: at a target in for more than 3 turns, a draw at 64 and then one at 128, each for +2; else, at a
  target with Attack, Defence, Sp. Atk, Sp. Def or evasion at +3 or more, or rocks on its side, one draw at
  128 for +2; else -3 with no draw (`confirmed`, the roar-flag2 cases below; Spikes and Toxic Spikes, which
  the explainer also names, are not played). A member that comes in during a turn counts its turns from the
  next turn, as one sent in after a faint; flags 1, 3 and 7 add nothing (`likely`).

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
no level test at the wild Starly, 4 of 10. The roar-atplayer cases give the wild Starly Roar in slot 0 and
force it, at the player at level 6 above the Starly's 3 (roar-atplayer, a level draw) and with the Starly at
60 (roar-atplayerhigh, none): 10 cases, 11 of 11 turns the same, 9 battles ended by the Starly's Roar; with
no level test, 4 of 10. The roar-mine cases give the trainer's lead Roar in slot 0 and force it, its AI
flags written to 0, at the player at 200 HP with two more members, copies of the first (a Turtwig and a
Chimchar with Tackle) in each copy of the party (roar-mine, and roar-minelow with the trainer at level 2): 12
cases, 51 of 51 turns the same, 23 of them the player's member switched. Picking % (party size + 1), 1 of 13
the same; with no level test, 44 of 47.

**Not measured:** the switch in a double battle at the trainer's side; Suction Cups, Ingrain and Soundproof;
flag 2 at Spikes and Toxic Spikes. Play seats no party in a double battle yet, so there the switch is refused.

`confirmed` for the switch at the player's side in a double battle: `battle_doubles.py`'s roar-three cases,
the foes choosing Roar beside Tackle against the player's two Turtwigs with a third in the party: 18 cases,
108 of 108 turns the same, 13 of the player's battlers switched. The pick is `r % party size` until a member
on the bench, as in a single battle; the newcomer's ability pass is a pass, a draw for each battler, so 4 in a
double and 2 in a single. With the single battle's 2 draws in a double, 98 of 108; with the pick over one
more, 100 of 108.

Roar and Whirlwind are counted among the moves the engine plays. `confirmed` for the AI: `battle_turns.py`'s
roar-ai cases, the first trainer's lead with Roar beside Tackle, choosing for itself under flags 0x01, 0x03
and the rival's own 0x23, at the player at 200 HP with two more members: 18 cases, 72 of 72 turns the same,
Roar chosen 29 times and 12 of the player's members switched. With flag 0's -10 at a side with a member to
come in, 16 of 34. The doubles' roar-three cases now play too: 144 of 144 turns the same. They record it: the
accuracy draw, one pick draw at equal levels, then the switch-in's passes and sorts.

`confirmed` for flag 2: `battle_turns.py`'s roar-flag2 cases, the same lead and player under flags 0x04 and
0x07 for eight turns, both sides at 200 HP, with the player's Attack at +3 or not: 16 cases, 128 of 128 turns
the same, Roar chosen 24 times. With "3 turns or more" for "more than 3", 55 of 70; without the stage branch,
56 of 64; without the -3, 24 of 39; with the first draw at 128, 115 of 117. With a member that came in during
a turn counted from that turn, 90 of 98.

## Baton Pass

**Effect 127** (Baton Pass 226, Normal, status, target 0x10, the user) has no draw of its own. It fails when
no member on the user's side can come in. Otherwise the user goes back, and the member its trainer picks comes
in, as after a faint (in a single battle, the engine's pick of the trainer's next Pokémon). The newcomer keeps
the leaver's stat stages, and from its condition word (battler +0x70) the bits 0x15100007, from its
move-effect word (+0x80) the bits 0x0FA3843F; everything else is cleared as on any switch. Then the newcomer's
two ability-pass draws and the pass, as when Roar brings one in
(`~/pt-explainer/out/effects-28-127-181-9.txt`, part 2).

`confirmed` for the trainer's Baton Pass in a single battle: `battle_turns.py`'s baton cases, the first
trainer's lead with Baton Pass forced, two reserves behind it, the player using Withdraw so nothing faints:
plain, with Attack +2 and Defence -2, and confused for 7 turns with Focus Energy, 4 each. 12 cases, 60 of 60
turns the same; the first reserve came in each time. The stages passed: without them, 40 of 44 the same. Focus
Energy and the confusion count passed: with only one of them, 43 of 47.

The AI (`likely`): flag 0 gives -10 when no member on its side can come in, with no draw; flags 1, 3 and 7
have no term; flag 5 has a test of its own, which is refused. Flag 2 reads the highest of the AI's own Attack,
Defence, Special Attack, Special Defence and evasion stages and the turn order (the target first, as for Recover):
- at +3 or more, with its HP at most 70% (the target first) or 60% (the AI first), a draw for +2 at 80; else 0;
- at +2, -2 with its HP at 70% or more (the target first) or above 60% (the AI first); else 0;
- below +2, -2. No draw in the last two.

`confirmed` by `battle_turns.py`'s pass2 cases, the trainer's lead with Baton Pass and Tackle under flags 0x07, two
reserves behind it, its Attack at +3, +2 or none and its HP 100%, 65% or 50%, slower or faster than the player: 36
cases, 108 of 108 turns the same; without the +3 draw, 90 of 96; without the +2 branch, 91 of 97 (the explainer's
reading: `~/pt-explainer/out/effects-28-127-181-9.txt` 5).

`confirmed` for the player's Baton Pass: the party screen opens after the move and waits, with no draw, for
the member to come in; the engine takes it with the move, as `Choice::passTo`, the member's party place, and
refuses the player's Baton Pass without one. `battle_turns.py`'s baton-mine cases, the player's lead with
Baton Pass in slot 0 and a Chimchar with Tackle as its second member, picked on the party screen, against the
first trainer's lead at 200 HP, plain, with Attack +2 and Defence -2, and confused for 7 turns with Focus
Energy: 12 cases, 60 of 60 turns the same. Without the stages passed, 17 of 26; with only Focus Energy or only
the confusion count, 42 of 46.

In a double battle the foes' picker draws once before the newcomer comes in (the replacement picker 0x0225BA88,
its draw's low bit the opponent it weighs the members against, `likely`: `~/pt-explainer/out/baton-pass-double-draw.txt`
2); then the same passes, each of a double battle's size. `confirmed` for the draw: `battle_doubles.py`'s
forest-baton cases, Eterna Forest's multi battle with foe 1 (trainer 201) using Baton Pass alone, plain and at
Attack +2, against the player's Tackle: 6 cases, 24 of 24 turns the same; without the draw, 18 of 24; without the
stages passed, 21 of 24. Which opponent the low bit picks is `likely`: 0 the player's battler 0, 1 its battler 2,
and a fainted pick gives the other with no new draw (`~/pt-explainer/out/open-guesses-ranked.txt` A1); the cases
match either way (O237).

**Not measured:** the bits passed other than the stages, Focus Energy and the confusion count (`likely`:
Substitute, Leech Seed, Ingrain, Curse and others not named); which member the trainer's pick brings in when
it differs from the party order (the cases' two reserves score alike); the player's side in a double battle
(refused without its pick); one onto Stealth Rock (refused).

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
- flag 0: -10 with rocks already on the target's side, or with no member there left to come in;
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

`confirmed` for the member to come in: `battle_turns.py`'s rocks cases, the first trainer's lead with Stealth
Rock beside Tackle under flag 0 alone, at the player alone (rocks-alone) and with two more members, copies of
the first (rocks-mine): 12 cases, 48 of 48 turns the same. With the player's members not given to the battle,
26 of 32.

**Not measured:** the shares other than the neutral one; a faint from the rocks; a single battle's switches
onto rocks (refused); Magic Guard; Rapid Spin and Defog.

## Beat Up

**Effect 154** (Beat Up 251) strikes once for the user and once for each other party member standing with no status,
in party order (the order is the explainer's reading, `likely`: the records' strikers are too alike to tell it). Each
strike makes a critical draw and a random factor's draw, and the first an accuracy draw after them; a miss there ends
the move. A strike's damage is the striker's species' base Attack × 10 × (its level × 2 / 5 + 2), over the target's
species' base Defence, over 50, plus 2; doubled on a critical hit, then times the random factor over 100, at least 1.
No stages, type chart, STAB, items or abilities count. A pass follows each strike while the target stands, and one
ends the move, as a multi-hit move's. The trainer's AI estimates it as a plain hit of power 10 with the user's own
stats and scores it under flags 0, 1, 5 and 7 as other damaging moves. A double battle is refused. `confirmed`:
`battle_turns.py`'s beatup cases, the player's Beat Up against the wild Starly at 200 HP, alone and with a Chimchar
and a Piplup behind, and the trainer's beside Tackle with a Chimchar and a Turtwig behind under flags 0x01 and 0x03:
24 cases, 138 of 138 turns the same. With the user striking alone, 74 of 86; with an accuracy draw at every strike, 74
of 86.

## Toxic Spikes

**Effect 249** (Toxic Spikes 390) lays a layer on the foes' side, with no draw: a pass if it takes and one at the end,
as Stealth Rock. At two layers it fails. With its target down after a confused self-hit, it still lays its layer; a
failed one then is refused (the game drew one fewer than the engine's pass, in the one case met). A Pokémon sent in
after a faint onto the layers is poisoned at one layer and badly at two (status 0x08, or 0x80 with the counter at 0,
which rises at the turn's end as Toxic's), with one draw as it comes in onto the layers, poisoned or not. A Flying
type or one with Levitate is not poisoned; nor, in the explainer's reading (`likely`), one with a status, a Steel
type, or one on a side under Safeguard. A grounded Poison type taking the layers up, Magic Guard, Gravity, Immunity
and Leaf Guard are refused, and so is every other way in onto them: a free or chosen switch, Roar, Baton Pass, U-turn,
the trainer's switch out, a double battle. The layers stay to the battle's end; Rapid Spin clears them (`likely`, not
played). `confirmed`: `battle_turns.py`'s tspikes-in cases, the player's Toxic Spikes against a trainer's lead
confused at 3 HP with a copy behind it: 12 cases, 68 of 69 turns the same, with the copy in poisoned at one layer in
10 and badly at two in 2, and 1 refused. And the tspikes-fly cases, the same with a Starly behind, which comes in
unpoisoned: 8 cases, 44 of 45 turns the same, 1 refused. With no draw at the entry, 15 of 25 and 15 of 21; with bad
poison at one layer, 20 of 29.

The trainer's AI scores it as Stealth Rock: under flag 0, 10 off at two layers on the target's side, or with no member
there to come in; under flag 2, a draw for +1, and on a pass a second for +1 when it knows Roar or Whirlwind.
`confirmed` for flags 0x01 and 0x03: the tspikes-ai cases, the trainer's beside Tackle with the player's Chimchar
behind and with none: 15 cases, 90 of 90 turns the same; with a bench it laid one or two layers and never a third, and
with none it never used it. With the AI blind to the layers, 86 of 89.

## Bug Bite and Pluck

**Effect 224** (Bug Bite 450, Bug; Pluck 365, Flying; physical, power 60, accuracy 100) is a plain hit, and
after the damage, at a target holding a berry, the user eats it and takes its effect; Sticky Hold keeps it
(`~/pt-explainer/out/effects-266-224-188.txt`, part 2). The engine refuses every turn with a held item, so it
plays the hit alone. The AI: flags 0, 1 and 7 score it as any damaging move; flag 2 (-1 when resisted, else
one or two draws) and flag 3 are refused.

`confirmed`: `battle_doubles.py`'s bite cases (below, with Knock Off).

Flag 2 (`~/pt-explainer/out/effects-266-224-188.txt`): -1 at a target the move hits at half or less; else, on the
AI's battler's turn of arrival (command 67, as Pursuit's), a draw at 64 for +1; then a draw at 128 for +1.
`confirmed`: `battle_turns.py`'s r208 cases, Bug Bite beside Tackle under flags 0x07 at a plain player or a Fire
one, four turns: with the Rollout cases, 72 of 72 turns the same; without the block, 48 of 54.

**Not measured:** a berry eaten and its effects (Starf's draws among them); Sticky Hold; flag 3.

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

## Whirlpool

**Effect 261** (Whirlpool 250) is Wrap's (battle.md, Wrap and Bind) hold after a hit, the same draws:
accuracy, critical, roll, then the hold's turns. It also reaches a target under water, at double power (the
explainer's reading; the engine plays no Dive). The AI scores it as a plain damaging move. `confirmed`:
`battle_turns.py`'s whirl cases, the player's Whirlpool at the wild Starly's Tackle, the Starly's beside
Tackle, and the trainer's beside Tackle under flags 0x01, 0x03 and 0x07: 22 cases, 126 of 126 turns the same;
with no hold, 60 of 75.

## Leaf Storm

**Effect 204** (Leaf Storm 437) is a hit, then a chance's draw at 100 after the damage roll that lowers the
user's Special Attack two stages, not past -6 (a row of the user's stage chances beside AncientPower's). The
trainer's AI under flag 2 gives -1 at a target the move does not hurt fully, else -1 unless its own HP is
above 80% with the target moving first or above 60% with it not, with no draw, and refused at equal speeds
(the game's turn-order test draws on a tie); `confirmed` by the order cases, the trainer's at 140 of 200 HP
against a Normal player faster and slower: 16 cases, 64 of 64 turns, and with the turn order not read, 37 of
45. `confirmed`: `battle_turns.py`'s lstorm cases, the player's Leaf Storm at the wild Starly's Tackle, the
Starly's beside Tackle, and the trainer's beside Tackle under flags 0x01, 0x03 and 0x07: 23 cases, 132 of 132
turns the same; with a fall of 1, 11 of 34; without flag 2's -1, 115 of 118.

## Wring Out

**Effect 237** (Wring Out 378) has power 1 + 120 x the target's HP / its maximum HP (1 to 121), worked out
before the accuracy draw; then accuracy, critical and roll as any hit. The trainer's AI estimates it at 0, as
Magnitude, so it is never its strongest and never weaker. Flag 2: -1 at a target it does not hurt fully or
below half HP; at the target's full HP +1 when the target is faster, else +2, then a draw at 25 for +1; above
85% a draw at 25 for +1; equal speeds at full HP are refused (the game's turn-order test draws on a tie).
`confirmed`: `battle_turns.py`'s wring cases, the player's Wring Out at the wild Starly at full and at 9 HP,
the Starly's beside Tackle, and the trainer's beside Tackle under flags 0x01, 0x03 and 0x07 at full and half
HP: 36 cases, 204 of 204 turns the same. With full power always, 127 of 155; with the power in the estimate,
159 of 170. Whether the faster target's +1 is +1 and the slower's +2 is the explainer's reading (`likely`):
with +1 for both, the cases match.

## Memento

**Effect 168** (Memento 262) sets its user's HP to 0 before the accuracy draw, then lowers the target's Attack
and Special Attack two stages each as a stat move's (each on its own at the limit; with both at -6 it fails),
and the user faints after, whether or not it lands. No draw of its own. In a single battle the user's faint
ends the turn as a knock-out's would, and the other side's move goes at nothing: its PP is spent, with the
fainted side's one draw. `confirmed`: `battle_turns.py`'s memento-ai cases, the trainer's beside Tackle with a
copy behind, sent in after the faint, under flags 0x01, 0x03 and 0x07: 17 cases, 102 of 102 turns the same, 17
Memento uses. With Attack only lowered, 31 of 48; with the other side's PP kept, 31 of 48.

**The trainer's AI** under flag 0, first match: -10 at a target with Clear Body or White Smoke (unless its own
has Mold Breaker), -10 at the target's Attack at -6, -8 at its Special Attack at -6, -10 with no member to
come in (`likely`, the cases have a member). Flag 2: -1 at the target's evasion past +0 and a draw at 128 for
another past +3; then by its own HP: at 80% or more, unless the target moves first, a draw at 50 for -3 (with
it not, 84 of 87); above half a draw at 50 for -1; else a draw at 128 for +1, and at 30% or less a draw at 50
for another. The turn-order test is true when the target is strictly faster (Leaf Storm's order cases confirm
it); with the player faster, the fast-memento cases match, 8 cases, but do not tell the two ways apart. Equal
speeds at 80% are refused.

The wild Starly's Memento ends the battle before the record's line catches the Special Attack fall, and the
player's Memento stops the recorder before its next member comes in: neither is used as evidence.

## Petal Dance

**Effect 27** (Petal Dance 80) is a hit at the one foe of a single battle. Its first hit draws % 2 + 2 for its
turns, after the damage roll, into the condition word's bits 10-11 (`kRampageTurns`), and locks its user: it
is not asked, and its later turns spend no PP. At each turn's end, after the losses and before Yawn's step,
the count falls by 1, the first turn's included; at 0 a user not confused, without Own Tempo, is confused for
a draw % 4 + 2 turns. `confirmed`: `battle_turns.py`'s petal cases, the player's Petal Dance at the wild
Starly's Tackle, the Starly's beside Tackle, the player's with Own Tempo, and the trainer's beside Tackle
under flags 0x01, 0x03 and 0x07: 33 cases, 264 of 264 turns the same. With turns of 3-4, 20 of 53; with PP
spent each turn, 53 of 86; with no confusion draw, 107 of 134; with Own Tempo not read, 225 of 231.

A user kept from moving on a turn of the lock (asleep, frozen, fully paralysed, hurting itself, flinching,
barred) ends the lock at that turn's end with no confusion: the explainer's reading (`likely`), no case
reaches it. A miss does not end it (`guess`). A user asleep at a turn's end in the lock, two users locked at
once, and Petal Dance beside Follow Me are refused.

**In a double battle** Petal Dance and Outrage (200, the same effect) aim at a foe drawn each turn as Uproar's is
(target 0x02): one draw whose low bit picks the foe when both stand. The draw comes as the action starts, before the
checks that may stop the move (confusion, paralysis), and so for Uproar too. A locked user's choice keeps its last
target. `confirmed`: `battle_doubles.py`'s outrage cases, as the uproar cases with Outrage: 12 cases, 96 of 96 turns
the same, confused users among them. With the foe drawn after the checks, 66 of 96; with the locked choice's target
the battler across, 80 of 96. The AI scores it as a plain damaging move under flags 0,
1, 2, 3 and 7 and is not asked while its Pokémon is locked.

**The first mover in a record.** The recorder takes the first mover as the first side whose PP falls;
`battle_turn_test` passes over a first action that spent no PP when the other side's PP fell.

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
Soundproof test for sound moves is the only other term (`likely`). The engine measures it under flags 0, 1, 2 and
7: flag 2 has no block for it (`~/pt-explainer/out/effects-137-267-159.txt`), `confirmed` by `battle_turns.py`'s
uproar2 cases, Uproar beside Tackle under flags 0x07: 6 cases, 24 of 24 turns the same.

`confirmed`: `battle_doubles.py`'s uproar cases, every battler at 999 HP for eight turns, so an uproar ends
and starts again. Uproar beside Tackle for player battler 0 against Tackle and Growl or Leer; for Magnemite
beside Tackle, with Ralts on Tackle and Growl. 12 cases: 96 of 96 turns the same. With 2 to 5 turns, 69 of
them are the same; with PP spent on locked turns, 29; with the chosen target in place of the drawn foe, 3;
with the turns drawn again at each hit, 31; with the user's own slot as a locked choice's target, 62; with no
lock, 62.

**Not measured:** sleep during an uproar (the wake at the turn's end and before a move, and sleep moves and
Rest failing); its early end; Soundproof; Follow Me; flags 3 and 5. A record with both foes locked in an
uproar has no AI draw to mark where a turn starts, so the cases keep Ralts off Uproar.

## False Swipe

**Effect 101** (False Swipe, move 206) is a plain damaging hit, except that damage that would knock its target
out leaves it at 1 HP, as after Endure; the draws are a plain hit's. `confirmed`: `battle_turns.py`'s swipe
cases, the strong player's False Swipe every turn at a wild Starly of 30 HP, and a trainer's Pokémon with
Tackle and False Swipe choosing under flags 0x01 and 0x03: 18 cases, 72 of 72 turns the same; with the target
not spared, 24 of 35 (with refused turns left out).

Flag 2 has no block of its own for it: its general terms score it as any damaging move, the knock-out estimate
included, although the hit cannot knock out (`~/pt-explainer/out/effects-177-46-38-101-260-253.txt`, 4).
`confirmed`: `battle_turns.py`'s fswipe cases, False Swipe beside Tackle under flags 0x05 and 0x07, the player's
battler at 200, 12 and 6 HP, five turns: 22 cases, 91 of 91 turns the same; with no damage estimate for it, 83 of 87.

**Not measured, refused by the engine:** the trainer AI with it under flags past 0, 1, 2 and 7.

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
multi-hit move, Bide or a fixed amount (`likely`: every hit takes the same step).

Flag 2 (`~/pt-explainer/out/effect-116.txt`, block 0x146C) reads only the AI's own HP: below 4%, -1; from 4% to below
35%, a draw, +1 at 70 or more; from 35%, -1. `confirmed` by `battle_turns.py`'s endure2 cases, Endure beside Tackle
under flags 0x07 at 100%, 50%, 30%, 10% and 2% of its HP: 24 cases, 62 of 62 turns the same, Endure used on 29; with
no band for the draw, 32 of 42.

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

Flag 2 has no block for it (`~/pt-explainer/out/effect-117.txt`). `confirmed`: `battle_turns.py`'s r208 cases,
Rollout beside Tackle under flags 0x07 and 0x21 (flag 5 has no block either), with the Bug Bite cases above: 96
of 96 turns the same. The chain's later turns spend no PP, so the recorder's first mover, the first side whose PP
falls, names the other battler there; the replay reads them as Petal Dance's (`~/pt-explainer/out/rollout-lock-order.txt`
read a sort by index for a locked battler, which puts the HP 1 off on both sides).

## Snore

**Effect 92** (Snore 173, Normal, special, power 40, accuracy 100, chance 30) is used through sleep: the turn's
sleep check passes it, and it hits with a draw for the flinch, as Bite (Flinching). Awake, it makes the accuracy draw
and fails, with a pass (`~/pt-explainer/out/refusals-embargo-painsplit-snore.txt`; that the accuracy draw comes
first, from the records). The AI: flag 0 gives -8 when its battler is awake, flag 2 gives +2, with no draws.

`confirmed`: `battle_turns.py`'s snore cases, the wild Starly's asleep for 3 or 5 turns against Tackle, and a
trainer's beside Tackle under flags 0x01 and 0x07, asleep or awake: 24 cases, 105 of 105 turns the same. Awake with
no accuracy draw, one draw short; without flag 2's +2, 89 of 93; without flag 0's -8, 78 of 85.

**Not measured:** Sleep Talk calling it; Soundproof on the target (`guess`: no draws); a double battle.

## Sketch

**Effect 95** (Sketch 166, status, accuracy 0, PP 1) makes no draw. The target's last used move takes the first
slot holding Sketch for good, with the move's full PP, and a pass; then a pass either way. It fails with no last
move, one the user knows, or Struggle, Sketch or Chatter (`~/pt-explainer/out/effect-95-sketch.txt`). No AI script
has a term for it. A caught Pokémon keeps the battler's moves, so the copy stays.

`confirmed`: `battle_turns.py`'s sketch cases, the wild Starly with Sketch alone or beside Tackle against the
player's Tackle or Growl, four turns: 14 cases, 56 of 56 turns the same; with one pass, 2 draws short.

**Not measured, refused by the engine:** Sketch by the player's side, whose party keeps the move after the battle;
a transformed user (Transform is refused).

## Self-Destruct

**Effect 7** (Self-Destruct 120, Normal, physical, power 200; Explosion 153, power 250) hits every other battler on
the field, the ally included. On the first target the user's HP is set to 0, before the damage; then each target
takes its hit, with its raw Defense halved (rounding down) before the stage multiplier and the other modifiers. The
user faints at the end of the use (`~/pt-explainer/out/effect-7.txt`). In a single battle where the user moves
first and the trainer has a Pokémon to send in, the other battler's move goes at no target: its PP spent, with no
draw, as after Memento (`~/pt-explainer/out/selfdestruct-faint-draws.txt`). `confirmed` by `battle_turns.py`'s
chant5-blast cases: 6 of 6 first turns the same; with the PP not spent, 0 of 6.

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

Flag 1, as the estimate is never a knock-out: a draw for -2 at 51, then at a four-times target a draw for +2 at 80
(never, for a Normal move). Flag 2 (`~/pt-explainer/out/effect-7.txt`): -1 at a target's evasion above neutral, and
from +4 a draw for another -1 at 128; then at 80% of the AI's own HP or more with the AI moving first (the order
test, operand 1), a draw for -3 at 50; else above half a draw for -1 at 50; else a draw for +1 at 128. `confirmed`
by `battle_turns.py`'s blast cases, Explosion beside Tackle under flags 0x07, by the order, at 100%, 60%, 40% and
20% of its HP, the player's evasion at +0, +1 or +4: 100 of 100 turns played the same; without flag 2's block, 0
of 68. At 20% the game's turns differ by four draws in 4 of 22 cases, where the explainer reads a second draw for
+1 at 30% or less; the engine refuses flag 2 there.

**Not measured:** Damp on the field (refused); a miss (`guess`: the user still faints in the engine; the game may
not run the effect at all when every target is missed); a target behind a substitute or protected; flag 2 at 30%
of the AI's HP or less (refused).

## SolarBeam

**Effect 151** (SolarBeam 76). Outside sun, on the first turn the user charges: no draw, two passes, the move
locked (the charge-lock bit, as Bounce and Dig), and its PP spent. On the second it strikes as a plain hit,
with no PP and a pass at the end. In sun it strikes at once. The trainer's AI estimates it at 0, as Magnitude.
Flag 2, with no draw: -2 at a target it does not hurt fully; else +2 in sun or holding a Power Herb (271);
else -1 at 38% of its own HP or less. The engine refuses rain, sand and hail (the damage is halved), a double
battle, and flag 2 at a target that knows Protect (the game reads the moves it has seen the target use, which
the engine does not keep). Cloud Nine and the Power Herb's use are not measured (`likely`, from the
explainer).

`confirmed`: `battle_turns.py`'s solar cases, the player's SolarBeam at the wild Starly, the Starly's beside
Tackle, and the trainer's beside Tackle under flags 0x01, 0x03 and 0x07: 24 cases, 144 of 144 turns the same;
and solar2, the player's at a Starly that knows Sunny Day alone: 4 cases, 16 of 16. With one pass on the
charge, 33 of 53; with PP spent on the strike, 53 of 73; with the power in the estimate, 126 of 130; with no
flag 2 -2, 123 of 127; charging in sun, 8 of 12.

## Last Resort

**Effect 246** (Last Resort 387). Each battler keeps a list of the moves it has used since it came in, up to
four, each once, Last Resort not counted; Struggle and moves called by others are counted as the game's list
counts what goes ahead (`likely`). With K moves known, counted to the first empty slot, it works when K is 2
or more and the list holds K - 1 or more: then a plain hit of power 130. Else it fails after the accuracy
draw. Flag 0: -10 when it would fail. Flag 2, no draw: -1 at a target it does not hurt fully, else +1 when it
would work. The list is cleared as the battler comes in (`guess`, from the explainer), and Mimic copying Last
Resort clears it in the game; the engine does not clear it then.

`confirmed`: `battle_turns.py`'s resort cases, the player's Last Resort beside nothing used (it fails), the
wild Starly's beside Tackle, and the trainer's beside Tackle under flags 0x01, 0x03 and 0x07: 24 cases, 144 of
144 turns the same. Needing all K used, 74 of 89; always working, 24 of 44; never working, 74 of 89; failing
with no accuracy draw, 84 of 94. Flag 2's +1 does not change a choice in these cases (`likely`).

## Role Play

**Effect 178** (Role Play 272): no draw. It fails for a user with Multitype or holding the Griseous Orb (112),
or at a target with Wonder Guard, Multitype or no ability; it does not fail when the abilities are already the
same. Else the user takes the target's ability, with a pass, and a pass at the end. The engine refuses taking
Truant, Slow Start, Trace or Forecast (each has state the game sets as it is taken), and a double battle.

Flag 2: -1 when the AI's own ability is one it seeks; else at a target with one, a draw at 50 for +2; else -1.
The abilities it seeks: Speed Boost, Battle Armor, Sand Veil, Static, Flash Fire, Wonder Guard, Effect Spore,
Swift Swim, Huge Power, Rain Dish, Cute Charm, Shed Skin, Marvel Scale, Pure Power, Chlorophyll, Shield Dust,
Adaptability, Magic Guard, Mold Breaker, Super Luck, Unaware, Tinted Lens, Filter, Solid Rock and Reckless.
The target's ability it reads is its species' own, not the battler's (`likely`: in a run not kept, a Turtwig
given Huge Power drew the trainer's -1 with no draw; the engine does not play Huge Power, so those turns'
damage differed). After the AI's Role Play shows the target's ability, it reads the shown one (`likely`, from
the same run). The engine refuses a species with two abilities, and a battler whose ability is not its
species' own.

`confirmed`: `battle_turns.py`'s roleplay cases, the player's at the wild Starly, the Starly's beside Tackle,
and the trainer's beside Tackle under flags 0x01, 0x03 and 0x07: 24 cases, 144 of 144 turns the same; and
roleplay2, the player's at a Starly given Wonder Guard and the trainer's at a player of Wurmple's species and
ability (Shield Dust) under flag 0x07: 12 cases, 48 of 48. With no copy, 33 of 53; with no pass for it, 33 of
53; with no flag 2 -1, 123 of 127; with Wonder Guard copied, 32 of 36; with +2 and no draw, 16 of 24; with the
AI's own ability not read, 25 of 33.

## Mimic

**Effect 82** (Mimic 102) makes no draw. It copies the target's last used move (ctx+0x307C + 2 x battler) into the
slot that holds Mimic, with the move's PP but at most 5, and marks the slot in the counter word (bits 2-5, one a
slot); the party keeps its own move and PP there, so Mimic comes back after the battle. It fails with no last move,
a move the user knows, or Metronome, Struggle, Sketch, Mimic and Chatter (0x0226EC5C); then only the pass at the end
follows, success or not. The engine clears a battler's last move as it comes in (`guess`). The AI: one load under
flag 0, nothing else (`~/pt-explainer/out/mimic-gravity.txt`).

`confirmed`: `battle_doubles.py`'s mimic cases, Mimic beside Tackle for the player battlers and for Magnemite and
Ralts, six turns at 300 HP: 12 cases, 72 of 72 turns the same, 6 copies. The replay carries each battler's last move
from the engine's last turn. In a single battle: the sg-mimic cases, Mimic beside Tackle for the player against
Tackle and Growl and for the trainer under flag 0x01, 12 cases, every turn the same. After a single battle the party
keeps the PP of each slot but the mimicked one, as after a double battle (`wild_test.cpp`, `keptAfterMimic`; `guess`
for the PP, which no record compares).

**Not measured:** a transformed user and a target behind a substitute (neither played); the slot after a switch-out
within the battle.

## Lucky Chant

Lucky Chant (move 381, effect 240) makes no draw. It sets a counter of 5 on the user's side (the explainer reads it as
bits 12-14 of the side word at battle context +0x1BC + 4 × side, `likely`). Each turn's end takes 1 from each side's
counter, so it covers the turn it is used and four more. Used again while the counter is not 0, it fails, and the
counter is not renewed. While it lasts, a hit on that side still takes its critical-hit draw, but is never critical.
After the move, a single battle draws as after a stat move: 4 values, or a miss's 2 when it fails. A double battle
makes a pass, then one at the end; a failed one makes only the pass at the end. In the trainer's scoring, flag 0 takes
10 off with Lucky Chant already on the trainer's side (the explainer's reading). Flags other than 0, 1, 2, 5 and 7 are
refused with it.

**Flag 2** has a block of its own for it and no general part for status moves
(`~/pt-explainer/out/luckychant-flag2.txt`). Each path ends the block:

- below 70% of its own HP: -1, no draw;
- else, when the target has been seen using a move of effect 43, 200 or 209 (a high critical-hit chance: Slash,
  Blaze Kick, Cross Poison and the others): +1, no draw;
- else one draw: +1 when its low byte is below 64.

`confirmed`: `battle_turns.py`'s chant cases under flags 0x05 and 0x07, Lucky Chant beside Tackle with the trainer's
Pokémon at 200, 100 and 40 of 200 HP, eight turns: 24 cases, 192 of 192 turns the same; and the chantslash cases, the
same at full HP against the player's Slash: 12 cases, 96 of 96. With no block, 16 of 40; with +1 at 64 or more, 149
of 155; without the seen-move test, 12 of 24 of the Slash cases.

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

In a double battle the game keeps the lock's turns in bits 3-4 of the target's word +0x80: 0x10 when set, 0x08 after
one end of turn, then 0. Only the user's moves at that target are sure; its partner's, a foe's and its own at the other
foe roll as usual, and a spread move is sure only at the locked one. The count goes down on the target's own step of
the turn's end, in turn order, and a fainted target's does not (`~/pt-explainer/out/lockon-doubles-mark.txt`). The
records show the 0x08 after the turn the lock was set; the doubles replay compares it with the engine's count and
carries it from turn to turn. `confirmed` by the lock cases recorded in the dpart set (both foes with Lock-On beside
Tackle at accuracy stage 0, 6 cases): every turn the same, the mark included. A fainted target's mark is not
measured.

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

## Counter and Mirror Coat

**Effect 89** (Counter, physical, priority -5) and **effect 144** (Mirror Coat, special, priority -5) deal twice
the damage of the last physical (Counter) or special (Mirror Coat) hit the user took this turn, at the battler that
dealt it, with no critical, random factor, STAB or type multiplier. The class is the move record's, not its type's.
Each hit stores its damage over the one before, so the last hit and its dealer count; status moves store nothing,
and the store is cleared at the turn's end. The move makes its ordinary accuracy draw whether it works or not; it
fails, as a miss with nothing after it, with no such hit, with the dealer on the user's side, or with the dealer
down. The engine keeps the store in the turn (`Turn::struck`), as the game clears it each turn (ctx+0x1D8 + 0x40
per battler, the explainer reads).

The trainer's AI: flags 0 and 1 estimate them at 0 damage, so they are never the strongest move; flag 2 scores
them (the explainer's reading, matched by the runs below):
- -1 at a target asleep, infatuated or confused, and nothing more;
- at 30% of its own HP or less, a draw at 10 for -1, and at half or less, a draw at 100 for -1;
- knowing the other move of the pair, a draw at 100 for +4, and nothing more;
- at a taunted target, a draw at 100 for +1;
- when the target's last move had no power, or it has used none: nothing more when either of its types is Normal
  to Steel (Fire to Dark for Mirror Coat); else a draw at 50 that ends it when it fails, then a draw at 100 for +4;
- when the target's last move had power: -1 when it is of the other class, else a draw at 100 for +1.

`confirmed`: `battle_turns.py`'s counter cases, the player's Counter or Mirror Coat against the wild Starly with
Tackle, Gust, Growl, or Tackle and Gust, and the Starly's Counter beside Tackle: 33 cases, 198 of 198 turns the
same. Counter at three times the damage changes 22 turns, Counter with no draw on a failure 19, and the classes
swapped 29. The counter-ai cases, the trainer's Pokémon with Counter beside Tackle, or with Mirror Coat as well,
under flags 0x03 and 0x07, against the player's Tackle, Gust or Growl: 34 cases, 204 of 204 turns the same. Counter
estimated as a damaging move changes 26 turns; flag 2's rule without its stops changes 9, without the -1 for the
other class 3, and with no 50 draw 7. Whether the first or the last of two hits in a turn counts, and the dealer
down or on the user's side, are `likely` (synthetic tests only).

**Not measured, refused by the engine:** Counter and Mirror Coat in a double battle, at a type they cannot touch
or at Wonder Guard, and the trainer's AI with them at such a target.

## Wrap and Bind

**Effect 42** (Wrap, Bind and others) deals damage as plain damage. After a hit on a target not already held, one
draw from 0x02242C91, the confusion length's draw, sets bits 13-15 of the target's condition word (+0x70) to the draw
mod 4 plus 3, so 3-6; a target already held makes no draw and keeps its counter. At the turn's end, after poison or a
burn, each held battler's counter falls by 1; while it is not 0, the battler loses a sixteenth of its maximum HP,
rounded down, at least 1, with no draw; at 0 it is let go with no loss. So a hold costs 2-5 losses. The hold ends at
once when the battler that holds faints or its place is filled by another Pokémon (a switch, a send-in or, in a double
battle, a replacement): in a single battle the other side's counter is cleared, and in a double battle the engine
keeps, for each battler, which one holds it (`BattleState::trapper`, saved with the battle). A held trainer's Pokémon
does not test a switch out (battle.md, The trainer's switch-out test, 0x2000 to 0x8000).

`confirmed`: `battle_turns.py`'s wrap cases, Wrap for the player against the wild Starly with Tackle in both slots,
Bind for the Starly beside Tackle, and Wrap for the trainer's Pokémon beside Tackle (flags 0x23), 300 HP, 8 turns:
18 cases, 144 of 144 turns the same, 67 losses to a hold. `battle_doubles.py`'s wrap cases, Wrap for both player
battlers against the foes with Tackle and Growl or Leer, and Bind and Wrap for the foes beside Tackle (flag 7): 12
cases, 60 of 60 turns the same, 38 losses. The minimum of 1 and the release on a newcomer are `likely` (synthetic
tests only); the explainer reads Grip Claw making the hold last its longest, and Rapid Spin ending it.

**Not measured, refused by the engine:** a faint from a hold, Magic Guard (98) on the held battler, Grip Claw, and a
run, switch, ball or item in a turn with a battler held, as with any condition.

## Flag 2's simple blocks

The trainer's AI under flag 2 (Expert) for six effects whose blocks have no ladder (the explainer's reading,
`~/pt-explainer/out/ai-flag2-part4.txt`):

- Defense Curl (156), Teleport (153) and Safeguard (124): no block; flag 2 adds nothing and draws nothing.
- Fake Out (158): +2, no draw.
- Imprison (192): on the turn the AI's battler came in, nothing; later, a draw, below 100 nothing, else +2.
- Poison Powder's effect (66, battle.md, Poison): -1 at the AI's own HP below half, else -1 at the target's at half or
  less. No draw.

`confirmed` by `battle_turns.py`'s flag2 cases, each move beside Tackle (Imprison beside Pound, which the player does
not know) under flags 0x07, and Poison Powder at either side's HP 100% or 40%: 40 cases, 120 of 120 turns the same;
without Fake Out's, Imprison's and Poison Powder's terms, 81 of 99.

**Not measured:** these effects under flags 3, 4, 6 and from 8.

## Flag 2's raises

The trainer's AI under flag 2 (Expert) for a move that raises its user's Attack one stage (effect 10: Meditate, Sharpen,
Howl) or its Special Attack one stage (effect 13: Growth); the explainer read them first
(`~/pt-explainer/out/ai-flag2-part4.txt`, A and E):

- With the raised stage at 9 or more (+3), a draw, below 100 nothing, else -1. Otherwise, at its own HP exactly 100%, a
  draw, below 128 nothing, else +2.
- Then by its own HP: above 70%, nothing more; below 40%, -2; from 40% to 70%, a draw, below the move's odds nothing,
  else -2. The odds are 40 for Attack and 70 for Special Attack.

`confirmed` by `battle_turns.py`'s raise cases, Meditate (96) and Growth (74) beside Tackle under flags 0x07, at stage 6
or 9 and HP 100%, 60% or 30%: 43 cases, 129 of 129 turns the same; without the ladder, 0 of 43.

Attack up two stages (effect 50: Swords Dance) takes the same block as effect 10, with odds 40
(`~/pt-explainer/out/flag2-stat.txt`, 0xCC6). `confirmed` by the swords2 cases, Swords Dance beside Tackle under flags
0x07 at HP 100%, 70%, 60%, 55%, 45% and 30%, its Attack at +0 or +3: 40 cases, 120 of 120 turns the same; with the odds
70, 108 of 113.

### Defence raises, Agility and Reflect

The explainer's reading (`~/pt-explainer/out/ai-flag2-part4.txt`, D, F and G); "the target's last move" is as in
battle.md, The last move's class:

- Defence up one or two stages (effects 11 and 51: Harden, Withdraw, Barrier, Acid Armor, Iron Defense): the stage
  step above, with Defence. Then at its own HP 70% or more, a draw: below 200 nothing more. Then below 40%, -2. Else by
  the target's last move: none or of power 0, a draw for -2 at 60; special, -2 with no draw; physical, a draw at 60 and,
  when it passes, another for -2 at 60.
- Calm Mind (effect 211) and Amnesia (effect 54, Sp. Def up two stages): as Defence up, with Sp. Def, and the last
  move's branches swapped: physical, -2 with no draw; special, the two draws (`~/pt-explainer/out/flag2-stat.txt`,
  the block for Sp. Def up).
- Speed up two stages (effect 52: Agility, Rock Polish): with the target the faster, a draw for +3 at 70; else -3. At
  equal speeds the order test draws once and takes the second branch (Recharge).
- Reflect (effect 65): below half its own HP, -2 and nothing more; at 90% or more, a draw for +1 at 128; then with the
  target's last move physical (or none), a draw for +1 at 64.
- Light Screen (effect 35): as Reflect, with the target's last move special.

`confirmed` by `battle_turns.py`'s guard cases beside Tackle under flags 0x07: Harden and Barrier at HP 100%, 80%,
50% or 30% and Reflect at 100%, 70% or 40%, the player using Ember, Tackle or Growl; Agility with the trainer's
Pokémon slower, faster and as fast: 84 cases, 252 of 252 turns the same. Each part switched off in turn: 128 of 171,
203 of 220, 189 of 213; the Defence step's special and physical branches swapped, 232 of 243. Light Screen by the
screen cases, the same HPs and player moves: 27 cases, 81 of 81 turns the same; without the special-move draw, 69 of
75; without the high-HP draw, 54 of 63. Calm Mind by the guard-calm cases, the same HPs and player moves as Harden's: 22
cases, 66 of 66 turns the same; with Defence up's branches instead, 55 of 61. Amnesia (133) by the guard-amnesia
cases, the same way: 20 cases, 60 of 60 turns the same; with Defence up's branches instead, 50 of 56.

**Not measured:** the other raises under flag 2 (Attack or Special Attack two stages and more, Special Defence one stage,
accuracy, evasion, and moves that raise more than one stat), which the engine refuses.
