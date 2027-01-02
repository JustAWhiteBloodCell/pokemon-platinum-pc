# Battles: move effects, part 3

More move effects the engine plays, as measured: Heal Bell, Embargo, substitutes, weather, switching moves and
hazards, moves over several turns, and moves that hit back. [battle-moves.md](battle-moves.md) holds the conventions;
the battle states, the battler layout, the generator and the terms are in [battle.md](battle.md).

## Heal Bell

**Effect 102** (Heal Bell 215, Normal, status, accuracy 0, at the user's side; Aromatherapy 312). Source:
`~/pt-explainer/out/moves-149-215-322-373-54.txt`.

| Point | Rule |
|---|---|
| Failure and draws | no test that it fails, and no draw of its own |
| Effect | the user's status word is cleared (Nightmare's bit with it), then each member of its party off the field |
| Soundproof | a Soundproof user, or partner, keeps its status with a message |
| Passes, single battle | two, with a status to cure or none, as Refresh when it cures |
| AI flag 0 | no block for it |
| AI flag 2 | -5 when neither the AI's battler nor its party has a status (battle-moves-2.md, Psywave's estimate; with a status `likely`, not measured) |

`confirmed`: `battle_turns.py`'s healbell cases, the wild Starly with Heal Bell beside Tackle, poisoned, badly
poisoned, burned, paralysed or well, against the player's Tackle: 14 cases, 56 of 56 turns the same. With one pass,
11 of 24; with the status kept, 19 of 29.

**Not measured:** the player's Heal Bell (refused: the battle does not hold the player's bench); a trainer's under
flag 2 in a double battle (battle-doubles.md, Heal Bell); Soundproof; Nightmare (refused); a benched
Soundproof member (`guess`: cured).

## Embargo

**Effect 232** (Embargo 373, Dark, status, accuracy 100, PP 15). Source:
`~/pt-explainer/out/moves-149-215-322-373-54.txt`.

| Point | Rule |
|---|---|
| Accuracy | it makes the accuracy draw first |
| Fails | at a target already under it (its count not 0), with Multitype, or behind a substitute |
| Takes | sets the move-effect word's bit 0x04000000 and a count of 5 in the counter word's bits 19-21 (battler +0x8C), with no draw of its own |
| Countdown | each turn's end takes 1 off the count; at 0 the bit goes, so it lasts the turn it is used and four more |
| While it lasts | the target's held items and the bag's items used on it do nothing |
| Engine | refuses an item used on a battler under it, by the player or the trainer |
| AI flag 0 | -10 at a target already under it (a known held item in a facility's battle gives -10 too, which the engine leaves out) |
| AI flag 2 | a draw for +1 at 128 |

`confirmed`: `battle_turns.py`'s embargo cases in format 4, a trainer's Pokémon with Embargo and Tackle under flags
0x01 and 0x07, and the player's Embargo at a trainer's Tackle, eight turns so the count runs out and it is used again:
12 cases, 96 of 96 turns the same. Without flag 0's -10, 52 of 60; without flag 2's draw, 0 of 4.

**Not measured:** a substitute (refused); Multitype; Fling and held berries under it (refused as held items); the
bag's items on a battler under it (refused); a switch (`guess`: the count goes, as Magnet Rise's).

## Substitute

**Effect 79** (Substitute 164, Normal, status, accuracy 0). Source: `~/pt-explainer/out/story-batch2-c.txt`.

| Point | Rule |
|---|---|
| Draws | no draw and no accuracy draw |
| The cost | a quarter of the maximum HP (at least 1) |
| Fails | with a substitute already up (the condition word's bit 0x01000000), or with HP no more than the cost |
| Takes | the user loses the cost, the bit is set, and the substitute has the cost as its HP (battler +0xA0) |
| Passes | two when it is made, one when it fails |
| A hit at a battler behind it | goes to the substitute: its HP falls by the damage, at most what it has, and at 0 the bit goes; the battler keeps its HP, and no touch ability follows; the rest is [below](#what-a-substitute-keeps-off) |
| Baton Pass | passes the bit and the HP the substitute has left |
| Engine | keeps the substitute's HP in the battle state |

`confirmed`: `battle_turns.py`'s substitute cases, the wild Starly with Substitute beside Tackle at full HP, at 40 of
200 (no more than the cost) and at 24 of 24 so its substitute of 6 breaks, against the player's Tackle, and the
player's Substitute at a Starly with Tackle alone, six turns: 15 cases, 82 of 82 turns the same. With the hit on the
battler behind it, 33 of 44; with one pass when it is made, 25 of 36.

**Not measured, refused by the engine:** Substitute in a hold; the trainer's choice of it under flags past 0, 1, 2 and 7.

The trainer's choice of Substitute (the explainer's reading, `~/pt-explainer/out/ai-effects-after-league.txt`):

| Flag | Its own state | Score |
|---|---|---|
| 0 | a substitute up | -8, and nothing more |
| 0 | HP at 25% or less | -10 |
| 2 | it knows Focus Punch (264; `likely`, not run) | a draw at 96 for +1 |
| 2 | HP at 90% or less; at 70% or less; at 50% or less | at each, a draw at 100 for -1 |
| 2, then, when the AI moves first | the target's last move gives sleep, poison, bad poison, paralysis or a burn, and the target has no status | a draw at 100 for +1 |
| 2, the same | that move confuses and the target is not confused, or is Leech Seed and the target is not seeded | a draw at 100 for +1 |

`confirmed`: `battle_turns.py`'s 87 `subai` cases, Substitute beside Tackle under flags 0x01, 0x04 and 0x07 at five HPs, and after
seven moves of the player's, the player slower and faster; and `wallown-164`, behind its own. 300 turns: 297 the same, 3 refused (the
3 first turns refused are a Will-O-Wisp at a Fire type).

