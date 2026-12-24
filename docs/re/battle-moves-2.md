# Battles: move effects, continued

More move effects the engine plays, as measured: [battle-moves.md](battle-moves.md) holds the rest and its
conventions. The battle states, the battler layout, the generator and the terms are in [battle.md](battle.md).

## Miracle Eye

**Effect 216** (Miracle Eye 357) makes no draw and never fails, a second use too: it sets bit 0x00400000 of the
target's move-effect word, with a pass for its message and one at its end, as Foresight. Against a marked target a
raised evasion counts as neutral in the accuracy draw; a lowered one still counts. The trainer's AI under flag 0
scores it −10 at a target already marked. Under flag 2: at a Dark target (either type) a draw at 80, and past it a
second at 80 for +2; at a target with its evasion at +3 or more one draw at 80 for +2; at any other target −2.
`confirmed`: `battle_turns.py`'s eye cases, the player's Miracle Eye every turn against the trainer's Tackle, and the
trainer's beside Tackle under flags 0x01, 0x05 and 0x07 at the player's Pokémon as it is, made Dark, or with its
evasion at +3: 40 cases, 200 of 200 turns the same. Without flag 2's block, 84 of 108; with the evasion counted, 164
of 175; without flag 0's −10, 112 of 137; with one draw at a Dark target, 163 of 171. A Psychic move at a marked Dark
target (the explainer reads that the chart's Dark row of 0 is skipped, `likely`) and a double battle are refused.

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

Flag 2 (`~/pt-explainer/out/flag2-batch-247.txt`): at its own HP of 50% or more a draw at 128 for +1, then a draw at
64 for +1; nothing ends it early. `confirmed`: `battle_turns.py`'s worry cases, the trainer's Worry Seed beside Tackle
under flags 0x05 and 0x07 at 200, 100 and 40 of its 200 HP: 23 cases, 138 of 138 turns the same. Its +1 first at a
target seen using Rest is refused: Rest leaves the target asleep, where Worry Seed itself is refused.

**Not measured:** a sleeping target (refused: whether and when it wakes); a substitute.

## Foresight

**Effect 113** (Foresight, Odor Sleuth) makes no draw and never fails: it sets bit 0x20000000 of the target's condition
word, and from then on the type chart's rows after its mark are skipped against that target, so Normal and Fighting
moves hit a Ghost type. It passes for its message and at its end, as Lucky Chant. `confirmed`: `battle_turns.py`'s
foresight cases, the player's Foresight against the wild Starly, the trainer's Pokémon's beside Tackle, and the
Starly's Foresight beside Tackle against a Ghost-type player, whose Tackle then hits: 18 cases, 144 of 144 turns the
same.

Against an identified target a raised evasion counts as neutral in the accuracy draw, as against one Miracle Eye
marked. Flag 2 (`~/pt-explainer/out/flag2-batch-247.txt`): with the AI's own battler a Ghost type, a draw at 80 and
past it a second at 80 for +2; else at a target with its evasion at +3 or more one draw at 80 for +2; else −2.
`confirmed`: `battle_turns.py`'s sight cases, the trainer's Foresight beside Tackle under flags 0x05 and 0x07, as it
is, made a Ghost itself, at a Ghost-type player, or at the player with its evasion at +3: 31 cases, 155 of 155 turns
the same. Without flag 2's block, 39 of 63; with the Ghost test on the target's types, 80 of 95; with the evasion
counted, 137 of 143.

## Fury Cutter

**Effect 119** (Fury Cutter 210, Bug, physical, power 10, accuracy 95) strikes as plain damage at its power doubled
for each hit in a row before it, up to 16 times (160). The game keeps a count of 1 to 5 in battler +0x88 bits 18-20
(the engine keeps the hits before, 0 to 4, in `BattleState::furyCuts`). A miss clears it, and so does a turn the
battler does not move; the game clears it in the same routine as Rollout's lock
(`~/pt-explainer/out/effects-41-32-119-193-225.txt`). A miss by another damaging move clears it too; another
move's hit leaves it. The AI estimates it at its base power (`likely`); flag 2 has no block for it.

`confirmed`: `battle_doubles.py`'s furycutter cases, the same shape as Dragon Rage's: 72 of 72 turns the same.
Without the doubling, 21 of them are the same; with the power at most 40, 39; with a miss keeping the count, 60.
And `battle_turns.py`'s cutter7 cases, the trainer's Fury Cutter beside Tackle under flags 0x07: 10 cases, 60 of 60
turns the same; with a missed Tackle keeping the count, 58 of 59.

**Not measured:** a failed status move between two Fury Cutters (the engine keeps the count). A switch (`guess`: the
count goes).

## Magic Coat

**Effect 183** (Magic Coat 277, priority +4, target field 0x01) makes no draw. It fails when its user is the last to
act this turn; otherwise it marks the user for the rest of the turn, with a pass, and passes at its end
(`~/pt-explainer/out/magic-coat-183.txt`). `confirmed`: `battle_turns.py`'s coat-wild cases, the wild Starly's Magic
Coat beside Tackle against the player's Tackle, which it does not bounce: 8 cases, 48 of 48 turns the same. Without
the pass as it takes, 7 of 15.

**Not measured, refused by the engine:** the bounce of a move whose flags byte has 0x04 (the explainer reads that it
goes back at its user as a new use, `likely`); the failure as the last to act (no single battle reaches it at +4);
a double battle. Flag 2's block is read (`likely`): at a target at 30% or less a draw at 100, then −1; on the first
turn +1. Its AI under flag 2 is refused with the other status moves not measured.

## Metal Burst

**Effect 227** (Metal Burst 368, Steel, physical, power 1, target field 0x01) plays as Counter: 15/10 of the last hit
of either class the user took this turn, at the foe that dealt it, with no critical or random factor. One accuracy
draw; with no such hit it fails as a miss; a pass after a hit, and one at the end (`~/pt-explainer/out/
story-batch2-c.txt`). `confirmed`: `battle_turns.py`'s burst cases, the player's Metal Burst every turn against the
wild Starly's Tackle and Growl, slower than it or faster: 15 cases, 75 of 75 turns the same. At twice the hit, 46 of
53.

The trainer's AI (`~/pt-explainer/out/metal-burst-ai.txt`) estimates it at 0, as Counter. Flag 0 gives −10 when the
AI's battler is faster. Flag 2: −1 at a target asleep, infatuated, confused, or seen using a move of effect 185, 170
or 78 (moves that go last); else at its own HP of 30% or less a draw at 10 for −1, at 50% or less a draw at 100 for
−1; then a draw at 192 for +1. `confirmed`: `battle_turns.py`'s burst7 cases, the trainer's Metal Burst beside
Tackle under flags 0x07, faster, slower, slower at 50 and 20 of 200 HP, and slower at a sleeping player: 24 cases, 96
of 96 turns the same. Without the draw at 192, 15 of 39; without either HP draw, 56 of 66; without flag 0's −10, 82
of 86.

**Not measured, refused by the engine:** the battler that hit it down; a type it cannot touch or Wonder Guard; a
double battle. For the AI: equal speeds (flag 0's compare draws there) and hold effect 107 on either battler.

At a Taunted target flag 2 draws once at 100 for +1, and once more when the target's last move had power.
`confirmed`: `battle_turns.py`'s bursttaunt cases, Metal Burst beside Taunt and Tackle under flags 0x07: 12 cases, 72 of
72 turns the same.

## Present

**Effect 122** (Present 217) makes one draw before the accuracy draw and keeps its low byte: below 102 the move is a
hit of power 40, below 178 of power 80, below 204 of power 120, and these play as any hit. Otherwise it heals the
target by a quarter of its maximum HP, at least 1: an accuracy draw, then no critical or damage draws; a pass if
it heals and one at the end. At full HP it heals nothing. The explainer:
`~/pt-explainer/out/present-conversion2-miracleeye.txt`.
`confirmed`: `battle_turns.py`'s present cases, the player's Present against the wild Starly at 200 and at 120 of
200 HP: 14 cases, 70 of 70 turns the same. With no heal, 44 of 53; with no heal band, 32 of 43; with the 40 and 80
bands swapped, 7 of 21.

**Not measured, refused by the engine:** a double battle; the trainer AI with it; a target under Heal Block (Heal
Block is not played).

## Conversion 2

**Effect 93** (Conversion 2, 176) reads a record each battler keeps: the last move aimed at it and that move's type
(Normal under its user's Normalize). A move at one battler or at the foes writes the record as it lands, status moves
too, and clears it when it misses, has no effect (a damaging move at a type it cannot touch) or fails. A move at its
user, a side or the field clears the record of the battler its action names. Nothing else clears it. Conversion 2
fails with Multitype or with no record. Otherwise it makes up to 1000 draws, each modulo 112, a raw row of the type
table, its two marks counted. The first row of the recorded type with a factor of 5 or less, at a type the user does
not have, gives the user that type for both of its types. After 1000 misses it takes the first such row in table
order, with no draw. A pass if it takes and one at the end. The trainer's AI has no block for it. The explainer:
`~/pt-explainer/out/present-conversion2-miracleeye.txt`, `conversion2-record.txt`. `confirmed`:
`battle_turns.py`'s conv2 cases. They are the player's Conversion 2 against the wild Starly's Tackle and Growl, against
Ember, and slower at +6 evasion so the foe misses; and the trainer's beside Tackle under flags 0x07: 23 cases, 115 of
115 turns the same. With no clear on a move of no effect, 79 of 82; with a write on a miss, 93 of 99; with no write
by a status move, 55 of 65.

**Not measured, refused by the engine:** a double battle; a record of a two-turn move (the game fails while that
move's user still charges), and of Struggle, Weather Ball, Judgment or Natural Gift, whose recorded type the engine
does not keep. The 1000-draw limit and the scan after it, `likely`: no record reaches them.

## Dive

**Effect 255** (Dive 291) is Dig's two turns with the user under water: the same lock, passes and PP (none on the
second turn). The move-effect word has bit 0x40000 from the first turn to the strike, and the second turn is a plain
hit. While the user is under water a foe's move misses after its accuracy draw, except Surf and Whirlpool, which strike
it at double power. The trainer's AI scores it under flags 0 and 1 as a plain damaging move. `confirmed`:
`battle_turns.py`'s dive cases. They are the player's Dive against the wild Starly's Tackle and against its Surf, the
Starly's beside Tackle against the player's Tackle, and the trainer's beside Tackle under flags 0x01 and 0x03: 28
cases, 224 of 224 turns the same. With Tackle reaching under water, 111 of 128; with Surf not doubled, 184 of 189.

**Not measured, refused by the engine:** as for Dig; and the trainer AI with it under flag 2, whose block for it is
not read.

## Fly

**Effect 155** (Fly 19) is Bounce's two turns ([battle-moves.md](battle-moves.md#bounce)) with a plain hit for the
strike: up on the first turn with the PP spent, no draw and bit 0x40 of the move-effect word, down on the second with
no PP. What reaches a battler up in Bounce reaches one up in Fly (Gust at double power; Twister, Thunder and Sky
Uppercut, `likely`: not run). Protect makes the strike miss, and the user is down again.

`confirmed`: `battle_turns.py`'s fly cases, 474 of 474 turns the same. They are the player's Fly, moving first and
last, against the wild Starly's Tackle, Gust, Earthquake, Surf, Growl and Protect, at a type it cannot touch and while
paralysed; the Starly's beside Tackle and beside three other moves; and a trainer's beside Tackle under flags 0x01,
0x03 and 0x07. With Fly not counted as in the air, 51 of 128; with PP spent on the second turn, 89 of 166.

**What brings a hidden battler back without its strike.** Full paralysis and a hit on itself in confusion do, with one
more pass, the lock and the mark gone and the PP not given back. Sleep from Yawn does at once, at that turn's end.
`confirmed` by the paralysed, hidden-user and hidden-yawn cases.

A battler that knows two such moves uses the one whose mark it carries (`kLocks`). Fly and Bounce share a mark, so the
engine refuses either by a battler that knows both.

## Shadow Force

**Effect 272** (Shadow Force 467) is the same two turns with a mark of its own, 0x20000000, and a plain hit. While the
user is away every move misses it, those that reach Bounce, Dig and Dive too. A protection does not stop the strike.

`confirmed`: `battle_turns.py`'s shadow cases, the same ones as Fly's, 480 of 480 turns the same, and four more beside
Giratina's other three moves, 32 of 32. With moves reaching the user, 76 of 151; with a protection stopping the
strike, 466 of 472.

`likely`, the explainer's reading: a hit lifts the target's protection for the rest of the turn, with message 1243. The
engine lifts it; only a double battle can show it, and none was run.

**The trainer's AI** scores both under flag 2 with Dig's block (battle-moves.md, Dig, The trainer's AI), but for one
rule: a target seen using Protect gives -1 to Fly and nothing to Shadow Force. `confirmed` by the charge cases.
Without the block, 430 of 441 (Fly) and 420 of 435 (Shadow Force); with the -1 for Shadow Force, 472 of 476.

**Not measured, refused by the engine:** as for Bounce. The message of 1243 is not shown. The battle
screen's lines, sounds and sprites of both: battle-view.md, Two-turn moves.

## What misses a hidden battler

A move at a battler away in Bounce, Fly, Dig, Dive or Shadow Force that does not reach it makes the draws it makes
before its accuracy test, then the accuracy draw, and misses with one pass. A move whose accuracy is 0 in its data has
no such draw: Swift, Yawn and Mean Look miss with none.

`confirmed`: `battle_turns.py`'s hidden cases, 252 of 252 turns the same: Thunder Wave, Toxic, Leech Seed, Confuse
Ray, Sing, Swagger, DoubleSlap, Roar, Taunt, Mean Look, Giga Drain, Night Shade, Will-O-Wisp, Swift, Attract, Disable,
Encore, Yawn, Super Fang, Guillotine and Counter at the player up in Fly. With an accuracy draw for the moves of
accuracy 0, 234 of 240. The engine gives every other status move at a chosen target the same rule in a single battle
(`likely`).

**Future Sight** can be used at a hidden battler as at any other: it aims at the slot. Landing while the battler there
is away, it makes its accuracy draw and misses; the countdown and the slot are free again. `confirmed`:
`battle_turns.py`'s away-future cases, the player's Future Sight every turn at the wild Starly with Fly, Shadow Force
and Dig, 96 of 96 turns the same; with the landing as a hit, 36 of 46. In a double battle the use is refused, and the
landing's miss is `likely`.

**The player's other actions at a hidden foe.** A ball is refused in the bag, with a message, no draw and no turn; the
bag stays open. An item, a run or a switch is a turn as ever: the foe's strike comes after it, on the Pokémon sent in
after a switch. No draw opens the choice, since the foe is not asked.

`confirmed` for the ball: `battle_turns.py ball`, the wild Starly away with Fly, Dig and Shadow Force, and the same touches
throwing the ball at a Starly in sight. For the other three: `battle_turns.py`'s vanish cases, 35 of 35 turns the same,
12 of them runs, of which 3 got away.

**Not measured, refused by the engine:** Self-Destruct (its two runs drew less than the engine's rule), Memento and moves
of other handlers at a hidden battler, all of these in a double battle, and No Guard on either side.

## Dream Eater

**Effect 8** (Dream Eater 138, Psychic, special, power 100, accuracy 100) at a sleeping target is Absorb's hit and
drain (battle.md, Drain): plain damage, then the user regains half the HP the target lost. At a target that is awake
it fails after the accuracy draw, as Feint does. In a double battle it acts the same at the chosen target.

The trainer AI does not estimate its damage, as for Counter (battle.md, The enemy's choice). Flag 0 gives -10 at a
target that is awake. Flag 2 does nothing at a target that resists it. At a target that is awake it makes no draw
(its -1 there is the explainer's reading and is `guess`: flag 0's -10 always comes with it). At a sleeping target it
makes a draw: +3 when the draw's low byte is 51 or more, nothing otherwise. The explainer read the test as the AI's own
status with -1 on a failed draw (`~/pt-explainer/out/story-batch3-victory-road.txt`); the harness shows the target's
sleep and no change.

`confirmed`:
- `battle_turns.py`'s dream cases: the player's at 100 of 200 HP against the wild Starly's Tackle, the Starly asleep
  or awake, and the trainer's beside Tackle under flags 0x01, 0x05 and 0x07, the player asleep or awake and the
  trainer's battler burned or well: 44 cases, 185 of 185 turns the same. With the AI's own status read and -1 on a
  failed draw, 115 of 134; with no flag 2 draw, 121 of 137; with no drain, 130 of 146; hitting a target that is
  awake, 160 of 165.
- `battle_doubles.py`'s dream cases: Magnemite's beside Tackle with player battler 0 asleep, and player battler 0's
  beside Tackle at Ralts asleep, or at Ralts awake beside a sleeping Magnemite: 12 cases, 72 of 72 turns the same.
  With no drain, 54 of 72; hitting a target that is awake, 54 of 72.

**Not measured, refused by the engine:** a substitute; Liquid Ooze, as for Absorb; the AI at a type it cannot touch,
and under flags past 0, 1, 2 and 7.

## Perish Song: both faint

When both battlers of a wild single battle reach 0 at one turn's end (battle-moves.md, Perish Song) and the player
has a member left, both faint, one after the other, and the battle ends as won. The player's member left is not
sent in, and the fallen fighter gets no experience. `confirmed` by `battle_turns.py`'s perish-two cases: the wild
Starly's Perish Song beside Tackle against a party of two, its record taken 1200 frames after the faint, past the
second faint (700 to 800 frames after the first), when the battle has ended: 5 cases, 23 of 23 turns the same. The
record then reads freed memory but for the player's HP of 0, so the replay compares that HP and the battle's end.
With the double faint refused as before, 18 of 23 and 5 refused. `tests/wild_test.cpp` shows the win: no wait, the
fighter's experience unchanged; with the member left waited for, it fails.

**Not measured, refused by the engine:** both at 0 together in a trainer battle or with the player's last member
(O238); and Perish Song in a double battle.

## Flower Gift

Ability 122, Cherrim's (421). While sun holds, its holder's own moves read its Attack x 15 / 10, and moves at it read
its Special Defence x 15 / 10, both rounded down, before the stages. Mold Breaker's user passes over the second, and
Cloud Nine or Air Lock stops both (`likely`, from the explainer: `~/pt-explainer/out/flower-gift-snow-cloak.txt`). Its
own hit in confusion does not read the raised Attack (`confirmed`). No draw, nor for the form change.

The form (`likely`, the same file): Cherrim shows its sunny form while sun holds, whatever its ability, tested as a
battler comes in and after each move. The change writes no stat, type or ability, and the multiplier does not read it,
so the engine keeps no form and draws none.

The trainer's AI:
- its damage estimate reads the weather as the battle does: Flower Gift (`confirmed`), and by the same routine sun and
  rain on Fire and Water and sand's Special Defence for Rock (`likely`: the sun cases of battle_doubles.py play with
  it, and none turns on it);
- Sunny Day with its own Flower Gift: flag 0 skips Hydration's test and its load, and keeps -8 with sun up; flag 2 gives
  +1 when no other term does (`confirmed`); flag 7 gives +2 beside a partner (`likely`), refused.

`confirmed`: `battle_turns.py`'s flower cases, each battler made Cherrim with Flower Gift: the wild one's Tackle and
Swift against the player's Sunny Day; the player's Tackle or Swift against a trainer's Sunny Day, Tackle and Swift;
the trainer's own under flags 0x01 and 0x07; confused; against a player of a species with two abilities; and under
flags 0x03 with Tackle estimated above Swift only in sun. 66 cases, 392 of 392 turns the same. Of the first 272 turns,
without the Attack 166 are the same, without the Special Defence 231, without flag 2's +1 238. With the estimate blind
to the weather, 17 of the last 50. With flag 0's load kept, none of the 20 at two abilities.

**Not measured, refused by the engine:** a double battle, where the holder's partner has both (`likely`); Jump Kick's
crash with it.

## Snow Cloak

Ability 81, Froslass's and others'. While hail holds, the accuracy of a move at its holder is x 80 / 100, rounded down,
at Sand Veil's step, and Mold Breaker's user passes over it (`likely`, from the explainer:
`~/pt-explainer/out/flower-gift-snow-cloak.txt`). Its holder takes no loss from hail. No draw of its own. The trainer's
AI has no term for it with Hail under flags 0 to 2; flag 7 gives +2 beside a partner (`likely`), refused.

`confirmed`: `battle_turns.py`'s cloak cases, Snow Cloak on the wild Starly using Hail beside Tackle, against the
player's Tackle or Swift; on the player against a trainer's Hail and Tackle; and on the trainer's Pokémon with Hail
beside Tackle under flags 0x07: 40 cases, 240 of 240 turns the same. With the accuracy kept, 163; with the hail's loss
taken, 28.

## Mirror Move under flag 2

The rest of Mirror Move is in [battle-moves.md](battle-moves.md). Flag 2 looks for the target's last move in a list of
47 (`kMirrorWanted`; `~/pt-explainer/out/effects-28-127-181-9.txt`, part 4):
- in the list, with the AI's battler first: a draw, +2 at 128 or more;
- in the list, with the target first: nothing, and no draw;
- not in the list, or no last move: a draw, -1 at 80 or more.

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

Flag 5 draws for Punishment, whose table power is 1, as for a status move; for Petal Dance it draws nothing.
`confirmed`: `battle_turns.py`'s punish-ai21 cases, 33 of 33 turns the same, and its petal-ai21 cases, 40 of 40, each
beside other moves of a trainer's Pokémon under flags 0x21.

## Sky Uppercut

**Effect 207** (Sky Uppercut 327) is a plain hit that also strikes a target up in the air in Bounce or Fly, with its
power as it is there. The AI has no block for it under flags 0, 1, 2 and 5.

`confirmed`: `battle_turns.py`'s upper cases, the player's at the wild Starly, also while it is up in Bounce, and a
trainer's beside Tackle under flags 0x01 and 0x21, against a Normal and a Ghost player: 27 cases, 135 of 135
turns the same. The strike at a user of Fly is `likely`: no record has one.

## Psywave's estimate

Flag 0's compare (AI command 32) estimates all four of the battler's moves each time, and a Psywave among them makes
one draw of the battle's generator per estimate (LR 0x022230D5): level x (draw % 11 + 5) / 10. Flag 0 runs the compare
twice for each damaging move it scores, before its ability loads and again before the Soundproof load, and once when
the target's type is one the move cannot touch. So Psywave draws while its neighbours are scored too. A status move's
compare makes no estimate and no draw. Flag 2 has no block for Psywave.

`confirmed`: the calls and draws of one choice, traced in ten cases; and `battle_turns.py`'s psywave-ai cases,
Psywave beside Tackle for a trainer's Pokémon under flags 0x01 and 0x05, at a player it can touch, a Dark one and one
of two abilities: 24 cases, 96 of 96 turns the same; its psywave-four cases, beside Double-Edge, Heal Bell and
Safeguard under flags 0x05: 9 cases, 36 of 36. With one draw a choice, 0 of the first 24 turns; without flag 2's -5 for
Heal Bell with nothing to cure, 1 of the first 6.

**Not measured, refused by the engine:** Psywave under other flags, with Mold Breaker, and in a double battle.

## Flag 0 at a target of two abilities

Agility, Leaf Storm, Brine, Bounce, Fire Fang, Ice Fang, Helping Hand, Sky Uppercut, Double-Edge and Heal Bell have no
ability branch of their own in flag 0: a damaging one makes the Soundproof load's draw as Tackle does (battle.md, The
AI's ability guess). `confirmed`: `battle_turns.py`'s guess3 cases at Geodude, 17 cases, 51 of 51 turns the same, and
the upper and psywave-four cases.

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
