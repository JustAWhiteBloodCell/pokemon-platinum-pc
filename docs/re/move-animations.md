# Move animations

What a move's animation asks to be heard, and when. The pictures the scripts draw are not read yet.

## The scripts

`wazaeffect/we.arc` holds one script a move, by move number (501 members); `wazaeffect/we_sub.narc` holds 50 more,
9 of them empty, which the battle picks for effects that are not a move (the explainer's reading, `likely`; which
paths pick them is not traced). The explainer named both and read the command table below from the game's code.

A script is a run of 32-bit little-endian words: a command word, then its operand words. `confirmed` by
`tools/re/check_move_animation.py`: every member of both archives is whole words, and from its first word every path,
following the flow commands below, reads only commands of the table with their operands inside the member, lands its
jumps inside it, and ends at command 4. Commands met on the way: 18,466 in we.arc, 949 in we_sub.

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

The walk does not prove each count: it passes with 2 for 73 and 79 too, as their last six words also read as commands,
a wait among them. Their 8 are `confirmed` by `tools/harness/audio_move_operands.py`: in moves 57 and 137 the game
fetches its next command 9 words after each of the four, and its handler reads the eight between in the same frame. 31
moves hold one.

Commands 6, 7, 9, 27, 28, 37-43 and 54 do not move on, and no script reaches them. Where a command is expected, 55 starts
an argument block, `55 n` and n words, read by the command before it and skipped.

### Flow

Offsets count in words from the operand word that holds them (`confirmed` by the walk: every target lands on a
command). 2 N and 3 repeat what lies between them N times (three deep); 10 calls and 11 returns (three deep); 15
jumps. 13 A B goes by A or B on the form of the move: a two-turn move takes A in the turn its user goes away or
charges and B in the turn it strikes, on either side. 14, 64, 70, 71 and 72 branch on the battle (the move's kind, the
battlers' sides and types). 4 ends the script once its objects and its sound are done, or after 90 frames.

`confirmed` for 13 by `tools/harness/audio_two_turns.py`: Fly, SolarBeam, Dig, Sky Attack, Dive, Bounce and Shadow
Force, used by the player's Pokémon and by the wild one, start the sequences of A in the first turn and those of B in
the second, 14 of 14. By the attacker's side, the explainer's first reading, each would play the same one both times.
Other moves hold a 13 too (Razor Wind, Bide, Skull Bash, Curse, Present, Future Sight, Brick Break and others); what
chooses their form is not measured, and the engine takes A, but B for Razor Wind and Skull Bash, whose first turn it
does not play.

### Time and sound

A script runs once every 2 frames, and 0 N waits N + 2 of these ticks. 1 waits until the animation's own tasks end, a
time the script does not say. The sound commands:

- 5 S plays sequence S; 22 S P plays it at pan P; 24 S A B T I plays it at pan A and moves the pan toward B every
  I + 1 ticks. The moves count from the centre, not from A: the first sets the pan to T, the next to 2 T, on B's side
  (T is 4 or 8 and I is 2 in every script);
- 25 S P I C plays S at pan P C times, the first a tick after the command, then every I + 1 ticks; 26 S P D plays it
  once, D + 1 ticks after the command. The script goes on meanwhile;
- 44 S stops S at once. No script holds 35 or 36, which the explainer read as replays.

The times and the sequences are `confirmed` by `tools/harness/audio_move_sounds.py`: every start and stop comes within a
frame of the script's in the 16 moves run, among them 6 (24, 26), 17 and 61 (25) and 75 (25, 44). It checks scripts
that run straight, with no task's wait after the first sound. The pan's
moves are `confirmed` by the same tool in moves 6 and 41, whose calls of the pan's routine (0x02005818) give T, 2 T and
so on, 6 frames apart. The first pans are the explainer's reading (`likely`), and the cry commands too:

- 65 M P V plays the attacker's cry in mode M at pan P and volume V; 66 waits until that cry has ended.
- A pan is the script's for an attacker on the player's side, -127 (left) to 127; for the foe's it is turned:
  `confirmed` by `tools/harness/audio_battle.py`, where the foe's Growl (`65 9 -117 100`) cries at pan 117.

In the game (`likely`: one harness run, not yet a tool, with exec hooks on the command lookup and on the sound and cry
routines, from grass-jit.dst):
Tackle's 1833 starts 10 frames after its script's first command and Growl's first cry 10 frames after its own; the
reader puts both at frame 0. Both scripts open with the same commands, ending in a 1, which waits those frames.
Growl's second cry (mode 10) starts when the first ends, 28 frames later (its 66).

**The waits.** The 31 moves that hold a 73 or a 79, in the game against `soundsOf`, which gives the waits no time
(`likely`: one run each with the hooks of `audio_move_sounds.py`). 14 agree within a frame of the first sound: 118,
132, 137, 193, 199, 212, 252, 265, 266, 275, 306, 333, 337 and 338. Six have sounds that come later in the game: 184
by 26 frames, 207 by 21, 232 by 76, 259 by 39 (its last two), 269 by 124 and 288 by 26. In each of the six one wait of
command 1 holds the script before a later sound: 184's at word 11 for 26 frames, 207's at 30 for 22, 232's at 30 for
75, 259's at 58 for 40, 269's at 98 for 123 and 288's at 11 for 26, the same within a frame for the player's Pokémon
and the foe's (`confirmed` by `audio_move_waits.py`, which times each command word the game fetches; one battle).
Whether other Pokémon change a length is not measured. Not compared: 57, 81 and 330, which branch, and 90, 134, 155,
226, 270, 271, 274 and 415, which failed in that battle.

## In the engine

`formats::move_animation::soundsOf` walks a script for an attacker on either side and one form of the move, and gives
its sounds by time: each sequence started (25's and 26's at their own times) or stopped, cry and cry wait, with the
frame counted from the 0 waits before it and the pan, with its moves, turned for the side. A wait for a task (1, 20,
53) counts the frames `pictureWaitsOf` has for the move, for the six above, and none in any other move, so what comes
after one in the script is early there (O267). Where the script branches on the battle it takes the first way, but 13
by the form. It refuses a command outside the table, operands, a block or a jump outside the script, nesting over
three, and a script that runs 65,536 commands. `battledata_test` checks it on synthetic scripts and, with `PT_ROM`,
reads every member for both sides: Tackle plays 1833 at pan 117, and the foe's Growl cries in mode 9 at 117, waits,
and cries in mode 10.
