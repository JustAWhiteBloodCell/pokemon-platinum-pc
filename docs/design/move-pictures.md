# The pictures of move animations

A battle plays a move's pictures where every command of its script is one of those below; any other move keeps its
sounds only. The scripts are in [move-animations.md](../re/move-animations.md), the particle files in
[particles.md](../re/particles.md).

| Part | Where |
|---|---|
| The script, the shakes, slides and colours | `src/apps/move_pictures.*` (`MovePictures`) |
| The particles and their drawing | `src/apps/move_pictures_particles.*` (`ParticlePlay`, `drawParticles`) |
| Which emitters are drawn, and where they start | `src/apps/move_pictures_emitters.*` |
| The flat pictures | `src/apps/move_pictures_flat.*` (`FlatPlay`) |
| The water of Surf and Muddy Water | `src/apps/move_pictures_water.*` (`WaterPlay`) |
| Where a Pokémon is posed by the pass alone | `src/apps/move_pictures_poses.*` (`poseAt`) |
| The Pokémon's doubles; its copies in front | `src/apps/move_pictures_doubles.*` (`DoublePlay`), `src/apps/move_pictures_copies.*` (`CopyPlay`) |
| In a battle | `src/apps/battle_screen_moves.cpp`: the beats Pictures and PicturesEnd start them and wait for their end |

| | |
|---|---|
| Drawn whole | 449 of the game's 467 moves; all 378 the story's trainers know, 4,592 uses |
| State | None in a save or in the battle's state: the screen makes the player as the move starts and drops it after its end |
| Random numbers | The player's own, from a fixed start; never the battle's |
| Battle scene OFF | No pictures, as no sounds |
| A file that does not read | The move keeps its sounds |
| Cost | Made as the battle screen is, 44 to 60 ms for the waits of all sounds. A frame that draws: 0.27 ms on average and 7 ms at most (move 435, large turned squares), and 0.24 to 0.37 ms for the layer, an effect held only while its move plays (one core, -O2) |

## Commands