Each rule left out breaks the record. Of the 297 turns, still the same: 142 without the draws by HP, 243 without the draw for
the target's last move, 246 with that draw for a slower AI too, 285 without flag 0's -8, 292 without its -10 (a replay stops at
a case's first difference).

### What a substitute keeps off

| Move at a battler behind one | Rule |
|---|---|
| A hit with a chance to give a status, a confusion, a flinch or a lower stage | the chance is drawn, and nothing is given |
| A hit that holds its target | does not hold it |
| What the hit changes of the user: Close Combat's stages, Hyper Beam's rest, Rapid Spin | as at a battler |
| A drain, or recoil | the user heals or loses its share of what the substitute lost |
| Several blows | each goes to the substitute while it stands; those after it breaks go to the battler |
| A fixed damage, a one-hit knock-out, Counter's and Metal Burst's answer, Bide's release, Spit Up, Last Resort | the substitute takes it |
| Future Sight as it lands | the substitute takes it |
| Dream Eater at one asleep | fails, with no accuracy draw |
| A status, a confusion, Swagger, Yawn, Leech Seed, Mimic, Pain Split, Mean Look, Embargo, Worry Seed | fails after its accuracy draw, if it has one |
| A Ghost's Curse | fails; the user loses nothing |
| A lower stage | fails after its accuracy draw; but one the target's ability keeps (Keen Eye) is told and drawn as without a substitute |
| Attract, Taunt, Torment, Encore, Disable, Spite, Foresight, Miracle Eye, Psych Up, Role Play, Power Swap, Guard Swap | goes through |

`confirmed`, `battle_turns.py`, one move an effect at the wild Starly behind a substitute of 60 HP on two seeds, and of 1 HP, which the first hit breaks, on one:

| Cases | Turns the same |
|---|---|
| 433 `wall-` and `wall2-`, 134 effects and 11 that need something first | 1,263 of the 1,271 played; the 8 others are the first two rows below |
| 28 `walllast-`: a Ghost's Curse, Bide let go, Spit Up and Last Resort, at 60 HP and at 1 HP | 144 of 144 |
| 6 `wallpass`, Baton Pass by either side; a substitute of 4 HP breaks at the next member's second Tackle | 20 of 20 |

| Cases that do not count | Why |
|---|---|
| Self-Destruct and Memento by the player's last (7, 168) | the record ends at the user's faint, before the hit |
| Return and Frustration once the substitute is gone (121, 123) | the record does not hold the friendship |
| Sketch, Fling, a taunted, disabled or tormented wild Pokémon's next choice | refused with no substitute too |

A case stops at its first difference:

| Engine changed | Turns the same, of the 1,263 |
|---|---|
| the chance not drawn | 978 |
| what the chance gives given | 1,146 |
| the stages lowered | 1,183 |
| no drain or recoil | 1,207 |
| the substitute read before Keen Eye | 1,254 |

| Engine changed | Turns the same, of the 144 `walllast-` |
|---|---|
| the curse lands | 128 |
| Bide goes past the substitute | 128 |

**The trainer's choice** at one behind a substitute, or behind its own, is what it is without: no flag from 0 to 2 reads it, but flag 0 for [Substitute itself](#substitute).
`confirmed`: the `wallai` and `wallown` cases, Tackle beside a move of each of 55 effects at a substitute, and beside Swords Dance,
Recover, Light Screen, Growl and Protect behind its own, under flags 0x07: 338 of 338 turns played are the same.

**Not measured, refused by the engine:** Pursuit at a switch from behind one. **Not measured:** a double battle's; Trick, Magic Coat and Snatch beside one; flags past 2.

## Refresh

**Effect 193** (Refresh 287, status, at the user). Source: `~/pt-explainer/out/effects-41-32-119-193-225.txt`.

| Point | Rule |
|---|---|
| Fails | unless the user is poisoned, badly poisoned, burned or paralysed (status mask 0xD8); asleep or frozen it fails too |
| Takes | the whole status word is cleared, the Toxic counter with it |
| Draws and passes | no draw; a pass if it cures and one at the end |
| AI flag 0 | -10 with none of those statuses (`likely`: no record's choice turns on it) |
| AI flag 2 | -1 at a target below half its HP, with no draw |

`confirmed`:

| Cases | Set-up | Result |
|---|---|---|
| `battle_doubles.py`'s refresh | the same shape as Dragon Rage's with the player battlers burned and the foes poisoned | 72 of 72 turns the same; with a burn left, 66 of them are the same |
| `battle_turns.py`'s refresh-ai (flag 2) | a trainer's poisoned Pokémon with Refresh and Tackle under flags 0x07, the player at 40% and 75% | 10 cases, 35 of 35 turns the same; without the -1, 22 of 27 |

## Acupressure

**Effect 226** (Acupressure 367, status, accuracy 0, target 0x200: the user, or its partner when chosen). Source:
`~/pt-explainer/out/effect-226.txt`.

1. It lists the target's stages below +6, Attack to evasion in that order.
2. With none it fails with no draw.
3. Else one draw (LR 0x0224851A) picks list[r % count], and that stage rises 2, at most to +6, with a pass.
4. A pass at the end.

The AI:

| Case | Term |
|---|---|
| the double battle's pick | records a foe it chose Acupressure at as the user itself |
| flag 7 at the AI's partner | -30 with a partner stage at +6; else by the partner's HP: below 51%, -1; above 90%, a draw, +2 at 80 or more; between, a draw that ends below 128, then that draw |
| flag 0 | -10 with one of the AI's own stages at +6, or past +2 with Simple (`likely`: no record's choice turns on it) |

`confirmed`: `battle_doubles.py`'s acupressure cases, the same shape as Dragon Rage's: 72 of 72 turns the same.

| With the engine changed | Turns the same |
|---|---|
| the raise 1 | 3 |
| the draw over all seven stages | 13 |
| without flag 7's term at the partner | 36 |
| its threshold at 64 | 66 |
| a foe pick kept as recorded | 70 |

**Not measured:** a substitute; a Simple partner (refused); flag 2's block (refused).

## Tailwind

**Effect 225** (Tailwind 366, status, target 0x20: the user's side). Source:
`~/pt-explainer/out/effects-41-32-119-193-225.txt`, part 5.

| Point | Rule |
|---|---|
| Takes | sets the side's count to 3 |
| Countdown | it falls by 1 at each turn's end and the wind stops at 0, so it blows on the turn of use and the next two |
| Fails | while the side has it, with the count unchanged |
| Draws and passes | no draw: a pass when it takes and one at the end, as Safeguard |
| Speed | while it blows, the turn-order compare doubles the speed of each battler on that side, after paralysis's quarter |
| Gyro Ball | the compared speeds Gyro Ball reads hold it (`likely`) |
| Countdown's place | where it falls among the turn's end steps is a `guess` (the engine puts it after Safeguard's; no draw depends on it) |

The AI:

| Case | Term |
|---|---|
| its speed compare (flag 2's speed-drop terms) | doubles a battler's speed under Tailwind (`likely`, from the explainer; no record reaches it) |
| flag 0 | -10 when Tailwind already blows on its own side (`likely`: no record's choice turns on it). The game's same -10 under Trick Room is not played: the engine has no Trick Room |
| flag 2's block, with its draws | refused |

`confirmed`: `battle_doubles.py`'s tailwind cases, Tailwind beside Tackle and Tackle beside Tailwind for the player
battlers against Tackle and Growl or Leer, and for the foes, eight turns at 999 HP so it ends and is used again: 12
cases, 96 of 96 turns the same. The count at each turn's end is the engine's (the record does not hold it).

| With the engine changed | Turns the same |
|---|---|
| without the doubling | 36 |
| a count of 2 | 63 |
| a count of 4 | 58 |
| no failure while it blows | 53 |
| without the pass on success | 73 |

**Not measured:** Gyro Ball under Tailwind; flag 2's block (refused).

## Sandstorm

**Effect 115** (Sandstorm 201, status, target 0x40: the field). Source: `~/pt-explainer/out/effect-115.txt`;
`effect-115-more.txt`.

| Point | Rule |
|---|---|
| Takes | sets the weather word (+0x180) to temporary sand and its count to 5 |
| Fails | while sand is up, with the count unchanged |
| Draws and passes | no draw: a pass when it takes and one at the end, as Safeguard |
| Smooth Rock | adds turns; the engine refuses a turn with one |

At each turn's end, in the field's steps after Reflect, Light Screen, Safeguard, Tailwind and Lucky Chant and before
every battler's own steps (Aqua Ring, the held items, Leech Seed, poison, Wrap):
1. The count falls by 1.
2. At 0 the sand stops, with no loss that turn.
3. Otherwise each battler loses a sixteenth of its maximum HP, at least 1, unless it has fainted or is a Rock, Ground
   or Steel type, or has Sand Veil or Magic Guard.

A faint from it is refused (`guess`: the game handles it before the next field step); see battle.md, A faint at the
turn's end.

While sand is up and no standing battler has Cloud Nine or Air Lock:

| What | Change |
|---|---|
| a Rock defender's Special Defence | x 15 / 10, rounded down, before its stages (it matters to special moves only) |
| a move's accuracy at a Sand Veil target | x 80 / 100 after the stage ratio and Gravity's rise, unless the user has Mold Breaker (`guess` for Mold Breaker) |
| Morning Sun, Synthesis and Moonlight | heal a quarter of the maximum HP, at least 1; Recover's moves still heal half |

The AI:

| Flag or step | Term |
|---|---|
| flag 0 | -8 with sand already up, Cloud Nine or not |
| flag 1 | no change, but at a target four times weak to Rock the draw of [Flag 1's type reading](battle.md#flag-1s-type-reading) |
| flags 2 and 3 | no change |
| flag 7 | +2 when the AI is a Rock type or has Sand Veil, and +2 more when its partner is; Ground, Steel and Sand Stream count for nothing. A partner that has fallen counts by its type still (`confirmed`) and by Sand Veil (`likely`) |
| a special move's estimate at a Rock target in sand | reads the rise (`likely`; battle-moves-2.md, Flower Gift) |

`confirmed`: `battle_doubles.py`'s sand cases, each with every battler at 999 HP for eight turns, so the sand runs out
and comes again: Sandstorm beside Tackle and Tackle beside Sandstorm for the player battlers against Tackle and Growl
or Leer; for the foes, with no, the first or the second foe a Rock type; Ember into Rock-typed foes; Tackle into Sand
Veil foes; and beside Morning Sun at 300 of 999 HP. 30 cases: 239 of 240 turns the same; the other follows a level
gained, which resets the harness's 999 HP, as in the known differences.

| With the engine changed | Turns the same |
|---|---|
| a loss of an eighth | 34 |
| 4 turns | 126 |
| no failure while it is up | 78 |
| Rock and Steel taking the loss | 76 |
| without the pass when it takes | 180 |
| without the Rock rise | 204 |
| Sand Veil's accuracy unchanged | 234 |
| Morning Sun's half heal in sand | 229 |
| without flag 0's -8 | 214 |
| without flag 7's +2 | 209 |

With the partner fallen: `battle_doubles.py`'s fallen cases, a foe with a weather move and Growl whose partner falls in
the first turn, nine turns, so that the AI chooses again as the weather ends: 20 cases, 180 of 180 turns the same. With the
Rock type of the fallen one not counted 177, with its Blizzard counted 172. Its Sand Veil changes no choice there.

**Not measured:** Cloud Nine and Air Lock (no record has them); Mold Breaker at Sand Veil;
Sand Stream's permanent sand; Smooth Rock; a battler underground or underwater (the engine plays neither);
Solar Beam (halved in sand) and Weather Ball (a power 100 Rock move in sand), which the engine does not play.

## Sunny Day

**Effect 137** (Sunny Day 241, Fire, status, target 0x40: the field). Source:
`~/pt-explainer/out/effects-137-267-159.txt`, part 1.

| Point | Rule |
|---|---|
| Takes | sets the weather word to temporary sun in place of any other weather, with a count of 5 |
| Fails | while sun is up, with the count unchanged |
| Draws and passes | no draw: a pass when it takes and one at the end, as Sandstorm |
| Heat Rock | adds turns; the engine refuses a turn with one |
| Countdown | at each turn's end, in sand's place among the field's steps, the count falls by 1; at 0 the sun stops |
| Loss | sun hurts no battler but those with Dry Skin or Solar Power, which lose an eighth of the maximum HP (`likely`) |
| Engine | refuses Dry Skin, Solar Power and Flower Gift on any battler while sun is up: what each does in it is not measured |

While sun is up and no standing battler has Cloud Nine or Air Lock:

| What | Change |
|---|---|
| a Fire move's damage | x 15 / 10, rounded down, after the screens and the spread 3/4 and before the 2 added (so before the random factor, STAB and the chart) |
| a Water move's damage | / 2, at the same step |
| Morning Sun, Synthesis and Moonlight | heal 20/30 of the maximum HP, at least 1; Recover's moves still heal half |
| freezing | a hit's chance to freeze makes its draw and freezes nobody (`confirmed`: the barred-ice cases, Blizzard by a user with Serene Grace: 5 cases, 25 of 25 turns the same; freezing as without sun, 4 differ; without the draw, 7 of these and the barred-sun cases) |

### Chlorophyll

| Point | Rule | Confidence |
|---|---|---|
| Chlorophyll (34) | doubles its holder's speed in the turn order while sun is up | `confirmed` by the chloro cases |
| the trainer AI under flags 0 and 1 | no term for it with Sunny Day | `likely`, from the explainer: flag 0 skips to its sun test for Flower Gift, Leaf Guard and Solar Power only |
| Cloud Nine and Air Lock | stop it, like the sun's other effects | `guess` |
| Gyro Ball's recorded speeds | include the doubling | `guess` |

`confirmed`: `battle_turns.py`'s chloro cases, the player at speed 100 using Sunny Day at a wild Starly with
Chlorophyll at speed 60 or 40 or without it at 60, and a trainer's Pokémon with Chlorophyll, Sunny Day and Tackle at
speed 60 under flags 0 and 1: 30 cases, 150 of 150 turns the same, the AI's choices included. With the speed not
doubled, 54 of 58 wild turns and 24 of 40 trainer turns. Refused, as not measured: flag 2's speed compares beside
Chlorophyll in sun.

The AI:

| Flag or step | Term |
|---|---|
| flag 0 | -8 with sun already up, Cloud Nine or not; before it, -10 at a target with Hydration and a status (`likely`: no record has Hydration). With the AI's own ability Flower Gift, Leaf Guard or Solar Power the game skips to the sun test, which the engine refuses. Its ability loads are Hydration's |
| flag 1 | no change, but at a target four times weak to Fire the draw of [Flag 1's type reading](battle.md#flag-1s-type-reading) |
| flag 2 | -1 below 40% HP, else +1 with hail, rain or sand up, else terms for Flower Gift and Leaf Guard, which are refused; no draw (`likely`: no record turns on it) |
| flag 3 | no change |
| flag 7 | terms only for an AI or partner with Leaf Guard, Flower Gift, Dry Skin or Solar Power, which are refused. A fallen partner with none gives nothing |
| a Fire or Water move's estimate in sun | refused: whether the estimate reads the weather is not measured (played with sun's step, the foes' turns came out the same with it and without) |

`confirmed`: `battle_doubles.py`'s sun cases, each with every battler at 999 HP for eight turns, so the sun runs out
and comes again. For the player battlers against Tackle and Growl or Leer, Sunny Day beside Water Gun, Sandstorm,
Ember, and Morning Sun at 300 of 999 HP; for the foes against Tackle, Sunny Day beside Ember and Water Gun, and beside
Growl. 36 cases: 285 of 288 turns the same, the foes' estimates of Ember and Water Gun in sun included. The other 3
follow a level gained, which resets the harness's 999 HP, as in the known differences.

| With the engine changed | Turns the same |
|---|---|
| Fire's x 15 / 10 removed | 206 |
| it after the 2 added | 207 |
| Water's / 2 removed | 204 |
| no failure while sun is up | 107 |
| a failure while any weather is up (so Sandstorm and Sunny Day do not replace each other) | 197 |
| Morning Sun's half heal in sun | 238 |
| without flag 0's -8 | 233 |

**Not measured:** Dry Skin, Solar Power and Leaf Guard; Cloud Nine and Air Lock; Heat Rock;
Drought's permanent sun; Hydration; flags 2 and 7; Solar Beam (no charge turn in sun),
Thunder (accuracy 50 in sun) and Weather Ball, which the engine does not play.

## Rain Dance and Hail

**Effect 136** (Rain Dance 240, Water, status, target 0x40: the field) and **effect 164** (Hail 258, Ice, status,
target 0x40). Source: `~/pt-explainer/out/effects-136-164.txt`.

| Point | Rule |
|---|---|
| Takes | sets the weather word to temporary rain (0x01) or hail (0x40) in place of any other weather, with a count of 5 |
| Fails | each while its own weather is up, with the count unchanged |
| Draws and passes | no draw: a pass when it takes and one at the end, as Sandstorm |
| Damp Rock and Icy Rock | add turns (`guess`); the engine refuses a turn with one |
| Countdown | at each turn's end, in the field's steps with sand and sun, the count falls by 1; at 0 the weather stops, with nothing else that turn |
| Rain's loss | none: rain hurts nobody |
| Hail's loss | a sixteenth of the maximum HP, at least 1, from each standing battler as sand does, sparing Ice types, Snow Cloak and Magic Guard. A faint from it is refused |

While rain is up and no standing battler has Cloud Nine or Air Lock:

| What | Change |
|---|---|
| a Water move's damage | x 15 / 10, rounded down, at sun's step (after the screens and the spread 3/4, before the 2 added) |
| a Fire move's damage | / 2, at the same step |
| Morning Sun, Synthesis and Moonlight | heal a quarter of the maximum HP, at least 1, as in sand; so they do in hail |

| Point | Rule |
|---|---|
| Hail and damage | hail does nothing else to damage |
| Swift Swim | doubles its holder's speed in the turn order while rain is up, as Chlorophyll in sun |
| Other abilities | the engine refuses, while the weather is up, the other abilities that work in it (`likely`): in rain Rain Dish (+ max/16), Dry Skin (+ max/8); Hydration is played (battle.md, Shed Skin and Hydration); in hail Ice Body (+ max/16) |
| Snow Cloak in hail | battle-moves-2.md |
| Thunder and Blizzard | Thunder in rain and Blizzard in hail always hit; the engine does not play either move |

The AI (`likely` where marked):

| Flag or step | Term |
|---|---|
| flag 0, Rain Dance | -8 at a target with Hydration and a status (`likely`: no record has Hydration), else -8 with rain up. With the AI's own Swift Swim or Hydration, it skips to the rain test: no Hydration test and no load of the target's ability (`~/pt-explainer/out/flag2-batch-247.txt`). Otherwise it loads Hydration |
| flag 0, Hail | -8 with hail up, else -8 at a target with Ice Body (0 when the AI has it too; `likely`). It loads Ice Body when hail is not up |
| flag 0, other own abilities | with another of the AI's own abilities that work in the weather the move is refused, as is Swift Swim's under other flags |
| flag 1 | no change, but at a target four times weak to Water or Ice the draw of [Flag 1's type reading](battle.md#flag-1s-type-reading) |
| flag 2 | -1 below 40% HP, else +1 with another weather up, Hail +2 more when the AI knows Blizzard; else 0. No draw (`likely`) |
| flag 3 | no change |
| flag 7 | Rain Dance has terms only for Hydration and Dry Skin, which are refused; Hail gives +2 for the AI and +2 for its partner that knows Blizzard (`likely`). A fallen partner's Blizzard gives nothing (`confirmed`) |
| estimates | read the weather, as in sun |

`confirmed` for Swift Swim: `battle_turns.py`'s swim cases, the trainer's Pokémon with Swift Swim at speed 6, Rain
Dance beside Tackle under flags 0x01: 12 cases, 60 of 60 turns the same, the order turning with the rain. Without the
doubling, 25 of 37. Its skipped load is `likely`: keeping it changes no turn there.

`confirmed`: `battle_doubles.py`'s rain and hail cases, every battler at 999 HP for eight turns, so the weather runs
out and comes again. For the player battlers against Tackle and Growl or Leer: Rain Dance beside Water Gun, Ember,
and Morning Sun at 300 of 999 HP; Hail beside Tackle, into Ice-typed foes, and beside Rain Dance. For Magnemite, Rain
Dance or Hail beside Growl, with Ralts on Tackle and Growl. 48 cases: 384 of 384 turns the same.

| With the engine changed | Turns the same |
|---|---|
| rain's Water x 15 / 10 removed | 343 |
| its Fire / 2 removed | 339 |
| no hail loss | 259 |
| Ice types not spared | 342 |
| Morning Sun's 20/30 in rain and hail | 380 |
| without flag 0's -8 with rain up | 371 |
| without flag 0's -8 with hail up | 368 |

With the partner fallen: the fallen cases (Sandstorm).

**Not measured:** the abilities above; Cloud Nine and Air Lock; Drizzle's and Snow
Warning's permanent weather (Hail does not fail on permanent hail); Thunder, Blizzard,
Weather Ball and Solar Beam, which the engine does not play.

## Roar and Whirlwind

**Effect 28** (Roar 46, Normal, a sound move; Whirlwind 18, Normal; both status, accuracy 100, priority -6) sends the
target out for another member of its trainer's party. Source: `~/pt-explainer/out/effects-28-127-181-9.txt`, part 1.

After the accuracy draw, in order:

| Case | What happens | Confidence |
|---|---|---|
| Target with Suction Cups (21) or Ingrain (move-effect bit 0x400) | fails, with no draw | |
| Wild battle | the level test, and then the battle ends: nothing comes in, and nothing draws after it, neither the pass nor the turn's end | `confirmed` in a single battle, used by either side |
| Trainer battle, the target's trainer has no more members able to fight than places out | fails; in a double both places count, so the move fails with one reserve and a fainted partner | |
| Trainer battle, otherwise | the steps below | `confirmed` in a single battle at either side |

The trainer battle's switch:
1. The level test.
2. The member that comes in is drawn: r % party count, fainted members counted, drawn again until it lands on one
   able to fight that is not out. No one is asked.
3. The newcomer comes in as on the trainer's own switch-out.
4. Its ability pass, then the pass at the end; in a single battle no sort.

The level test (`confirmed`):
- the user's level at least the target's: no draw;
- else one draw, passing when

      ((r & 0xFF) x (the two levels' sum)) >> 8, plus 1, is greater than the target's level / 4

A failure has the pass at the end only.

| The engine | |
|---|---|
| Plays | the failure; in a single battle the switch at either side and the wild battle's end, whoever uses it; in a double battle the switch at the player's side |
| The player's members able to fight | come in from the battle's copy of the party, which the wild layer makes before each turn |
| Refuses the switch | in a double battle at the trainer's side or with no party seated, a wild double battle, a multi battle's split parties, and at a target with Soundproof (`playRoar` and `roarOut` in effects_switching.cpp) |

**Before its target has moved** (both use Roar, so the faster's comes first): the newcomer does not act in the turn, and nothing
is drawn for it. `confirmed`: `battle_turns.py`'s roar-first cases, one turn each, 12 of 12 the same; with the newcomer
acting, the 6 that send in a trainer's differ.

That the player's last move is unknown to the foe after the switch is a `guess`, as after the player's own switch (no
record changes with it).

The AI (`likely` where marked):

| Flag | Case | Score | Confidence |
|---|---|---|---|
| 0 | no member on the target's side to come in, or at Suction Cups | -10 | |
| 0 | Roar at Soundproof | -10, refused with the sound load | |
| 0 | a member to come in | no term | `confirmed`, the roar-ai cases below |
| 5 | | adds the status moves' draw | |
| 2 | a target in for more than 3 turns | a draw at 64 and then one at 128, each for +2 | `confirmed`, the roar-flag2 cases below |
| 2 | else, a target with Attack, Defence, Sp. Atk, Sp. Def or evasion at +3 or more, or rocks, Spikes or Toxic Spikes on its side | one draw at 128 for +2 | `confirmed`, the roar-flag2 cases below |
| 2 | else | -3 with no draw | `confirmed`, the roar-flag2 cases below |

Spikes or Toxic Spikes on the target's side count as rocks do there: `confirmed` by the roar-laid cases, 60 of 60 turns the same, and
20 of 30 without. For flag 2's turns, a member that
comes in during a turn counts its turns from the next turn, as one sent in after a faint: `confirmed` by the
roar-flag2 cases below (d812bad0, which played it). Flags 1, 3 and 7 add nothing (`likely`; the `likely` covers this
sentence alone: d812bad0 added the sentence before it, with its own evidence).

`confirmed`: `battle_doubles.py`'s roar cases in trainer 368's double, where neither side has a member to come in,
every battler at 999 HP for six turns: Roar for the player battlers beside Tackle, and Whirlwind for both, against
Tackle and Growl or Leer; and Magnemite's Roar beside Growl, with Ralts on Tackle and Growl. 18 cases: 108 of 108
turns the same. The roar-three cases, with the player's third member as a reserve: below.

| Engine changed | Turns the same |
|---|---|
| no accuracy draw | 48 |
| a second pass | 48 |
| without flag 0's -10 | 89 |

`confirmed` in single battles, `battle_turns.py`'s roar cases:

| Cases | Setup | Result |
|---|---|---|
| roar-trainer, roar-whirl, roar-low | the player at 200 HP with Roar or Whirlwind against trainer 368's lead with two reserves; roar-low with the player at level 2, below the trainer's | with the wild ones: 30 cases, 99 of 99 turns the same, with 56 switches and 10 ends |
| roar-wild, roar-wildlow | the same player against the wild Starly; roar-wildlow with the player at level 1 and the Starly at 60 | (counted with the trainer ones) |
| roar-atplayer, roar-atplayerhigh | the wild Starly with Roar in slot 0, forced, at the player at level 6 above the Starly's 3 (roar-atplayer, a level draw) and with the Starly at 60 (roar-atplayerhigh, none) | 10 cases, 11 of 11 turns the same, 9 battles ended by the Starly's Roar |
| roar-mine, roar-minelow | the trainer's lead with Roar in slot 0, forced, its AI flags written to 0, at the player at 200 HP with two more members, copies of the first (a Turtwig and a Chimchar with Tackle) in each copy of the party; roar-minelow with the trainer at level 2 | 12 cases, 51 of 51 turns the same, 23 of them the player's member switched |

| Cases | Engine changed | Turns the same |
|---|---|---|
| trainer and wild | no level test at the trainer | 58 of 63 |
| trainer and wild | passing at reach equal to a quarter | 82 of 83 |
| trainer and wild | picking % (party size + 1) | 4 of 18 |
| trainer and wild | without the newcomer's ability pass, or without the pass at the end | 0 of 14 |
| trainer and wild | no level test at the wild Starly | 4 of 10 |
| roar-atplayer | no level test | 4 of 10 |
| roar-mine | picking % (party size + 1) | 1 of 13 |
| roar-mine | no level test | 44 of 47 |

`confirmed` for the switch at the player's side in a double battle: `battle_doubles.py`'s roar-three cases, the foes
choosing Roar beside Tackle against the player's two Turtwigs with a third in the party: 18 cases, 108 of 108 turns
the same, 13 of the player's battlers switched (2026-12-11, a7bdc83a). They record the accuracy draw, one pick draw at
equal levels, then the switch-in's passes and sorts. The pick is `r % party size` until a member on the bench, as in a
single battle. The newcomer's ability pass is a pass, a draw for each battler, so 4 in a double and 2 in a single.

| Engine changed | Turns the same |
|---|---|
| the single battle's 2 draws in a double | 98 of 108 |
| the pick over one more | 100 of 108 |

Roar and Whirlwind are counted among the moves the engine plays. `confirmed` for the AI: `battle_turns.py`'s roar-ai
cases, the first trainer's lead with Roar beside Tackle, choosing for itself under flags 0x01, 0x03 and the rival's
own 0x23, at the player at 200 HP with two more members: 18 cases, 72 of 72 turns the same, Roar chosen 29 times and
12 of the player's members switched. With flag 0's -10 at a side with a member to come in, 16 of 34.

`confirmed` for flag 2: `battle_turns.py`'s roar-flag2 cases, the same lead and player under flags 0x04 and 0x07 for
eight turns, both sides at 200 HP, with the player's Attack at +3 or not: 16 cases, 128 of 128 turns the same, Roar
chosen 24 times.

| Engine changed | Turns the same |
|---|---|
| "3 turns or more" for "more than 3" | 55 of 70 |
| without the stage branch | 56 of 64 |
| without the -3 | 24 of 39 |
| counting a newcomer from its own turn (d812bad0) | 90 of 98 |
| the first draw at 128 | 115 of 117 |
| a member that came in during a turn counted from that turn | 90 of 98 |

**Not measured:** the switch in a double battle at the trainer's side; Suction Cups, Ingrain and Soundproof; flag 2 at
Spikes and Toxic Spikes. Play seats no party in a double battle yet, so there the switch is refused.

## Baton Pass

**Effect 127** (Baton Pass 226, Normal, status, target 0x10, the user). Source:
`~/pt-explainer/out/effects-28-127-181-9.txt`, part 2.

| Rule | Value |
|---|---|
| Draws of its own | none |
| Fails | when no member on the user's side can come in |
| Otherwise | the user goes back, and the member its trainer picks comes in, as after a faint (in a single battle, the engine's pick of the trainer's next Pokémon) |
| The newcomer keeps | the leaver's stat stages |
| Kept from the condition word (battler +0x70) | the bits 0x15100007 |
| Kept from the move-effect word (+0x80) | the bits 0x0FA3843F |
| Everything else | cleared as on any switch |
| Then | the newcomer's two ability-pass draws and the pass, as when Roar brings one in |

`confirmed` for the trainer's Baton Pass in a single battle: `battle_turns.py`'s baton cases, the first trainer's lead
with Baton Pass forced, two reserves behind it, the player using Withdraw so nothing faints: plain, with Attack +2 and
Defence -2, and confused for 7 turns with Focus Energy, 4 each. 12 cases, 60 of 60 turns the same; the first reserve
came in each time.

| Engine changed | Turns the same |
|---|---|
| without the stages passed | 40 of 44 |
| with only one of Focus Energy and the confusion count passed | 43 of 47 |

The AI (`likely`):

| Flag | Score |
|---|---|
| 0 | -10 when no member on its side can come in, with no draw |
| 1, 3 and 7 | no term |
| 5 | a test of its own, which is refused |

Flag 2 reads the highest of the AI's own Attack, Defence, Special Attack, Special Defence and evasion stages and the
turn order (the target first, as for Recover). No draw in the last three rows:

| Highest stage | The AI's HP | Score |
|---|---|---|
| +3 or more | at most 70% (the target first) or 60% (the AI first) | a draw for +2 at 80 |
| +3 or more | else | 0 |
| +2 | 70% or more (the target first) or above 60% (the AI first) | -2 |
| +2 | else | 0 |
| below +2 | any | -2 |

`confirmed` by `battle_turns.py`'s pass2 cases, the trainer's lead with Baton Pass and Tackle under flags 0x07, two
reserves behind it, its Attack at +3, +2 or none and its HP 100%, 65% or 50%, slower or faster than the player: 36
cases, 108 of 108 turns the same (the explainer's reading: `~/pt-explainer/out/effects-28-127-181-9.txt` 5).

| Engine changed | Turns the same |
|---|---|
| without the +3 draw | 90 of 96 |
| without the +2 branch | 91 of 97 |

`confirmed` for the player's Baton Pass: the party screen opens after the move and waits, with no draw, for the member
to come in. The engine takes it with the move, as `Choice::passTo`, the member's party place, and refuses the player's
Baton Pass without one. `battle_turns.py`'s baton-mine cases, the player's lead with Baton Pass in slot 0 and a
Chimchar with Tackle as its second member, picked on the party screen, against the first trainer's lead at 200 HP,
plain, with Attack +2 and Defence -2, and confused for 7 turns with Focus Energy: 12 cases, 60 of 60 turns the same.

| Engine changed | Turns the same |
|---|---|
| without the stages passed | 17 of 26 |
| with only Focus Energy or only the confusion count | 42 of 46 |

**In a double battle:**

| Rule | Confidence | Evidence |
|---|---|---|
| The foes' picker draws once before the newcomer comes in | `confirmed` for the draw | the forest-baton cases, below |
| The picker is the replacement picker 0x0225BA88, its draw's low bit the opponent it weighs the members against | `likely` | `~/pt-explainer/out/baton-pass-double-draw.txt` 2 |
| Then the same passes, each of a double battle's size | | |
| Which opponent the low bit picks: 0 the player's battler 0, 1 its battler 2; a fainted pick gives the other with no new draw | `likely` | `~/pt-explainer/out/open-guesses-ranked.txt` A1; the cases match either way (O237) |

`battle_doubles.py`'s forest-baton cases, Eterna Forest's multi battle with foe 1 (trainer 201) using Baton Pass
alone, plain and at Attack +2, against the player's Tackle: 6 cases, 24 of 24 turns the same; without the draw, 18 of
24; without the stages passed, 21 of 24.

**Not measured:**
- the bits passed other than the stages, Focus Energy and the confusion count (`likely`: Substitute, Leech Seed,
  Ingrain, Curse and others not named);
- which member the trainer's pick brings in when it differs from the party order (the cases' two reserves score
  alike);
- the player's side in a double battle (refused without its pick).

What lies on the side meets the one that comes in ([Onto what lies on a side](#onto-what-lies-on-a-side)).

## Stealth Rock

**Effect 266** (Stealth Rock 446, Rock, status, accuracy 0, target 0x80: the foes' side). Source:
`~/pt-explainer/out/effects-266-224-188.txt`, part 1; the draw: `~/pt-explainer/out/effect-266-draw.txt`.

| Rule | Value |
|---|---|
| Effect | sets bit 0x80 of the foes' side word |
| Fails | while the bit is set |
| Count | none: Rapid Spin clears them from its user's side ([battle-moves.md](battle-moves.md#rapid-spin)); Defog is not played |
| Draw in a double battle | one as the move starts, whether it takes or not: the foe picker every move at the foes' side goes through (Spikes and Toxic Spikes too) |
| Draw in a single battle | none |
| Passes | one when it takes and one at the end, as Safeguard |

A battler coming in on a side with rocks loses its maximum HP over a share set by the chart's score for Rock against
its types:

| Score | Share |
|---|---|
| four times | 2 |
| twice | 4 |
| neutral | 8 |
| half | 16 |
| a quarter | 32 |

| Rule | Value |
|---|---|
| Least loss | 1 |
| No loss | at a score of 0, or with Magic Guard |
| Do not avoid it | Flying, Levitate and Magnet Rise |
| When | right after the send-out, before the faint check |
| The engine plays it | at every way in but a multi battle's |
| The engine refuses | a faint from it; in play the newcomer then stands unhurt (`guess`) |

The AI:

| Flag | Score |
|---|---|
| 0 | -10 with rocks already on the target's side, or with no member there left to come in |
| 1 | no change, but at a target four times weak to Rock the draw of [Flag 1's type reading](battle.md#flag-1s-type-reading) |
| 2 | a draw at 128 for +1, and after a pass, when the AI knows Roar or Whirlwind, a draw at 64 for +1 (`likely`: no record reaches it) |
| 3 and 7 | no change |

`confirmed`: `battle_doubles.py`'s rocks cases, Stealth Rock beside Tackle for the foes with player battler 0 or 2 at
8 to 24 HP, so it falls and the third member comes in onto the rocks, and for the player battlers against Tackle and
Growl or Leer at 999 HP, eight turns: 12 cases, 96 of 96 turns the same, 3 members coming in onto rocks at a neutral
score. The foes are at 999 HP so none falls: a level gained raises friendship, which the engine does not play.

| Engine changed | Turns the same |
|---|---|
| without the first draw | 41 |
| no failure while the rocks lie | 51 |
| without the pass when it takes | 84 |
| the neutral share 4 | 93 |
| no loss on coming in | 93 |
| without flag 0's -10 for rocks already there | 92 |

`confirmed` for the member to come in: `battle_turns.py`'s rocks cases, the first trainer's lead with Stealth Rock
beside Tackle under flag 0 alone, at the player alone (rocks-alone) and with two more members, copies of the first
(rocks-mine): 12 cases, 48 of 48 turns the same. With the player's members not given to the battle, 26 of 32.

The other shares, Magic Guard and a single battle's ways in: [Onto what lies on a side](#onto-what-lies-on-a-side).

**Not measured:** a score of 0, which no pair of types has; Defog.

## Beat Up

**Effect 154** (Beat Up 251):

| Rule | Value |
|---|---|
| Strikes | once for the user and once for each other party member standing with no status |
| Order | party order (the explainer's reading, `likely`: the records' strikers are too alike to tell it) |
| Draws of each strike | a critical draw and a random factor's draw |
| Accuracy | the first strike makes an accuracy draw after its two; a miss there ends the move |
| Not counted | stages, type chart, STAB, items and abilities |
| Passes | one after each strike while the target stands, and one that ends the move, as a multi-hit move's |
| The AI's estimate | a plain hit of power 10 with the user's own stats |
| The AI's score | under flags 0, 1, 5 and 7 as other damaging moves |
| Double battles | a multi battle's foes play it ([battle-doubles.md](battle-doubles.md), Beat Up); other double battles are refused |

A strike's damage:
1. The striker's species' base Attack × 10 × (its level × 2 / 5 + 2).
2. Over the target's species' base Defence, over 50, plus 2.
3. Doubled on a critical hit.
4. Then times the random factor over 100, at least 1.

`confirmed`: `battle_turns.py`'s beatup cases, the player's Beat Up against the wild Starly at 200 HP, alone and with a
Chimchar and a Piplup behind, and the trainer's beside Tackle with a Chimchar and a Turtwig behind under flags 0x01
and 0x03: 24 cases, 138 of 138 turns the same.

| Engine changed | Turns the same |
|---|---|
| the user striking alone | 74 of 86 |
| an accuracy draw at every strike | 74 of 86 |

## Toxic Spikes

**Effect 249** (Toxic Spikes 390) lays a layer on the foes' side.

| Rule | Value |
|---|---|
| Draws | none, but one as it takes with its target already down after a confused self-hit |
| Passes | one if it takes and one at the end, as Stealth Rock |
| Fails | at two layers |
| Its target down after a confused self-hit | it goes on: it lays its layer with the draw above, or fails at two with none |
| How long | the layers stay to the battle's end |
| Rapid Spin | clears them ([battle-moves.md](battle-moves.md#rapid-spin)) |

A Pokémon that comes in onto the layers:

| Rule | Value |
|---|---|
| One layer | poisoned (status 0x08) |
| Two layers | badly poisoned (0x80 with the counter at 0, which rises at the turn's end as Toxic's) |
| Draw | none, by whatever way it comes in |
| Not poisoned | a Flying or Steel type, or one with Levitate, Magic Guard or Immunity |
| Takes the layers up, one or two | a Poison type on the ground; it is not poisoned, and the next one in meets none (`likely`) |
| Not poisoned, in the explainer's reading (`likely`) | one with a status, one with Leaf Guard in sun (seen on the screen, one run), or one on a side under Safeguard |
| Refused | Gravity; in play the newcomer is then not poisoned (`guess`) |
| Not measured: a member sent in after a faint in a double battle | a replay refuses it; in play the battle goes on, and the newcomer is poisoned by the rules above without the draw (`guess`) |

`confirmed`, `battle_turns.py`:

| Cases | Setup | Result |
|---|---|---|
| tspikes-in | the player's Toxic Spikes against a trainer's lead confused at 3 HP with a copy behind it | 12 cases, 72 of 72 turns the same; the copy in poisoned at one layer in 10 and badly at two in 2 |
| tspikes-fly | the same with a Starly behind, which comes in unpoisoned | 8 cases, 48 of 48 turns the same |

With bad poison at one layer, 20 of 29 turns are the same. With the draw above in the failing move too, one case in each row differs.

### Onto what lies on a side

Who comes in onto Stealth Rock, Toxic Spikes or [Spikes](battle-moves-4.md#spikes) in a single battle meets them before the ability pass, by whatever way it came:

| Way in | Cases (`hazard-`) | Turns the same |
|---|---|---|
| The player's switch by choice | `switch` | 150 of 150 |
| The player's member after a faint | `faint` | 36 of 36 |
| The trainer's next after a faint | `next` | 36 of 36 |
| The player's free switch before the trainer's next | `free` | 30 of 30 |
| The trainer's switch out | `out` | 36 of 36 |
| Baton Pass, on each side | `baton` | 26 of 26 |
| U-turn, on each side | `uturn` | 26 of 26 |
| Roar, on each side | `roar` | 24 of 24 |

`confirmed`: `battle_turns.py`'s 126 `hazard-` cases, with rocks, one layer, two layers, rocks and two layers, one to three layers of Spikes, or all three written on the side
before the first turn; two seeds a case. The newcomers of `switch` cover the five shares, Magic Guard, and at the layers a Steel, Flying and Poison
type, Levitate, Immunity and Magic Guard.
That the layers go as a Poison type comes in is `likely`: two runs of the screen show its line (1065), and no case sends another in after it.

Without the loss to Spikes 274 of 307 turns of the 126 are the same, with an eighth whatever the layers 314 of 331, with a Flying type and
Levitate hurt 344 of 350, and with Magic Guard hurt 358 of 360. The rows below were run on the 84 cases without Spikes.

| Engine changed | Cases of the 84 that differ |
|---|---|
| no rocks | 37 |
| no poison | 30 |
| an eighth from the rocks for every type | 16 |
| a draw at the entry of the trainer's next, or of the player's after a faint | 12 |
| Magic Guard poisoned and hurt by the layers | 2 |
| Immunity poisoned | 2 |
| a Steel type poisoned | 2 |

The trainer's AI scores it as Stealth Rock:

| Flag | Score |
|---|---|
| 0 | 10 off at two layers on the target's side, or with no member there to come in |
| 2 | a draw for +1, and on a pass a second for +1 when it knows Roar or Whirlwind |

`confirmed` for flags 0x01 and 0x03: the tspikes-ai cases, the trainer's beside Tackle with the player's Chimchar
behind and with none: 15 cases, 90 of 90 turns the same. With a bench it laid one or two layers and never a third, and
with none it never used it. With the AI blind to the layers, 86 of 89.

#### One that falls to the rocks

It loses what HP it has left, and its line and its faint are told as it comes in. Then, in a single battle:

| It came in | What follows |
|---|---|
| by a switch, the player's or the trainer's | one draw; the other side's move; one draw and the turn's end, as after any faint; its side sends in another |
| after a faint | no draw; its side sends in another |

- The other side's move finds no target: its PP is spent and nothing else is drawn. One on the user itself is used as ever (Splash, with
  its own draw); that the same goes for one on the user's side or the field is a `guess`.
- A trainer's that falls gives its experience at once, before the player's move, and each that falls gives its own.
- The pair of the ability pass is drawn once another stands.

`confirmed`: `battle_turns.py`'s 23 `fallen-` cases, 29 of 29 turns the same: the player's switch at a foe with Splash, Tackle (slower and
faster) and Toxic, its member after a faint, the trainer's next, and its switch. The order of the experience is seen in pictures of
`fallen-out-0` alone (`likely`).

| Engine changed | Cases of the 23 that differ |
|---|---|
| no draw at the fall of one that came in by a switch | 16 |
| the other side does not move | 16 |
| a draw at the fall of one sent in after a faint | 11 |
| Splash finds no target too | 3 |

Not measured: a fall by Baton Pass, U-turn, Roar, the free switch before the trainer's next, or in a turn in which both sides switch (refused), and
in a double battle.

## Bug Bite and Pluck

**Effect 224** (Bug Bite 450, Bug; Pluck 365, Flying; physical, power 60, accuracy 100). Source:
`~/pt-explainer/out/effects-266-224-188.txt`, part 2.

| Rule | Value |
|---|---|
| The hit | plain |
| After the damage, at a target holding a berry | the user eats it and takes its effect |
| The HP of the user | does not count: any berry of the 64 (items 149-212) is eaten; its effect is left out where there is nothing to heal, cure or raise |
| A berry with another effect, or none (against a type, or for cooking) | eaten, and nothing more |
| A user with Klutz, or under Embargo | eats it for nothing |
| Starf Berry | one draw, % 5, for the stat; drawn again at a stat already at its highest (`likely`) |
| A target that falls to the hit | its berry is eaten too, before the line of its fall |
| A substitute struck | keeps the berry |
| Sticky Hold | keeps the berry, and says so; not from Mold Breaker (`likely`: Knock Off's rule) |
| After the battle | the berry is gone (the `taken-won-bite` cases) |
| The AI, flags 0, 1 and 7 | score it as any damaging move |
| The AI, flags 2 and 3 | refused (flag 2: -1 when resisted, else one or two draws) |

`confirmed`: `battle_doubles.py`'s bite cases (below, with Knock Off).

Flag 2 (`~/pt-explainer/out/effects-266-224-188.txt`):
1. -1 at a target the move hits at half or less.
2. Else, on the AI's battler's turn of arrival (command 67, as Pursuit's), a draw at 64 for +1.
3. Then a draw at 128 for +1.

`confirmed`: `battle_turns.py`'s r208 cases, Bug Bite beside Tackle under flags 0x07 at a plain player or a Fire one,
four turns: with the Rollout cases, 72 of 72 turns the same; without the block, 48 of 54.

`confirmed`: `battle_cases_taken.py`, 80 cases of these moves and Knock Off at an item, by either side: 224 of 224 turns the same.
The berry gone after the battle: `battle_doubles.py`'s `taken-won-bite` cases, seven holders bitten and one not hit, which has it.

| Engine changed to | Turns no longer the same |
|---|---|
| the berry is not eaten | 111 of 224 |
| it gives its eater nothing | 103 of 224 |
| Klutz does not count | 6 of 224 |
| no draw for Starf Berry | 6 of 224 |
| taken from behind a substitute (Knock Off too) | 6 of 224 |

A case stops at its first turn that differs, so the later ones of it count too.

**Not measured:** Starf's second draw; Micle, which the engine eats with no effect; flag 3.

## Knock Off

**Effect 188** (Knock Off 282, Dark, physical, power 20, accuracy 100). Source:
`~/pt-explainer/out/effects-266-224-188.txt`, part 3.

| Rule | Value |
|---|---|
| The hit | plain, with no power change |
| After the damage | the target's item is knocked off |
| Not knocked off | the target has Sticky Hold or Multitype, holds the Griseous Orb, or the hit struck a substitute |
| With no item held | the hit alone |
| Says | the item's line, or Sticky Hold's; not from Mold Breaker |
| A target that falls to the hit | loses it too |
| For the rest of the battle | the loser gets no item by Trick or Switcheroo; back from the bench it has none (`guess`) |
| After the battle | the player's Pokémon has its item again |
| The AI, flag 0 | -10 at a target with no item or with Sticky Hold |
| The AI, flags 1 and 7 | score it as any damaging move |
| The AI, flags 2 and 3 | refused (flag 2: a draw at 180 for +1 unless the target is below 30% HP) |

`confirmed`: `battle_doubles.py`'s bite cases, Bug Bite beside Tackle and Pluck beside Knock Off for the player
battlers against Tackle and Growl or Leer, and Bug Bite beside Knock Off and Knock Off beside Pluck for the foes, every
battler at 999 HP, six turns: 12 cases, 72 of 72 turns the same. Without flag 0's -10 at a target with no item, 71 of
them are the same.

`confirmed` with an item: the cases of Bug Bite above; the item back after the battle, by `taken-won-knock`, four battles.

| Engine changed to | Turns no longer the same |
|---|---|
| the item is not knocked off | 40 of 224 |
| Sticky Hold does not keep it (the berry of Bug Bite too) | 12 of 224 |
| it keeps it from Mold Breaker | 6 of 224 |
| the loser takes an item by Trick | 6 of 224 |


**Not measured:** Thief after it; the loser back from the bench; flag 2.

## Chatter

**Effect 267** (Chatter 448, Flying, special, power 60, accuracy 100, a sound move) is plain damage. Source:
`~/pt-explainer/out/effects-137-267-159.txt`, part 2.

| Rule | Value |
|---|---|
| Who draws | after a hit, a user that is Chatot (species 441) and not transformed, at a living target |
| The draw | one, after the damage draw and before the passes |
| Confuses the target | when the draw % 100 is at most a chance of 0, 10 or 30 |
| The chance | from the loudness of the cry the player recorded |
| A foe Chatot | has no recorded cry: a chance of 0, so 1 in 100 |
| Any other user | no draw |
| The engine | keeps the recorded cry (sound.md), but the battle does not read how loud it is, so it refuses Chatter by the player's Chatot |

The AI scores it as a plain damaging move; flag 0's Soundproof test for sound moves is the only other term (`likely`).
The engine measures it under flags 0, 1 and 7, as Bug Bite.

`confirmed`: `battle_doubles.py`'s chatter cases, Chatter beside Tackle for the player battlers against Tackle and
Growl or Leer, and for the foes, every battler at 999 HP, six turns: 12 cases, 72 of 72 turns the same. With a draw
after the hit, 5 of them are the same. Its chatot cases, Magnemite made Chatot with Chatter beside Tackle against
Tackle, eight turns: 12 cases, 96 of 96 turns the same, 95 draws and 2 targets confused.

| Chatot cases, engine changed | Turns the same |
|---|---|
| a chance of 10 | 84 |
| a chance of 30 | 62 |
| no draw | 5 |

**Not measured:** Chatter by the player's Chatot, and its chance by cry; a transformed Chatot; Soundproof; flags 2
and 3.

## Whirlpool

**Effect 261** (Whirlpool 250) is Wrap's (battle.md, Wrap and Bind) hold after a hit, with the same draws:
1. Accuracy.
2. Critical.
3. Roll.
4. The hold's turns.

It also reaches a target under water, at double power (the explainer's reading; the engine plays no Dive). The AI
scores it as a plain damaging move.

`confirmed`: `battle_turns.py`'s whirl cases, the player's Whirlpool at the wild Starly's Tackle, the Starly's beside
Tackle, and the trainer's beside Tackle under flags 0x01, 0x03 and 0x07: 22 cases, 126 of 126 turns the same; with no
hold, 60 of 75.

## Leaf Storm

**Effect 204** (Leaf Storm 437) is a hit, then a chance's draw at 100 after the damage roll that lowers the user's
Special Attack two stages, not past -6 (a row of the user's stage chances beside AncientPower's).

The trainer's AI under flag 2, with no draw:

| Case | Score |
|---|---|
| a target the move does not hurt fully | -1 |
| else, its own HP above 80% with the target moving first, or above 60% with it not | no -1 |
| else | -1 |
| equal speeds | the order test draws once and reads the AI first, whatever the draw |

`confirmed` by the order cases, the trainer's at 140 of 200 HP against a Normal player faster and slower: 16 cases, 64
of 64 turns, and with the turn order not read, 37 of 45.

`confirmed`: `battle_turns.py`'s lstorm cases, the player's Leaf Storm at the wild Starly's Tackle, the Starly's beside
Tackle, and the trainer's beside Tackle under flags 0x01, 0x03 and 0x07: 23 cases, 132 of 132 turns the same.

| Engine changed | Turns the same |
|---|---|
| a fall of 1 | 11 of 34 |
| without flag 2's -1 | 115 of 118 |

## Wring Out

**Effect 237** (Wring Out 378) has a power, worked out before the accuracy draw, of

    1 + 120 x the target's HP / its maximum HP (1 to 121)

then accuracy, critical and roll as any hit. The trainer's AI estimates it at 0, as Magnitude, so it is never its
strongest and never weaker.

Flag 2:

| Case | Score |
|---|---|
| a target it does not hurt fully, or below half HP | -1 |
| the target at full HP, faster | +1, then a draw at 25 for +1 |
| the target at full HP, not faster | +2, then a draw at 25 for +1 |
| the target above 85% | a draw at 25 for +1 |
| equal speeds at full HP | the order test draws once and reads the AI first: +2 |

Whether the faster target's +1 is +1 and the slower's +2 is the explainer's reading (`likely`): with +1 for both, the
cases match.

`confirmed`: `battle_turns.py`'s wring cases, the player's Wring Out at the wild Starly at full and at 9 HP, the
Starly's beside Tackle, and the trainer's beside Tackle under flags 0x01, 0x03 and 0x07 at full and half HP: 36 cases,
204 of 204 turns the same.

| Engine changed | Turns the same |
|---|---|
| full power always | 127 of 155 |
| the power in the estimate | 159 of 170 |

## Memento

**Effect 168** (Memento 262), no draw of its own:
1. Before the accuracy draw, the user's HP is set to 0.
2. The target's Attack and Special Attack fall two stages each as a stat move's: each on its own at the limit; with
   both at -6 it fails.
3. The user faints after, whether or not it lands.

In a single battle the user's faint ends the turn as a knock-out's would, and the other side's move goes at nothing:
its PP is spent, with the fainted side's one draw.

`confirmed`: `battle_turns.py`'s memento-ai cases, the trainer's beside Tackle with a copy behind, sent in after the
faint, under flags 0x01, 0x03 and 0x07: 17 cases, 102 of 102 turns the same, 17 Memento uses.

| Engine changed | Turns the same |
|---|---|
| Attack only lowered | 31 of 48 |
| the other side's PP kept | 31 of 48 |

**The trainer's AI** under flag 0, first match:

| Case | Score |
|---|---|
| a target with Clear Body or White Smoke, unless its own has Mold Breaker | -10 |
| the target's Attack at -6 | -10 |
| the target's Special Attack at -6 | -8 |
| no member to come in | -10 (`likely`, the cases have a member) |

Flag 2:
1. -1 at the target's evasion past +0, and a draw at 128 for another past +3.
2. Then by its own HP:
   - at 80% or more, unless the target moves first, a draw at 50 for -3 (with it not, 84 of 87);
   - above half, a draw at 50 for -1;
   - else a draw at 128 for +1, and at 30% or less a draw at 50 for another.

The turn-order test is true when the target is strictly faster (Leaf Storm's order cases confirm it). With the player
faster, the fast-memento cases match, 8 cases, but do not tell the two ways apart. At equal speeds the test draws once and
reads the AI first ([battle-moves.md](battle-moves.md#the-order-test-at-equal-speeds)).

Not used as evidence: the wild Starly's Memento ends the battle before the record's line catches the Special Attack
fall, and the player's Memento stops the recorder before its next member comes in.

## Petal Dance

**Effect 27** (Petal Dance 80) is a hit at the one foe of a single battle.

| Rule | Value |
|---|---|
| Turns | its first hit draws % 2 + 2, after the damage roll, into the condition word's bits 10-11 (`kRampageTurns`) |
| Lock | its user is not asked, and its later turns spend no PP |
| Count | at each turn's end, after the losses and before Yawn's step, it falls by 1, the first turn's included |
| At 0 | a user not confused, without Own Tempo, is confused for a draw % 4 + 2 turns |

`confirmed`: `battle_turns.py`'s petal cases, the player's Petal Dance at the wild Starly's Tackle, the Starly's beside
Tackle, the player's with Own Tempo, and the trainer's beside Tackle under flags 0x01, 0x03 and 0x07: 33 cases, 264 of
264 turns the same.

| Engine changed | Turns the same |
|---|---|
| turns of 3-4 | 20 of 53 |
| PP spent each turn | 53 of 86 |
| no confusion draw | 107 of 134 |
| Own Tempo not read | 225 of 231 |

| Case | Confidence |
|---|---|
| A user kept from moving on a turn of the lock (asleep, frozen, fully paralysed, hurting itself, flinching, barred) ends the lock at that turn's end with no confusion | the explainer's reading (`likely`), no case reaches it |
| A miss does not end it | `guess` |

Refused: a user asleep at a turn's end in the lock, two users locked at once, and Petal Dance beside Follow Me.

**In a double battle** Petal Dance and Outrage (200, the same effect) aim at a foe drawn each turn as Uproar's is
(target 0x02):

| Rule | Value |
|---|---|
| The draw | one, whose low bit picks the foe when both stand |
| When | as the action starts, before the checks that may stop the move (confusion, paralysis), and so for Uproar too |
| A locked user's choice | keeps its last target |
| The AI | scores it as a plain damaging move under flags 0, 1, 2, 3 and 7, and is not asked while its Pokémon is locked |

`confirmed`: `battle_doubles.py`'s outrage cases, as the uproar cases with Outrage: 12 cases, 96 of 96 turns the same,
confused users among them.

| Engine changed | Turns the same |
|---|---|
| the foe drawn after the checks | 66 of 96 |
| the locked choice's target the battler across | 80 of 96 |

**The first mover in a record.** The recorder takes the first mover as the first side whose PP falls;
`battle_turn_test` passes over a first action that spent no PP when the other side's PP fell.

## Uproar

**Effect 159** (Uproar 253, Normal, physical, power 50, target 0x02: a random foe, a sound move). Source:
`~/pt-explainer/out/effects-137-267-159.txt`, part 3.

| Rule | Value |
|---|---|
| Its foe | drawn as it starts, as Metronome's called moves do: with both foes standing, one draw whose low bit picks the foe |
| The hit | plain damage at that foe |
| Turns | after its first hit, the hit's chance draw (after the damage draw and before the passes): the draw % 4 + 3, in bits 4-6 of the user's condition word (+0x70) |
| Lock, while the turns are set | the player is not asked, and the AI makes no draws for it |
| A locked choice | keeps its last target, and the foe is drawn again each turn |
| A locked use | spends no PP, and makes no new draw for the turns |
| Count | at each turn's end, after the field's steps and the battlers' own steps, the turns fall by 1 |
| At 0 | the uproar ends, so it lasts 3 to 6 turns, counting the first |

Refused: Uproar beside Follow Me.

**Sleep while one runs.** Soundproof shuts out the noise: its holder sleeps on and can be put to sleep.

| When | What | Line |
|---|---|---|
| a sleeper's move comes | it wakes, with no count of its sleep, and moves | 305 |
| the turn's end, before the uproar's turns fall | every sleeper wakes, in battler order | 305 |
| a sleep move at a battler | its accuracy draw, then nothing | 323 at one in its own uproar, else 326 |
| Rest | nothing, no HP either | the same two |
| Yawn | fails | 796 |
| Yawn's sleep comes due | the battler stays awake, after the uproar's own line | the same two |
| the user is kept from moving (paralysis seen) | the uproar ends at that turn's end | 314 |
| the user misses, or sleeps (with Soundproof) | the uproar goes on, its turns falling | 311 |

`confirmed`: `battle_turns.py`'s loud cases, 42 cases, 168 of 168 turns the same, and `battle_doubles.py`'s loud cases, a partner asleep and the foes' Spore, 9 cases, 36 of 36.
The lines are read from the game's message box in a case of each, but 326 at a sleep move and as Yawn's sleep comes due, which are `likely`
(the explainer, `~/pt-explainer/out/effect-187.txt`), as is Effect Spore's sleep kept off.

| Engine changed to | Cases that differ, of 51 |
|---|---|
| no uproar keeps anyone awake | 30 |
| Soundproof not read | 6 |
| no waking before a move | 9 |
| no waking at the turn's end | 3 |
| a sleep move lands | 6 |
| Rest works | 6 |
| Yawn works | 6 |
| Yawn's sleep comes | 3 |
| the uproar goes on past a stop | 1 |
| its user's sleep ends it | 3 |

The AI scores Uproar as a plain damaging move, picking a foe as its target as for a chosen move; flag 0's Soundproof
test for sound moves is the only other term (`likely`). The engine measures it under flags 0, 1, 2 and 7: flag 2 has
no block for it (`~/pt-explainer/out/effects-137-267-159.txt`), `confirmed` by `battle_turns.py`'s uproar2 cases,
Uproar beside Tackle under flags 0x07: 6 cases, 24 of 24 turns the same.

`confirmed`: `battle_doubles.py`'s uproar cases, every battler at 999 HP for eight turns, so an uproar ends and starts
again. Uproar beside Tackle for player battler 0 against Tackle and Growl or Leer; for Magnemite beside Tackle, with
Ralts on Tackle and Growl. 12 cases: 96 of 96 turns the same.

| Engine changed | Turns the same |
|---|---|
| 2 to 5 turns | 69 |
| PP spent on locked turns | 29 |
| the chosen target in place of the drawn foe | 3 |
| the turns drawn again at each hit | 31 |
| the user's own slot as a locked choice's target | 62 |
| no lock | 62 |

**Not measured:** its end by a flinch, confusion or ice; Follow Me; flags 3 and 5. A record with both foes locked in an uproar has no AI
draw to mark where a turn starts, so the cases keep Ralts off Uproar.

## False Swipe

**Effect 101** (False Swipe, move 206) is a plain damaging hit, except that damage that would knock its target out
leaves it at 1 HP, as after Endure; the draws are a plain hit's.

`confirmed`: `battle_turns.py`'s swipe cases, the strong player's False Swipe every turn at a wild Starly of 30 HP,
and a trainer's Pokémon with Tackle and False Swipe choosing under flags 0x01 and 0x03: 18 cases, 72 of 72 turns the
same; with the target not spared, 24 of 35 (with refused turns left out).

Flag 2 has no block of its own for it: its general terms score it as any damaging move, the knock-out estimate
included, although the hit cannot knock out (`~/pt-explainer/out/effects-177-46-38-101-260-253.txt`, 4).
`confirmed`: `battle_turns.py`'s fswipe cases, False Swipe beside Tackle under flags 0x05 and 0x07, the player's
battler at 200, 12 and 6 HP, five turns: 22 cases, 91 of 91 turns the same; with no damage estimate for it, 83 of 87.

**Not measured, refused by the engine:** the trainer AI with it under flags past 0, 1, 2 and 7.

## Endure

**Effect 116** (Endure 203, Normal, status, at the user, priority +3). Source: `~/pt-explainer/out/effect-116.txt`.

| Rule | Value |
|---|---|
| Success rule | Protect's, sharing its counter: the chain of Protect, Detect and Endure, one 16-bit draw, and failure for the last to act |
| On success | marks the user for the rest of the turn (the turn record's bit 0x200, `guess` from the code; the engine keeps it in `Turn::endured`) |
| Each hit that would knock it out | leaves it 1 HP instead |
| Moves that respect Protect | still hit: it does not stop a move |
| The AI | scores it as a status move with no entry under flags 0, 1 and 7 |

`confirmed`: `battle_doubles.py`'s endure cases, Endure beside Tackle and Tackle beside Endure for the player battlers
against Tackle and Growl or Leer, and for Magnemite and Ralts against Tackle, six turns at 999 HP (12 cases), and the
same for three turns with the Endure users at 3 HP (12 cases): 96 of 102 turns the same. The other 6 follow a foe's
faint, which gives the player battlers a level from their real experience, and the game keeps the HP above the
made-up maximum.

| Engine changed | Turns the same |
|---|---|
| without the 1 HP kept | 93 |
| Endure out of the chain | 80 |

Flag 2 (`~/pt-explainer/out/effect-116.txt`, block 0x146C) reads only the AI's own HP:

| The AI's HP | Score |
|---|---|
| below 4% | -1 |
| from 4% to below 35% | a draw, +1 at 70 or more |
| from 35% | -1 |

`confirmed` by `battle_turns.py`'s endure2 cases, Endure beside Tackle under flags 0x07 at 100%, 50%, 30%, 10% and 2%
of its HP: 24 cases, 62 of 62 turns the same, Endure used on 29; with no band for the draw, 32 of 42.

**Not measured:** Endure beside a Focus Band or a Focus Sash; Endure against
Self-Destruct, a multi-hit move, Bide or a fixed amount (`likely`: every hit takes the same step).

## Rollout

**Effect 117** (Rollout 205, Rock, physical, power 30, accuracy 90; Ice Ball 301, Ice) locks the user into the move for
five uses. Source: `~/pt-explainer/out/effect-117.txt`.

| Rule | Value |
|---|---|
| The first use | sets the lock bit (battler +0x70 bit 0x1000, the one Bide uses) and a count of 5 (+0x88 bits 15-17, `guess` from the code; the engine keeps it in `BattleState::rolls`, counted after the use) |
| Each use | lowers the count and doubles the base power once for every use before it: 30, 60, 120, 240, 480 |
| After Defense Curl | twice that |
| Ends the lock | the fifth use, or a miss |
| Draws | none of its own: each use makes the usual accuracy, critical-hit and damage draws |
| While it lasts | the battler is not asked, as in Bide's turns: the trainer AI makes no draw for it, the player's choice is taken from it, and it keeps the target of its last choice |
| PP | comes off the first use only |
| The AI | scores it as a plain power-30 move: no flag has an entry for it |

`confirmed`: `battle_doubles.py`'s rollout cases, Rollout beside Tackle and Tackle beside Rollout for the player
battlers against Tackle and Growl or Leer (6 cases), and Rollout beside Tackle for Magnemite or for Ralts, the other
foe with Tackle and Growl or Leer, so its pick opens each turn of the record (12 cases), six turns at 999 HP: 108 of
108 turns the same, 45 of them with a foe in the chain.

| Engine changed | Turns that differ |
|---|---|
| without the doubling | 19 of the player's 36 and 35 of the foes' 72 |
| PP spent at each use | 23 and 37 |
| a miss not ending the chain | 2 of the player's |

Flag 2 has no block for it (`~/pt-explainer/out/effect-117.txt`). `confirmed`: `battle_turns.py`'s r208 cases,
Rollout beside Tackle under flags 0x07 and 0x21 (flag 5 has no block either), with the Bug Bite cases above: 96 of 96
turns the same. The chain's later turns spend no PP, so the recorder's first mover, the first side whose PP falls,
names the other battler there; the replay reads them as Petal Dance's (`~/pt-explainer/out/rollout-lock-order.txt`
read a sort by index for a locked battler, which puts the HP 1 off on both sides).

**Not measured:**
- Defense Curl's doubling (`likely`, from the code);
- a protected target (`guess`: its own path ends the lock, as a miss does);
- the battler kept from moving in the chain, asleep, paralysed or flinching (refused);
- a switch; Ice Ball;
- both foes in a chain at once (the record has no pick to open the turn).

## Snore

**Effect 92** (Snore 173, Normal, special, power 40, accuracy 100, chance 30). Source:
`~/pt-explainer/out/refusals-embargo-painsplit-snore.txt`.

| Rule | Value |
|---|---|
| Asleep | used through sleep: the turn's sleep check passes it, and it hits with a draw for the flinch, as Bite (Flinching) |
| Awake | makes the accuracy draw and fails, with a pass; that the accuracy draw comes first is from the records |
| The AI, flag 0 | -8 when its battler is awake, no draw |
| The AI, flag 2 | +2, no draw |

`confirmed`: `battle_turns.py`'s snore cases, the wild Starly's asleep for 3 or 5 turns against Tackle, and a
trainer's beside Tackle under flags 0x01 and 0x07, asleep or awake: 24 cases, 105 of 105 turns the same.

| Engine changed | Result |
|---|---|
| awake with no accuracy draw | one draw short |
| without flag 2's +2 | 89 of 93 the same |
| without flag 0's -8 | 78 of 85 the same |

**Not measured:** Sleep Talk calling it; Soundproof on the target (`guess`: no draws); a double battle.

## Sketch

**Effect 95** (Sketch 166, status, accuracy 0, PP 1). Source: `~/pt-explainer/out/effect-95-sketch.txt`.

| Rule | Value |
|---|---|
| Draws | none |
| Effect | the target's last used move takes the first slot holding Sketch for good, with the move's full PP, and a pass |
| Then | a pass either way |
| Fails | with no last move, one the user knows, or Struggle, Sketch or Chatter |
| The AI | no script has a term for it |
| A caught Pokémon | keeps the battler's moves, so the copy stays |

`confirmed`: `battle_turns.py`'s sketch cases, the wild Starly with Sketch alone or beside Tackle against the player's
Tackle or Growl, four turns: 14 cases, 56 of 56 turns the same; with one pass, 2 draws short.

**Not measured, refused by the engine:** Sketch by the player's side, whose party keeps the move after the battle; a
transformed user (Transform is refused).

## Self-Destruct

**Effect 7** (Self-Destruct 120, Normal, physical, power 200; Explosion 153, power 250). Source:
`~/pt-explainer/out/effect-7.txt`.

| Rule | Value |
|---|---|
| Targets | every other battler on the field, the ally included |
| The user's HP | set to 0 on the first target, before the damage |
| Each target's hit | its raw Defense halved (rounding down) before the stage multiplier and the other modifiers |
| The user | faints at the end of the use |

In a single battle where the user moves first and the trainer has a Pokémon to send in, the other battler's move goes
at no target: its PP spent, with no draw, as after Memento (`~/pt-explainer/out/selfdestruct-faint-draws.txt`).
`confirmed` by `battle_turns.py`'s chant5-blast cases: 6 of 6 first turns the same; with the PP not spent, 0 of 6.

The trainer AI estimates it at 0, as for Sucker Punch, so it is never the strongest move and flag 7 gives it only the
partner terms. Flag 0:

| Case | Score |
|---|---|
| a Ghost target | -10 |
| Damp; the target's ability is loaded unless the AI's own ability is Mold Breaker | -10 |
| no Pokémon left off the field on the AI's side, one still on the target's side | -10 |
| no Pokémon left off the field on the AI's side, none on the target's side | -1 |

`confirmed`: `battle_doubles.py`'s selfdestruct cases, Self-Destruct beside Tackle and Tackle beside Self-Destruct for
the player battlers against Tackle and Growl or Leer (6 cases), and for Magnemite and Ralts against Tackle (12 cases),
three turns at 999 HP: 49 of 54 turns the same. The other 5 follow a foe's explosion, which gives the player battlers
a level from their real experience, so the made-up maximum HP of 999 goes to 25.

| Engine changed | Turns the same |
|---|---|
| the Defense not halved | 43 |
| the user not fainting | 43 |
| Self-Destruct estimated | 18 |
| without flag 0's -1 | 47 |

Flag 1, as the estimate is never a knock-out: a draw for -2 at 51, then at a four-times target a draw for +2 at 80
(never, for a Normal move).

Flag 2 (`~/pt-explainer/out/effect-7.txt`):
1. -1 at a target's evasion above neutral, and from +4 a draw for another -1 at 128.
2. Then at 80% of the AI's own HP or more with the AI moving first (the order test, operand 1), a draw for -3 at 50.
3. Else above half, a draw for -1 at 50.
4. Else a draw for +1 at 128.

`confirmed` by `battle_turns.py`'s blast cases, Explosion beside Tackle under flags 0x07, by the order, at 100%, 60%,
40% and 20% of its HP, the player's evasion at +0, +1 or +4: 100 of 100 turns played the same; without flag 2's block,
0 of 68. At 20% the game's turns differ by four draws in 4 of 22 cases, where the explainer reads a second draw for +1
at 30% or less; the engine refuses flag 2 there.

**Not measured:**
- Damp on the field (refused);
- a miss (`guess`: the user still faints in the engine; the game may not run the effect at all when every target is
  missed);
- a target behind a substitute or protected;
- flag 2 at 30% of the AI's HP or less (refused).

## SolarBeam

**Effect 151** (SolarBeam 76):

| Turn | What happens |
|---|---|
| Outside sun, the first | the user charges: no draw, two passes, the move locked (the charge-lock bit, as Bounce and Dig), and its PP spent |
| Outside sun, the second | it strikes as a plain hit, with no PP and a pass at the end |
| In sun | it strikes at once |

The trainer's AI estimates it at 0, as Magnitude. Flag 2, with no draw:
1. -2 at a target it does not hurt fully.
2. Else +2 in sun or holding a Power Herb (271).
3. Else -1 at 38% of its own HP or less.

In rain, sand and hail it charges as outside sun, and its damage is halved, truncated, before the 2 is added.
`confirmed`: `battle_turns.py`'s weak-beam cases, in each weather: 9 cases, 36 of 36 turns the same; not halved, all 9 cases differ;
halved after the 2, all 9 too.

[A double battle](battle-doubles.md#moves-that-play-as-in-a-single-battle) plays it the same. The engine refuses flag 2 at a target that knows
Protect (the game reads the moves it has seen the target use, which the engine does not keep). Cloud Nine and the
Power Herb's use are not measured (`likely`, from the explainer).

## Razor Wind, Skull Bash and Sky Attack

They charge as SolarBeam does (two passes, the charge-lock bit, the PP spent), in every weather, and strike the turn after with
no PP:

| Move | Effect | The charge | The strike |
|---|---|---|---|
| Razor Wind (13) | 39 | plain | critical stage +1 |
| Skull Bash (130) | 145 | raises the user's Defence a stage, with one draw more | a plain hit |
| Sky Attack (143) | 75 | plain | critical stage +1, and a flinch at the move's chance (30) |

A Power Herb lets each strike on the turn it is chosen; Skull Bash's Defence rises then too, without the draw.

The trainer's AI estimates them at 0. Under flag 2 Razor Wind and Skull Bash are scored as SolarBeam, without the sun.

`confirmed`: `battle_turns.py`'s winds cases, each move by the player's side first and second, by a wild foe, with a Power Herb,
and beside Tackle for the trainer under flags 0x01 and 0x07: 84 cases, 432 of 432 turns the same. A case stops at its first
turn that differs:

| Engine changed | Cases that differ, of 84 |
|---|---|
| no draw with Skull Bash's rise | 28 |
| no rise | 28 |
| each strike a plain hit | 30 |

`confirmed`: `battle_turns.py`'s solar cases, the player's SolarBeam at the wild Starly, the Starly's beside Tackle,
and the trainer's beside Tackle under flags 0x01, 0x03 and 0x07: 24 cases, 144 of 144 turns the same; and solar2, the
player's at a Starly that knows Sunny Day alone: 4 cases, 16 of 16.

| Engine changed | Turns the same |
|---|---|
| one pass on the charge | 33 of 53 |
| PP spent on the strike | 53 of 73 |
| the power in the estimate | 126 of 130 |
| no flag 2 -2 | 123 of 127 |
| charging in sun | 8 of 12 |

## Last Resort

**Effect 246** (Last Resort 387):

| Rule | Value |
|---|---|
| The list | each battler keeps a list of the moves it has used since it came in, up to four, each once, Last Resort not counted |
| Struggle and moves called by others | counted as the game's list counts what goes ahead (`likely`) |
| K | the moves known, counted to the first empty slot |
| Works | when K is 2 or more and the list holds K - 1 or more: then a plain hit of power 130 |
| Else | it fails after the accuracy draw |
| Flag 0 | -10 when it would fail |
| Flag 2, no draw | -1 at a target it does not hurt fully, else +1 when it would work |
| The list cleared | as the battler comes in (`guess`, from the explainer) |
| Mimic copying Last Resort | clears it in the game; the engine does not clear it then |

`confirmed`: `battle_turns.py`'s resort cases, the player's Last Resort beside nothing used (it fails), the wild
Starly's beside Tackle, and the trainer's beside Tackle under flags 0x01, 0x03 and 0x07: 24 cases, 144 of 144 turns the
same. Flag 2's +1 does not change a choice in these cases (`likely`).

| Engine changed | Turns the same |
|---|---|
| needing all K used | 74 of 89 |
| always working | 24 of 44 |
| never working | 74 of 89 |
| failing with no accuracy draw | 84 of 94 |

## Role Play

**Effect 178** (Role Play 272):

| Rule | Value |
|---|---|
| Draws | none |
| Fails | for a user with Multitype or holding the Griseous Orb (112), or at a target with Wonder Guard, Multitype or no ability |
| Does not fail | when the abilities are already the same |
| Else | the user takes the target's ability, with a pass, and a pass at the end |
| The engine refuses | taking Truant, Slow Start, Trace or Forecast (each has state the game sets as it is taken). [A double battle](battle-doubles.md#moves-that-play-as-in-a-single-battle) plays it the same |

Flag 2:
1. -1 when the AI's own ability is one it seeks.
2. Else at a target with one, a draw at 50 for +2.
3. Else -1.

The abilities it seeks: Speed Boost, Battle Armor, Sand Veil, Static, Flash Fire, Wonder Guard, Effect Spore, Swift
Swim, Huge Power, Rain Dish, Cute Charm, Shed Skin, Marvel Scale, Pure Power, Chlorophyll, Shield Dust, Adaptability,
Magic Guard, Mold Breaker, Super Luck, Unaware, Tinted Lens, Filter, Solid Rock and Reckless.

| Rule | Confidence | Evidence |
|---|---|---|
| The target's ability it reads is its species' own, not the battler's | `likely` | in a run not kept, a Turtwig given Huge Power drew the trainer's -1 with no draw; the engine does not play Huge Power, so those turns' damage differed |
| After the AI's Role Play shows the target's ability, it reads the shown one | `likely` | the same run |

The engine refuses a species with two abilities, and a battler whose ability is not its species' own.

`confirmed`: `battle_turns.py`'s roleplay cases, the player's at the wild Starly, the Starly's beside Tackle, and the
trainer's beside Tackle under flags 0x01, 0x03 and 0x07: 24 cases, 144 of 144 turns the same; and roleplay2, the
player's at a Starly given Wonder Guard and the trainer's at a player of Wurmple's species and ability (Shield Dust)
under flag 0x07: 12 cases, 48 of 48.

| Engine changed | Turns the same |
|---|---|
| no copy | 33 of 53 |
| no pass for it | 33 of 53 |
| no flag 2 -1 | 123 of 127 |
| Wonder Guard copied | 32 of 36 |
| +2 and no draw | 16 of 24 |
| the AI's own ability not read | 25 of 33 |

## Mimic

**Effect 82** (Mimic 102). Source: `~/pt-explainer/out/mimic-gravity.txt`.

| Rule | Value |
|---|---|
| Draws | none |
| Copies | the target's last used move (ctx+0x307C + 2 x battler) into the slot that holds Mimic, with the move's PP but at most 5 |
| Mark | the slot in the counter word (bits 2-5, one a slot) |
| The party | keeps its own move and PP there, so Mimic comes back after the battle |
| Fails | with no last move, a move the user knows, or Metronome, Struggle, Sketch, Mimic and Chatter (0x0226EC5C) |
| After the move, whether it copies or fails | only the pass at the end (`playMimic` in effects_other.cpp makes one pass either way) |
| The engine | clears a battler's last move as it comes in (`guess`) |
| The AI | one load under flag 0, nothing else |

`confirmed`: `battle_doubles.py`'s mimic cases, Mimic beside Tackle for the player battlers and for Magnemite and
Ralts, six turns at 300 HP: 12 cases, 72 of 72 turns the same, 6 copies. The replay carries each battler's last move
from the engine's last turn. In a single battle: the sg-mimic cases, Mimic beside Tackle for the player against Tackle
and Growl and for the trainer under flag 0x01, 12 cases, every turn the same.

After a single battle the party keeps the PP of each slot but the mimicked one, as after a double battle
(`wild_test.cpp`, `keptAfterMimic`; `guess` for the PP, which no record compares).

**Not measured:** a transformed user and a target behind a substitute (neither played); the slot after a switch-out
within the battle.

## Lucky Chant

Lucky Chant (move 381, effect 240):

| Rule | Value |
|---|---|
| Draws | none |
| Counter | 5 on the user's side (the explainer reads it as bits 12-14 of the side word at battle context +0x1BC + 4 × side, `likely`) |
| Count | each turn's end takes 1 from each side's counter, so it covers the turn it is used and four more |
| Used again while the counter is not 0 | fails, and the counter is not renewed |
| While it lasts | a hit on that side still takes its critical-hit draw, but is never critical |
| Draws after the move, single battle | as after a stat move: 4 values, or a miss's 2 when it fails |
| Passes, double battle | a pass, then one at the end; a failed one makes only the pass at the end |
| Flag 0 | takes 10 off with Lucky Chant already on the trainer's side (the explainer's reading) |
| Other flags | flags other than 0, 1, 2, 5 and 7 are refused with it |

**Flag 2** has a block of its own for it and no general part for status moves
(`~/pt-explainer/out/luckychant-flag2.txt`). Each path ends the block:

- below 70% of its own HP: -1, no draw;
- else, when the target has been seen using a move of effect 43, 200 or 209 (a high critical-hit chance: Slash,
  Blaze Kick, Cross Poison and the others): +1, no draw;
- else one draw: +1 when its low byte is below 64.

`confirmed`: `battle_turns.py`'s chant cases under flags 0x05 and 0x07, Lucky Chant beside Tackle with the trainer's
Pokémon at 200, 100 and 40 of 200 HP, eight turns: 24 cases, 192 of 192 turns the same; and the chantslash cases, the
same at full HP against the player's Slash: 12 cases, 96 of 96.

| Engine changed | Turns the same |
|---|---|
| no block | 16 of 40 |
| +1 at 64 or more | 149 of 155 |
| without the seen-move test | 12 of 24 of the Slash cases |

`confirmed`: `battle_turns.py`'s chant cases:

| Cases | Result |
|---|---|
| the player's Lucky Chant every turn and the trainer's Pokémon's beside Tackle (flags 0x23) | 12 cases, 120 of 120 turns |
| in the wild battle, where critical hits are drawn, the player's Lucky Chant against the Starly and the Starly's beside Tackle against the player's Tackle | 11 cases, 110 of 110 turns the same; with the critical hits not stopped, 4 turns differ |

`battle_doubles.py`'s chant cases: battler 2's Lucky Chant every turn, and both foes with Tackle beside it: 6 cases, 60
of 60 turns; with the critical hits not stopped, 8 differ; with a pass after a failed one, every case differs on its
second turn.

## Lock-On

Lock-On (move 199, effect 94; Mind Reader shares the effect and is played the same way, not measured):

| Rule | Value |
|---|---|
| Draws | none: its accuracy is 0 |
| Lock | 2 turns on the target, for the user (the explainer reads bits 3-4 of the target's word +0x80, and its +0x8C for the user, `likely`) |
| Count | each turn's end takes 1, so the lock covers the rest of its turn and the next |
| While it lasts | the user's moves at that target still take their accuracy draw, but a miss hits |
| Using the lock | does not end it |
| A switch or a replacement | ends a lock on the battler leaving and its own locks |
| Double battle | a pass after it and one at the end |
| Flag 0 | takes 10 off with a lock already on the target, or with No Guard (99) on either side (the explainer's reading) |
| Other flags | flags other than 0, 1, 5 and 7 are refused with it |

`confirmed`: `battle_turns.py`'s lock cases, the wild Starly's and the trainer's Pokémon's Lock-On beside Tackle with
their accuracy stage at 0: 14 cases, 140 of 140 turns the same; with a miss not turned into a hit, 13 of the first 65
differ. `battle_doubles.py`'s lock cases, both foes with Lock-On beside Tackle, accuracy stage 0: 6 cases, 60 of 60
turns; without the lock's hit, 6 differ. A lock ended by a switch is not measured.

In a double battle (`~/pt-explainer/out/lockon-doubles-mark.txt`):

| Rule | Value |
|---|---|
| The lock's turns | bits 3-4 of the target's word +0x80: 0x10 when set, 0x08 after one end of turn, then 0 |
| Sure | only the user's moves at that target |
| Roll as usual | its partner's, a foe's, and its own at the other foe |
| A spread move | sure only at the locked one |
| The count | goes down on the target's own step of the turn's end, in turn order |
| A fainted target's count | does not go down |

The records show the 0x08 after the turn the lock was set; the doubles replay compares it with the engine's count and
carries it from turn to turn. `confirmed` by the lock cases recorded in the dpart set (both foes with Lock-On beside
Tackle at accuracy stage 0, 6 cases): every turn the same, the mark included. A fainted target's mark is not measured.

## Bide

**Effect 26** (Bide, priority +1, accuracy 0) takes three turns with no draw of its own:
1. The first uses 1 PP and sets the user's condition word (+0x70) bits 0x1000 (locked into the move) and 0x200 (bits
   8-9, a counter of 2).
2. On the next two turns the user is not asked: no choice and, for a trainer's or wild Pokémon, no AI draw. It uses
   Bide again at priority +1, with no PP. The counter falls by 1 as the move begins.
3. At 1 nothing more happens.
4. At 0 the lock clears and Bide deals twice the damage the user took from moves since it began, with no accuracy,
   critical or random factor, at the last battler that dealt it (in a double battle, a foe drawn by the retarget when
   that one is down, the explainer reads).

| Rule | Value |
|---|---|
| No damage taken | it fails |
| A flinch or full paralysis on a later turn | clears both bits |
| Draws after the move, every turn | those of a move that lands: 4 in a single battle; in a double battle a pass after the user and one at the move's end |
| Where the engine keeps the store and the last attacker | the battle state (`BattleState::stored` and `struckBy`), as the game keeps them outside the battler (ctx+0x30E4 and ctx+0x30F4 per battler, the explainer reads) |

The trainer's AI (the explainer's reading, `likely`):

| Flag | Score |
|---|---|
| 0 | takes 10 off at a Ghost type or Wonder Guard (25) |
| 2 | takes 2 off when the user's HP is at 90% or less, with no draw |
| 1 and 7 | score it as a status move |

`confirmed`:

| Cases | Setup | Result |
|---|---|---|
| `battle_turns.py`'s bide | the player's Bide against the wild Starly with Tackle in both slots, and the Starly's beside Tackle (its locked turns make no choice draw; `record` ends such a turn at the next turn's opening draws, and takes the first mover from the Bide bits as well as the PP) | 12 cases, 90 of 90 turns the same, 22 releases |
| `battle_doubles.py`'s bide | battler 0's Bide beside Tackle against the foes with Tackle and Growl or Leer, and Magnemite's beside Tackle (flags 0x81; the record keeps an old target for a foe that is not asked) | 12 cases, 72 of 72 turns the same, 11 releases |

The failure with no damage, the retarget and the end by full paralysis are `likely` (synthetic tests only).

**A faint from its release in a double battle** gives its experience at once and has the two passes of any release, and the battle
goes on. `confirmed`: `battle_doubles.py`'s bide-fells cases, by the player's side and by a foe, 12 cases, 36 of 36 turns the
same; with one pass after the faint, each of the four releases of a first run that felled a foe differs.

**Its release strikes a Ghost type** as any other: `confirmed`, `battle_turns.py`'s 4 `walllast-bide-ghost` cases, 16 of 16 turns the same; with no damage at a Ghost, 8.

**Not measured, refused by the engine:** Bide's
turns while confused or asleep, and the trainer's AI with Bide under flags past 0, 1, 2 and 7, at a Ghost type or
Wonder Guard.

## Counter and Mirror Coat

**Effect 89** (Counter, physical, priority -5) and **effect 144** (Mirror Coat, special, priority -5):

| Rule | Value |
|---|---|
| Damage | twice the damage of the last physical (Counter) or special (Mirror Coat) hit the user took this turn, at the battler that dealt it |
| Not counted | critical, random factor, STAB or type multiplier |
| The class | the move record's, not its type's |
| The store | each hit stores its damage over the one before, so the last hit and its dealer count; status moves store nothing; cleared at the turn's end |
| Accuracy | its ordinary accuracy draw whether it works or not |
| Fails, as a miss with nothing after it | with no such hit, with the dealer on the user's side, or with the dealer down |
| Where the engine keeps the store | in the turn (`Turn::struck`), as the game clears it each turn (ctx+0x1D8 + 0x40 per battler, the explainer reads) |

The trainer's AI: flags 0 and 1 estimate them at 0 damage, so they are never the strongest move. Flag 2 scores them
(the explainer's reading, matched by the runs below):
- -1 at a target asleep, infatuated or confused, and nothing more;
- at 30% of its own HP or less, a draw at 10 for -1, and at half or less, a draw at 100 for -1;
- knowing the other move of the pair, a draw at 100 for +4, and nothing more;
- at a taunted target, a draw at 100 for +1;
- when the target's last move had no power, or it has used none: nothing more when either of its types is Normal to
  Steel (Fire to Dark for Mirror Coat); else a draw at 50 that ends it when it fails, then a draw at 100 for +4;
- when the target's last move had power: -1 when it is of the other class, else a draw at 100 for +1.

`confirmed`, `battle_turns.py`:

| Cases | Setup | Result |
|---|---|---|
| counter | the player's Counter or Mirror Coat against the wild Starly with Tackle, Gust, Growl, or Tackle and Gust, and the Starly's Counter beside Tackle | 33 cases, 198 of 198 turns the same |
| counter-ai | the trainer's Pokémon with Counter beside Tackle, or with Mirror Coat as well, under flags 0x03 and 0x07, against the player's Tackle, Gust or Growl | 34 cases, 204 of 204 turns the same |

| Cases | Engine changed | Turns changed |
|---|---|---|
| counter | Counter at three times the damage | 22 |
| counter | Counter with no draw on a failure | 19 |
| counter | the classes swapped | 29 |
| counter-ai | Counter estimated as a damaging move | 26 |
| counter-ai | flag 2's rule without its stops | 9 |
| counter-ai | without the -1 for the other class | 3 |
| counter-ai | with no 50 draw | 7 |

Whether the first or the last of two hits in a turn counts, and the dealer down or on the user's side, are `likely`
(synthetic tests only).

**Not measured, refused by the engine:** Counter and Mirror Coat in a double battle, at a type they cannot touch or at
Wonder Guard, and the trainer's AI with them at such a target.

## Wrap and Bind

**Effect 42** (Wrap, Bind and others) deals damage as plain damage.

| Rule | Value |
|---|---|
| After a hit on a target not already held | one draw from 0x02242C91, the confusion length's draw, sets bits 13-15 of the target's condition word (+0x70) to the draw mod 4 plus 3, so 3-6 |
| A target already held | makes no draw and keeps its counter |
| At the turn's end, after poison or a burn | each held battler's counter falls by 1 |
| While the counter is not 0 | the battler loses a sixteenth of its maximum HP, rounded down, at least 1, with no draw |
| At 0 | it is let go with no loss; so a hold costs 2-5 losses |
| Ends at once | when the battler that holds faints or its place is filled by another Pokémon (a switch, a send-in or, in a double battle, a replacement) |
| Single battle, on that end | the other side's counter is cleared |
| Double battle | the engine keeps, for each battler, which one holds it (`BattleState::trapper`, saved with the battle) and with which move (`BattleState::trapMove`), which the lines at the turn's end name |
| A held trainer's Pokémon | does not test a switch out (battle.md, The trainer's switch-out test, 0x2000 to 0x8000) |

`confirmed`:

| Cases | Setup | Result |
|---|---|---|
| `battle_turns.py`'s wrap | Wrap for the player against the wild Starly with Tackle in both slots, Bind for the Starly beside Tackle, and Wrap for the trainer's Pokémon beside Tackle (flags 0x23), 300 HP, 8 turns | 18 cases, 144 of 144 turns the same, 67 losses to a hold |
| `battle_doubles.py`'s wrap | Wrap for both player battlers against the foes with Tackle and Growl or Leer, and Bind and Wrap for the foes beside Tackle (flag 7) | 12 cases, 60 of 60 turns the same, 38 losses |

The minimum of 1 and the release on a newcomer are `likely` (synthetic tests only); the explainer reads Grip Claw
making the hold last its longest, and Rapid Spin ending it.

**Not measured, refused by the engine:** a faint from a hold, Magic Guard (98) on the held battler, and a
run, switch, ball or item in a turn with a battler held, as with any condition.

## Flag 2's simple blocks

The trainer's AI under flag 2 (Expert) for six effects whose blocks have no ladder (the explainer's reading,
`~/pt-explainer/out/ai-flag2-part4.txt`):

| Effect | Flag 2 |
|---|---|
| Defense Curl (156), Teleport (153) and Safeguard (124) | no block; flag 2 adds nothing and draws nothing |
| Fake Out (158) | +2, no draw |
| Imprison (192) | on the turn the AI's battler came in, nothing; later, a draw, below 100 nothing, else +2 |
| Poison Powder's effect (66, battle.md, Poison) | -1 at the AI's own HP below half, else -1 at the target's at half or less; no draw |

`confirmed` by `battle_turns.py`'s flag2 cases, each move beside Tackle (Imprison beside Pound, which the player does
not know) under flags 0x07, and Poison Powder at either side's HP 100% or 40%: 40 cases, 120 of 120 turns the same;
without Fake Out's, Imprison's and Poison Powder's terms, 81 of 99.

**Not measured:** these effects under flags 3, 4, 6 and from 8.
