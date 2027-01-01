# The pictures of move animations

A battle plays a move's pictures where every command of its script is one of those below; any other move keeps its
sounds only. The scripts are in [move-animations.md](../re/move-animations.md), the particle files in
[particles.md](../re/particles.md).

| Part | Where |
|---|---|
| The script, the shakes, slides and colours | `src/apps/move_pictures.*` (`MovePictures`) |
| The particles and their drawing | `src/apps/move_pictures_particles.*` (`ParticlePlay`, `drawParticles`) |
| In a battle | `src/apps/battle_screen_moves.cpp`: the beats Pictures and PicturesEnd start them and wait for their end |

| | |
|---|---|
| Drawn whole | 215 of the game's 467 moves; 178 of the 378 the story's trainers know, 2,308 of their 4,592 uses |
| State | None in a save or in the battle's state: the screen makes the player as the move starts and drops it after its end |
| Random numbers | The player's own, from a fixed start; never the battle's |
| Battle scene OFF | No pictures, as no sounds |
| A file that does not read | The move keeps its sounds |
| Cost | Made as the battle screen is, 25 ms for the waits of all sounds. A frame that draws: 0.21 ms on average and 7 ms at most (move 435, large turned squares), an effect held only while its move plays (one core, -O2) |

## Commands

| Command | Drawn |
|---|---|
| 51, 46, 50, 53 | Loads a file into a slot, starts an emitter of it, waits for all, frees the slot |
| 46's places | 0, 3, 4, 19 and 20; 17 with its START 0 to 27 but 12 and 13, DIRECTION 0 or 1 and BITS 16 and 4096 ([particles.md](../re/particles.md#places-and-ways)) |
| 45 33 | The background and the platforms toward a colour |
| 45 34, its long form | A Pokémon toward a colour and back |
| 45 36 | A Pokémon shakes |
| 45 57 | A Pokémon slides |
| 45 52 | A Pokémon goes sideways: dots and steps, the other way for one of the foe's side whoever attacks (`confirmed`: Rage 24 in 3 steps, Screech 8 in 8, by both sides) |
| 45 78, 56 to 60 | The opening's copies of the Pokémon: nothing to see |

A branch on the battle (71) takes its first way, which is the player's Leer's; the foe's is not measured.

## When each shows

Frames from the script's tick that starts it. `confirmed` on the moves named, a wild Starly as the target.

| What | First seen | Lets the script go | Seen in |
|---|---|---|---|
| Slide of N passes | 4 | 2 N + 4 | Tackle |
| Shake of N times | 8 | 8 N + 8 | Tackle, Scratch, Ember |
| A Pokémon's colour to S and back, with no hold | 8, S for 6 frames | 4 S + 12 | Ember, 123 |
| The background's colour, N steps | not measured; drawn from 2 | 2 N + 2 | Leer, 84 |
| Emitter | 6 | when its last particle is gone, 6 frames before the screen shows it so | Tackle, Ember, 84 |
| The script's end | | once its last sound is over, at most 90 frames (`likely`); the hit 13 frames later after Tackle, 11 after Ember; the engine waits 12 | Leer: its sound starts at 60 and lasts 60, its end is at 122 |
| The HP boxes | gone 2 after the script's first command, 10 before its first picture | back 8 after its end | Leer, 84, 97, 123; Tackle with the bit turned |

**The HP boxes** go only for a move without bit 0x40 in its flags: 348 of the 467 ([moves.md](../re/moves.md)). The
engine hides them for the moves drawn whole.

`tools/harness/move_pictures.py` times the scripts of Tackle, Leer, Ember, 84 and 123 by the words the game fetches,
and `move_pictures_test` ends each on the same frame. The first frames were read from pictures of every second frame.

## Cries

A script that plays its user's cry (65) and waits for it (66: Growl) waits by the species. `confirmed` by one harness
run of Growl with the player's species rewritten, ten species:

| Cry | Waits, from its start |
|---|---|
| The first, mode 9 | The cry's wave, and about 3 frames more, in steps of 2; at most 28 |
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
| A wild Pokémon's Poison Sting | The needle's start and way | The bubbles |
| A wild Starly's Tackle | The lunge, down and to the left, and the burst | The sparks |
| In a double battle, Tackle by battler 2 and Ember by battler 0, both on battler 3 | The lunge, the burst, the flame and the red | The sparks; the foes are of other species |

A slide by a foe goes the other way on both axes: Tackle's is (-14, 8), by battler 1 in a single battle and by 3 in a
double one (`confirmed`, `move_pictures_battle_test` checks it).

Not compared: any other move, an aimed effect in a double battle, and the other battlers of a double battle as targets.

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