| Command | Drawn |
|---|---|
| 47 | 46 with a number a task calls the emitter by; a plain 46's is 0 (`likely`) |
| 51, 46, 50, 53 | Loads a file into a slot, starts an emitter of it, waits for all, frees the slot |
| 48 SLOT, six emitters, 18 | One of the six by the user, where the file has it ([below](#an-emitter-for-each-user)). 72 before it goes on, so 49, for a move at the user's own partner, is not reached |
| 46's places | 0, 3, 4, 19 and 20; 17 with its START 0 to 34 but 12, 13 and 29, its DIRECTION 0 to 2, 5 to 21 and 26, and BITS 16 and 4096 ([particles.md](../re/particles.md#places-and-ways)). DIRECTION 6 at the user's own partner has no known record and goes along the file's axis |
| 45 33 0 | The background and the platforms toward a colour |
| 45 33 2 | The same of the background the move shows (Thunder's white sky: `confirmed` by the game's pictures) |
| 45 34, with a hold or without | A Pokémon toward a colour and back |
| 45 42 | A Pokémon's width and height out and back ([below](#how-a-pokémon-stretches)) |
| 45 36 | A Pokémon shakes |
| 45 57 | A Pokémon slides |
| 45 52 | A Pokémon goes sideways: dots and steps, the other way for one of the foe's side whoever attacks (`confirmed`: Rage 24 in 3 steps, Screech 8 in 8, by both sides) |
| 45 65, 45 66 | An emitter goes from one Pokémon to another, straight or in an arc ([below](#how-an-emitter-travels)) |
| 45 25 | A Pokémon tilts: the user, or with a 1 the target ([below](#how-a-pokémon-tilts)) |
| 45 27 0, 45 31, 45 43, 45 50 N 0 | A Pokémon sways, swells, is startled, blinks ([below](#swaying-swelling-and-blinking)) |
| 45 41 | The sides close over the background ([below](#the-closing-sides)) |
| 45 24 | The earthquake ([below](#the-earthquake)) |
| 45 60 WHO TURNS PASSES | A Pokémon goes round a ring ([below](#rings-and-the-grounds-shake)) |
| 45 56 0 0 | Nothing to see: no sprite value changes, one pass (Superpower only; `likely`) |
| 45 68 X Y GAP TIMES MORE | The background shakes; MORE 0, or Eruption's 3 ([below](#rings-and-the-grounds-shake)); 87's, with six operands, shows nothing over its sky (`confirmed`: the sky goes its even 2 dots every 4 frames through it) |
| 45 67 2 0 0 8 10, 45 67 2 0 0 -8 2 | Dig: the user goes into the ground, and comes out ([below](#dig)) |
| 45 38 1 16 0 0 16 8, 45 38 1 0 16 16 0 8 | The user fades out, and in ([below](#growing-and-looming-doubles)) |
| 12, 16, 18, 19, 20, 67 | A background of the move's own ([below](#a-moves-own-background)); MODE 0 is not drawn |
| 45 76 N | The move's background waves ([below](#a-moves-own-background)) |
| 45 83 2 3 0 | A shine slides over the user ([below](#the-shine)) |
| 62 SLOT 0 | The slot's particles are seen in depth, the near ones larger ([particles.md](../re/particles.md#the-eye)) |
| 45 40 WHO, 1 or 0 | Hides a Pokémon or shows it again, first seen 4 frames after the command as a slide is (Aqua Jet, beside the game), and the script goes on (`confirmed`: Toxic, Substitute, Dig and Fly, bit 0 of the sprite's word +0x54 in the game). Dive's and Bounce's strikes start with their user hidden. A copy of it (58) stays seen, as in Toxic, which is not drawn yet |
| 45 7, 45 8, 45 11, 45 23 | Doubles of a Pokémon ([below](#doubles-of-a-pokémon)) |
| 45 75 COPY, 63, 81 COPY 0, 60 COPY | A copy of a Pokémon over the particles, and its tint ([below](#copies-in-front)) |
| 45 12, with 31 and 32 | The user melts away and is back ([below](#acid-armors-melting)) |
| 45 20, with 31 and 32 | A see-through copy of the target, its rows going from side to side ([below](#spites-copy)) |
| 45 37, with 31 and 32 | The target slants by rows ([below](#the-slant)) |
| 45 74 1 1, 45 74 1 0 | The background and the platforms go grey at once, and back. The grey is that of [Double Team's pairs](#double-teams-pairs), whole |
| 45 17, 45 18, 45 35 | A double looms, the target darkens, a double grows ([below](#growing-and-looming-doubles)) |
| 45 10, 45 30 | Both go round each other; the throw ([below](#submissions-and-vital-throws-ways)) |
| 45 51 3 1 DOTS WHO | A Pokémon is DOTS to the side at once, at pass 4, and stays there; the script goes on after 6 (`confirmed`: ExtremeSpeed by the player) |
| 45 4, 5, 9, 13, 14, 15, 19, 47, 48, 53 | Pecks, splashes, charges ([below](#poses)) |
| 45 22 1 0 | Minimize's doubles ([below](#growing-and-looming-doubles)) |
| 45 32 | Memento's doubles ([below](#growing-and-looming-doubles)) |
| 45 59 WHO 0 | Shadow Punch's lunge ([below](#growing-and-looming-doubles)) |
| 45 61, 45 62 | The target is driven off, and put back ([below](#driven-off)) |
| 45 28 1 1 | Magnitude's shake, by its number ([below](#magnitude)) |
| 45 49, 45 44, 45 45 | Surf's and Muddy Water's wave and water ([below](#the-water)) |
| 45 58 | Mimic's: nothing to see. A copy of the target shrinks to a fifth and sinks behind it (`confirmed`: the game's objects, and its pictures without it) |
| 17 0 or 1, SPEED | The scroll of the move's background, right or down, is SPEED from the next pass on (`likely`: 69 beside the game) |
| 82 1 1 0, 83 1 | Spite's, for its copy (45 20) |
| 82 WHO 0 4, 83 0, 81 4 0 | Make a double of the user (WHO 2) or the target (3), free it, hide it (`likely`); the task draws it, so nothing by themselves. Other operands are not drawn |
| 73 to 77, 78, 80 | Flat pictures: loaded, shown, freed ([below](#flat-pictures)); twenty-one of 78's kinds. 79 loads one for a task, and only 45 49's is drawn. Not drawn: 78's other kinds and 72 |
| 68 2 | The user's picture is its substitute's doll from here on ([battle-view.md](battle-view.md#a-substitutes-doll)) |
| 45 77 | In the battle's own scripts: a battler slides out to its side, or in ([the same](battle-view.md#a-substitutes-doll)) |
| 45 78, 56 to 60 | The opening's copies of the Pokémon: nothing to see |

A branch on the battle (71) takes its first way, which is the player's Leer's; the foe's is not measured. 13 takes its second way for a two-turn move's strike, for Bide's and for Present's heal, 64 goes by the side, and 72 takes its way at the user's own partner, but for 55, 63, 324, 341 and 451, where that way is not drawn and the one at a foe is taken; the sounds are always the latter's ([move-animations.md](../re/move-animations.md)).

**The target.** For a move at its user, at the user's side or at the field the script's target is the user itself (`confirmed` by
the player and by a foe in a single battle, in Howl, 273, 312, 300 and 356: an emitter put at the target's place stood at the user's).
For Spikes, Toxic Spikes and Stealth Rock it is a foe (`confirmed` by the player in a single battle); in a double battle the engine takes the one across from the user (`guess`).

**0x800 in a task's WHO** names battlers by side, whoever attacks: 2 and 4 the player's first and second, 8 and 16 the foe's (`confirmed` for the foe's by the player's Destiny Bond in a single battle; which of two is which is a `guess`).

## When each shows

Frames from the script's tick that starts it. `confirmed` on the moves named, a wild Starly as the target.

| What | First seen | Lets the script go | Seen in |
|---|---|---|---|
| Slide of N passes | 4 | 2 N + 4 | Tackle |
| Shake of N times | 8 | 8 N + 8 | Tackle, Scratch, Ember |
| A Pokémon's colour to S and back, with no hold | 8, S for 6 frames | 4 S + 12 | Ember, 123 |
| The background's colour, N steps | not measured; drawn from 2 | 2 N + 2 | Leer, 84 |
| The colour of the move's own background | 6 to 9 | 2 passes more than the other | Thunder |
| Emitter | 6 | when its last particle is gone, 6 frames before the screen shows it so | Tackle, Ember, 84 |
| The script's end | | once its last sound is over, at most 90 frames (`likely`); the hit 13 frames later after Tackle, 11 after Ember; the engine waits 12 | Leer: its sound starts at 60 and lasts 60, its end is at 122 |
| The first command, after the move's line is out | 10 for each opening (45 78) a script begins with: 20 in the 25 moves that load two sets of pictures, and in others after a branch (19 to 22 in 91, 92, 245 and 307); 30 for the three of 463 (`guess`). 2 without, in 43 scripts: 0 to 3 in the game, by what they load (74, 101, 222, 262) | | |
| The HP boxes | gone 2 after the script's first command, 10 before its first picture | back 8 after its end | Leer, 84, 97, 123; Tackle with the bit turned |

**The shadows** go and come back with the HP boxes in the 53 moves with bit 0x80 ([moves.md](../re/moves.md)).

**The HP boxes** go only for a move without bit 0x40 in its flags: 348 of the 467 ([moves.md](../re/moves.md)). The
engine hides them for the moves drawn whole.

`tools/harness/move_pictures.py` times the scripts of Tackle, Leer, Ember, 84 and 123 by the words the game fetches,
and `move_pictures_test` ends each on the same frame. The first frames were read from pictures of every second frame.

## How a Pokémon stretches

Task 42's words: who, 100, the width's share, 100, the height's share, 100, then the times and the hold, and the passes
out and back, each pair in one word, the first low. A share is of 100. Every stretch of the 467 moves has one time and the
three 100s; the engine draws no other.

| Passes after the start | Width and height, of 256 |
|---|---|
| 1 to `out` | In equal steps to 256 x share / 100, whole. The first pass gives the height the width's step; its own steps go on from there, so it ends one step short of its share |
| 1, and `hold` more | The same |
| `back` | In equal steps from the share back to 256 |
| 1 | The same: 255 or 256 |
| 1 | 256, and the script goes on |

A step is rounded to the nearest 4096th. The feet stay where they are. `confirmed` by the two words of the Pokémon's
record in main memory, each frame, in 254 by the player and by the foe and in 336, 23 and 311. That the first pass is the one
after the start is read from 336's pictures (`likely`).

Where a stretch starts on the pass another ends, as in 254, the game shows 256 for that pass and the engine the new one's first
step.

## How an emitter travels

The words of tasks 65 and 66: the emitter's number, dots right and up added to the end, 0, the passes N, the arc's height
in dots. Each may have more:

| Task | More words | They say |
|---|---|---|
| 66 | 1 | The way goes from the target to the user; else from the user to the target |
| 65 | 0 0 1, with N 19 and 64 (Psywave only) | It waves about the line: 4096 of the places' units x sin(18 degrees x pass) up, by both sides the same way first, and goes on so at the end until its emitter is gone (`confirmed`: its place in memory at each of 36 passes, by the player and by a foe) |
| 65 | 0, then the pass it stops before and the first, in the high half | The part of the way it does; a stop of 0 is all. Aqua Jet's three columns have one pass each, 2, 5 and 7 of 8, and stand still (`confirmed`, the emitters' places in memory) |

| What | Rule |
|---|---|
| The ends | The two Pokémon's places ([particles.md](../re/particles.md#places-and-ways)) in whole dots, toward 0. For a foe's move what is added goes the other way, on both axes |
| The line | A pass's share of the way is rounded to the nearest 4096th of a dot; the place is whole dots, down |
| The arc, 66 only | Added up the screen: height x sin(pass x (12868 / N, whole) / 4096 radians), whole dots, down; the sine has 4096 steps a turn. A height under 0 goes under the line, and a foe's is not turned round |
| The times | The start's tick puts it at the first place, each pass at the next, and it stays at the last. Its depth stays. A particle born at a pass is first shown a step after it. One that stays with its emitter, and the children it bears, are shown at the emitter's next place, as the task runs after the particles (`likely`: Egg Bomb, Pin Missile, Present, Crush Grip and Mud Bomb, each a step of 6 to 12 dots behind without it, lined up by the Pokémon's shakes) |
| Its end | The emitter and all its particles go at once, when its first particle's life is over: also one that the file leaves without an end |

`confirmed` by the emitter's place in main memory, each frame, for N of 8, 10, 12, 13, 15, 18 and 19, by the
player, by a foe, and by each of the four of a double battle (51): every place recorded is the rule's. What was born
before stays where it was. The end is from pictures of three moves (`confirmed`): in 51, 48 and 319, with lives of 23, 37
and 23 and N of 8, 14 and 20, the whole trail is gone at frames 51, 79 and 51.

## How a Pokémon tilts

Task 25, by pass after the start, in steps of 910 of a turn's 65,536 (5 degrees):

| Passes | 3 | 4 | 5, 6 | 7 | 8 | 9, 10 | 11 to 18 | 19 to 34 |
|---|---|---|---|---|---|---|---|---|
| Steps | 1 | 2 | 3 | 2 | 1 | 0 | The same to the other side | All again |
| Dots down | 0 | 1 | 2 | 1 | 0 | 0 | The same | |

It leans right first for the player's move and left for a foe's, whichever Pokémon it is. It turns about a point 51 dots
under its frame's middle and 16 to the side it leans away from, and is drawn one dot further right and half a dot higher
than that turn gives. Its shadow stays.

`confirmed`: the angle, the dots and the 16 by the Pokémon's record in main memory, each frame, in 204 and 321 by the
player and by a foe; the point by pictures of a Turtwig and a Starly turned by 10 and 15 degrees.

## Swaying, swelling and blinking

Passes after the start. `confirmed` by the Pokémon's record in main memory, each frame: 27, 31 and 43 by both sides, 50
by the player.

| Task | Move | Who | What |
|---|---|---|---|
| 27 0 | Flail, 165, 218, 313, 343 | The user | Turns about a point 100 dots under its middle from one side to the other and back, a pass held at each end: 20 degrees to each side in 3 passes, 15 in 3, 10 in 2, 5 in 2. The script goes on after 34. A foe turns the same way |
| 27 1 2 0 0 5 | Flail | The target | 2 dots right for 2 passes and back for 2, five times, from pass 2 |
| 31 | Swagger | The user | A sixteenth larger each pass to half as large again at 8, back from 15 to 22, its feet where they are. The script goes on after 42 |
| 43 | Fake Out | The target | From pass 3, in four to 0.7 of its width and three times its height, one held, back in three, its feet where they are; 2 dots right, 0, 2 left, 0 over again |
| 50 N 0 | Double Team, 245, 467 | The user | Out of sight every other pass, N times |

The point of 27 is the record's own word, and a turned copy of the game's picture about it covers the game's next ones
(0.93 of the dots, the best of the points tried).

## The closing sides

Task 41 (Fake Out only), by pass after the start; read from the game's pictures every fourth frame, both sides (`likely`).

| Passes | What |
|---|---|
| 11 to 18 | Black from both sides over the background and the platforms, 16 dots more each pass, until they meet; not over the Pokémon |
| 12 to 19 | All of that goes to white, 2 of 16 a pass |
| 19 | The sides are gone; 22 to 29 the white goes as it came |

Before the sides move, the game shows a black line one dot wide at the right edge; the engine does not.

## An emitter for each user

Commands 48 and 49, in 55, 63, 324, 341 and 451. `confirmed` for 48 by the emitter that
starts, in 55, 63, 324 and 451 by both sides of a single battle and in 55 and 63 by all four of a double one.

| User | 0 | 2 | 1 | 3 |
|---|---|---|---|---|
| Which of the six | First | Second | Fourth | Fifth |

The third and the sixth were never seen.

## The earthquake

Task 24 (Earthquake only), by pass after the start:

| Passes | What |
|---|---|
| 4 to 12 | The background and the platforms go to black, 2 of 16 every second pass, up to 10 |
| 13 + 21 k, k from 0 to 6 | Every Pokémon goes D right, back, D left and back, a pass each, five times, then a pass of rest; D is 12, 10, 8, 6, 4, 2, 1 |
| One pass earlier | The background and the platforms do the same the other way |
| The first two of each k | The background and the platforms are 10 of 16 black, or white for an odd k; then their own colours |

`confirmed` by a foe's Earthquake: the Pokémon's record each frame, and pictures of the ground. That the player's goes the
same way, and that all four shake in a double battle, is `likely`: the wild Starly flies, so the player's never hit.

## A move's own background

Which pictures, and the commands: [move-animations.md](../re/move-animations.md#backgrounds). By the pass of two frames
after 16 or 18, as seen (`confirmed` beside the game in 38, 56 by both sides and 59):

| Pass | Strength of the black or white, of 16 |
|---|---|
| 1 to 3 | 0 |
| 4 to 11 | 2 more each pass, to 16 |
| 12 | 16; the picture changes, and a new one takes its first step |
| 13 to 20 | 2 less each pass, to 0 |

| Case | What is drawn |
|---|---|
| Edges | The picture goes round |
| Clear dots | Black, under the fade |
| 45 33 0 while it is there | It keeps its colours (`confirmed`: Outrage, Mist Ball and Aura Sphere) |
| Scroll | The speed is added each pass to the dot at the screen's top left, until the picture changes back |
| A file that does not read | The move keeps its sounds |
| Cost | Each screen is read as its move starts: 1.0 ms on average, 6.3 at most (one core, -O2), 512 KB at most, held until the move ends. A move with a foe's own screen reads both |

**The wave (76).** Each row of the background is taken from further right, by a list that turns. `confirmed` in 250's
script with another background and with N of 50, 100 and 130: every row of 172 frames, and the pictures to the dot.

| | |
|---|---|
| The list | 192 rows; row r holds 32 sin(r degrees) dots, rounded down, for the first 161, and 0 for the rest. The angle is 182 r of 65,536, its sine read from 4096 steps of a turn |
| By pass | It turns by two rows a pass; a row of the screen takes the entry of the row above it |
| First seen | 4 passes after the command |
| Over | N - 2 passes later, and the script goes on then |
| 19 | Waits for eleven passes after a 16: until just before the picture changes |

## Dig

| | Goes in | Comes out |
|---|---|---|
| Words | 67 2 0 0 8 10 | 67 2 0 0 -8 2 |
| Rule | 8 dots lower at pass 12 and every 10 passes after it, ten times; what is under the place of its feet is not seen | None of it is seen at pass 2; 8 dots more every 2 passes, and a step past its place before it is in it: 22 passes for the player's Turtwig with 72 rows, 18 for a foe's Starly with 60 |
| Over | Pass 103; the script has hidden the user before | Pass 23, a Starly's 19 |
| Shadow | None while it is in the ground (`confirmed` for the strike of a foe) | The same, until it is in its place |
| Confidence | `confirmed`: the sprite's place and window by frame, by the player | `confirmed`: the same, by both sides |

## Rings and the ground's shake

| | Ring (60) | Shake (68) |
|---|---|---|
| Rule | Pass k of a turn of N: 16 sin right, 8 - 4 cos down, each rounded down, the angle in 4096 steps of a turn | The background X and Y one way for two passes, the other way for two, TIMES over |
| First seen | 6 frames after the command | 6 frames after the command |
| Over | After TURNS turns, back in place | After 4 TIMES passes, back in place; the script goes on two passes later |
| MORE | | So many runs more, each after one pass of rest (`confirmed`: 284, both sides, 33 pictures) |
| By a foe | The same way round | The same |
| Seen in | 37 with N 12, all twelve places, and 38 with N 10 (`confirmed`) | 38, 80, 140, 153 and 414 (`confirmed`) |

The shake adds to a scroll. With the battle's own background the platforms go with it, and the rows it leaves are black.

## Doubles of a Pokémon

Read from the game's sprite table and blending registers by frame, both sides, in 94, 97, 98, 185 and 332 (`confirmed`).
A double is over the Pokémon and the particles and under the HP boxes, without a shadow. Its light: OWN sixteenths of
its own and UNDER sixteenths of what it lies over, added, each channel up to its most.

| Task | Who | What is seen |
|---|---|---|
| 8 | The user | Goes round a ring once in 10 passes, two after-images behind it by 2 and by 4 passes. OWN 16, UNDER 5 |
| 23 | The user | Only its double: twice round a ring of 16 passes, fading out; away for 17 passes; back in its place, fading in over 32 passes; then the Pokémon again |
| 7 | The user | Two pairs of doubles go 32 dots out to both sides and back ([below](#double-teams-pairs)). OWN 8, UNDER 6 |
| 11 | The target | A light double over it grows, wavers and shrinks in 13 passes. OWN 16, UNDER 15 |

| Rule | Value at pass k |
|---|---|
| Ring of N passes | 32 sin right, 8 - 8 cos down, each rounded down; the angle (65,535 / N, whole) k. A foe's sine is turned first, then rounded |
| 23's fade out, k from 0 to 32 | OWN 15 - k / 2, UNDER (k + 1) / 2 |
| 23's fade in, k from 0 to 31 | OWN (k + 1) / 2, UNDER 15 - k / 2 |
| 11's height, of its own | 1 + k / 14 to pass 7, the same at 8, 1/8 less each pass to 12, 1 at 13 |
| 11's width | As the height with 1/5 for 1/2, and 1/10 more in odd passes, 1/10 less in even ones |
| 11's place | 2 right, 0, 2 left, 0, over again |

| Task | First seen, frames after the command | Lets the script go |
|---|---|---|
| 8 | 6, its first after-image 10 | 32 |
| 23 | 2 | 168 (`likely`: the double was gone a pass later) |
| 11 | 6 | 30 |

Of doubles over each other, the DS adds the top one alone to the picture under them all.

### Double Team's pairs

By the game's objects by frame (`confirmed`, by the player). A way of the pairs ends with a pass held.

| Way | 1, out | 2, 3 | 4, 5 | 6, 7 | 8, 9 |
|---|---|---|---|---|---|
| Passes of the fast pair | 7 | 6 | 5 | 4 | 3 |
| Of the slow pair | 10 | 9 | 8 | 7 | 6 |

Way 9 ends out, and there they fade: OWN one less and UNDER one more a pass.

| Rule | Value (`confirmed` by the game's objects and their palettes, both sides) |
|---|---|
| Colour | A grey: (76 red + 151 green + 29 blue) / 256, then 128 of 256 of it for the dark pair and 196 for the light one, each rounded down |
| Which is dark | The player's fast pair, a foe's slow one; the dark pair is on top |

## Copies in front

Task 75 (`COPY, a word, 3, 0, WHO`; WHO 0 the user, 1 the target, 2 and 3 their partners) shows a whole copy of a Pokémon over the
particles, without a shadow. 81 or 60 with its number puts it away. 461's and 464's other forms are not drawn.

Task 63 (`WHO 0 1 FROM TO COLOUR`) takes the copies' tint from FROM to TO sixteenths, one a pass. In 50 it gives the
grown double one tint. By Toxic's pictures, both sides alike, frames after the command (`confirmed`):

| Frames | 9 | 13 | 17 | 21 | 25 | 29 |
|---|---|---|---|---|---|---|
| Sixteenths | 1 | 3 | 5 | 7 | 9 | 10 |

## The slant

Task 37 (Extrasensory only). The target is hidden and its copy is drawn with each row moved to the side. Row r of its
80; read from pictures, both sides, within two dots (`likely`).

| Passes | Dots to the right |
|---|---|
| 1, 2 | 0 |
| 3 to 20 | 25 sin(2 pi (58 - r) / 176) |
| 21 to 38 | As much to the left |
| 39 to 54 | 43 sin(2 pi (58 - r) / 188) |
| 55, 56 | Nothing is seen; then the Pokémon again |

Every other two rows are a dot further right than the others.

## Spite's copy

Task 20 (Spite only), passes after the start. The target stays where it is, with its copy over it.

| | |
|---|---|
| Light | OWN 0 and UNDER 15 from 2, one more and one less every 3 passes up to 7 and 8 at 23, and back from 60; over at 86 (`confirmed`: the blending register by frame) |
| Rows | Row y of the screen goes 5 sin(5 degrees x (y + pass)) dots to the right, rounded (`likely`: fitted to 18 of the game's pictures, by the player) |

## Acid Armor's melting

Task 12 (Acid Armor only), passes after the start. The user is hidden from 5 to 71 and its copy is drawn.

| | |
|---|---|
| Light | OWN 31 and UNDER 0 to 28, then 2 less and 2 more a pass, gone at 44; from 55 back in the same way, whole at 70 (`confirmed`: the blending register by frame). Over 16 counts as 16 |
| Height | From 7 on lower, to 0.7 at 32, toward a row 53 dots under its middle |
| Rows | From 8 on each row goes to the side by a curve that turns into a lean: its head 8 dots to the right, its feet 38 to the left |
| Back | In its place, straight and whole |
| Confidence | `likely`: height and rows read from 14 of the game's pictures, by the player, and drawn evenly between them. By a foe the same way round (`guess`) |

## Growing and looming doubles

Passes after the start, by the game's objects and blending registers (`confirmed` by the player).

| Task | Move | Who | What |
|---|---|---|---|
| 35 | Extrasensory, Disable | 326 the user, 50 the target | A double, OWN 8, UNDER 8, its feet in place: grows from pass 3 to 12 to half as large again (326) or a fifth (50), stands for 2, and back |
| 17 | Night Shade | The user | A double 1.4 as large about its middle from pass 1: OWN 4 and 2 more a pass to 16, UNDER 27 and 2 less a pass to 15, where more than 16 counts as 16; from pass 43 a twentieth smaller each pass, gone at 51. The script goes on after 54 |
| 18 | Night Shade | The target | Black, a sixteenth more each pass from pass 2 to 16, from pass 19 a sixteenth less; it stands 4, 1, -4, -1 dots right over again |
| 38 | Brave Bird, Sky Attack's strike | The user | A double, OWN 16 to 0 and UNDER 0 to 16, 2 a pass; the script hides the user under it on the second pass and goes on after 9. Back the same way, the user shown again after 9 (the game's registers by frame; 413 by the player) |
| 32 | Memento | The user | A double: OWN 16 to 8, UNDER 0 to 8 by pass 10; from 13 to 20 an eighth higher each pass, its feet in place; from 20 to 23 narrower, 198, 140, 82 and 25 of 256. From 13, to a pass, its colours are half black (pictures: 0.74 of the light where it covers the user) |
| 32 | The same | The target | Half black, OWN 8, UNDER 8, from pass 27 twice as high and a fifth as wide, 8 dots down a pass for seven; from 35 to 42 to its own shape, its frame's bottom in place; fades from 43 to 50. The script goes on after 52 |
| 22 | Minimize | The user | Out of sight from pass 3 to 72. Three doubles in its place, OWN 12, UNDER 6, shrink into its feet in 5 passes by 49 of 256 each: at 6, 11 and 17, and all whole again at 23; the same 21 and 42 passes later. From 66 to 71 all grow back, solid |
| 59 | Shadow Punch | The user | 48 dots right in 3 passes from pass 3 and back in 3 from 13, a foe's to the right too. Two grey doubles behind it, OWN 8, UNDER 8: one 8 dots a pass out and back, one 6 out and back in 9 |

## Driven off

Task 61 in Roar and Whirlwind, by the Pokémon's record in main memory, each frame, both sides (`confirmed`).

| | |
|---|---|
| The way | 144 dots off its own side in 20 passes: a foe's target to the left, the player's to the right; each place rounded down to a dot |
| After it | 62 puts the sprite back. Of a Roar that lands the screen then hides the target until the newcomer's Enter beat |

## Magnitude

Ten seeds of the battle's random numbers, by both Pokémon's records each frame and by the ground's place in the pictures
of three of them (`confirmed` by the player).

| What | Value, N the number the battle tells, 4 to 10 |
|---|---|
| Both Pokémon | N - 2 dots to one side, 0, N - 2 to the other, 0, a pass each, ten times |
| The ground and the platforms | The other way by as much, and N - 4 up and down with it, 0 at the least |

Seen for N from 4 to 9. In a double battle all four shake (`guess`).

## The water

Surf (57) and Muddy Water (330), by the game's objects and blending registers by frame, both sides (`confirmed`); the
layer's place by fitting its picture to the recorded ones. Passes from the first one seen.

| The wave, task 49 | Value |
|---|---|
| Picture | The cell of the script's first 79, and for a foe's the second one's |
| Its foot, from the user | 12 right and 32 down, behind the Pokémon; a foe's 48 left and 40 down, before them |
| Rises | To pass 12: 256 to 153 of 256 wide, 12 to 384 high. It stands to 17 |
| Falls | To pass 29: 385 wide, 24 high |
| Light | OWN one more a pass to 12, and back from 17; UNDER 31 - OWN |

| The water, tasks 44 and 45 | The player's | A foe's |
|---|---|---|
| Picture | Background 48 or 49 (Muddy Water), screen 0 | Screen 1 |
| Where | Over the ground and the platforms, under the Pokémon; it goes round to the sides, and above and below it is nothing | The same |
| Its dot at the top left, pass k | -6 (k + 1), 6 (k + 1) - 172 | 6 (k + 1), 172 - 6 (k + 1) |
| Starts to go | Pass 31 | Pass 14 |

| Light, by 2 a pass | OWN | UNDER |
|---|---|---|
| Surf | 0 to 20 | 31 to 7 |
| Muddy Water | 0 to 16 | 16 to 4 |

More than 16 counts as 16. The move's background, 512 by 256 dots (512 KB), is read as the move starts and held until
it ends. A frame with the water takes 0.6 ms more, one with the wave 1.0 ms (one core, -O2).

The player's wave was up to two passes ahead of the game's as it falls.

## Poses

By the Pokémon's record in main memory, each frame, used by the player (`confirmed`; Splash by both sides). Passes after the
start. A foe's goes the other way to the side (`guess`).

| Task | Move | Who | What |
|---|---|---|---|
| 4 | Peck | The target | Turns by 910 of 65,536 at pass 3 and as much more at 4, back at 6 and 7, about the corner of its frame, 40 left of its middle and 40 under it |
| 4, its longer form | Skull Bash | The user | Turns by 273 more a pass from 3 to 12, a pass held, and back to 23, about a point 64 under its middle; the strike does it again |
| 5 | Strength | The user | Smaller by 3 in a hundred a pass from 3 to 12, its feet in place; 2 dots right every other two passes, and from 11 on; red by a sixteenth more a pass to 10 from 14, a pass held, and back, three times 23 passes apart; from 83 to 87 it swells to 1.2, 6 dots higher |
| 53 | Spit Up | The user | As Strength, with no red, and it swells from 30 to 34; its own size from 36. The dots to the right are to the right for a foe too |
| 9 | Drill Peck | The user | 11 dots back at 3, 4 and 5; from 7 to 14 turns by 455 a pass about the same corner; to its place at 19 and 20; upright by 910 a pass from 55 |
| 13 | Growth, 353 | The user | White by a sixteenth more a pass, from 3 to 8, and back from 11; the size a pass later, 262, 268, 274, 281, 287, 293 of 256; twice, 16 passes each |
| 14 | Meditate | The user | Its feet in place: from 4 to 11 half as wide again and half as high, from 14 to 21 through its own size to half as wide and half as high again, back from 24 to 31 |
| 15 | Teleport | The user | From 4 to 13 a tenth as wide and 1.8 as high; 19 dots up a pass from 16 to 20; from 23 to 27 down to no height; then out of sight, and an Away beat keeps it so |
| 19 | Splash | The user | Three times, 22 passes each: flat from pass 4, 204 high and 306 wide at the most; from 11 up, 307 high; from 18 back. Five steps each, its middle 21 dots lower and then 6 higher |
| 47 | Megahorn | The user | 4 right, 0, 4 left, 0, four times from pass 4 |
| 48 | Megahorn | The user | 40 dots forward and 7 up in four from pass 2, and back from 16 |
| 48 | Megahorn | The target | 40 away and 16 up in four from pass 4; 4 further and back every two passes, four times from 9; back from 26 |

## Submission's and Vital Throw's ways

By the Pokémon's record in main memory, each frame (`confirmed` by the player).

| Task | Who | What |
|---|---|---|
| 10 `TURNS PASSES WHO` | Both | The ring of [the doubles](#doubles-of-a-pokémon), 32 wide and 8 high, TURNS times; the player's goes left first, the foe's right |
| 30 | The user | The same ring once in 64 passes, from pass 4; at 68 and 69 16 dots toward the target's side each, and from 74 on 4 back a pass |
| 30 | The target | The same push at passes 71 and 72, and back from 83 on |

A foe's goes the other way (`guess`).

## The shine

Task 83, in 106, 231, 232 and 334 (`confirmed` by the game's blending and window registers and the layer's place by
frame, 106 by both sides). Files 58, 59 and 289 of `battle/graphic/pl_batt_bg.narc`: grey with light stripes.

| | |
|---|---|
| Where | Over the user's own dots only; no particle is seen there |
| Light | 12 sixteenths of the stripes' and 4 of the Pokémon's; from step 25 on 1 less and 1 more a step |
| Way | 6 dots to the right a step, one step a pass; the picture goes round at 256 dots, though it has 512 |
| First seen, over | 3 passes after the command; the 37th. The script goes on after 38 |

## Flat pictures

Claws, eyes, a bone: cells of `wazaeffect/effectclact/` (tiles `wechar`, colours `wepltt`, cells `wecell`, sequences
`wecellanm`), over the particles and under the HP boxes. `78 SLOT KIND TILES COLOURS CELLS SEQUENCES` and five or more
words: 73 to 77 before it only load the same files. 31 moves have them. `confirmed` for these twenty-one kinds, but for Trick by a foe (a `guess`: the cups stand by user and target; in a story battle a foe's always fails, so it is not seen): the game's objects
by frame, from the command on, with one move of each kind by both sides; `move_pictures_flat_test` holds the numbers.

| Kind | Moves | What, in passes from the first picture | Script goes on after |
|---|---|---|---|
| 1 | String Shot | A band of threads 32 dots under the target's middle, in three places 4 dots apart that flicker from 8 on; from 44 all three stay, draw in to 0.6 of their width in 10 from 46, light out from 100 | 119 |
| 2 | Kinesis | A spoon 32 dots beside its user comes to light in 31, goes half round it (32 wide, 8 down) from 32 and back to its middle, there at 61, and bends from 124. Two white ones go the same way 9 and 17 passes later, each gone two passes after it is there. From 176 it fades in 31 | 211 |
| 3 | Trick | The user goes down to 0.7 of its height in 8, up to 1.2 and back, by 18. Two cups, 36 right and 6 over the user's middle and 12 left and 43 under the target's, come down from 47 and change places five times, 10 steps and 2 held each: a straight way and half a sine of 40 dots, one over it and one under. They start from where the last turn ended, rounded down, and fade from 109 in 8 | 121 |
| 4 | Metronome | A hand grows out of the user in 8, wags by 10 degrees a pass up to 40 three times in 30, and goes back in 8 | 60 |
| 6 | Bonemerang | A bone from pass 8: ten steps over an arc to the target, ten back under another | 42 |
| 7 | Glare, Scary Face | Eyes by the user, from half their size to 1.2 in 32; their light goes in 8. The user grows half as high again in 12, and back in 12 after one, about its picture's middle | 45 |
| 8 | Foresight | A glass over the target, by its corners in 83, then it fades in 16 | 108 |
| 9 | Lock-On | A sight from corner to corner of the target in 43, where it closes and blinks twice | 86 |
| 10 | Taunt's second | A mark beside the target, 8 on one side and after 5 more 8 on the other, 1 to 1.4 of its size | 34 |
| 11 | Mean Look | An eye over the target throbs four times, each smaller, in 51, then opens and fades from 112. From 82 on all but the eye goes to white in 8 and back in 8 | 124 |
| 12 | Torment | Six bubbles about the user from 0, 19, 38, 49, 60 and 71; each opens in 6 and is seen 3 later; all burst from 82 on. At each of the six the user is flat, high and itself again in 8, its feet in place | 93 |
| 13 | Baton Pass | A ball opens at the user's middle in 9; from 35 the user goes into it, an eighth smaller and a dot higher a pass, and is gone at 42. The ball shuts from 43 and leaves by 14 dots a pass from 88 | 100 |
| 15 | Grudge | Six flames on a ring of 96 passes, 50 wide, with five waves 10 high; behind the user on its far half; light in 9, out from 40; they stand from 47 | 55 (`guess`) |
| 18 | Fake Out | Two hands over the target: light in 8, a clap from 16 to 21, as the sequence has it, light out from 47 | 58 |
| 19 | Taunt | A hand at (128, 80) whoever attacks; light in 14, out from 44 | 62 |
| 20 | Helping Hand | Two hands: light in 13; they clap at 20, 27 and 34, each time from another place; they part from 36, light out from 40 | 59 |
| 21 | Assist | Twelve paws, one after another from 3 to 20, each with a beat of 8; from 33 they go to the corners and the edges in 10 to 17 | 55 |
| 22 | Metal Claw, Dragon Claw, Crush Claw | Two cuts over the target, the second 10 later; each is one picture twice, 32 dots apart | 41 |
| 23 | Ingrain | Four roots about the user, begun at 3, 6, 11 and 18; light out from 108 | 125 |
| 27 | Fissure | A crack behind the target, 16 dots over its middle, as the sequence has it, a count a pass | 117 (`guess`) |
| 26 | Follow Me | A finger under the user's middle goes 41 dots right, and left, in 41, behind it from 10 to 30, and wags by 20 degrees about its foot | 75 |

| | |
|---|---|
| First seen | 4 frames after the command, and then every pass of two frames |
| The places | From (64, 112) for the player's Pokémon and (192, 48) for the foe's, whatever its height. In a double battle as far from each one's place (`confirmed` for Scary Face by battlers 0 and 2; a `guess` for the rest) |
| A foe's | The same about the other Pokémon; kinds 4, 7, 10 and 23 have other offsets, and 4, 19 and 26 a sequence of their own. 19, 20 and 21 have places on the screen, the same for both sides. Grudge's ring is 14 dots lower and goes round the other way, its far half the same. Fissure's was not seen (`guess`) |
| The sequence's count | One a pass for 19, 22, 23, 27 and 13's second, two for the others |
| Light | Of its own and of what it lies over, sixteenths, added: both whole for 7 and 9 |
| Cost | Read as the move starts: 0.4 ms at most (one core, -O2), 704 KB at most (Taunt), held until the move ends |

## Cries

A script that plays its user's cry (65) and waits for it (66: Growl) waits by the species. `confirmed` by one harness
run of Growl with the player's species rewritten, ten species:

| Cry | Waits, from its start |
|---|---|
| The first, mode 9 | The cry's wave, and about 3 frames more, in steps of 2; at most 28 |
| Roar's first, mode 7 | 24: twice its cut-off of 11 and a pass (`confirmed`: Roar with 387 and with 396) |
| The second, mode 10 | The wave at that mode's lower pitch, and about 3 frames more, in steps of 2 |

| Species | 387 | 396 | 25 | 74 | 129 | 143 | 265 | 403 | 54 | 399 |
|---|---|---|---|---|---|---|---|---|---|---|
| Wave, frames | 31.5 | 63.2 | 46.9 | 66.8 | 53.6 | 14.6 | 24.7 | 42.6 | 37.0 | 46.9 |
| First wait | 28 | 28 | 28 | 28 | 28 | 18 | 28 | 28 | 28 | 28 |
| Second wait | 36 | 70 | 52 | 74 | 60 | 20 | 30 | 48 | 44 | 52 |

`apps::cryHold` gives these from the ROM's waves, but 42 for 54's second.

## Limits

A script is the ROM's, so its numbers are not trusted: a number of a task or a wait past 1,024 either way, or an offset
past 0x8000, makes the move not whole. The game's own reach 160, 96 and 27,520.

## The layer

The particles are drawn on a layer of their own, where the Pokémon and their shadows are solid and the rest is empty;
the layer then goes over the picture and under the HP boxes (`BattleStage::over`). It is made for each frame of a move's
pictures, two buffers of 192 KB. Why: [particles.md](../re/particles.md), Drawing.

## Against the game

Turtwig on Starly, in the game and in `move_pictures_battle_test`, every second frame side by side (one run each):

| Move | The same | Differs |
|---|---|---|
| Tackle | The lunge within a dot and the shake, each on its frame; the burst's place, colours and frames | Which way the sparks fly: random |
| Scratch | The shake, on its frame | |
| Ember | The flame, the red on the target on its frame | The last small flames are a little brighter |
| Growl | The shake's shape | |
| Leer | The dark, the light's place, the HP boxes, the sound at 60 and the end | |
| Poison Sting | The needle's start, way and frames; the purple on the target | Where the bubbles rise: random |
| Absorb, BubbleBeam, Jump Kick, Spike Cannon, Drain Punch | The ways, sizes, colours and fading; Jump Kick's prints to the dot | Which way each starts: random |
| Stomp, Bind | The stretch, the foot and the bands, their colours and frames | The sparks; in Bind one band more, low down, for a few frames |
| Howl | The stretch, and bolts that stand upright | Which place each bolt starts at: random |
| Hypnosis, Tri Attack, Hyper Voice | The ways, sizes and colours | In Tri Attack and Hyper Voice only some frames were set side by side, and not at the same step |
| Dragon Pulse | The ball with its white middle, the ring, the beam's way and width | Which way the sparks fly: random |
| Swallow, Sand Tomb, Astonish | The ways, sizes, colours and the stretch | Which place each starts at: random |
| Slash, Take Down, Wing Attack, Rock Throw, Stone Edge | The ways, sizes, colours and steps | Which way the sparks, feathers and stones fly: random |
| Acid, Leech Seed, Seed Bomb | The arc and its steps, the trail's shape, the burst | Which place the burst's parts start at: random |
| Supersonic, Metal Sound, Bullet Seed | The way, the rings and their growth, and the end of the whole trail at once | Which way the seeds bounce: random |
| Charm | The tilt and the sway | Where the hearts rise: random; the first looks larger |
| Roar, Whirlwind by both sides | The cry's wait, the stretch, the ring, the way off | Where the bolts start: random |
| A foe's Shadow Punch | The lunge, its grey doubles, the dark; the fist, a see-through grey box with a dark outline, flat at the top and the sides, and its trail; the burst | |
| Surf, Muddy Water by both sides | The wave, the water's edge, way and light, the target's tint | The splashes: random |
| Assist, Helping Hand, String Shot, Follow Me, Torment, Spit Up, Baton Pass, Grudge by both sides | The places, steps, beats, light and ends, the user's stretch, its way into the ball | Which way Spit Up's blobs fly: random |
| The first turns of Fly, Dive, Bounce, Shadow Force, SolarBeam, Razor Wind and Sky Attack, by the player | The bubble and its way, the white and the grey, the flicker frame by frame, the wind, the dark and the glow | The drops and lights: random |
| Superpower and Eruption by both sides; Octazooka, Crabhammer and Power Whip by the player | The backgrounds, the rocks, the shake by frame; how far the smoke and the drops go | The particles: random |
| Psywave, Trick, Spite and Acid Armor by the player; Kinesis by both sides | The rings' wave; the cups; the copy's light and waves; the melting; the spoons | Acid Armor's drops: random |
| Thunder by the player; Brave Bird, Bubble and Dig's strike by both sides; Dig's first turn by the player | The sky, its white and its scroll; the fading, the red; the bubbles' start and way; the way into the ground and out of it | The sparks, bubbles and dust: random |
| Fissure, ExtremeSpeed by the player | The crack; the pushes | The sparks, the dust: random |
| Meditate, Teleport, Strength, Minimize, Skull Bash's first turn | The poses, sizes, tints and doubles | Where Strength's bursts are: random |
| Mud Bomb, Egg Bomb, Pin Missile, Present's harm, Crush Grip | The thing thrown, step by step, and the shake | The parts of the burst: random |
| Spikes, Toxic Spikes, Stealth Rock | The arc to the foe's side, the pile, its colours | Which of the places each lands on: random |
| Shadow Ball, Worry Seed, 384, 385, 412, 430 | The ways, sizes, colours and steps | Which way the small ones start: random |
| Destiny Bond, Detect, Captivate | The dark, both Pokémon's colours, the light and the shakes | Where the hearts rise: random |
| 205, 230, 257, 321, 30, 32, 49, 369 | The ways, tints, rings, stretch and both hidings of 369 | The sparks and petals: random |
| Aqua Jet | The user's dip and its leaving, the three columns | The height of the columns: random |
| Bounce's and Dive's strikes | The user unseen, the drop, and the frame it is back on | Where the splashes go: random |
| The player's Earthquake | The dark, the flashes, both shakes | Where the dust is; the foe is of another species |
| A foe's Earthquake | The dark, the flashes, both shakes, all on one frame | Where the dust is: random; the foe is of another species |
| Confuse Ray, Poison Gas, Spider Web | The bent way up to the target, its colours and steps, the web | Which way the gas and the drops spread: random |
| Night Slash | The streaks across the whole screen, the flash, the red | At which heights the streaks are: random |
| Hydro Pump by both sides, Blizzard, Close Combat, Giga Impact, Focus Blast, Fire Blast, Self-Destruct, Leaf Storm, Flare Blitz, Outrage, Mist Ball, Aura Sphere | The fades and their colour, the picture, its scroll and way, the steps | The particles: random |
| Double-Edge | The same, and the user's ring | Its background leaves 2 frames late |
| Thrash by both sides, Petal Dance | The user's ring | The particles: random |
| Explosion, Barrage, Dragon Rush, Wood Hammer, Hammer Arm, Psycho Boost, Tail Whip | The ground's shake where there is one, the steps | The particles: random |
| Quick Attack, Faint Attack and Psychic by both sides, Aerial Ace, Confusion, Rolling Kick, Future Sight | The doubles, their places, light and sizes, and the other layers, all on one frame | The particles: random |
| Whirlpool by both sides, Water Pulse | The fades, the wave, the ring, the tints, all on one frame | The bubbles: random |
| Gust, Twister, Rock Tomb | Where the clouds, the stones and the tornado are, their sizes and steps | The particles: random. Twister's rings are two of 31 levels lighter than the game's |
| Harden by both sides, Iron Defense | The shine, its stripes and its end, all on one frame | The sparks: random |
| Sing, Flash Cannon, Swords Dance | The rings, the notes' lean, the swords, the glow | Which note comes first and where the streaks start: random |
| Agility | The background, its lines | The particles: random; its after-images are the same task's |
| Foresight, Scary Face, Glare, Mean Look, Lock-On, Bonemerang, by both sides; Taunt and Ingrain by the player, a foe's Dragon Claw and Ingrain | The flat pictures, their places, sizes and light, each on its frame; the user's stretch; the flash | Bonemerang by the player was set side by side at another step; the particles: random |
| Metronome by both sides | The hand, its place, its swing of 20 frames and its end | The same to 6 frames, the recording's step |
| Megahorn, Peck, Drill Peck, Splash, Growth, DragonBreath | The poses, the charge, the background, the white, all on one frame | The particles: random |
| Memento, Night Shade, Growth, Seismic Toss | The start within three frames, the doubles and their light, the white, the shadows | The places of Seismic Toss's sparks: random |
| Toxic by both sides | The copies over the bubbles, their purple, all on one frame | The bubbles: random |
| Extrasensory by both sides | The ring, the slant, the growing double, the dark | The slant's rows within two dots |
| Night Shade | The dark, the looming double and its shrinking, the black target | |
| Seismic Toss | The background, its speeds and turn, the stones | The stones: random |
| Submission, Vital Throw | Both Pokémon's ways, all on one frame | The stars and sparks: random |
| Dark Pulse, Aqua Tail, Disable | The grey, the waves, the copies, the double, the tints | The particles: random |
| Fake Out by both sides | The hands, the closing sides, the white, the startle, the spark, all on one frame | The spark's turn. The black line before the sides move |
| Swagger by both sides | The swelling, the marks, the red | |
| Flail by both sides | The swaying, its point and its steps, the target's shake | The bubbles and which way the sparks fly: random. |
| Double Team by both sides | The pairs' places, steps and greys, the blinking | |
| Water Gun and Hyper Beam by both sides, Signal Beam, Charge Beam, Mud Shot | The stream or the beam, its way, width and steps, the tints, the background, Charge Beam's dots | The colours along Hyper Beam, the bolts and the drops: random |
| A foe's Howl, Mud Sport, Gravity and Aromatherapy | All of it on the foe's side: the stretch, the bolts, the mud's way up, the whirl, the petals | Which place each starts at: random |
| A wild Pokémon's Poison Sting | The needle's start and way | The bubbles |
| A wild Starly's Tackle | The lunge, down and to the left, and the burst | The sparks |
| In a double battle, Tackle by battler 2 and Ember by battler 0, both on battler 3 | The lunge, the burst, the flame and the red | The sparks; the foes are of other species |
| In a double battle, Surf and Earthquake by battlers 0 and 1 | The wave, the splash at the one struck first, the tint of all but the user, the shake, the dirt | The drops and the dirt: random |
| In a double battle, Scary Face by 0 and 2, Swagger and Shadow Ball by 1, Bite by 2 and 3, Swift, Swords Dance and Thunderbolt by 2, Rock Slide by 0 | All on one frame but Thunderbolt and Swift, within 7 frames | The particles: random. Swagger's, Shadow Ball's and 3's Bite's target was the other of the player's two |
| In a double battle, Poison Sting by battler 2 on battler 3 | The needle's way over the target, the burst and the purple | Where the bubbles rise: random |

A slide by a foe goes the other way on both axes: Tackle's is (-14, 8), by battler 1 in a single battle and by 3 in a
double one (`confirmed`, `move_pictures_battle_test` checks it).

Fly, Mega Kick and Earth Power gave the rules above and were not set side by side with ours.

Not compared: any other move.

## Sounds

A sound after a wait for the pictures comes as they let it go: `readMoveSounds` plays each whole script once and gives
`soundsOf` its waits. Any other move has the waits of move-animations.md (O267).

## What the story's moves need

The 530 trainers the story meets know 378 moves, 4,592 in all when each Pokémon's own are added up. Every command a
move's script can reach is counted, over the parties `pt_story` builds (a scratch count, 2027-01-01).

| Drawn | Moves, of 378 | Of the 4,592 |
|---|---|---|
| Ten commands: particles (46, 50, 51, 53), tasks (45), the opening's copies (56-60) | 279 | 3,306 (72%) |
| - with the tasks 78, 36, 33, 34 and 57 only | 192 | 2,410 (52%) |
| - and the tasks 52, 42, 65, 24 and 25 | 233 | 2,925 (64%) |
| The ten and 47, 62, 81, 16, 18, 12 and 67 | 327 | 3,724 (81%) |
| - and 17, 19, 82 and 83, with the flat drawings (73-80) | 370 | 4,508 (98%) |

Of a row without a task list, every task its moves start must be drawn too: 45 starts 63 kinds of task in these moves.

| Particles | Count |
|---|---|
| Moves that start an emitter with 46 | 342, 4,167 of the 4,592 |
| Files they load | 343 of 485; one a move, but two in 11 moves and none in 33 |
| Where 46 puts its emitters | 480 by the block after it (17), 460 on the target, 228 on the attacker, 68 elsewhere |
