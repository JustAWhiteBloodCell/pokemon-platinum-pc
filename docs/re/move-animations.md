# Move animations

What a move's animation asks to be heard, and when. Its pictures are in
[move-pictures.md](../design/move-pictures.md).

## The scripts

The explainer named both archives and read the command table below from the game's code.

| Archive | Members | Holds |
|---|---|---|
| `wazaeffect/we.arc` | 501 | One script a move, by move number |
| `wazaeffect/we_sub.narc` | 50, 9 of them empty | Scripts the battle picks for effects that are not a move (the explainer's reading, `likely`). 15, 16 and 26 are a substitute's: [battle-view.md](../design/battle-view.md#a-substitutes-doll) (`confirmed`); the rest are not traced |

A script is a run of 32-bit little-endian words: a command word, then its operand words.

`confirmed` by `tools/re/check_move_animation.py`, from the first word of every member of both archives along every
path, following the flow commands below:

| Claim | Evidence |
|---|---|
| Every member is whole words | the checker |
| Every path reads only commands of the table, with their operands inside the member | the checker |
| Every path lands its jumps inside the member | the checker |
| Every path ends at command 4 | the checker: every return goes back to a call (up to 8 deep), and every point a path reaches can reach command 4 |

Commands met on the way: 18,466 in we.arc, 949 in we_sub.

### Commands

Operand words after each command word (the explainer's reading of each handler, `likely`; `confirmed` as a whole by
the walk above):

| Operands | Commands |
|---|---|
| 0 | 1, 3, 4, 11, 19, 20, 29, 50, 56, 59, 67, 84 |
| 1 | 0, 2, 5, 10, 15, 21, 23, 32, 33, 44, 53, 57, 60, 61, 66, 68, 69, 71, 72, 80, 83 |
| 2 | 8, 12, 13, 14, 16, 17, 18, 22, 31, 51, 52, 62, 63, 74, 76, 77, 81 |
| 3 | 26, 30, 34, 46, 64, 65, 75, 82 |
| 4 | 25, 47, 58 |
| 5 | 24, 35, 36, 70 |
| 6 | 49 |
| 8 | 48, 73, 79 |
| 2 + n | 45, n its second operand |
| 9 + n | 78, n its ninth operand |

**73 and 79.** The walk does not prove each count: it passes with 2 for 73 and 79 too, as their last six words also
read as commands, a wait among them. Their 8 are `confirmed` by `tools/harness/audio_move_operands.py`: in moves 57 and
137 the game fetches its next command 9 words after each of the four, and its handler reads the eight between in the
same frame. 31 moves hold one.

| Commands | What |
|---|---|
| Commands 6, 7, 9, 27, 28, 37-43 and 54 | Do not move on, and no script reaches them |
| 55 | Where a command is expected, starts an argument block, `55 n` and n words, read by the command before it and skipped |

### Flow

Offsets count in words from the operand word that holds them (`confirmed` by the walk: every target lands on a
command).

| Command | What it does |
|---|---|
| 2 N and 3 | Repeat what lies between them N times (three deep) |
| 10 and 11 | 10 calls and 11 returns (three deep) |
| 15 | Jumps |
| 13 A B | Goes by A or B on the form of the move: a two-turn move takes A in the turn its user goes away or charges and B in the turn it strikes, on either side. Present (217) takes B when it heals and A for its harm (`confirmed`: the player's with six seeds of the battle's RNG, two of them heals) |
| 48 SLOT, six emitters, PLACE; 49 SLOT, four, PLACE | Starts one of them by who uses the move: the first and second for battlers 0 and 2, the fourth and fifth for 1 and 3 (`confirmed` for 48, by the emitter that starts: [move-pictures.md](../design/move-pictures.md#an-emitter-for-each-user)). 49 is behind 72 and was not reached |
| 64 WHO A B | Goes by A if the Pokémon is on the player's side and by B if on the foe's; WHO 0 is the attacker, another the target (only 317 has one). `confirmed` for WHO 0: Substitute's two ways move the doll by 40 and by 20 dots a step, and the player's had the first, a wild Starly's the second. WHO 1 is `likely` (the explainer) |
| 68 2 | In Substitute alone: the user's picture becomes the doll's (`confirmed`: it is the first thing seen when the user is shown again) |
| 72 A | Goes by A for a move whose target is the user's own partner (`confirmed` for Surf in a double battle: a foe's that struck its faster partner first took it, the player's that struck a foe first did not). 55, 57, 63, 143, 322, 324, 330, 341, 367, 436 and 451 have it |
| 14, 70 and 71 | Branch on the battle (the move's kind, the battlers' sides and types) |
| 71 | Nine of the moves drawn whole have it. A battle goes on past it: Spider Web's first emitter stands where the first way puts it, used by battlers 0, 1 and 2 of a double battle (`confirmed`, one run each). The other way is for contests (`guess`) |
| 4 | Ends the script once its objects and its sound are done, or after 90 frames (`likely`; Leer ends as its sound does) |

`confirmed` for 13 by `tools/harness/audio_two_turns.py`: Fly, SolarBeam, Dig, Sky Attack, Dive, Bounce and Shadow
Force, used by the player's Pokémon and by the wild one, start the sequences of A in the first turn and those of B in
the second, 14 of 14. By the attacker's side, the explainer's first reading, each would play the same one both times.

Other moves hold a 13 too (Razor Wind, Bide, Skull Bash, Curse, Present, Future Sight, Brick Break and others); what
chooses their form is not measured. The engine takes A, but B for Razor Wind and Skull Bash, whose first turn it does
not play.

### Flat pictures

31 moves show cells of `wazaeffect/effectclact/`. `confirmed` by the game's objects by frame in ten kinds of 78, and by the
pictures of the members each names.

| Command | What it does |
|---|---|
| 73 SLOT N ... | Makes room: N is how many pictures the 78 shows at once (`likely`) |
| 74, 75, 76, 77 SLOT MEMBER | Load a member of `wechar`, `wepltt` (a third word, always 1), `wecell` and `wecellanm` |
| 78 SLOT KIND and four members, the first two again, 0, 0, N, N words | Shows them, moved by KIND: 25 kinds are used, each by one to three moves |
| 80 SLOT | Frees them |
| 79 SLOT N and the words of 78 | The same pictures, held for a task: Surf's two for task 49: the player's and a foe's (`confirmed`: the game's objects) |
| 72 | Not measured |

What each kind shows: [move-pictures.md](../design/move-pictures.md#flat-pictures).

### Backgrounds

54 moves put a picture of their own in the battle background's place. All `confirmed` in Platinum US 1.0 by playing
scripts changed in memory (a player's Turtwig and a wild Starly, 2027-01-01), but for what is named otherwise.

| Table | Value |
|---|---|
| Where | Overlay 12 at 0x18D08, RAM 0x2238928 |
| Rows | 58 of five 32-bit words: tiles, palette, and three screens, all members of `battle/graphic/pl_batt_bg.narc` |
| Which screen | The first; the second for a move by the foe, if word 7 is set. The third was never seen used |

| Command | What it does |
|---|---|
| 16 N MODE | Shows background N. MODE 1 stands still (21 uses), 0x20001 scrolls (39), 0 is used once and not measured |
| 18 N MODE | Goes back to the battle's own; MODE 1 or 0x40001 |
| 19 | Waits for the first eleven passes of it, until just before the swap |
| 20 | Waits for the change: 20 passes of two frames |
| 12 SLOT VALUE | Writes one of ten words. A 45 writes its own operands over them and zeroes the rest |
| 17 N SPEED | Word N, 0 or 1, of a background that is there already: 69's slows, stops and turns back (`likely`, pictures of one run) |
| 67 | Sets the ten words to 0. With it taken out, 126's change to its background and 56's back go through white, and 126's background scrolls by a word an earlier task left |

| Word | For a background |
|---|---|
| 0, 1 | Its speed to the right and down, dots a pass |
| 4 | Not 0: the fade goes through white, else black |
| 5 | Nothing seen |
| 6 | Not 0: a foe's goes the other way on both axes |
| 7 | Not 0: a foe's has the second screen |

The platforms are gone while it is there.

**62 SLOT FLAT** sets how a slot's particles are seen: 0 in depth, 1 flat as they start (`confirmed`: one byte a slot, and
the projection). What that is: [particles.md](particles.md#the-eye).

The words of 81 to 83 (`likely`, from what the moves give them): 82 WHO 0 4 makes a sprite of a Pokémon in place 4, 83 0
frees it, 81 PLACE SHOWN hides or shows it. What is seen: [move-pictures.md](../design/move-pictures.md#doubles-of-a-pokémon).

Copies of a Pokémon over the particles, by what was seen with each move (`likely`):

| Words | What |
|---|---|
| 45 75 COPY, a word, 3, 0, WHO | Shows one |
| 81 COPY 0; 60 COPY | Puts it away |
| 31 1 0, 32 0 | Around task 37 in Extrasensory alone: nothing seen by themselves |
| 82 2 1 1, 83 1 | Around task 17 in Night Shade alone: the same |
| 82 2 1 2, 82 3 1 3, 83 1 | Around task 32 in Memento alone: the same |

What the tasks show: [move-pictures.md](../design/move-pictures.md#copies-in-front).

### Time and sound
A script runs once every 2 frames.

| Command | What it does |
|---|---|
| 0 N | Waits N + 2 of these ticks |
| 1 | Waits until the animation's own tasks end, a time the script does not say |
| 5 S | Plays sequence S |
| 22 S P | Plays S at pan P |
| 24 S A B T I | Plays S at pan A and moves the pan toward B every I + 1 ticks. The moves count from the centre, not from A: the first sets the pan to T, the next to 2 T, on B's side. T is 4 or 8 and I is 2 in every script |
| 25 S P I C | Plays S at pan P C times, the first a tick after the command, then every I + 1 ticks. The script goes on meanwhile |
| 26 S P D | Plays S once, D + 1 ticks after the command. The script goes on meanwhile |
| 44 S | Stops S at once |
| 35, 36 | No script holds them; the explainer read them as replays |
| 65 M P V | Plays the attacker's cry in mode M at pan P and volume V |
| 66 | Waits until that cry has ended |

| Claim | Confidence | Evidence |
|---|---|---|
| The times and the sequences | `confirmed` | `tools/harness/audio_move_sounds.py`: every start and stop comes within a frame of the script's in the 16 moves run, among them 6 (24, 26), 17 and 61 (25) and 75 (25, 44). It checks scripts that run straight, with no task's wait after the first sound |
| The pan's moves | `confirmed` | the same tool in moves 6 and 41, whose calls of the pan's routine (0x02005818) give T, 2 T and so on, 6 frames apart |
| The first pans | `likely` | the explainer's reading |
| The cry commands, 65 and 66 | `likely` | the explainer's reading |
| A pan is the script's for an attacker on the player's side, -127 (left) to 127; for the foe's it is turned | `confirmed` | `tools/harness/audio_battle.py`, where the foe's Growl (`65 9 -117 100`) cries at pan 117 |

**In the game** (`likely`: one harness run, not yet a tool, with exec hooks on the command lookup and on the sound and
cry routines, from grass-jit.dst):

| Fact |
|---|
| Tackle's 1833 starts 10 frames after its script's first command; the reader puts it at frame 0 |
| Growl's first cry starts 10 frames after its own script's first command; the reader puts it at frame 0 |
| Both scripts open with the same commands, ending in a 1, which waits those frames |
| Growl's second cry (mode 10) starts when the first ends, 28 frames later (its 66) |

### The waits

The 31 moves that hold a 73 or a 79, in the game against `soundsOf`, which gives the waits no time (`likely`: one run
each with the hooks of `audio_move_sounds.py`): 14 agree within a frame of the first sound, 118, 132, 137, 193, 199,
212, 252, 265, 266, 275, 306, 333, 337 and 338, and six have sounds that come later in the game.

In each of the six one wait of command 1 holds the
script before a later sound, the same within a frame for the player's Pokémon and the foe's (`confirmed` by
`audio_move_waits.py`, which times each command word the game fetches; one battle):

| Move | Sounds later in the game, frames | Wait of command 1: word, frames (`confirmed`) |
|---|---|---|
| 184 | 26 | 11, 26 |
| 207 | 21 | 30, 22 |
| 232 | 76 | 30, 75 |
| 259 | 39 (its last two) | 58, 40 |
| 269 | 124 | 98, 123 |
| 288 | 26 | 11, 26 |

Whether other Pokémon change a length is not measured. Not compared: 57, 81 and 330, which branch, and 90, 134, 155,
226, 270, 271, 274 and 415, which failed in that battle.

## In the engine

`formats::move_animation::soundsOf` walks a script for an attacker on either side and one form of the move.

| Case | What it does |
|---|---|
| Output | Its sounds by time: each sequence started (25's and 26's at their own times) or stopped, cry and cry wait |
| Frame and pan | The frame counted from the 0 waits before it, and the pan, with its moves, turned for the side |
| A wait for the pictures (1, 20, 50, 53) | In a move drawn whole, the frames its pictures take (move-pictures.md, Sounds). Else the frames `pictureWaitsOf` has, for the six above, and none in any other move, so what comes after one in the script is early there (O267) |
| A branch on the battle | Takes the first way, but 13 by the form |
| Refused | A command outside the table, operands, a block or a jump outside the script, nesting over three, and a script that runs 65,536 commands |

`battledata_test` checks it on synthetic scripts and, with `PT_ROM`, reads every member for both sides: Tackle plays
1833 at pan 117, and the foe's Growl cries in mode 9 at 117, waits, and cries in mode 10.
