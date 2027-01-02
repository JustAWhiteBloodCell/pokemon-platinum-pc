# Battles: move effects, continued

More move effects the engine plays, as measured: [battle-moves.md](battle-moves.md) holds the rest and its
conventions. The battle states, the battler layout, the generator and the terms are in [battle.md](battle.md).

## Miracle Eye

**Effect 216** (Miracle Eye 357):

| Rule | Value |
|---|---|
| Draws | none |
| Fails | never, a second use too |
| Mark | bit 0x00400000 of the target's move-effect word |
| Passes | one for its message and one at its end, as Foresight |
| Accuracy against a marked target | a raised evasion counts as neutral; a lowered one still counts |

The trainer's AI:

| Flag | Target | Score |
|---|---|---|
| 0 | already marked | −10 |
| 2 | Dark (either type) | a draw at 80, and past it a second at 80 for +2 |
| 2 | evasion at +3 or more | one draw at 80 for +2 |
| 2 | any other | −2 |

`confirmed`: `battle_turns.py`'s eye cases, the player's Miracle Eye every turn against the trainer's Tackle, and the
trainer's beside Tackle under flags 0x01, 0x05 and 0x07 at the player's Pokémon as it is, made Dark, or with its
evasion at +3: 40 cases, 200 of 200 turns the same.

| Engine changed | Turns the same |
|---|---|
| without flag 2's block | 84 of 108 |
| with the evasion counted | 164 of 175 |
| without flag 0's −10 | 112 of 137 |
| with one draw at a Dark target | 163 of 171 |

| Case | Confidence | Evidence |
|---|---|---|
| A double battle plays the move the same | `confirmed` | `battle_doubles.py`'s `sight-` cases, both sides' at targets with their evasion at +3, and both foes' beside Tackle: 60 of 60 turns |
| A Psychic move at a marked Dark target is refused; the explainer reads that the chart's Dark row of 0 is skipped | `likely` | explainer |

## Worry Seed

**Effect 247** (Worry Seed 388, Grass, status, accuracy 100, at one chosen battler). Source:
`~/pt-explainer/out/effect-247.txt`.

| Rule | Value |
|---|---|
| Effect | the target's ability becomes Insomnia |
| Fails, after the accuracy draw | at Truant, at Multitype, or at a target holding the Griseous Orb (item 112) |
| Target that already has Insomnia | takes it again |
| Passes | one if it takes, and one at the end; no draw |
| How long | the ability stays until the battler leaves (`guess`) |

