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
| Drawn whole | 164 of the game's 467 moves; 135 of the 378 the story's trainers know, 1,721 of their 4,592 uses |
| State | None in a save or in the battle's state: the screen makes the player as the move starts and drops it after its end |
| Random numbers | The player's own, from a fixed start; never the battle's |
| Battle scene OFF | No pictures, as no sounds |
| A file that does not read | The move keeps its sounds |
| Cost | Made as the battle screen is, 20 ms for the waits of all sounds. A frame that draws: 0.28 ms on average and 11 ms at most (move 435, large turned squares), an effect held only while its move plays (one core, -O2) |

## Commands

| Command | Drawn |
|---|---|
| 51, 46, 50, 53 | Loads a file into a slot, starts an emitter of it, waits for all, frees the slot |
| 46's places | 0, 3 and 4; 17 with its START 0 to 5 and no DIRECTION or BITS |
| 45 33 | The background and the platforms toward a colour |
| 45 34, its long form | A Pokémon toward a colour and back |
| 45 36 | A Pokémon shakes |
| 45 57 | A Pokémon slides |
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
| The script's end | | the hit 13 frames later after Tackle, 11 after Ember; the engine waits 12 | |

`tools/harness/move_pictures.py` times the scripts of Tackle, Leer, Ember, 84 and 123 by the words the game fetches,
and `move_pictures_test` ends each on the same frame. The first frames were read from pictures of every second frame.

## Against the game

Turtwig on Starly, in the game and in `move_pictures_battle_test`, every second frame side by side (one run each):

| Move | The same | Differs |
|---|---|---|
| Tackle | The lunge within a dot and the shake, each on its frame; the burst's place, colours and frames | Which way the sparks fly: random |
| Scratch | The shake, on its frame | |
| Ember | The flame, the red on the target on its frame | The last small flames are a little brighter |
| Growl | The shake's shape | It comes 6 frames late: the cry's second wait is 22 frames in the game and 28 here |
| Leer | The script's end | Its pictures are not compared |

Not compared: any other move, a move by the foe, double battles (the battlers' places there are the same table's,
`likely`).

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
