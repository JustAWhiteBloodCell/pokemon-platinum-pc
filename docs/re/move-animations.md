# Move animations

What a move's animation asks to be heard, and when. The pictures the scripts draw are not read yet.

## The scripts

`wazaeffect/we.arc` holds one script a move, by move number (501 members); `wazaeffect/we_sub.narc` holds 50 more,
9 of them empty, which the battle picks for effects that are not a move (the explainer's reading, `likely`; which
paths pick them is not traced). The explainer named both and read the command table below from the game's code.

A script is a run of 32-bit little-endian words: a command word, then its operand words. `confirmed` by
`tools/re/check_move_animation.py`: every member of both archives is whole words, and from its first word every path,
following the flow commands below, reads only commands of the table with their operands inside the member, lands its
jumps inside it, and ends at command 4. Commands met on the way: 18,633 in we.arc, 962 in we_sub.

### Commands

Operand words after each command word (the explainer's reading of each handler, `likely`; `confirmed` as a whole by
the walk above):

| Operands | Commands |
|---|---|
| 0 | 1, 3, 4, 11, 19, 20, 29, 50, 56, 59, 67, 84 |
| 1 | 0, 2, 5, 10, 15, 21, 23, 32, 33, 44, 53, 57, 60, 61, 66, 68, 69, 71, 72, 80, 83 |
| 2 | 8, 12, 13, 14, 16, 17, 18, 22, 31, 51, 52, 62, 63, 73, 74, 76, 77, 79, 81 |
| 3 | 26, 30, 34, 46, 64, 65, 75, 82 |
| 4 | 25, 47, 58 |
| 5 | 24, 35, 36, 70 |
| 6, 8 | 49; 48 |
| 2 + n | 45, n its second operand |
| 9 + n | 78, n its ninth operand |

Commands 6, 7, 9, 27, 28, 37-43 and 54 do not move on, and no script reaches them. Where a command is expected, 55 starts
an argument block, `55 n` and n words, read by the command before it and skipped.

### Flow

Offsets count in words from the operand word that holds them (`confirmed` by the walk: every target lands on a
command). 2 N and 3 repeat what lies between them N times (three deep); 10 calls and 11 returns (three deep); 15
jumps. 13 A B goes by A or B on the side of the attacker (the explainer's reading, `likely`; which bit is which side is
a `guess`); 14, 64, 70, 71 and 72 branch on the battle (the move's kind, the battlers' sides and types). 4 ends the
script once its objects and its sound are done, or after 90 frames.

### Time and sound

0 N waits N + 1 frames (the explainer's reading; the one more is a `guess`). 1 waits until the animation's own tasks
end, a time the script does not say. The sound commands (`likely`, from the explainer):

- 5 S plays sequence S; 22 S P plays it at pan P; 24 S P … plays it at pan P and moves the pan; 35 and 36 replay it
  from a task; 44 S stops it.
- 65 M P V plays the attacker's cry in mode M at pan P and volume V; 66 waits until that cry has ended.
- A pan is the script's for an attacker on the player's side, -127 (left) to 127; for the foe's it is turned:
  `confirmed` by `tools/harness/audio_battle.py`, where the foe's Growl (`65 9 -117 100`) cries at pan 117.

In the game (`likely`: one harness run, not yet a tool, with exec hooks on the command lookup and on the sound and cry
routines, from grass-jit.dst):
Tackle's 1833 starts 10 frames after its script's first command and Growl's first cry 10 frames after its own; the
reader puts both at frame 0. Both scripts open with the same commands, ending in a 1, which waits those frames.
Growl's second cry (mode 10) starts when the first ends, 28 frames later (its 66).

## In the engine

`formats::move_animation::soundsOf` walks a script for an attacker on either side and gives its sounds in order: each
sequence started or stopped, cry and cry wait, with the frame counted from the 0 waits before it and the pan turned for
the side. Where the script branches on the battle it takes the first way, but 13 by the side. It refuses a command
outside the table, operands, a block or a jump outside the script, nesting over three, and a script that runs 65,536
commands. `battledata_test` checks it on synthetic scripts and, with `PT_ROM`, reads every member for both sides:
Tackle plays 1833 at pan 117, and the foe's Growl cries in mode 9 at 117, waits, and cries in mode 10.