Flag 0, `likely` from the explainer (no record's choice turns on it): it loads the target's ability, and -10 for:
- Truant, Insomnia, Vital Spirit or Multitype;
- a sleeping target not seen using Sleep Talk or Snore (battle.md, The AI's seen moves).

`confirmed`: `battle_doubles.py`'s worryseed cases, the same shape as Payback's: 72 of 72 turns the same. Without the
ability change, 61 of them are the same.

Flag 2 (`~/pt-explainer/out/flag2-batch-247.txt`); nothing ends it early:
1. At its own HP of 50% or more, a draw at 128 for +1.
2. Then a draw at 64 for +1.

`confirmed`: `battle_turns.py`'s worry cases, the trainer's Worry Seed beside Tackle under flags 0x05 and 0x07 at 200,
100 and 40 of its 200 HP: 23 cases, 138 of 138 turns the same. Its +1 first at a target seen using Rest is refused:
Rest leaves the target asleep, where Worry Seed itself is refused.

**Not measured:** a sleeping target (refused: whether and when it wakes); a substitute.

## Foresight

**Effect 113** (Foresight, Odor Sleuth):

| Rule | Value |
|---|---|
| Draws | none |
| Fails | never |
| Mark | bit 0x20000000 of the target's condition word |
| Type chart against that target | from then on the rows after its mark are skipped, so Normal and Fighting moves hit a Ghost type |
| Passes | one for its message and one at its end, as Lucky Chant |

`confirmed`: `battle_turns.py`'s foresight cases, the player's Foresight against the wild Starly, the trainer's
Pokémon's beside Tackle, and the Starly's Foresight beside Tackle against a Ghost-type player, whose Tackle then hits:
18 cases, 144 of 144 turns the same.

Against an identified target a raised evasion counts as neutral in the accuracy draw, as against one Miracle Eye
marked. Flag 2 (`~/pt-explainer/out/flag2-batch-247.txt`):
1. With the AI's own battler a Ghost type, a draw at 80 and past it a second at 80 for +2.
2. Else at a target with its evasion at +3 or more, one draw at 80 for +2.
3. Else −2.

`confirmed`: `battle_turns.py`'s sight cases, the trainer's Foresight beside Tackle under flags 0x05 and 0x07, as it
is, made a Ghost itself, at a Ghost-type player, or at the player with its evasion at +3: 31 cases, 155 of 155 turns
the same.

| Engine changed | Turns the same |
|---|---|
| without flag 2's block | 39 of 63 |
| with the Ghost test on the target's types | 80 of 95 |
| with the evasion counted | 137 of 143 |

## Fury Cutter

**Effect 119** (Fury Cutter 210, Bug, physical, power 10, accuracy 95) strikes as plain damage at its power doubled
for each hit in a row before it, up to 16 times (160).

| Rule | Value |
|---|---|
| The game's count | 1 to 5, in battler +0x88 bits 18-20 |
| The engine's count | the hits before, 0 to 4, in `BattleState::furyCuts` |
| Clears it | a miss; a turn the battler does not move; a miss by another damaging move |
| Leaves it | another move's hit |
| Where the game clears it | in the same routine as Rollout's lock (`~/pt-explainer/out/effects-41-32-119-193-225.txt`) |
| The AI's estimate | at its base power (`likely`) |
| Flag 2 | no block for it |

`confirmed`: `battle_doubles.py`'s furycutter cases, the same shape as Dragon Rage's: 72 of 72 turns the same. And
`battle_turns.py`'s cutter7 cases, the trainer's Fury Cutter beside Tackle under flags 0x07: 10 cases, 60 of 60 turns
the same.

| Engine changed | Cases | Turns the same |
|---|---|---|
| without the doubling | furycutter | 21 of 72 |
| with the power at most 40 | furycutter | 39 of 72 |
| with a miss keeping the count | furycutter | 60 of 72 |
| with a missed Tackle keeping the count | cutter7 | 58 of 59 |

**Not measured:** a failed status move between two Fury Cutters (the engine keeps the count). A switch (`guess`: the
count goes).

## Magic Coat

**Effect 183** (Magic Coat 277, priority +4, target field 0x01). Source: `~/pt-explainer/out/magic-coat-183.txt`.

| Rule | Value |
|---|---|
| Draws | none |
| Fails | when its user is the last to act this turn |
| Otherwise | marks the user for the rest of the turn, with a pass |
| End | a pass |

`confirmed`: `battle_turns.py`'s coat-wild cases, the wild Starly's Magic Coat beside Tackle against the player's
Tackle, which it does not bounce: 8 cases, 48 of 48 turns the same. Without the pass as it takes, 7 of 15.
The failure as the last to act: `confirmed` by the lastact cases (battle-moves.md, Protect and Detect), after an action
that is not a move; no turn of moves in a single battle reaches it at +4.

**Not measured, refused by the engine:** the bounce of a move whose flags byte has 0x04 (the explainer reads that it
goes back at its user as a new use, `likely`). [A double battle](battle-doubles.md#moves-that-play-as-in-a-single-battle) plays the rest the same.

Flag 2's block is read (`likely`): at a target at 30% or less a draw at 100, then −1; on the first turn +1. Its AI
under flag 2 is refused with the other status moves not measured.

## Metal Burst

**Effect 227** (Metal Burst 368, Steel, physical, power 1, target field 0x01) plays as Counter. Source:
`~/pt-explainer/out/story-batch2-c.txt`.

| Rule | Value |
|---|---|
| Damage | 15/10 of the last hit of either class the user took this turn |
| Target | the foe that dealt it |
| Critical or random factor | none |
| Draws | one accuracy draw |
| With no such hit | fails as a miss |
| Passes | one after a hit, and one at the end |

`confirmed`: `battle_turns.py`'s burst cases, the player's Metal Burst every turn against the wild Starly's Tackle and
Growl, slower than it or faster: 15 cases, 75 of 75 turns the same. At twice the hit, 46 of 53.

The trainer's AI (`~/pt-explainer/out/metal-burst-ai.txt`) estimates it at 0, as Counter. Flag 0 gives −10 when the
AI's battler is faster. Flag 2:
1. −1 at a target asleep, infatuated, confused, or seen using a move of effect 185, 170 or 78 (moves that go last).
2. Else at its own HP of 30% or less a draw at 10 for −1; at 50% or less a draw at 100 for −1.
3. Then a draw at 192 for +1.

`confirmed`: `battle_turns.py`'s burst7 cases, the trainer's Metal Burst beside Tackle under flags 0x07, faster,
slower, slower at 50 and 20 of 200 HP, and slower at a sleeping player: 24 cases, 96 of 96 turns the same.

| Engine changed | Turns the same |
|---|---|
| without the draw at 192 | 15 of 39 |
| without either HP draw | 56 of 66 |
| without flag 0's −10 | 82 of 86 |

**Not measured, refused by the engine:** the battler that hit it down; a type it cannot touch or Wonder Guard; a
double battle. For the AI: hold effect 107 on either battler.

At equal speeds flag 0's compare draws once, and an odd draw reads the AI as the one not first, so no -10: `even-368` of
`battle_cases_late.py` ([The order test at equal speeds](battle-moves.md#the-order-test-at-equal-speeds)).

At a Taunted target flag 2 draws once at 100 for +1, and once more when the target's last move had power.
`confirmed`: `battle_turns.py`'s bursttaunt cases, Metal Burst beside Taunt and Tackle under flags 0x07: 12 cases, 72
of 72 turns the same.

## Present

**Effect 122** (Present 217) makes one draw before the accuracy draw and keeps its low byte. Source:
`~/pt-explainer/out/present-conversion2-miracleeye.txt`.

| Low byte | Effect |
|---|---|
| below 102 | a hit of power 40 |
| 102 to 177 | a hit of power 80 |
| 178 to 203 | a hit of power 120 |
| 204 or more | heals the target by a quarter of its maximum HP, at least 1 |

The hits play as any hit. The heal: an accuracy draw, then no critical or damage draws; a pass if it heals and one at
the end. At full HP it heals nothing.

`confirmed`: `battle_turns.py`'s present cases, the player's Present against the wild Starly at 200 and at 120 of 200
HP: 14 cases, 70 of 70 turns the same.

| Engine changed | Turns the same |
|---|---|
| with no heal | 44 of 53 |
| with no heal band | 32 of 43 |
| with the 40 and 80 bands swapped | 7 of 21 |

The AI: [flag 2's choice](battle-moves-4.md#what-the-trainers-past-the-league-choose).

**Not measured, refused by the engine:** the trainer AI with it at Wonder Guard; a target under Heal Block (Heal
Block is not played).

## Conversion 2

**Effect 93** (Conversion 2, 176). Sources: `~/pt-explainer/out/present-conversion2-miracleeye.txt`,
`conversion2-record.txt`.

The record each battler keeps: the last move aimed at it and that move's type (Normal under its user's Normalize).

| Event | Record |
|---|---|
| A move at one battler or at the foes lands, status moves too | written |
| That move misses, has no effect (a damaging move at a type it cannot touch) or fails | cleared |
| A move at its user, a side or the field | clears the record of the battler its action names |
| Anything else | does not clear it |

The move:
1. It fails with Multitype or with no record.
2. Otherwise up to 1000 draws, each modulo 112: a raw row of the type table, its two marks counted.
3. The first row of the recorded type with a factor of 5 or less, at a type the user does not have, gives the user
   that type for both of its types.
4. After 1000 misses it takes the first such row in table order, with no draw.
5. A pass if it takes and one at the end.

The trainer's AI has no block for it.

`confirmed`: `battle_turns.py`'s conv2 cases. They are the player's Conversion 2 against the wild Starly's Tackle and
Growl, against Ember, and slower at +6 evasion so the foe misses; and the trainer's beside Tackle under flags 0x07: 23
cases, 115 of 115 turns the same.

| Engine changed | Turns the same |
|---|---|
| with no clear on a move of no effect | 79 of 82 |
| with a write on a miss | 93 of 99 |
| with no write by a status move | 55 of 65 |

**Not measured, refused by the engine:** a record of a two-turn move (the game fails while that
move's user still charges), and of Struggle, Weather Ball, Judgment or Natural Gift, whose recorded type the engine
does not keep. The 1000-draw limit and the scan after it, `likely`: no record reaches them.

## Dive

**Effect 255** (Dive 291) is Dig's two turns with the user under water:

| Rule | Value |
|---|---|
| Lock, passes and PP | as Dig (no PP on the second turn) |
| Mark | bit 0x40000 of the move-effect word, from the first turn to the strike |
| Second turn | a plain hit |
| A foe's move at the user under water | misses after its accuracy draw |
| Surf and Whirlpool at the user under water | strike it at double power |
| The trainer's AI under flags 0 and 1 | scores it as a plain damaging move |

`confirmed`: `battle_turns.py`'s dive cases. They are the player's Dive against the wild Starly's Tackle and against
its Surf, the Starly's beside Tackle against the player's Tackle, and the trainer's beside Tackle under flags 0x01 and
0x03: 28 cases, 224 of 224 turns the same. With Tackle reaching under water, 111 of 128; with Surf not doubled, 184 of
189.

**Not measured, refused by the engine:** as for Dig; and the trainer AI with it under flag 2, whose block for it is
not read.

## Fly

**Effect 155** (Fly 19) is Bounce's two turns ([battle-moves.md](battle-moves.md#bounce)) with a plain hit for the
strike:

| Turn | What happens |
|---|---|
| First | up, with the PP spent, no draw, and bit 0x40 of the move-effect word |
| Second | down, with no PP |

What reaches a battler up in Bounce reaches one up in Fly: Gust at double power; Twister, Thunder and Sky Uppercut
(`likely`: not run). Protect makes the strike miss, and the user is down again.

`confirmed`: `battle_turns.py`'s fly cases, 474 of 474 turns the same. They are the player's Fly, moving first and
last, against the wild Starly's Tackle, Gust, Earthquake, Surf, Growl and Protect, at a type it cannot touch and while
paralysed; the Starly's beside Tackle and beside three other moves; and a trainer's beside Tackle under flags 0x01,
0x03 and 0x07. With Fly not counted as in the air, 51 of 128; with PP spent on the second turn, 89 of 166.

**What brings a hidden battler back without its strike** (`confirmed` by the paralysed, hidden-user and hidden-yawn
cases):

| Cause | Result |
|---|---|
| Full paralysis, or a hit on itself in confusion | one more pass; the lock and the mark gone; the PP not given back |
| Sleep from Yawn | at once, at that turn's end |

A battler that knows two such moves uses the one whose mark it carries (`kLocks`). Fly and Bounce share a mark, so the
engine refuses either by a battler that knows both.

## Shadow Force

**Effect 272** (Shadow Force 467) is the same two turns with a mark of its own, 0x20000000, and a plain hit.

| Rule | Value |
|---|---|
| A move at the user while it is away | misses, those that reach Bounce, Dig and Dive too |
| A protection | does not stop the strike |

`confirmed`: `battle_turns.py`'s shadow cases, the same ones as Fly's, 480 of 480 turns the same, and four more beside
Giratina's other three moves, 32 of 32. With moves reaching the user, 76 of 151; with a protection stopping the
strike, 466 of 472.

`likely`, the explainer's reading: a hit lifts the target's protection for the rest of the turn, with message 1243. The
engine lifts it; only a double battle can show it, and none was run.

**The trainer's AI** scores both under flag 2 with Dig's block (battle-moves.md, Dig, The trainer's AI), but for one
rule: a target seen using Protect gives -1 to Fly and nothing to Shadow Force. `confirmed` by the charge cases.

| Engine changed | Turns the same |
|---|---|
| without the block | 430 of 441 (Fly), 420 of 435 (Shadow Force) |
| with the -1 for Shadow Force | 472 of 476 |

**Not measured, refused by the engine:** as for Bounce. The message of 1243 is not shown. The battle screen's lines,
sounds and sprites of both: battle-view.md, Two-turn moves.

## What misses a hidden battler

A move at a battler away in Bounce, Fly, Dig, Dive or Shadow Force that does not reach it:
1. makes the draws it makes before its accuracy test;
2. then the accuracy draw;
3. and misses with one pass.

A move whose accuracy is 0 in its data has no such draw: Swift, Yawn and Mean Look miss with none.

`confirmed`: `battle_turns.py`'s hidden cases, 252 of 252 turns the same: Thunder Wave, Toxic, Leech Seed, Confuse
Ray, Sing, Swagger, DoubleSlap, Roar, Taunt, Mean Look, Giga Drain, Night Shade, Will-O-Wisp, Swift, Attract, Disable,
Encore, Yawn, Super Fang, Guillotine and Counter at the player up in Fly. With an accuracy draw for the moves of
accuracy 0, 234 of 240. The engine gives every other status move at a chosen target the same rule in a single battle
(`likely`).

Rollout and Ice Ball, SolarBeam's strike, U-turn, Pursuit, Fury Cutter, Payback, Knock Off, Brick Break and Giga Drain follow it
too. Rollout's miss ends its chain. `confirmed`: `battle_turns.py`'s hidden-from and hidden-roll cases, each from a faster and a
slower user at a wild Starly with Dig, and Rollout at Shadow Force, Fly and by the foe at Dig: 56 cases, 296 of 296 turns the
same; with a miss that keeps the chain, 24 cases differ.

**Future Sight** can be used at a hidden battler as at any other: it aims at the slot. Landing while the battler there
is away, it makes its accuracy draw and misses; the countdown and the slot are free again.

| Case | Confidence | Evidence |
|---|---|---|
| Single battle | `confirmed` | `battle_turns.py`'s away-future cases, the player's Future Sight every turn at the wild Starly with Fly, Shadow Force and Dig, 96 of 96 turns the same; with the landing as a hit, 36 of 46 |
| Double battle: the use is refused; the landing's miss | `likely` | |

**The player's other actions at a hidden foe.** No draw opens the choice, since the foe is not asked.

| Action | Result | Evidence |
|---|---|---|
| A ball | refused in the bag, with a message, no draw and no turn; the bag stays open | `confirmed`: `battle_turns.py ball`, the wild Starly away with Fly, Dig and Shadow Force, and the same touches throwing the ball at a Starly in sight |
| An item, a run or a switch | a turn as ever: the foe's strike comes after it, on the Pokémon sent in after a switch | `confirmed`: `battle_turns.py`'s vanish cases, 35 of 35 turns the same, 12 of them runs, of which 3 got away |

**Not measured, refused by the engine:** Self-Destruct (its two runs drew less than the engine's rule), Memento and
moves of other handlers at a hidden battler, all of these but the plain hits, Rollout, U-turn and the charged strikes in a double
battle, and No Guard on either side.

## Dream Eater

**Effect 8** (Dream Eater 138, Psychic, special, power 100, accuracy 100):

| Target | Effect |
|---|---|
| Sleeping | Absorb's hit and drain (battle.md, Drain): plain damage, then the user regains half the HP the target lost |
| Awake | fails after the accuracy draw, as Feint does |

In a double battle it acts the same at the chosen target.

The trainer AI does not estimate its damage, as for Counter (battle.md, The enemy's choice).

| Flag | Target | Score |
|---|---|---|
| 0 | awake | -10 |
| 2 | resists it | nothing |
| 2 | awake | no draw; its -1 there is the explainer's reading and is `guess` (flag 0's -10 always comes with it) |
| 2 | sleeping | a draw: +3 when the draw's low byte is 51 or more, nothing otherwise |

The explainer read the test as the AI's own status with -1 on a failed draw
(`~/pt-explainer/out/story-batch3-victory-road.txt`); the harness shows the target's sleep and no change.

`confirmed`:
- `battle_turns.py`'s dream cases: the player's at 100 of 200 HP against the wild Starly's Tackle, the Starly asleep
  or awake, and the trainer's beside Tackle under flags 0x01, 0x05 and 0x07, the player asleep or awake and the
  trainer's battler burned or well: 44 cases, 185 of 185 turns the same.
- `battle_doubles.py`'s dream cases: Magnemite's beside Tackle with player battler 0 asleep, and player battler 0's
  beside Tackle at Ralts asleep, or at Ralts awake beside a sleeping Magnemite: 12 cases, 72 of 72 turns the same.

| Engine changed | dream cases (battle_turns.py) | dream cases (battle_doubles.py) |
|---|---|---|
| with the AI's own status read and -1 on a failed draw | 115 of 134 | |
| with no flag 2 draw | 121 of 137 | |
| with no drain | 130 of 146 | 54 of 72 |
| hitting a target that is awake | 160 of 165 | 54 of 72 |

**Not measured, refused by the engine:** the AI at a type it cannot touch,
and under flags past 0, 1, 2 and 7.

## Perish Song: both faint

When both battlers of a wild single battle reach 0 at one turn's end (battle-moves.md, Perish Song) and the player
has a member left:
- both faint, one after the other, and the battle ends as won;
- the player's member left is not sent in;
- the fallen fighter gets no experience.

`confirmed` by `battle_turns.py`'s perish-two cases: the wild Starly's Perish Song beside Tackle against a party of two,
its record taken 1200 frames after the faint, past the second faint (700 to 800 frames after the first), when the
battle has ended: 5 cases, 23 of 23 turns the same. The record then reads freed memory but for the player's HP of 0,
so the replay compares that HP and the battle's end. With the double faint refused as before, 18 of 23 and 5 refused.
`tests/wild_test.cpp` shows the win: no wait, the fighter's experience unchanged; with the member left waited for, it
fails.

**Not measured, refused by the engine:** both at 0 together in a trainer battle or with the player's last member
(O238).

## Flower Gift

Ability 122, Cherrim's (421). Source: `~/pt-explainer/out/flower-gift-snow-cloak.txt`. No draw, nor for the form
change.

| Rule | Confidence |
|---|---|
| While sun holds, its holder's own moves read its Attack x 15 / 10, rounded down, before the stages | the flower cases, below |
| While sun holds, moves at it read its Special Defence x 15 / 10, rounded down, before the stages | the flower cases, below |
| Mold Breaker's user passes over the Special Defence | `likely`, explainer |
| Cloud Nine or Air Lock stops both | `likely`, explainer |
| Its own hit in confusion does not read the raised Attack | `confirmed` |

The form (`likely`, the same file): Cherrim shows its sunny form while sun holds, whatever its ability, tested as a
battler comes in and after each move. The change writes no stat, type or ability, and the multiplier does not read it,
so the engine keeps no form and draws none.

The trainer's AI:

| Part | Rule | Confidence |
|---|---|---|
| Damage estimate | reads the weather as the battle does: Flower Gift | `confirmed` |
| Damage estimate | by the same routine, sun and rain on Fire and Water and sand's Special Defence for Rock | `likely`: the sun cases of battle_doubles.py play with it, and none turns on it |
| Sunny Day with its own Flower Gift, flag 0 | skips Hydration's test and its load, and keeps -8 with sun up | `confirmed` |
| Sunny Day with its own Flower Gift, flag 2 | +1 when no other term does | `confirmed` |
| Sunny Day with its own Flower Gift, flag 7 | +2 beside a partner; refused | `likely` |

`confirmed`: `battle_turns.py`'s flower cases, each battler made Cherrim with Flower Gift: the wild one's Tackle and
Swift against the player's Sunny Day; the player's Tackle or Swift against a trainer's Sunny Day, Tackle and Swift;
the trainer's own under flags 0x01 and 0x07; confused; against a player of a species with two abilities; and under
flags 0x03 with Tackle estimated above Swift only in sun. 66 cases, 392 of 392 turns the same.

| Engine changed | Turns the same |
|---|---|
| without the Attack | 166 of the first 272 |
| without the Special Defence | 231 of the first 272 |
| without flag 2's +1 | 238 of the first 272 |
| with the estimate blind to the weather | 17 of the last 50 |
| with flag 0's load kept | none of the 20 at two abilities |

**Not measured, refused by the engine:** a double battle, where the holder's partner has both (`likely`); Jump Kick's
crash with it.

## Snow Cloak

Ability 81, Froslass's and others'. No draw of its own.

| Rule | Confidence |
|---|---|
| While hail holds, the accuracy of a move at its holder is x 80 / 100, rounded down, at Sand Veil's step | `likely`, explainer: `~/pt-explainer/out/flower-gift-snow-cloak.txt` |
| Mold Breaker's user passes over it | `likely`, the same |
| Its holder takes no loss from hail | |
| The trainer's AI: no term for it with Hail under flags 0 to 2 | |
| The trainer's AI, flag 7: +2 beside a partner; refused | `likely` |

`confirmed`: `battle_turns.py`'s cloak cases, Snow Cloak on the wild Starly using Hail beside Tackle, against the
player's Tackle or Swift; on the player against a trainer's Hail and Tackle; and on the trainer's Pokémon with Hail
beside Tackle under flags 0x07: 40 cases, 240 of 240 turns the same. With the accuracy kept, 163; with the hail's loss
taken, 28.

## Mirror Move under flag 2

The rest of Mirror Move is in [battle-moves.md](battle-moves.md). Flag 2 looks for the target's last move in a list of
47 (`kMirrorWanted`; `~/pt-explainer/out/effects-28-127-181-9.txt`, part 4):

| Target's last move | Order | Score |
|---|---|---|
| in the list | the AI's battler first | a draw, +2 at 128 or more |
| in the list | the target first | nothing, and no draw |
| not in the list, or no last move | | a draw, -1 at 80 or more |

Flags 0 and 1 have no block for it.

`confirmed`: `battle_turns.py`'s mirror-ai7 cases, a trainer's Mirror Move beside Tackle under flags 0x07 against
ExtremeSpeed (in the list) and Tackle (not in it), the player faster and slower: 20 cases, 120 of 120 turns the same.
With no +2, 101; with no order test, 100; with no -1, 72. The other 46 entries of the list are `likely`: no record uses
them.

## Helping Hand in a single battle

It fails, and flag 0 gives it -10; flags 1 and 2 have no term for it. `confirmed`: `battle_turns.py`'s help cases,
Helping Hand beside Tackle for the wild Starly and for a trainer's Pokémon under flags 0x01 and 0x07, and the player's:
15 cases, 90 of 90 turns the same; without the -10, 36 of 47.

## Punishment and Petal Dance under flag 5

| Move | Flag 5 |
|---|---|
| Punishment (table power 1) | draws, as for a status move |
| Petal Dance | draws nothing |

`confirmed`: `battle_turns.py`'s punish-ai21 cases, 33 of 33 turns the same, and its petal-ai21 cases, 40 of 40, each
beside other moves of a trainer's Pokémon under flags 0x21.

## Sky Uppercut

**Effect 207** (Sky Uppercut 327) is a plain hit that also strikes a target up in the air in Bounce or Fly, with its
power as it is there. The AI has no block for it under flags 0, 1, 2 and 5.

`confirmed`: `battle_turns.py`'s upper cases, the player's at the wild Starly, also while it is up in Bounce, and a
trainer's beside Tackle under flags 0x01 and 0x21, against a Normal and a Ghost player: 27 cases, 135 of 135 turns the
same. The strike at a user of Fly is `likely`: no record has one.

## Psywave's estimate

Flag 0's compare (AI command 32) estimates all four of the battler's moves each time. A Psywave among them makes one
draw of the battle's generator per estimate (LR 0x022230D5):

    level x (draw % 11 + 5) / 10

| Compare | Runs |
|---|---|
| for each damaging move flag 0 scores | twice: before its ability loads, and again before the Soundproof load |
| when the target's type is one the move cannot touch | once |
| for a status move | no estimate and no draw |

So Psywave draws while its neighbours are scored too. Flag 2 has no block for Psywave.

`confirmed`:
- the calls and draws of one choice, traced in ten cases;
- `battle_turns.py`'s psywave-ai cases, Psywave beside Tackle for a trainer's Pokémon under flags 0x01 and 0x05, at a
  player it can touch, a Dark one and one of two abilities: 24 cases, 96 of 96 turns the same;
- its psywave-four cases, beside Double-Edge, Heal Bell and Safeguard under flags 0x05: 9 cases, 36 of 36.

With one draw a choice, 0 of the first 24 turns; without flag 2's -5 for Heal Bell with nothing to cure, 1 of the
first 6.

**Not measured, refused by the engine:** Psywave under other flags, with Mold Breaker, and in a double battle.

## Flag 0 at a target of two abilities

Agility, Leaf Storm, Brine, Bounce, Fire Fang, Ice Fang, Helping Hand, Sky Uppercut, Double-Edge and Heal Bell have no
ability branch of their own in flag 0: a damaging one makes the Soundproof load's draw as Tackle does (battle.md, The
AI's ability guess). `confirmed`: `battle_turns.py`'s guess3 cases at Geodude, 17 cases, 51 of 51 turns the same, and
the upper and psywave-four cases.

## Focus Energy, Poison Gas and Fake Out

Jubilife's multi battle gives the foes these three: Stunky has Focus Energy and Poison Gas, Glameow has Fake Out.

| Cases (`battle_doubles.py`) | Battle | Size |
|---|---|---|
| multi-jubilife | that battle as the game sets it | 4 cases, 12 turns each |
| multi-real | the same battlers with their HP raised | 6 cases, 8 turns |

The explainer's reading is `~/pt-explainer/out/effects-47-66-158.txt` (`likely`); the replay confirms what follows.

### Focus Energy

**Focus Energy (effect 47):**

| Rule | Value |
|---|---|
| Draws | none at all, not even for accuracy |
| Effect | sets the user's focus bit (condition bit 0x100000), with two passes |
| Fails | when the bit is already set |
| A focused battler's moves | a critical hit at odds of 1 in 4 (the stage-2 row of the odds table, 16, 8, 4, 3, 2) |
| An unfocused battler's moves | 1 in 16 |
| The critical-hit draw | made either way |

The trainer's AI under flag 2 has no block for it, nor do flags 3, 4, 6, 8 and 9 (the explainer's scan, `likely`):
`battle_turns.py`'s focus2 cases, Focus Energy beside Tackle under flags 0x07, 10 cases, 30 of 30 turns the same.

### Poison Gas

**Poison Gas (effect 66):**
1. One accuracy draw at its one target.
2. If it lands, status 0x08 (poisoned), with a pass.
3. The end pass.

A target with a status already is not changed. The explainer reads it as failing at Immunity, a Poison or Steel type
and Safeguard; the cases do not meet those, and the engine refuses them.

### Fake Out

**Fake Out (effect 158):**

| Rule | Value |
|---|---|
| Priority, power | +1, 40 |
| Damage | as plain damage: the critical-hit draw, the random factor, accuracy |
| Flinch | a draw at 100%, made even when the target has already moved |
| Works | only on its user's first turn in play |

The game compares a turn number stored when the battler came in with the battle's turn count (battler +0x94 and the
context's +0x150, `guess` for which number each is). The engine keeps the turn each battler came in on
(`BattleState::arrived`, saved). After that turn the move fails: its accuracy draw is made and no other, and the game says
"But it failed!" (796). `confirmed`: `battle_turns.py`'s untouched-fakeout cases, three turns of it at the wild Starly,
9 of 9 turns the same; with no draw all 3 cases differ.

### The AI

Under flags 0, 1 and 7 (the multi battle's foes and partner), `confirmed` by the replay:

| Flag | Rule |
|---|---|
| 0 | -10 to Focus Energy when its user is focused |
| 0 | -10 to Fake Out after its user's first turn |
| 0 | -10 to Poison Gas at a target with a status or of the Poison or Steel type |
| 0, ability loads | Focus Energy and Fake Out as for plain damage |
| 0, ability loads | Poison Gas loads twice more, once for Immunity, Magic Guard, Poison Heal and Leaf Guard and once for Hydration, unless the target is Poison or Steel (battle.md, The AI's ability guess) |
| 1 and 7 | score Fake Out as any damaging move |

Flag 5 makes no draw for Fake Out, as for any damaging move with a damage estimate. `confirmed`: `battle_turns.py`'s
fakeout21 cases, Fake Out beside Tackle under flags 0x21, five turns: 35 of 35 turns the same; with flag 5's draw for
it, 0 of 7.

The engine refuses these three effects under any other flag (flag 3 draws for them, the explainer reads), and Poison
Gas at a target with any ability flag 0 tests.

### Replay

- The cases' 84 turns are all the same, among them the faints the engine once refused (a multi-hit move's faint and
  battler 2 fainting from poison: Double battles, The end).
- In multi-jubilife0's last turn the partner takes Absorb at Stunky, as the engine does: the harness read the choice
  after the battle had freed its memory, and now reads a battle's last choices as its first move draws.
- Three records (multi-real3, multi-jubilife1 and 2) end with battler 0 knocked out and its replacement sent in: the
  game stops after the send-out message, so no turn follows (open item O106).

## Flare Blitz and Head Smash

Sources: `~/pt-explainer/out/story-batch4-league-225-227.txt`, `story-batch3-victory-road.txt`.

| Move | Damage | After a hit |
|---|---|---|
| **Effect 253** (Flare Blitz) | as plain damage | the user loses a third of the HP the target lost, as Brave Bird; then the burn chance of [Burn and poison](battle.md#burn-and-poison) (10%) with its one draw |
| **Effect 269** (Head Smash) | as plain damage | the user loses half instead, with no chance |

A frozen user thaws to use Flare Blitz (battle.md, Freeze). Neither recoils with Rock Head or Magic Guard.

Flag 2 has one block for effects 48, 198, 253, 262 and 269 (`~/pt-explainer/out/ai-flag2-part1.txt`, block 0x2056):

| Case | Score |
|---|---|
| a target the move hurts half or less | nothing |
| otherwise, the AI's own ability Rock Head or Magic Guard | +1, with no draw (`likely`: no case has had it decide a choice) |

Flags 0, 1 and 7 have no block for them. The AI never estimates Head Smash's damage
(`~/pt-explainer/out/ai-head-smash-269.txt`: overlay 14's list at 0x0222EE90), so it is never the strongest move and a
weaker move beside it takes no -1.

`confirmed` by `battle_turns.py`'s recoil2 cases, the trainer's Chimchar with Flare Blitz, Head Smash or Take Down
beside Tackle under flags 0x07, at a plain Turtwig, one of a type that resists the move, and with the Chimchar made
Rock Head:
- Flare Blitz 12 cases and Take Down 12: 103 turns played, all the same, with the burns and the recoils.
- Head Smash 34 cases: 136 of 136 turns the same, Head Smash used on 90 and Tackle on the rest by the pick draw of the
  tie. Head Smash estimated as Flare Blitz (Tackle at -1): 4 of 4 first turns differed.

Reckless and recoil that knocks the user out: Recoil.

## Brick Break

**Effect 186** (Brick Break) is plain damage with the usual draws.

| Rule | Value |
|---|---|
| When its accuracy test passes at a standing target, before the damage | the target side's Reflect and Light Screen both end, with no draw |
| So | the screens never lower its damage |
| A target of a type it cannot touch | still loses them |
| A miss | leaves them |

`confirmed`: `battle_turns.py`'s brick cases, the trainer's Brick Break against the player's Reflect, forced or chosen
under flags 0x01 and 0x07, at a Ghost player, at a player with evasion +6, and the player's against the trainer's
Reflect: 24 cases, 144 of 144 turns the same.

| Engine changed | Result |
|---|---|
| with a pass at the break | the generator 2 draws ahead at the break |
| with no break | 29 of 53 turns the same |
| with a miss breaking them | 2 draws ahead after a miss |
| with a Ghost keeping them | 2 draws behind |

The explainer's reading had a miss break them and a Ghost keep them (`guess`); the records show the reverse.

**The AI's flag 2** adds 1 to Brick Break at a target side with Reflect or Light Screen up, with no draw.
`confirmed`: the brick-strength cases, the trainer's Brick Break beside Strength under flags 0x07 against the player's
Reflect: 6 cases, 36 of 36 turns the same; without the term, 10 of 16. Flags 0x01 and 0x07 have no other term for it.

In a double battle it ends both screens of its target's side by the same rules, and a partner's move after it meets none.
`confirmed`: `battle_doubles.py`'s `brick-` cases (the player's at Reflect or Light Screen, at a Ghost, and missing; the
foes' at both screens of the player's side) and its `spear-brick-` cases, the Spear Pillar battle with partner 619 against
trainers 528 and 407 under their own AI: 27 cases, 108 of 108 turns the same.

| Engine changed, double battles | Turns the same |
|---|---|
| the screens left up | 20 |
| a target it cannot touch keeps them | 102 |
| a miss ends them too | 102 |

The AI's +1 under flag 2 is `likely` in a double battle: no case shows it.

## Stat drops by chance

**Effects 68-73** deal damage as plain damage:

| Effect | Moves | Stage that falls |
|---|---|---|
| 68 | Aurora Beam | attack |
| 69 | Iron Tail | defence |
| 70 | Bubble, Bubble Beam, Rock Tomb, Mud Shot | speed |
| 71 | Mist Ball | special attack |
| 72 | Psychic, Acid, Shadow Ball | special defence |
| 73 | Mud-Slap, Muddy Water, Octazooka | accuracy |

After a hit:
1. One draw from 0x022538B3, the paralysis chance's draw, even at chance 100.
2. Below the chance mod 100, with the target standing, the stage falls by 1.
3. At stage 0, or with Keen Eye (51) against an accuracy drop, nothing changes and nothing shows.

A move aimed at both foes (Bubble, Acid, Muddy Water) makes the draw for each foe after its damage draws, in the speed
order (battle-doubles.md, Double battles: spread moves).

The explainer reads:
- Mist, Clear Body, White Smoke, Hyper Cutter (attack), Shield Dust and a substitute blocking it silently;
- Serene Grace doubling the chance;
- no AI flag naming these effects except flag 2 with effect 70 (Icy Wind, Rock Tomb and Mud Shot), which draws when
  the target would move first.

`confirmed`:
- `battle_turns.py`'s drop cases, Rock Tomb (chance 100), Acid (10) and Iron Tail (30) for the player against the wild
  Starly with Tackle in both slots, Mud-Slap (100) for the Starly beside Tackle, eight turns, to the player's accuracy
  stage 0, and Mud-Slap and Rock Tomb for the trainer's Pokémon beside Tackle (flags 0x23), 300 HP: 32 cases, 204 of
  204 turns the same, 81 drops.
- `battle_doubles.py`'s drop cases, Muddy Water (both foes, 30) and Rock Tomb for the player battlers against the foes
  with Tackle and Growl or Leer, and Mud-Slap and Bubble (both foes, 10) for the foes beside Tackle (flag 7): 12 cases,
  60 of 60 turns the same, 38 drops, among them speed stages in a double battle's turn order.

The synthetic tests cover Keen Eye and a fallen target.

Flag 2's block for effect 70 (`~/pt-explainer/out/ai-flag2-part3.txt`):

| Case | Score |
|---|---|
| a target the move hurts half or less | nothing |
| a move other than Icy Wind, Rock Tomb and Mud Shot | nothing |
| those three, with the target moving first (the order test, operand 1, as Agility's) | a draw for +2 at 70 |
| those three, else | -3 |

`confirmed` by `battle_turns.py`'s slow2 cases, each of the three and Bubble beside Tackle under flags 0x07, by the
order: 34 cases, 102 of 102 turns the same; without the block, 48 of 66.

Clear Body, White Smoke and Hyper Cutter on the target keep the stage ([battle.md](battle.md#stat-stage-moves)). Shield Dust
and Serene Grace: [Abilities at an added chance](battle.md#abilities).

## Feint

**Effect 223** (Feint 364, power 50, priority 2). Source: `~/pt-explainer/out/effect-223.txt`.

| Target | Effect |
|---|---|
| protected itself this turn (bit 0x04 of the target's word at ctx+0x1D4 + 0x40 x target) | deals damage, lifting the protection, and then is plain damage |
| any other | fails: one draw at 0x0224F231, the accuracy draw, then the pass at the end |

The AI scores it as plain damage: two loads under flag 0, its estimate under flags 1 and 7.

`confirmed`: `battle_doubles.py`'s feint cases, Feint beside Tackle for the player battlers against Tackle and Growl or
Leer, and for Magnemite and Ralts, six turns at 300 HP: 12 cases, 72 of 72 turns the same, every foe choice the game's.

Feint at a protected target is measured with Protect (see battle-moves.md, Protect and Detect).

**The trainer's AI under flag 2** (`~/pt-explainer/out/ai-198-148-223.txt`), in order:
1. Unless the AI has seen the target use a move of Protect's effect, a draw: 64 or more ends the block.
2. When the AI's own battler wears a stalling mark (as for Protect: bad poison, Curse, infatuation, Leech Seed, Yawn),
   a draw for +1 at 128.
3. Then by the target's Protect uses in a row, counted only when its last move was Protect, Detect or Endure:

| Uses in a row | Score |
|---|---|
| 0 or 2 | a draw for +1 at 128 |
| 1 | a draw for +1 at 192 |
| 3 | -2 |

At a target below full HP the game first reads the item the AI has recorded for it (Leftovers and Black Sludge take
the draw at 128); the engine refuses a hurt target holding an item.

`confirmed` by `battle_turns.py`'s feint cases, Feint beside Tackle under flags 0x07, at a player using Tackle or
Protect, and with the trainer's Pokémon badly poisoned: 16 cases, 64 of 64 turns the same; without the block, 0 of 16.
With the stalling draw ending the block, as the explainer first read it, 63 of 69 in five-turn cases.

Flag 5 (`~/pt-explainer/out/ai-flag5-and-232.txt`):

| Move | Flag 5 |
|---|---|
| Feint, which the AI estimates as a damaging move | no draw |
| a status move | its one draw, +2 at 100 or more |
| a damaging move the AI estimates at 0 (Magnitude, Sucker Punch, Self-Destruct, Low Kick, Grass Knot) | its one draw, +2 at 100 or more |

`confirmed` by `battle_turns.py`'s chant5 cases, Mud Sport, Feint, Protect, Sandstorm or Magnitude beside Tackle under
flags 0x21, Feint at a player using Tackle or Protect: 36 cases, 144 of 144 turns the same; without flag 5's draw, 48
of 54 for Mud Sport and Feint; with Magnitude taken as estimated (no draw), 0 of its 6 cases. The same for
Self-Destruct (its user at level 2, its copy sent in after), Low Kick and Grass Knot: 18 cases, 72 of 72 turns the
same.

**Not measured:** flag 3's draw for it (refused); the recorded item.

## Slash

**Effect 43** (Karate Chop 2, Razor Leaf 75, Crabhammer 152, Slash 163, Cross Chop 238 and nine more) deals damage as
plain damage with the critical stage one higher. Source: `~/pt-explainer/out/crit-spread.txt`.

The stage (command 38, 0x0225AEE4):

| Part | Value |
|---|---|
| Sum | a move field (ctx+0x214C), plus Focus Energy's 2, plus Super Luck's 1, plus (refused by the engine) Scope Lens or Razor Claw, and the Stick and Lucky Punch |
| Limit | at most 4 |
| Odds | from the table at 0x0226EBA0: 1 in 16, 8, 4, 3, 2 |
| Effect 43 | adds 1 to the move field each time its script runs |
| The field's clear | only at the end of the action |

So a move that reaches two foes has stage 1 at the first and stage 2 at the second (Razor Leaf: 1 in 8, then 1 in 4).
Battle Armor, Shell Armor, Sniper and Super Luck: [battle.md](battle.md#critical-hits-and-abilities).

`confirmed`: `battle_doubles.py`'s keen cases, Razor Leaf and Slash for the player battlers against Tackle and Growl or
Leer, Karate Chop and Slash for Magnemite and Ralts, eight turns at 300 HP: 12 cases, 96 of 96 turns the same, 36
critical hits. Three of the 96 turns differ with a stage of 1 at Razor Leaf's second target, and match with 2: its
draws there were 12 mod 16.

**The AI's flag 2** scores effect 43 by its effectiveness on the target (the explainer's reading,
`~/pt-explainer/out/partner-pick-607.txt`):

| Effectiveness | Score |
|---|---|
| resisted or immune | nothing |
| super effective | a chance draw for +1 (low byte 128 or more) |
| neutral | a first draw that must pass at 128 before that one, so 1 or 2 draws |

`confirmed` by count and choice in the barry cases (battle-doubles.md, Multi battles: the partner's replacement):
Barry's Heracross, flags 0x07, with Night Slash against Glameow takes its two draws before flag 7's, and the turns
replay with them; without the term, the partner's choice and the foes' targets differ.

**Not measured:** a third target (the explainer reads stage 3); the items, refused.

## Cross Poison

**Effect 209** (Cross Poison 440, Poison Tail 342) deals damage as plain damage with a critical hit one stage likelier,
as Slash, and then a chance to poison, as Poison Sting: the move's 10% draw, after the hit. The explainer reads it in
`~/pt-explainer/out/story-batch2-d.txt`.

The trainer's AI scores it as plain damage under flags 0 and 1. Flag 2 (`~/pt-explainer/out/places-near-batch1.txt`
§5, block 0x10E8):

| Target | Score |
|---|---|
| it is not very effective on | nothing |
| it is super effective on | a draw at 128 for +1 |
| even | a draw at 128, and only when it passes a second draw at 128 for +1 |

`confirmed`: `battle_turns.py`'s cross cases, the player's Cross Poison against the wild Starly using Tackle, four
turns, and the trainer's beside Tackle under flags 0x07 at a Grass, Normal or Rock player: 32 cases, 104 of 104 turns
the same, 12 of them critical hits.

| Engine changed | Result |
|---|---|
| with the critical stage not raised | 92 of 97 turns the same |
| with a burn in place of the poison | 77 of 88 turns the same |
| without flag 2's block | 16 cases differ |

**Not measured:** Poison Tail itself (`likely` the same); the AI's term for a user that knows move 244 (`guess` from
the explainer).

## Super Fang

**Super Fang** (162, effect 40) takes half the target's HP, rounded down, at least 1, as the fixed-damage moves do:
one accuracy draw, no critical-hit or damage draws, and a pass after a hit
(`~/pt-explainer/out/draws-208-215-sunyshore-tower.txt`).

Flag 0 scores it with Bide's block, 0x450: the immune test, then the target's ability loaded for Wonder Guard
(`~/pt-explainer/out/ai-flag2-part1.txt`, point 3). At a type it cannot touch: -10
([the cases](battle-moves-4.md#what-the-trainers-past-the-league-choose)). The engine refuses it at Wonder Guard.

`confirmed`: `battle_turns.py`'s fang cases, the player's Super Fang at a wild Pokemon at 200, 51 and 1 HP, and a
trainer's Pokemon with Super Fang and Tackle under flags 0x01 against the player at 200 or 3 HP: 150 of 150 turns the
same (with the cases the prefix also picks); a third of the HP instead, 119 of 127.

Flag 2 (block 0x10C9, which Horn Drill's tail shares):

| Target | Score | Confidence |
|---|---|---|
| at half its HP or less | −1, and nothing else | the fang2 cases, below |
| above half, badly poisoned (status 0x80), cursed (+0x70 0x10000000), infatuated (+0x70 0xF0000) or with +0x80 0x20 | a draw: 128 or more gives +1; the engine refuses that branch | `likely`: `~/pt-explainer/out/story-batch2-d.txt` |

`confirmed`: the fang2 cases, Super Fang and Tackle under flags 0x05 against the player at 200 and at 100 of 200 HP: 28
of 28 turns the same; without the −1, 14 of 18.

## Thief and Covet

**Effect 105** (Thief 168, Covet 343) is a hit with no draw of its own: accuracy, critical hit and roll as for any hit.
Then the user takes its target's held item, with these exceptions:

| Case | Takes nothing | Confidence |
|---|---|---|
| Foes' side in a story battle | never takes: the steal command refuses a side-1 attacker unless the battle type has 0x04 or 0x80 | `likely`, explainer: `~/pt-explainer/out/thief-covet-105.txt` |
| Player's side | when the user holds an item, or the target holds none, Mail, or the Griseous Orb, or has Sticky Hold or Multitype | the explainer's reading |

The AI scores it as a hit under flags 0, 1 and 7; flag 2 has a block of its own ([flag 2's choice](battle-moves-4.md#what-the-trainers-past-the-league-choose)).

`confirmed` for the foes' side and the player's taking nothing: `battle_turns.py`'s thief cases, the wild Starly's
Covet beside Tackle and the trainer's Thief beside Tackle under flag 0x01, the player holding Soothe Bell (at battler
+0x78) or nothing, and the player's Thief at the Starly, holding Soothe Bell: 20 cases, 80 of 80 turns the same. The
singles record does not carry held items, so that nothing moved is the explainer's reading, not compared.

**Not measured:** the player's side at a target with an item, where it would take it (refused); flag 2 at an item the AI wants (refused);
the Frontier and link battles, where the foes' side steals.

## Assist

**Effect 180** (Assist 274, Normal, status, target 0x01) plays a move of another member of the user's own party
(`~/pt-explainer/out/effects-28-127-181-9.txt`, part 3, `likely`):
1. The game reads every party member except the user, fainted ones too, and lists each move slot's move.
2. It leaves out 0, and the moves on the ROM's list that Metronome reads.
3. With no move listed it fails with no draw and a pass.
4. Else one draw (LR 0x022462AD) picks entry r % count, and the move plays as if chosen.
5. A move aimed at one chosen battler takes a foe drawn then, as Copycat's does, and the game writes that target into
   the user's chosen-target slot.

The AI has no term for it under any flag.

The engine reads the partner, where one trainer has both battlers, the members in reserve and those that fell
(`BattleState::fallen`), by their places in the party. Refused: Gravity; a party with an egg, or with a foe that fell with a move Mimic
changed or beside another of the same party.

`confirmed`: `battle_doubles.py`'s assist cases in trainer 368's double, where each side's party is the two out: Assist
beside Tackle for player battler 0 beside the second Turtwig's own moves, for Magnemite beside Ralts's own, and for
Ralts beside Magnemite's own, six turns at 999 HP. 108 of 108 turns the same, with 72 picks.

In a single battle, `battle_turns.py`'s assist cases: 24 cases, 70 of 70 turns the same. The player has two members in reserve,
whose five moves it draws from, one whose moves cannot be called, or none, and then it fails; a wild Pokémon's fails; the
trainer has two in reserve. With the user's own moves listed too, all 16 cases
of the player's that have another move differ.

The counts are of turns: the replay's summary (`battle_turn_test`, read by `tools/harness/battle_replay.py`) counts
turns played and the same, not picks.

| Engine changed | Turns the same, of 108 |
|---|---|
| with the user's own moves listed instead of the partner's | 56 |
| without the drawn foe | 61 |
| with the pick % (count + 1) | 66 |

A member that fell lends its moves too: the assist-fell cases, where the first of three falls on turn 1, the trainer's or the
player's, and who comes in next has only Assist. 24 cases, 96 of 96 turns the same.

| Engine changed | Turns the same |
|---|---|
| the fallen member left out | 44 of 66 |
| its moves listed after the others' | 27 of 51 |

**Not measured:** a partner with a move on Metronome's list, or with none to pick (the failure); a partner whose moves
Mimic changed, where the engine reads the changed ones; the guess that 0x02256044 and 0x02256078 bar more moves
(Gravity's and Heal Block's); a multi battle; an egg's moves.

## Flag 2's raises

The trainer's AI under flag 2 (Expert) for a move that raises its user's Attack one stage (effect 10: Meditate,
Sharpen, Howl) or its Special Attack one stage (effect 13: Growth); the explainer read them first
(`~/pt-explainer/out/ai-flag2-part4.txt`, A and E):

1. With the raised stage at 9 or more (+3), a draw, below 100 nothing, else -1. Otherwise, at its own HP exactly 100%,
   a draw, below 128 nothing, else +2.
2. Then by its own HP:

| Own HP | Score |
|---|---|
| above 70% | nothing more |
| from 40% to 70% | a draw, below the move's odds nothing, else -2 |
| below 40% | -2 |

| Raise | Odds |
|---|---|
| Attack | 40 |
| Special Attack | 70 |

`confirmed` by `battle_turns.py`'s raise cases, Meditate (96) and Growth (74) beside Tackle under flags 0x07, at stage 6
or 9 and HP 100%, 60% or 30%: 43 cases, 129 of 129 turns the same; without the ladder, 0 of 43.

Attack up two stages (effect 50: Swords Dance) takes the same block as effect 10, with odds 40
(`~/pt-explainer/out/flag2-stat.txt`, 0xCC6). `confirmed` by the swords2 cases, Swords Dance beside Tackle under flags
0x07 at HP 100%, 70%, 60%, 55%, 45% and 30%, its Attack at +0 or +3: 40 cases, 120 of 120 turns the same; with the odds
70, 108 of 113.

### Defence raises, Agility and Reflect

The explainer's reading (`~/pt-explainer/out/ai-flag2-part4.txt`, D, F and G); "the target's last move" is as in
battle.md, The last move's class.

**Defence up one or two stages** (effects 11 and 51: Harden, Withdraw, Barrier, Acid Armor, Iron Defense):
1. The stage step above, with Defence.
2. Then at its own HP 70% or more, a draw: below 200 nothing more.
3. Then below 40%, -2.
4. Else by the target's last move:

| Target's last move | Defence up | Calm Mind and Amnesia (Sp. Def up) |
|---|---|---|
| none, or of power 0 | a draw for -2 at 60 | as Defence up |
| special | -2 with no draw | a draw at 60 and, when it passes, another for -2 at 60 |
| physical | a draw at 60 and, when it passes, another for -2 at 60 | -2 with no draw |

**Calm Mind** (effect 211) and **Amnesia** (effect 54, Sp. Def up two stages): as Defence up, with Sp. Def, and the last
move's branches swapped (`~/pt-explainer/out/flag2-stat.txt`, the block for Sp. Def up).

**Speed up two stages** (effect 52: Agility, Rock Polish): with the target the faster, a draw for +3 at 70; else -3. At
equal speeds the order test draws once and takes the second branch (battle-moves.md, Recharge).

**Reflect** (effect 65):
1. Below half its own HP, -2 and nothing more.
2. At 90% or more, a draw for +1 at 128.
3. Then with the target's last move physical (or none), a draw for +1 at 64.

**Light Screen** (effect 35): as Reflect, with the target's last move special.

`confirmed` by `battle_turns.py`'s cases beside Tackle under flags 0x07:

| Cases | Moves | Setup | Size | Turns the same | Engine changed |
|---|---|---|---|---|---|
| guard | Harden, Barrier, Reflect, Agility | Harden and Barrier at HP 100%, 80%, 50% or 30% and Reflect at 100%, 70% or 40%, the player using Ember, Tackle or Growl; Agility with the trainer's Pokémon slower, faster and as fast | 84 cases | 252 of 252 | each part switched off in turn: 128 of 171, 203 of 220, 189 of 213; the Defence step's special and physical branches swapped, 232 of 243 |
| screen | Light Screen | the same HPs and player moves | 27 cases | 81 of 81 | without the special-move draw, 69 of 75; without the high-HP draw, 54 of 63 |
| guard-calm | Calm Mind | the same HPs and player moves as Harden's | 22 cases | 66 of 66 | with Defence up's branches instead, 55 of 61 |
| guard-amnesia | Amnesia (133) | the same way | 20 cases | 60 of 60 | with Defence up's branches instead, 50 of 56 |

**Not measured:** the other raises under flag 2 (Attack or Special Attack two stages and more, Special Defence one
stage, accuracy, evasion, and moves that raise more than one stat), which the engine refuses.

## Facade

**Effect 169** (Facade 263, Normal, physical, power 70, accuracy 100) is plain damage with the usual draws. Source for this
and the next three: `~/pt-explainer/out/ai-effects-after-league.txt`.

| Rule | Value |
|---|---|
| Its user poisoned, badly poisoned, burned or paralysed | power 140 |
| Its user burned | the burn still halves the damage, unless it has Guts |
| The AI's flag 2 | +1 at a target that is poisoned, badly poisoned, burned or paralysed; the AI's own status is not read |

`confirmed`: `battle_turns.py`'s `facade-` cases (the player's with each status, and burned with Guts; the trainer's beside
Tackle under flags 0x01 and 0x07) and `facadeidle-` cases (the trainer's beside Splash, which ties with it, under 0x07):
75 cases, 243 of 243 turns the same; `battle_doubles.py`'s `late-hits-` cases, by a burned battler 0: 3 cases, 12 of 12.
At 70 always, 440 of the 492 turns of this section's first cases, Superpower's and Teeter Dance's are the same; without
flag 2's +1, 11 of the 72 `facadeidle-` turns differ and 20 more are not reached.

## Superpower

**Effect 182** (Superpower 276, Fighting, physical, power 120, accuracy 100) is plain damage with the usual draws. After the
hit its user's Attack and then its Defence go one stage down, with no draw; one at its floor stays.

The AI rates no damage for it, as for Sucker Punch, so it is never the strongest move. Its flag 2, the first line that holds:

| State | Score |
|---|---|
| The target resists it or is immune | -1 |
| The AI's Attack is below its neutral stage | -1 |
| The target moves first | -1 with the AI's HP at 60% or more |
| The AI moves first | -1 with the AI's HP above 40% |

At equal speeds the order test draws once and reads the AI first.

`confirmed`: `battle_turns.py`'s `superpower-` cases (the player's, also from a floor of either stage; the trainer's beside
Tackle) and `superidle-` cases (beside Splash, at 200, 120, 118, 82 and 80 of 200 HP, slower, as fast and faster than the
player; its Attack lowered or raised; at a Ghost and at a Flying type): 93 cases, 317 of 317 turns the same.

| Engine changed | `superidle-` turns the same, of 152 |
|---|---|
| no stage lowered | 120 |
| no -1 at a target that resists it | 144 |
| no -1 with its Attack lowered | 129 |
| the 40% line whoever moves first | 142 |

With its damage rated, 31 of the turns beside Tackle differ.

Splash has no line in flag 2 (the same cases).

## Teeter Dance

**Effect 199** (Teeter Dance 298, Normal, status, accuracy 100) is Confuse Ray at every other battler, the partner too, in the
turn's order: for each its accuracy draw and, when it takes, the draw of the confusion's length. Own Tempo, Safeguard, a
substitute and a confusion already there keep it off one target, not the others. The AI's flags 0, 1 and 2 have no line for
it, not even at a target already confused.

`confirmed`: `battle_turns.py`'s `teeter-` cases (at a plain foe, Own Tempo, one confused, Safeguard and a substitute; the
trainer's beside Tackle under flags 0x01 and 0x07): 39 cases, 156 of 156 turns the same; `battle_doubles.py`'s `teeter-`
cases (by battler 0, by foe 1, a partner with Own Tempo, a foe down): 12 cases, 48 of 48. With the partner spared, 16.

## Heal Block

**Effect 236** (Heal Block 377, Psychic, status, accuracy 100), at both foes.

| Point | Rule |
|---|---|
| Accuracy | one draw for each foe |
| Fails | at a foe already under it, or behind a substitute |
| Takes | sets the move-effect word's bit 0x02000000 and a count of 5 in the counter word's bits 16-18 (battler +0x8C), with no draw of its own |
| Countdown | each turn's end takes 1 off; at 0 the bit goes, so it lasts the turn it is used and four more |
| Moves barred | 105, 135, 156, 208, 234, 235, 236, 256, 273, 303, 355, 361, 456 and 461 (`confirmed`, all 14: below); not 71, 73, 138, 217, 275 or 392 |
| A barred move already chosen | does not happen and costs no PP |
| A later choice | leaves the barred moves out; with nothing else it struggles. The menu refuses the player's pick ([battle-view.md](../design/battle-view.md), A barred move) |
| Drains, Leech Seed's gain, Aqua Ring and Ingrain | heal nothing; a drain and Leech Seed still hurt. Present's heal too (`likely`, not run) |
| AI flag 0 | -10 at a target already under it |
| AI flag 2 | At a target seen using a move of effect 3, 8, 32, 37, 84, 132, 157, 162, 181, 214, 220, 251 or 270, or with Aqua Ring or Ingrain, or with the AI seeded (`likely`): a draw for +1 at 25. At another: a draw first, which ends it at 96 or more |

`confirmed`: `battle_turns.py`'s `healblock-` and `blockseed-` cases, until the count runs out and it is used again (at a wild
one with Recover, Absorb, Ingrain, Aqua Ring, Leech Seed, Substitute or Splash; the trainer's beside Tackle under flags 0x01
and 0x07 at a player with Splash, Recover alone or Aqua Ring): 40 cases, 255 of 255 turns the same. `battle_doubles.py`'s
`healblock-` cases (at both foes, at both of the player's, and with one foe behind a substitute): 9 cases, 54 of 54 turns the same.
The list: `view_battle_barred.py`'s `heals-` cases pick each of the 20 moves under it; the menu refuses the 14 with its line and plays the other 6.

| Engine changed | Turns the same, of 227 (`healblock-`) |
|---|---|
| nothing barred | 189 |
| a drain heals | 219 |
| Aqua Ring and Ingrain heal | 152 |
| no -10 under flag 0 | 159 |
| no draw under flag 2 | 176 |
| flag 2's first draw left out | 176 |

With Leech Seed's gain kept, 4 of the 28 `blockseed-` turns differ and 23 more are not reached.

**Not measured:** where its bar of a move already chosen stands among Disable's and Taunt's (`guess`: after them, as in the menu); Baton Pass; a bag item on a
battler under it.

## Trick and Switcheroo

**Effect 177** (Trick 271, Psychic; Switcheroo 415, Dark; status, accuracy 100), at a chosen battler: the two held items change places.

| Point | Rule |
|---|---|
| Accuracy | one draw; no draw of its own |
| Fails | for a user on the foes' side in a story battle; for a user whose own item was knocked off in this battle (battle-moves-3.md, Knock Off); at a substitute; with no item on either side; with mail (137 to 148) or the Griseous Orb on either; with Multitype on either (the user's `likely`) |
| A target with Sticky Hold | nothing moves, and its line says so (714), even when it holds nothing; the pass of a move that lands |
| Else | the items change places, 510, and 513 for each battler that holds one now, the user first |
| After the battle | the player's Pokémon keeps what it holds then |
| AI flag 0 | -10 at a target that holds nothing, or with Sticky Hold by the AI's ability guess |
| AI flag 2 | by the AI's own item, a term for some hold effects that the engine does not play (`likely`); else -3 |

`confirmed`: `battle_turns.py`'s `trick-` cases, the player's at a wild one that uses Splash, where a Sitrus Berry heals whoever
holds it at half its HP or less, and the trainer's beside Splash or Tackle under flags 0x01, 0x05 and 0x07: 96 cases, 354 of
356 turns the same. The other 2 are the Griseous Orb's first turns, which the engine refuses; in the game the berry stays there too.
`view_battle_trick.py` shows the lines and both items in a wild and a trainer's battle (8 cases, one run each), and the Soothe Bell
taken from a wild one in the save's party after the battle.

| Engine changed | Turns the same, of the turns reached |
|---|---|
| mail and Multitype do not stop it | 336 of 344 |
| a trainer's swaps too | 314 of 328 |
| swaps with no item on either side | 336 of 346 |
| swaps behind a substitute | 348 of 352 |
| Sticky Hold does not stop it | 342 of 348 |
| lands but swaps nothing | 330 of 340 |
| no -10 at a target with no item | 320 of 334 |
| no ability load for Sticky Hold | 306 of 320 |
| no -3 under flag 2 | 279 of 304 |

**Not measured:** after Knock Off took an item (the explainer reads that it fails); Gluttony or Unburden on either side (refused); in a
double battle; an item got by it that the engine does not play, which refuses the next turn.
