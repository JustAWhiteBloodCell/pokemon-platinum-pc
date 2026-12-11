# Game scripts

ROM as in [rom.md](rom.md). The game's own script format: the files, how a command is encoded and how long each one
is, flow between commands, movement lists, level scripts, how a script number picks a file, and the variable space.
Events that start scripts are in [events.md](events.md).

**Evidence.** `tools/re/check_game_scripts.py ROM.nds` (static, 2026-12-06) passes every claim marked `confirmed`
here. It checks two independent things against each other:

- **The code.** For each of the 840 commands it follows the code that runs the command, along every path, and counts
  the operand bytes taken from the script. The result must equal the length table in `src/formats/gamescript.cpp` for
  every command of fixed length (831). The checker counts reads; it writes out no code.
- **The data.** Every one of the 575 command files is walked from its entry points, through every jump and call,
  with those lengths. Every byte of every file must end up in the entry table, a command, a movement list or a run of
  zero bytes. No command may run past the file or the table, and no two things may share a byte.

Both pass. So the length of every command is `confirmed`, including the eight whose length depends on a mode operand
and the one that reads in a loop, where the data walk is what confirms them. **What a command does is mostly
unknown.** Only commands whose effect on the flow is shown by structure are named below. The rest are numbers with a
length until a harness run shows their effect ([Harness questions](#harness-questions)).

## Where

`fielddata/script/scr_seq.narc` (FAT id 337): 1,124 members. `confirmed`:

| Kind | Members | Named by |
|---|---|---|
| Command files | 575 | a zone header's word 4 (481 of them), a [number range](#script-numbers), or nothing |
| Level script files | 489 | a zone header's word 6 (481); 8 are named by no zone. 191 hold no entries, only zero bytes |
| Empty | 60 | nothing: one or two zero words, named by no zone |

No member is both a zone's command file and a zone's level script file.

## Command files

| Part | What |
|---|---|
| Entry table | 4-byte signed offsets, each counted from the end of its own word. It ends at the 2-byte marker 0xFD13, or, in three files without the marker, where the table reaches the first entry's target. Entry *k* is script number *k* + 1 of the zone ([Script numbers](#script-numbers)) |
| Commands | From each entry: a 2-byte command id below 840, then its operands |
| Movement lists | 4-byte aligned: 2-byte action, 2-byte count, until an entry whose action is 0xFE (its count 0). Actions are at most 0xFE |
| Zero bytes | Padding between the above |

Operands are little-endian. **Command lengths**: the table `commandLengths` in `src/formats/gamescript.cpp`, operand
bytes per command (0-14). It is our own table, built from the two checks above. Eight commands take a mode first (one
byte for 463-465, two for the others), and their length depends on it. The mode tables are in the same file:

| Command | Mode | Operand bytes, mode included |
|---|---|---|
| 463, 464, 465 | 1 byte | 3 for mode 2, else 1 |
| 541 | 2 bytes | 6 for modes 0-3, 4 for 4-5, else 2 |
| 565 | 2 bytes | 4, 8, 2, 8, 6, 8, 4 for modes 0-6, else 2 |
| 567 | 2 bytes | 8 for modes 0-1, else 2 |
| 574 | 2 bytes | 2, 4, 4, 4, 2, 6, 6, 2, 2 for modes 0-8, else 2 |
| 636 | 2 bytes | 4 for modes 0-2, else 2 |

Command 649 reads a fixed loop of five 2-byte operands between two more: 14 bytes.

**How the code reads operands** (`confirmed`, as read by the checker). The script context keeps the script position
at byte 8. One helper reads a 2-byte operand and another a 4-byte one (ARM9 0x0203E838 and 0x0203E850). Handlers
also read single bytes in place. The command table is 840 code addresses at ARM9 0x020EAC58: 810 in the ARM9 code and
30 in overlay 5, loaded beside it while scripts run.

## Flow

These commands are named by what their operands do in the data, `confirmed` by the walk: their 4-byte operand, taken
as a signed offset from the end of the command, always lands on a command or a movement list, and nothing else does.

| Id | Operands | Seen to |
|---|---|---|
| 2 | none | End the script: nothing after it is reached |
| 22 | 4: offset | Jump: the walk continues only at the target |
| 26 | 4: offset | Call: the target runs, and command 27 there comes back |
| 27 | none | Return from a call |
| 28 | 1: condition, 4: offset | Jump if: both the target and the next command are reached |
| 29 | 1: condition, 4: offset | Call if |
| 94 | 2: a person, 4: offset | Give a movement list to a person (`confirmed`, Movement lists) |
| 461 | 6, then 4: offset | Its target is commands, the next command too (guess: start another script beside this one) |

What a condition byte tests is in [Variables and flags](#variables-and-flags).

Commands that cannot be reached from any entry are counted, and checked to decode, but nothing runs them. That is
4,863 bytes of commands, often a lone end after a jump, and 2,128 bytes of movement lists.

## Level scripts

When each type runs is in [field-movement.md](field-movement.md#level-scripts) (`confirmed`). `confirmed` for the layout:

| Part | What |
|---|---|
| Entries | A type byte (1-4) and a 4-byte value, until a zero byte |
| Table | For the type 1 entry (at most one): its value is an offset from the end of the value to rows of three 2-byte words, variable, value and script number, until a zero word |
| Zero bytes | To the end |

Types 2-4 carry a script number. Every row's variable is a saved variable, 0x4000-0x7FFF
([events.md](events.md) checks it). Type 1's first row whose variable holds its value starts its script
([field-movement.md](field-movement.md#level-scripts)).

## Script numbers

Events and level scripts name scripts by number. ARM9 code at 0x0203EB20 turns a number into a file, a message bank and
an entry with a chain of ranges, highest first (`confirmed`: the checker reads the ranges back from that code and
compares them with `numberRanges` in `gamescript.cpp`).

- **2000 and up**: 30 ranges, each a first number, a member of `scr_seq.narc` and a message bank in `pl_msg.narc`.
  Entry = number − first.
- **1-1999**: the zone's own command file and message bank (zone header words 4 and 8). Entry = number − 1.
- **0**: the code falls back to one fixed file and entry 0.

Every script number in an event or a level script names an existing entry, except one (`confirmed` in
[events.md](events.md)).

## Variables and flags

Read from the handlers in the command table and the helpers they call. Those marked `confirmed` are shown by
`tools/harness/script_commands.py`, which runs the test-bed script in the rival's house and changes one thing
each time: a flag, a variable, command 73's operand or 44's as its handler starts, the side the player talks from, or
when A is pressed. The rest are `likely`: read off the code,
not yet run with a change (question 2).

**The block** of saved variables and flags is at RAM 0x0227EF5C in that state (`confirmed`: setting a flag or a
variable there changes the branch the script takes).

**Lookup.** An operand that may name a variable goes through one lookup (ARM9 0x0203F118):

| Operand | Is |
|---|---|
| below 0x4000 | not a variable: the lookup gives nothing |
| 0x4000-0x411F | one of 288 saved variables, 2 bytes each in the save data; a higher id calls what is likely an assertion |
| 0x8000-0x800D | one of 14 temporaries, fields of the running scripts' shared environment (ids map to its fields 41-54) |
| 0x800E and up | not a variable: the lookup checks the end of the temporaries and gives nothing |

A second helper (0x0203F150) gives a variable's value, or, where the lookup gives nothing, the operand itself: below
0x4000 and from 0x800E on (`confirmed` by `tools/harness/script_plain_values.py`: the cry of 0x800E, 0x9000, 0xC000
and 0xFFFE gave those numbers, 0x800D its value, and 1 added to by 0x800E and 0xFFFE gave 0x800F and 0xFFFF; 148 took
0xFFFB-0xFFFE as negative counts, Command 148). Every command that takes a value uses this helper, by the explainer's
reading (`likely`). Saved ids past 0x411F read past the block (the explainer's reading); the engine refuses them. A
command that writes a variable has no such test: ids below 0x4000 or from 0x800E write to address 0 (`guess`), and
the engine refuses them.

**Flags** are bits, flag *n* at bit *n* mod 8 of byte *n* / 8, low bit first. Flag 0 is no flag: it reads clear and
setting it does nothing. 1-2911 live in 364 bytes right after the 288 saved variables, in the same block (a higher id
below 0x4000 calls the same likely assertion); 0x4000-0x403F are 64 temporary flags in 8 bytes of RAM outside the save.

**Comparisons** leave a result in the running script's context: 0 if the first value is less, 1 if equal, 2 if
greater, unsigned. The condition byte of 28 and 29 picks a row of a 6-by-3 table of yes or no beside the command
table (ARM9 0x020EABA6), indexed by that result:

| Condition | Goes when |
|---|---|
| 0 | less |
| 1 | equal (`confirmed` after 32) |
| 2 | greater |
| 3 | less or equal |
| 4 | greater or equal (`confirmed` after 17) |
| 5 | not equal |

**Commands** (operands are 2 bytes each):

| Id | Operands | Does |
|---|---|---|
| 17 | variable, number | Compare the variable with the number as it stands (not looked up). `confirmed` |
| 18 | variable, variable | Compare two variables |
| 30 | flag | Set the flag. `confirmed` |
| 31 | flag | Clear the flag |
| 32 | flag | Test the flag: the comparison result becomes 1 if set, else 0. `confirmed` with 28 on condition 1 |
| 34 | variable | Set the flag the variable holds; it goes on in the same frame. `confirmed` by `tools/harness/script_flagvar.py`: 1000 sets bit 0 of the save's flag byte 125 (block + 0x240 + 125) and nothing else, 0x4001 bit 1 of the temporary flags at 0x021C07F4 and nothing in the save, 0 nothing. The operand is always read as a variable: below 0x4000 the game reads address 0 (the explainer's reading, `likely`), and the engine fails |
| 73 | value | Ask the game's sound routine (ARM9 0x02005748) to play the value (looked up). `confirmed`: a changed number, or a variable in its place, is what the routine receives. The routine is the one a bump into a wall calls (with 1537), so it plays a sound effect (`likely`) |
| 35, 36, 37 | value | As 30, 31, 32 on flag 1360 + the value (looked up) |
| 38, 39 | variable, value | Add, subtract the value (looked up); the result is kept to 16 bits |
| 40 | variable, number | Set the variable to the number as it stands |
| 41 | variable, variable | Copy the second into the first |
| 42 | variable, value | Set the variable to the value (looked up) |

**Calls** keep their return positions in the context, at most 19: a call with the stack full jumps without keeping
its return. A return with nothing kept is not checked by the game.

**Waiting.** A command that must wait marks its context as waiting and leaves a check function in it (helper ARM9
0x0203E764); the context runs again once the check says so. Which commands do this is visible from their handlers;
what each waits for is not known.

## Movement lists (94, 95)

`confirmed` by `tools/harness/script_movement.py`: in the rival's house, a 94 on the test-bed person (local id 0) and a 95 are
written after the test-bed script's 73, followed by a list, and each frame the run reads the event environment's
running-movement count (+0x06 of the environment at RAM 0x022A64E0) and her object record's tile (+0x58, +0x60) and
facing (+0x28). Every action below is run with a count of 1 and of 2. That the five walk families move a tile in 32,
16, 8, 4 and 2 frames with walk animations 1-5, so that a repeat takes twice that, is the explainer's reading of the
action table at 0x020EE4B8 (`likely`); the frames a repeat are what the runs show.

**94** takes a person (u16, looked up: a value or a variable; 255 is the player) and an s32 offset from the command's
end to the list. It adds 1 to the running count and goes on at once. **95** waits until the count is 0; the script
then goes on 3 frames later (the cry after it is heard then): `confirmed` by `tools/harness/script_waitframes.py
move` with the 94 in the talk's first pass and, after a 3 of 1 or 2, two passes and three passes later (the count back
to 0 at frames 19, 23 and 25, the cry at 22, 26 and 28). The count drops between the game's passes, every other frame;
the next pass's poll finds it at 0 and ends the pass, and the script goes on in the pass after.

**The list** is entries of a u16 action and a u16 count (the action repeated), ended by action 0xFE. The count
returns to 0 on the frame of the 94 plus the sum of the repeats' lengths plus 2.

| Actions | Does | Frames a repeat |
|---|---|---|
| 0-3 | face up, down, left, right | 2 |
| 4-7 | walk a tile up, down, left, right, facing that way, slowest | 64 |
| 8-11 | the same, faster | 32 |
| 12-15 | the same, faster | 16 |
| 16-19 | the same, faster | 8 |
| 20-23 | the same, fastest | 4 |
| 32-35 | face the direction, not moving, for a while | 18 |
| 36-39 | the same, shorter | 10 |
| 40-43 | the same, shortest | 6 |
| 117-119 | walk 3 tiles up, down, left | 48 |
| 60, 61, 62, 63, 64, 65, 66 | nothing seen in the record: wait | 4, 6, 10, 18, 32, 34, 66 |
| 67, 68 | the same (the explainer: rise and fall 20 tiles in the drawing only) | 40 |
| 69, 70, 73, 74 | the same (the explainer: 69 and 70 set and clear the hidden bit 0x200, 73 and 74 set and clear 0x100) | 2 |
| 71 | lock the facing: later faces, walks and turns keep the facing the object has; walks still move it (the explainer: bit 0x80) | 2 |
| 72 | free the facing again | 2 |
| 75, 153 | the same | 78, 84 |
| 100, 101, 102, 103, 104 | the same | 20, 18, 44, 78, 44 |

The tile and facing after each list match the table: a walk of count *n* ends *n* (or 3*n*) tiles on. A wait leaves
the facing as it was. A scripted walk does not check collision (the test-bed person walked onto the player's tile in an
earlier run with action 12). What 32-39 and the waits show on screen is not read here. Action 116 was seen to step
right while facing left. The facing lock (`confirmed` by `script_movement.py`): after 71, a walk left (14) moves the
test-bed person a tile left and a turn up (32) leaves her facing down; after 71, 14, 72, a walk right (15) faces right. A
facing lock left set at the end of a list stays on the object; whether the player's own walking keeps it is not run. The ROM's 94s name a person by id 1,445
times, the player 728 times, a variable 40 times and objects 0xF1 or 0xF2 26 times (special objects). Object 0xF2
is the person with movement code 0x30 (`confirmed` by `tools/harness/script_follower.py`, from the test-bed script:
after `109 0 0x30`, 94 on 0xF2 with a walk left walks her a tile left, with the cry 21 frames after its 73 as for a
walk by her id; the explainer pointed at code 0x30). With no such person the 94 reaches the game's error routine,
no one moves and the script goes on; the engine counts that list done at once (O40). Object 0xF1 is the hidden
stand-in that 776 makes (Commands 776 and 777); before any 776, 94 on 0xF1 reaches the error routine, and the engine
fails there.

### Movement 0x30

A person whose movement code (record +0x14, set by 109) is 0x30 follows the player: Cheryl's script (file 219, entry
1) runs `109 0 0x30; 108 0 1`, and entry 2 gives code 0x0F back. `confirmed` by `tools/harness/field_follow.py`, from
the test-bed script with that 109 and 108, the player walking down, right and back:

- On the frame the player starts a step (their target tile, record +0x64 and +0x6C, changes), she starts one to the
  tile the player leaves, facing the way she steps. Both reach their tiles on the same frame.
- A turn alone does not move or turn her.
- She does not block the player: the player walks onto her tile, and she takes the player's.

The explainer's reading (`likely`, not run): the step routine is 0x02069C0C. It steps toward the player's last tile
along x first, even from further than a tile, and takes its speed from the player's last action: a run is the fast
walk (codes 0x10-0x13). Code 0x0F faces down once and stands. Nothing else treats the follower apart, except 94's
object 0xF2. The house cannot be run in, so the run is not measured. The engine does the same, the run as a walk of
the player's run frames (O103).

## In the engine

`src/formats/gamescript.*`:
- `operandLength` gives the length of any command, modes included.
- `readScriptFile` walks a command file from its entries the way the checker does. It refuses jumps outside the
  commands, overlaps and unended lists.
- `readLevelScripts` reads level scripts.
- `resolveScript` turns a number into a file, a message bank and an entry.

`tests/gamescript_test.cpp` builds files in the test. With `PT_ROM` set, it also walks every command file of the ROM.

`src/script/` runs scripts ([script-runner.md](../design/script-runner.md)) with the meanings of Flow and of
Variables and flags, and 34, 20, 21, 44, 45, 48, 49, 52, 75, 76, 77, 78, 79, 81, 82, 84, 85, 87, 94, 95, 96, 97, 100, 101, 104, 123, 124, 125, 126, 127, 128, 205, 206, 209, 210, 211, 679, 828, 51, 54, 55, 56, 3, 53, 57, 58, 59, 62, 64, 65, 66, 67, 105, 188, 189, 190, 203, 204,
228, 229, 230, 231, 232, 233, 234, 236, 237, 238, 239, 281, 302, 327, 328, 333, 334, 347, 354, 390, 391, 392, 393, 394, 410, 411, 438, 439, 445, 460, 461, 505, 513, 523, 566, 568, 571, 645, 672, 674, 685, 702, 754, 787, 812, 813, 814, 824, 825, 826, 827, 300, 301, 397, 398, 399, 400, 557, 360, 361, 362, 363, 364, 345, 346, 643, 600, 601, 705, 706, 109, 180, 181, 161, 337, 207, 222, 293, 150, 220, 98, 99, 80, 408, 286, 213, 776, 777, 68, 70, 71, 375, 305, 306, 307, 308, 154, 214, 197, 670, 352, 353, 463, 464, 465, 235, 466, 469, 348, 608, 217, 340, 341, 342, 668, 836, 838, 564, 616, 395, 609, 200, 108, 550, 552, 553, 554, 677, 403, 583, 441, 701, 133, 586, 713, 714, 208, 215, 448, 102, 103, 817, 818, 151, 409, 485, 696, 187, 401, 369, 349, 288, 199, 114, 115, 116, 512, 284, 332, 113, 717, 659, 638, 646, 647, 648, 303, 572, 367, 372, 671, 368, 117, 118, 119, 447, 603, 604, 839, 835, 594, 514, 795, 641, 329, 330, 700, 727, 433, 434, 526, 528, 669, 358, 359, 373, 374, 808, 785, 786, 610, 811, 50, 69, 726, 695, 504, 821, 757, 527, 573, 437, 644, 712, 778, 595, 728, 624, 473, 621, 805, 596, 693, 627, 658, 791, 540, 74, 387, 43, 651, 614, 388, 169, 170, 800, 738, 574, 283, 285, 797, 72, 524, 371, 525, 782, 278, 634, 517, 165, 428, 735, 299, 792, 606, 607, 484, 709, 721, 480, 725, 732, 440, 556, 803, 796, 758, 756, 148, 780, 559, 555, 335, 752, 522, 582, 93, 396, 794 and 192. Run from a fresh state
for up to 64 frames, with each movement counted done at once, each sound, volume fade (84, 85), screen fade, count down (3) and healing machine (571) over at once, each battle won at once (229, 239, 672, 293), each shop (and shop of goods), records screen (437, 712) and screen of 169, 170, 800, 278, 634, 517, 165, 428, 299 and 738 closed at once, each starter screen closed at once on the first starter, each naming screen closed at once with the name kept, each start of the field map (161) over at once, each Pokémon given (150) taken at once, each warp (190) and trip (573, with its prop near the player) made at once, each save (301) ended at once unwritten with a save present (300 gives 3), a door wherever 360 looks, A pressed each step (so YES
at every 62, and the first option of every choice menu, but the last option of a menu shown again in the same entry, by
its variable, bank and options), no Pokémon in the party (none marked for 281), no record of save section 14 in use, no badge, zone 0 with place 0, the player facing down, everyone on ground, the clock at Monday 1 January 2024, none of 702's saved counts, the field generator at 0, the clock at 12 o'clock, no money, no Day Care egg waiting, no Unown form seen, empty PC boxes, no Mystery Gift waiting, no Great Marsh visit (its balls, steps and record 0), bit 0 of save section 10 + 0x74D clear, an empty bag with room for anything and every item in pocket 0 and no one present (101 removes no one), the looks a boy of trainer id 0 is offered, 608's points and the trades' records as the ROM gives them, each party screen left with no member and each trade made and over at once, save section 12 as a new game's (an empty store and a count of 0), each gym turn (714) shown at once, save section 23 + 0xBDB at 0 (484), section 23's u16 at + 0 and + 0x95C at 0 (480), of the 4,079 entries of the ROM's command
files 3,431 end,
119 stop at a command with no meaning yet (69 different commands), 478 at another error, most of them (394) at a
230 whose trainer has no line of that kind (the pass starts the trainers' shared routine with every trainer's number;
trainers without such a line have scripts of their own, `guess`), the rest at a 187, 208, 214 or 408 naming a party slot past an
empty party, a 441 or 641 with no party given, people not present, a 233 whose number names a trainer past the archive (event
number 3927), a 368 with no water level, a 527 or 528 with no tram, a 374 with no walkways or a 604 with no lift (each entry runs alone, without the zone's 367, 526, 373 or 603), a 603 in zone 0, a 387 of item 0 (no berry chosen) and a missing signboard, and 51 still run (A at every choice menu, the lifts' rides after 285, 525's effect 4, 43's messages between sounds, 388's pose, a 572's or 671's wait past the pass's 64 frames, or file 213's entries
12-15, not looked at). With `PT_SCRIPT_STOPS` naming a file, the pass writes each entry's outcome there, a line each. The commands that stop the most entries:

| Command | Entries stopped |
|---|---|
| 477 | 11 |
| 567 | 11 |
| 404 | 5 |

Most of the entries 101 held stopped at 674, 828, 679, 210 and 461 in turn, and now end. So do the 284 entries 566
and then 34 held. The 29 that stopped at 813, and then the 27 of
them that stopped at 824, stopped at movement actions 22 and 23 and then
391, movement action 70, 814 and 825; they now end. The 22 that stopped at 390 now stop at later commands, and the 19 that stopped at 702 stop at 438. The 20 that stopped at 645 now end. Of the 28 that stopped at 438, 9 now end and the others stop at later commands. Of the 19 that stopped at 100, 6 now end, and of the 18 that stopped at 190, 14. Those that stopped at 505 and 392 now stop at later commands, mostly 45 and 393. The 18 that stopped at 411 now end, and the 17 that stopped at 81 stop at 87. Of those that stopped at 393, 45 and 439, most now end; one more reaches movement action 71. Of those that stopped at 281 and 354, 22 now end and the others stop at later commands; the 14 that stopped at 394 now end. Of the 21 that stopped at 87, 7 now end and most of the others stop at 84; those now stop at 82. The 11 that stopped at 302 and the 11 at 754 now end. The 12 that stopped at 787 now stop at later commands, mostly 826. Of the 16 that stopped at 82, 14 now end. The 24 that stopped at 826 now stop at later commands, mostly 300, or still run. The 12 that stopped at 300 now go on: one more entry ends, and 727 and 485 now stop 11 and 9. Of the 17 that stopped at 557, 12 now end. The 18 that stopped at 360 and then at 363 now go on: 7 more end. The one that stopped at 643 (the bedroom's) and the one at 346 now end. Of the 5 that stopped at movement action 71, Twinleaf's two among them, 4 end and 1 stops at action 41. The 9 that stopped at 109 now stop there for want of a person. The one that stopped at a 94 on 0xF2 (the lake's) now ends. The 4 of the Eterna Gym's file 73 that stopped at 713 and 714 now end, and 17 that stopped at 208, 215 and 448. With 102, 103, 817 and 818, 4 more end, and with 485 another 4. The Cycle Shop's entry 0, which stopped at 332, now ends, and the 5 that stopped at 113, and the T.G. Eterna Bldg's that stopped at 717. Of the 4 that stopped at 659 and 638, 3 now end and Hearthome's ends after 646, 647 and 648. The 5 of the Contest Hall that stopped at 303 now end, and the 6 that stopped at 572 now wait past the pass's end. The ones that stopped at 367 and 372 now end. The 3 that stopped at 671 now wait past the pass's end, the Pastoria Gym's 3 that stopped at 368 stop for want of the level the zone's 367 sets, and the one that stopped at 117 stops at 678. The Day Care's that stopped at 447 now ends. The 18 that stopped at 603 and 604 still stop there, 603 in the pass's zone 0, which has no lift, and 604 with no lift set up. Of the 7 that stopped at 669, 6 now end and one still runs at the pass's end. The 7 that stopped at 358 now end. Of the 8 that stopped at 373 and 374, 3 now end and 5 stop at 374 with no walkways. Of the 4 that stopped at 808, 3 now end and 1 stops at 693. Of the 8 that stopped at 785 and 786, 7 now end. The 4 that stopped at 610, the 5 at 811 and the 4 at 50 now end; of the 4 that stopped at 69, 2 now stop at 821, 1 at 757 and 1 still runs at the pass's end. Of the 11 that stopped at 726, 10 now end and 1 stops at 336; of the 5 at 695, 1 now ends, 1 stops at a 408 with an empty party and 3 at later commands. The 6 that stopped at 504 now stop at later commands, 4 of them at 708. The 2 that stopped at 821 now stop at 112, and the one at 757 at 783. The 11 that stopped at 527 now stop there for want of the tram that their zone's 526 sets up: 527 works, but the pass runs each entry alone, without its zone's level script, so these 11 do not count as ending. The 6 that stopped at 573 now end, the 6 at 437 and the 5 at 644. The 5 of file 500 that stopped at 712 then still ran at the pass's end, as their menu
came back after each record; since the pass takes the last option of a menu shown again, they end, and 6 more that
ran with menus (files 92, 209, 344, 375, 423 and 440) end too; file 479's entry 1 now stops at 596. The 4 that stopped at 778 now end, the 4 at 595, the 4 at 728, the 3 at 624, the 3 at 473, the 3 at 621, the 3 at 805, the 1 at 596, the 2 at 693, the 2 at 627, the 2 at 658 1 of the 2 at 791 the 1 at 540, 1 of the 3 at 74, the 2 at 651, the 1 at 614 and the 4 at 169, 170, 800 and 738, and the 2 at 574.

`script_test` prints the full list.

## Screens

The screen commands each open a screen and hold the script until it is left. The engine sets `ScriptState::screen`,
counts the frames since in `ScriptState::screenFrames` for whoever draws it, and waits (`Until::Screen`) until whoever
runs the screen clears it, or the runner does for 800. Play draws 800's swirl until the runner ends it, and runs
none of the others, clearing each in the frame it opens, none drawn (O153). Each command's paragraph below has the evidence.

| Command | `Screen` | The screen, and how it is left | Record |
|---|---|---|---|
| 169 | `BallCapsules` | The Ball Capsule editor; B | `script_screens.py` |
| 170 | `TownMapView` | The Town Map to look at; B | `script_screens.py` |
| 800 | `Overlay121` | Not named, a swirl that play draws; it ends by itself after 266 frames, which the runner counts | `script_screens.py` |
| 738 | `CardPick` | Three cards to pick from; not with A or B | `script_screens.py` |
| 782 | `Phrase` | A phrase of words; CONFIRM writes 1 to its variable, a quit leaves 0 | `script_phrase_screen.py` |
| 278 | `ContestRecord` | The player's link contest record; A or B | `script_key_screens.py` |
| 634 | `Unnamed634` | Not named; A or B | `script_key_screens.py` |
| 517 | `Geonet` | Geonet: text, then a menu; B | `script_geonet.py` |
| 165 | `PhraseInterview` | Questions answered with phrases; B when the player changes their mind | `script_phrase_interview.py` |
| 428 | `Hatch` | The party's first egg whose counter is 0 hatches; the nickname question | `script_hatch.py` |
| 299 | `Autograph` | An autograph drawn by touch; YES after DONE saves it | `script_autograph.py` |

## Link-only and out of scope

These commands need another DS or the Nintendo Wi-Fi Connection, which this port does not make. The engine refuses
them, and `tools/re/rank_refused.py` reads this table and leaves them out of its ranking. Each reason is from the
explainer's reading of the handler (`likely`); none was run.

| Command | Why |
|---|---|
| 163 | Runs the Wi-Fi task in its mode 2: the Wi-Fi menu and what it starts (file 213 entry 10, file 423) |
| 179 | Runs the same Wi-Fi task in its mode 1, a check of the player's Wi-Fi profile before the menu |
| 246 | Starts the Colosseum's link battle from a work block the link set-up leaves in script slot 0x13 (file 213 entry 2, started by no script) |
| 569 | The Colosseum reception's Battle Mode choice before a link battle (file 213 entry 1, message bank 221) |

## The queue, read statically

What the commands that block the most scripts may do, from the ROM alone: which routines each handler calls (and how
many of the 840 handlers share each one), how wide each operand is, the range of each operand over every use, and
which commands stand next to it. `tools/re/survey_script_commands.py ROM.nds` prints all of it (static, 2026-12-06).
Nothing here has been run with a change, so nothing is `confirmed`: each row needs a harness case like
`script_commands.py`'s, listed in [Harness questions](#harness-questions) question 1.

Two checks are exact, over every use, and make their rows `likely`:

- **44**: its byte is below the message count of the file's bank in every one of 4,788 uses (one more use is in a
  file no zone or range names). It shares a routine (overlay 5, 0x021DD444) with 45, 46, 47 and five others.
- **20**: its operand names an existing script numbered 2000 or more in all 573 uses. It shares a routine
  (0x0203EAB8) only with 19, beside the code that turns a script number into a file.

| Id | Operands | Static evidence | Reading |
|---|---|---|---|
| 44 | 1 byte | above | Show message *n* of the script's bank. `confirmed`: the byte, changed as the handler starts, is the third argument the text routine (overlay 5, 0x021DD444) receives (0, 2 and 3 tried), and the box drawn on the top screen is the same for the same byte and different for each. That the number indexes the bank stays `likely` (the count check above) |
| 48 | none | | Wait for A or B, as 49 does. `confirmed` by `tools/harness/script_keywait.py`: with 48 after the test-bed script's 73, nothing runs for 200 frames with no key; A or B held at frame 30 brings the next command at frame 32, as A does for 49; X, up, select and start do not end it. The explainer reads the wait as testing bits 0 and 1 of the newly pressed keys (`likely`) |
| 49 | none | Calls only the wait helper; follows 44 in 1,801 of 1,983 uses; 52 comes next | Wait for A or B. `confirmed`: in the test-bed script 49 starts once her message is all out, nothing more runs over 300 frames with no press, and one press runs 52, 97 and the end; B ends it as soon as A (`tools/harness/script_keywait.py`). (44 itself waits through the message's pages: with no press it never finishes, and each page takes one press) |
| 50 | none | | Wait for A, B or a direction. `confirmed` by `tools/harness/script_keywait_any.py`: with 50 after the test-bed script's 73, nothing runs for 200 frames with no key; A, B, up, down, left or right held at frame 30 brings the next command at frame 32, as A does for 48; X, Y, L, R, select and start do not end it within 200 frames. The engine waits as for 48 and lets a direction end it too (`Until::PressOrWay`) |
| 52 | none | Follows 49 or 44 in 2,469 of 3,001 uses; 97 follows in 2,014. Calls two window routines | Close the message box. `confirmed`: with 52 replaced by an end in the script's copy in RAM, the box stays on the top screen after the script; with 97 replaced instead, it is gone |
| 97 | none | Follows 52 in 2,014 of 2,622; the script ends next in 2,587. Calls one routine (0x02062C78) nothing else calls | Clear bit 0x40 (the bit 96 sets) on the records. `confirmed`: with 97 replaced by an end, the player's and the test-bed person's records keep the bit after the script; with 52 replaced instead (so 97 does not run either) they keep it too, and as found both are clear. It does not touch the box |
| 96 | none | Follows 73 in 1,494 of 1,733 uses; 104 next in 1,193. Waits | Set bit 0x40 in the flag word of the records, the player's and the test-bed person's at least. `confirmed` by the 49-97 case: both are clear before talking and set from 96 until 97. What the bit does is open: the player walks with it set, by hand with no script and after a script that skipped 97; the player is kept still while a script runs by something else (the explainer points at the pad being read only while no script runs: `likely`, not yet run). Whether it stops people who walk about is not yet run |
| 104 | none | Follows 96 in 1,193 of 1,293. Calls 0x0205EA78, shared with 191-193 and 445 | The person whose script runs turns to face the player. `confirmed`: talked to from below, from her left and from her right, the test-bed person's facing word becomes 1, 2 and 3 (down, left, right), from 1 as placed |
| 105 | variable, variable | Both always temporaries or saved variables (0x8004/0x8005 in 122 of 144); 17 follows in 119. Calls two routines next to 104's, used by nothing else | Put the player's tile x and z in the two variables (guess) |
| 75 | value | Numbers 1493-1634, the range of 73's sounds (73: 1480-1634). Waits; does not call 73's sound routine | Wait until the sound of that number is over. `confirmed` by writing 75 into the test-bed script after its 73 (1500): `75 1500` holds the script until frame 16, against frame 4 for `75 1539` or after 73 played 0; a variable holding 1500 waits as 1500 does. It waits on the sound's player, not the sound: `confirmed`, see Commands 75, 78 and 79 |
| 76 | value, value | First: numbers 25-493 (the species numbers' range) or a variable; second 0 in 97 of 98 uses. 75 comes before it in 55, 44 after it in 84 | Play a species' cry. `confirmed`: written into the test-bed script, 76 gives the cry routine (0x02005844) the species, looked up from a variable too, and 0 as its second argument, with the second operand 0 or 7. That the routine plays the cry is `likely` |
| 54 | 1 byte, 1 byte, 2, variable | Third always 0, fourth always 0x800C, in 150 uses; always followed by 56, then 57 | Open a menu whose choice goes to 0x800C (guess) |
| 55 | 1 byte, 2 | Shares routines with 54; always followed by 56 | Another way to open the same kind of menu (guess) |
| 56 | 1 byte | After 54 or 55 in 176 of 179 uses; 57 next | Add to or show that menu (guess) |
| 188 | 2, 2, 2, 2 | First always 6; always followed by 189, which only waits. Calls a routine only it calls | Start a screen fade; 189 waits for it to end (guess) |
| 645 | variable, variable | The same two saved variables (0x410B, 0x410C) in all 20 uses; 38 before it in 14 | Unknown |
| 568 | value, variable | Numbers 2-19; result in 0x4000 in 21 of 22 uses; 17 always follows | Read something numbered into a variable to compare (guess) |
| 394 | 2, 2, 2 | Numbers only: 0-6, 1-783, 1-840; often in runs of 394s | Moves a warp (Command 394, `confirmed`) |

**Commands 205, 206 and 333** (`confirmed` by `script_commands.py`, in the test-bed script, which runs 333 0x800C, compares
0x800C with 0 and with 1, then 205 0, 206 1 and a message):

| Id | Operands | Does |
|---|---|---|
| 333 | variable | Put the player's gender, the profile byte at RAM 0x0227E230 in that state, into the variable: with the byte at 0 she compares 0 and shows message 0; flipped to 1, she compares 1 and shows message 1 |
| 205 | 1 byte | Put the player's name (the profile's start, 0x0227E218) into message buffer *n*: with 205 on buffer 0 as found, changing a character of the name changes the drawn box; with 205 moved to buffer 3, the name no longer changes it |
| 206 | 1 byte | Put the save's other name, the rival's (block 0 + 0x27E8, RAM 0x02280998 in that state), into message buffer *n*: with 206 on buffer 1 as found, changing a character of that name changes the drawn box; with 206 moved to buffer 3, it no longer does |

**Command 220** (`confirmed` by `tools/harness/script_rivalstarter.py`, from the test-bed script: 0x4030 set, then `220
2` and a cry after its 73; the explainer named the routine that picks the species). One byte, a buffer. It puts the
name of the rival's starter into the buffer, the species after the player's in the round 387, 390, 393: with 0x4030 at
387 the buffer gets entry 390 of message bank 412 (the species' names, entry n for species n), at 390 entry 393, at
393 or any other value entry 387. It goes on in the same frame. The engine sets the buffer to `Text::SpeciesName`
with the species as its value, and play shows the name.

**Command 207** (`confirmed` by `tools/harness/script_othername.py`, from the test-bed script: the gender byte set and
`207 2` written after its 73; the explainer named the routines). One byte, a buffer. It puts the other character's
name, from message bank 553, into the buffer: entry 1 for a boy (gender byte 0) and entry 0 for a girl (1), the
string the game puts in buffer 2 being that entry's codes. It goes on in the same frame. The engine sets the buffer to
`Text::OtherName` with the entry as its value, and play shows the name. The scripts name buffers 0-4.

**Command 228** (`confirmed` by `script_commands.py`: 228 0x8004 and then 76 0x8004 written after the test-bed script's 73,
so that the cry routine shows what 228 left): its one operand is a variable, which gets the number the event was
started with, less 2999 below 5000 and less 4999 from 5000 on, in 16 bits. Her event is number 1 and the cry routine
gets 62538 (1 − 2999). The number is the u16 at +0x0A of the event's environment (0x022A64E0 in that state, found
holding 1 there, with 1 at +0x09 beside it); set to 3005, 4999, 5000 and 6000 as 228 starts, the result is 6, 2000,
1 and 1001. (Where to look came from the explainer, [README.md](README.md).) The 928 scripts that reach 228 are the
trainers': trdata.narc has 928 trainers, and 233 reads the trainer by this number.

**Command 233** (`confirmed` by `script_commands.py`: 233 0x8004 and then 76 0x8004 after the test-bed script's 73, the event's
number set as 233 starts): its one operand is a variable, which gets 1 if the trainer the event's number names,
counted as 228 counts it, has a non-zero word at +0x10 of its 20-byte record in `poketool/trainer/trdata.narc`, and 0
if it is zero. The case reads the records from the ROM and picks two trainers of each kind: numbers 3014 and 3054
give 1, 3000 and 3001 give 0, and through the other base 5014 gives 1 and 5000 gives 0. 900 trainers have 0 there and
28 have 2; the word reads as single or double battle (`guess`; the explainer says the battle setup ORs it into the
battle type, `likely`, not run).
A number past the archive gives what the game's loader leaves (1 in the runs), which the runner refuses. (The
explainer said where it reads, [README.md](README.md).)

**Command 234** (`confirmed` by `script_commands.py`: 234 written after the test-bed script's 73, the music routine at
0x02004950 watched): its one operand is a trainer number, looked up (a value or a variable). The music routine gets the
music the table at 0x020EC3E0 pairs with the trainer's class (byte +0x01 of its trdata record): 79 pairs of u16 class
and u16 music. Trainers 1, 5, 14 and 300 (classes 2, 4, 7 and 52) give 1100, 1100, 1104 and 1102 as the table says;
with class 7's music changed in the table to 1111, trainer 14 gives 1111; with that pair's class changed so that no pair
matches, it gives 1101. The script goes on at once. It does not start a battle (the explainer, who names 229, 239 and
672 for that, `likely`).

**Command 238** (`confirmed` by `script_commands.py`: 238 0x8004 and then 76 0x8004 after the test-bed script's 73): its one
operand is a variable, which gets 1 if the routine at 0x02054A10 returns 2 or more, else 0. In the house the player has
no Pokémon (block 0 +0x9C is 0) and it gives 0; with the routine replaced by one that returns 0, 1, 2, 3 or 6 it gives
0, 0, 1, 1, 1. That the routine counts the party's Pokémon that are neither eggs nor fainted is the explainer's
reading (`likely`, not run). Scripts use it before a double battle.

**Commands 229, 672 and 239** start a trainer battle (`confirmed` by `script_commands.py`: each written after the
test-bed script's 73, the trainer loader 0x02079170 watched; its first argument is the battle's parameter block). 229 takes
enemy 1 and enemy 2, each looked up; 672 takes the partner, enemy 1 and enemy 2; 239 takes nothing and names trainer
1. The block gets enemy 1 at +0x1C, the partner at +0x20 and enemy 2 at +0x24, and a type word at +0x00:

| Written | +0x00 | +0x1C | +0x20 | +0x24 |
|---|---|---|---|---|
| 229 5 0 | 1 | 5 | 0 | 0 |
| 229 5 5 | 3 | 5 | 0 | 5 |
| 229 5 14 | 0x13 | 5 | 0 | 14 |
| 40 0x8004 14; 229 0x8004 0 | 1 | 14 | 0 | 0 |
| 672 9 5 14 | 0x4B | 5 | 9 | 14 |
| 239 | 1 | 1 | 0 | 0 |

The script waits: a cry written after 229 is not heard in 400 frames (the house's player has no Pokémon, so the
battle is not played out). When the script goes on after a battle, and what the battle writes, are not measured
(O42). 229 takes its partner from the game's travelling partner (the explainer, `likely`, not run with one). After
loading, the explainer says the trainers' battle kind word (+0x10) is ORed into the type (`likely`).

**Command 51** (`confirmed` by `script_commands.py`): no operands. It opens the message window and the script goes
on in the same step (a cry written after it is heard). The event environment's byte +0x08 goes from 0 to 1, and the
word at +0x14 gets a window record. Her own 44 also leaves +0x08 at 1 (0 as it starts, 1 while she waits for A), and
52 after 51 puts it back to 0. The window's place and frame (layer 3, 2, 19, 27 × 4 tiles; the frame from the
options) are the explainer's reading (`likely`, not run).

**Commands 231 and 232** (`confirmed` by `script_commands.py`: each then 76 on its three variables, after the
test-bed script's 73, with the event's number set as they start): three variables each, set to the message kinds 230 shows
for the event's trainer (counted as 228 counts it):

| | Single trainer (+0x10 zero) | Double, number below 5000 | Double, 5000 on |
|---|---|---|---|
| 231 | 0, 2, 0 | 3, 5, 6 | 7, 9, 10 |
| 232 | 17, 0, 0 | 18, 0, 6 | 19, 0, 10 |

(Trainers 1 and 15 tried, through both bases.)

**Command 230** (`confirmed` by `script_commands.py`: 51 and 230 after the test-bed script's 73, the routine at 0x020792F8
watched; its third argument is the string it fills): operands trainer and kind, each looked up. The string gets entry
*n* of pl_msg bank 0x269, where *n* is found in `poketool/trmsg/trtbl.narc`, a table of (u16 trainer, u16 kind)
pairs: `trtblofs.narc` holds a u16 per trainer, the byte offset of the trainer's first pair, and the pairs that follow
for the same trainer are searched for the kind; *n* is the matching pair's index. For trainers 1, 14 and 300 and kinds
0 and 2 (one through variables) the string is that entry: 12, 14, 60, 62 and 774. The script then waits while the line
prints. A trainer with no pair of that kind gets an empty string, and the script goes on 123 frames after the 230
(37 characters: 144), which is not explained (O45). 836 of the 928 trainers have pairs; 516 have kind 0 (the most
common kinds are 1, 0, 2 and 17).

**Signboards: commands 54-57** (`confirmed` by `script_commands.py`, and 55 by `script_board55.py`: 54, 55, 56 with requests and 57 written after
the test-bed script's 73, then a cry; the routine at 0x021E1B40, which 56 calls, is given the board, whose bytes +0x10-0x13 are
read each frame):

| Id | Operands | Does |
|---|---|---|
| 54 | u8 message, u8 style, u16 picture, u16 (a variable in every use; read, effect not seen) | Builds the board: +0x13 gets bit 7 and +0x12 the style (0, 1, 2 tried). Then waits while the message prints: 56 runs 1, 8 or 12 frames later for her messages 11, 3 and 0 |
| 55 | u8 style, u16 picture (as it stands, not looked up) | Builds the board with no message and posts request 1: by the end of its frame +0x10 holds the picture, +0x12 the style and +0x13 0x80, the request served in the same frame. Goes on at once; a 57 after it lets the script on one frame later. Styles 0, 2 and 3 tried; the ROM's 55s all use 3. That style 0-1 gives a narrow window and others a wide one, drawn on layer 3 from archive file 0x2A3, is the explainer's reading (`likely`) |
| 56 | u8 request | Posts the request in +0x13's low bits. 3 (open) and 2 (close) are served 6 frames after they are posted: the bits go back to 0. 4 (remove) is served at once and +0x13 becomes 0 |
| 57 | none | Waits until the request is served. Marked served as 57 starts, the script goes on in the same frame; kept posted, it does not go on in 80 frames. After a serve the script goes on 4 frames later |

The ROM uses the styles 0-2 with 54, 3 with 55, and the requests 2-4. What the picture shows (0, the explainer says, is the person's
own) and how the board looks are not read here. 60 is not run.

**Commands 58 and 59** (`confirmed` by `script_commands.py`: a sign built and opened with 54, 56 3 and 57, then 59 or
58 writing a saved variable, then a cry, after the test-bed script's 73; a key held for 2 frames during the wait):

| Id | Operands | Does |
|---|---|---|
| 59 | u16 variable | Waits until the player leaves the sign. A or B give 0. A direction turns the player that way (facing 0 up, 1 down, 2 left, 3 right) and gives 0; down and left together turn down. X gives 1 and leaves the facing as it was. With no key, the script is still waiting 300 frames later |
| 58 | u8 message, u16 variable | Shows the message on the board and waits: 2 once the page is out, or before that a direction (0, with the turn) or X (1). A and B do not end it; they only drive the text. Her message 11 gives 2 four frames after 58 starts; her message 3 stops for a press of its own, and gives 2 only after A is pressed at it |

In each case the cry comes 2 frames after the key goes down, and the board's bytes +0x10-0x13 are as they were when
the wait started: the board stays open, and a later 56 closes it. Which direction wins over which beyond down over left,
and that the key word read is the keys newly pressed this frame (at 0x021BF67C +0x48), are the explainer's reading
(`likely`: up, down, left, right in that order). The engine's runner ends the wait in the step whose input has the key.
The explainer reads 60 (no operands, goes on) as asking the field menu to open once the script ends, which the scripts
run after an answer of 1 (`guess`; O49).

**Choice menus: commands 64-67** (`confirmed` by `tools/harness/script_menu.py`, from the test-bed script: 64 or 65,
two 66s, 67 and a cry of the answer's variable, with keys held 2 frames at chosen frames after 67; the explainer named
the routines and the layout).

| Id | Operands | Does |
|---|---|---|
| 64 | u8 x, u8 y, u8 cursor, u8 cancel, u16 variable | Sets up a menu and writes 0xEEEE to the variable; goes on at once. The options' texts are entries of bank 361 (the explainer's reading, `likely`) |
| 65 | as 64 | The same, with the texts from the script's own bank (`likely`); the same answers |
| 69 | as 64 | As 65 (`confirmed` by `script_menu.py`: down and A give the second option's value, B with cancel 1 gives 0xFFFE, the script going on 5 frames after A as with 65). The explainer read it as handing the same operands to the same set-up routine as 65 (`likely`) |
| 66 | u8 entry, u8 value | Adds an option; goes on at once |
| 669 | value entry, value value | As 66, with each a value kept whole (see below) |
| 67 | none | Shows the menu and waits for the answer |

Keys count from 5 frames after 67 (A held at 67 + 0 to 4 does nothing). A writes the value of the option under the
cursor; down moves the cursor to the next option, and with two options a second down stays; B writes 0xFFFE with
cancel 1 and does nothing with cancel 0. The script goes on 4 or 5 frames after the press: 4 from a press on an even
frame after 67 and 5 from an odd one with 64; with 65 one frame later in the cases run. That one key counts a frame
in the order A, B, up, down, and that x and y place the window are the explainer's reading (`likely`). Up and down
wrap with 4 and with 5 options (`confirmed` by `tools/harness/script_listmenu.py`: up on the first gives the last,
and five downs go round), and not with 2. The engine goes on 4 steps after a press on an even frame after 67, 5 after
an odd one, and one more for a menu set up by 65 or 69 (`Menu::own`; 6 after an odd frame with 65 is not run, `likely`).
Play draws the menu ([field-menus.md](../design/field-menus.md#script-menus), Script menus).

669 (`confirmed` by `tools/harness/script_menu_values.py`, from the test-bed script: two 40s, 64, two 669s, 67 and
a cry of the answer): the option routine (0x021DC1A4) gets 669's entry and value as they are, and A gives the value.
With 0x8005 = 279 and 0x8006 = 0x123, `669 0x8005 0x8006` gives the routine entry 279 and value 0x123, and A gives
0x123, so neither is cut to a byte; the ROM's 669s name entries up to 279. The cry comes as many frames after A as with
two 66s in the same script. The explainer read 669 as 66 with values (`likely`).

**List menus: commands 68, 70 and 71** (`confirmed` by `tools/harness/script_listmenu.py`, run as
`script_menu.py` runs 64-67: 68, two to five 70s, 71 and a cry of the answer's variable; the explainer named the
routines and the layout). Jubilife City's script runs one (file 2, entry 5).

| Id | Operands | Does |
|---|---|---|
| 68 | u8 x, u8 y, u8 cursor, u8 cancel, u16 variable | As 64: writes 0xEEEE to the variable and goes on. The texts are entries of bank 361 (`likely`) |
| 70 | value entry, value help, value value | Adds an option; the low byte of each counts (a value of 0x155 gives 0x55, a variable works). Help 0xFF means none; the ROM's 70s all give 0xFF. Goes on at once |
| 71 | none | Shows the list and waits for the answer |

The answers and frames are those of 67: A gives the option's value, the script going on 4 frames after a press on an
even frame after 71 and 5 after an odd one; keys count from 71 + 5; B gives 0xFFFE with cancel 1 and does nothing with
cancel 0. Unlike 67's menu the list does not wrap: with 4 or 5 options up on the first stays and downs stop at the
last. 64, 65 or 69 in 68's place sets up the same list (`confirmed` by `script_listmenu.py`: with 70s and 71 after
each, A, down and A, and B give the same answers and up on the first of 4 stays, the script going on 4 frames after A at
71 + 20 with 64 and 5 with 65 and 69), so what makes a list is 70 and 71, not the set-up. The ROM's 69s are followed by
70s. By the explainer's reading (`likely`, not run) the list is a scrolling one of 8 rows, its window as wide as the
widest text plus 12 pixels, a help text shows for the option under the cursor, B with cancel 0 makes no sound, and a
value of 0xFA makes a row that cannot be picked; no script in the ROM gives 0xFA. The engine keeps the list in
`ScriptState::menu` with `list` set, which any 70 sets, and `MenuOption::help`, with 67's timing, the one frame more
with 65 and 69 included. Play draws it, 8 rows scrolling ([field-menus.md](../design/field-menus.md#script-menus); O64
for a first cursor past the 8 rows).

**Command 62** (`confirmed` by `script_commands.py`: 62 writing a saved variable, then a cry, after the test-bed script's 73,
with keys held for 2 frames, 12 frames apart): one operand, a variable. Shows the YES/NO menu, its cursor on YES, and
waits for the answer: A gives 0 on YES and 1 on NO, B gives 1. Down moves the cursor to NO and up back to YES; a second
down leaves it on NO, and up on YES leaves it on YES. Left, right and X do nothing; with no key, or only a cursor
move, the script is still waiting 300 frames later. The cry comes 3 frames after the answering key goes down, one
frame later than after 59. The entries are pl_msg bank 361's entries 41 and 42, the window is at tile (25, 13), 6 × 4
tiles, and A, B and a move play sound 1500 (`likely`, the explainer's reading; not drawn or played here, O50). The
message window stays open; a later 52 closes it.

**Command 105** (`confirmed` by `script_commands.py`: 105 writing two saved variables after the test-bed script's 73): two
operands, variables. The first gets the player's tile x and the second their tile z, from the player's record at +0x64
and +0x6C; those written as 105 starts (7 and 9, 300 and 2) are what the variables get. In the house state they equal
+0x58 and +0x60 (4 and 7), the words the movement runs compare with the field's tile. The script goes on.

**Command 53** (`confirmed` by `script_commands.py`: 44 with her message 11, then 53 or 52, then a cry, after the
test-bed script's 73): no operands. Like 52 it closes the message window (the environment's +0x08 goes from 1 to 0, and its
pointer at +0x14 to 0) and the script goes on, but it leaves the box's picture: the 192 non-blank tilemap entries of
background 3, rows 17-23, are still there at the cry and 400 frames later, where after 52 there are none. The
explainer reads 53 as freeing the window without clearing its tiles (`likely`); a script uses it before a fade or
another screen.

**A Pokémon Center's commands: 203, 204, 334, 347, 410, 513, 571** (`confirmed` by `script_center.py`, from
`whiteout-center.dst`: the player has just woken in a Pokémon Center, zone 420, after a lost battle, with one Pokémon at
0 HP; A pressed every 20 frames, the nurse's script, common script 2021, runs to its heal at frame 543):

| Id | Operands | Does |
|---|---|---|
| 203 | u16 mask (a value) | Gathers changes to the player's look; the script goes on 2 frames later (204 at frame 97 after 203 at 95) |
| 204 | none | Makes them: after 203 0x100 and 204 the player's record +0x10 is 200 (the pose of handing the Pokémon over); with the mask 0 or 1 in its place it stays 0. Later in the script 203 0x0001 and 204 bring the usual look back. That the mask's bits each name a change (8 the pose, 0 the usual look) is the explainer's reading (`likely`) |
| 513 | variable | Writes the zone: 420 here; 421 written to the live zone word (0x0227F430) as 513 starts gives 421 |
| 410 | variable | Writes how many Pokémon of the party are not eggs, fainted ones counted: 1 here, 2 with member 0 copied to slot 1 and the count set to 2. That eggs are left out is the explainer's reading (`likely`; no egg tried) |
| 347 | badge (value or variable), variable | Writes 1 if the badge byte (block 0 +0x82, 0x0227E232) has that badge's bit: badges 0 and 1 against bytes 0, 1 and 2 give 0, 1, 0, 1; badge 7 against 0x80 gives 1. A badge of 8 or more stops the game at an assertion (the explainer's reading, `likely`; not run) |
| 571 | balls (value or variable) | Plays the healing machine with that many balls and waits: the next command (a 94) starts 180 + 34 × balls frames after it (214, 248 and 384 frames for 1, 2 and 6). Sound 1166 starts 38 frames in (seen in one run, not checked). Without the machine's model on the map the game stops at an assertion (the explainer's reading, `likely`) |
| 334 | none | Heals the party and goes on: HP to max (0 to 23), every move's PP to full (33 to 35), status to 0 (8, poison, and 0x40 written first), for every member (a second at 5 HP healed too) |

**Commands 209 and 828** (`confirmed` by `tools/harness/script_names.py`, from the test-bed script: `209 n item` or
`828 n item` and a cry, the game's message routines watched; the explainer named them). The operands are a buffer
number n (a byte, never a variable) and an item (a value; a variable works in its place). 209 reads entry `item` of
message bank 392, the items' names, and 828 entry `item` of bank 393, the names after "a" or "an", into buffer n, for a
later message to show; both go on in the same frame. That bank 393's entries hold the name between two colour
commands is the explainer's reading (`likely`): the engine draws only their letters (O35).

**Command 461** (`confirmed` by `tools/harness/script_journal.py`, from the test-bed script: a chain of 461s and a cry;
the explainer named the routine, 0x0202B758, and the list). Five values; only the first two count, a kind k and a
parameter p. It adds a word to a list of four at an object's +4 (the field system's +0x9C; the explainer reads it as
the journal's day, a `guess`): kinds 16, 17 and 36-40 add k, kinds 18, 19 and 21-26 add k | p << 16, and other kinds
(20 and 30 run) add nothing. The word goes into the first empty word (low 6 bits 0), or, with all four taken, words
1-3 move down and it goes last; a word equal to the last one taken is not added again. The last three operands change
nothing. The command after a 461 starts at the next even frame (1 frame after a 461 on an odd frame, 2 on an even one):
the game's next pass, as after any command that stops (`~/pt-explainer/out/cmd-461-timing.txt`, `likely`).
In the house state the object is null and 0x0202B758 writes nothing; the run points it at spare memory. **Command 460**
(no operands, goes on in the same pass) sets flag 0x963 and gives 461 its object: run before two 461s in the house, the
flag is set at the cry and both 461s pass the same non-null object, into which they write 0x10 and 0x50013 as above
(`confirmed`, the same script's second part; without 460 both pass null). The explainer reads the object as today's
page of the journal in save section 0x12, set at each field start from flag 0x963 and moved to a new page when the
date changes (`likely`; the page and the date are not run). The engine writes the list only while flag 0x963 is set.

**Command 566** (`confirmed` by `tools/harness/script_story.py`, from the test-bed script: `566 v` and a cry, with
save section 27 changed before 73 starts; the explainer named the routine and the section's layout). Its operand is a
value v. Group 2 of save section 27, from +0x0C, holds four entries of 0x30 bytes: +0 a kind, +1 a count, +4 the date
(weekday, day, month, year - 2000), +8 a halfword value and +10 a halfword place. Into an empty group, 566 writes
entry 0: kind 6, count 0, the date, v and the place (1 in the house's zone, 412). With an entry of kind 6 already there,
a second 566 changes nothing while its count is under 3; with the count set to 3 the entry is written again, count 0
and the new v. With kind 5 in entry 0, entry 1 is written. The script goes on in the same frame. The date is the game
clock's (the explainer's reading, `likely`); the place is the low byte of the zone header's halfword at +0x12 (the
explainer's reading, `likely`: 1 in zone 412 fits it). What 566 does with all four entries taken was not run (O59).

**Command 555** (`confirmed` by `tools/harness/script_dex_genders.py`, as 556). No operands. It sets the byte at
section 7 + 0x319 (block 0 + 0x1641) to 1, the Pokédex's other languages' entries ([pokedex.md](pokedex.md), The
save), changes no other byte, and goes on in the same frame; a second 555 leaves the same. Its one use is file 1122
entry 1. The engine sets `ScriptState::dexLanguages`, which play loads from the save and writes back.

**Command 780** (`confirmed` by `tools/harness/script_story.py`, as 566; the explainer named the routine and the
writer). No operands. It writes a record of kind 0x19 into group 2 as 566 writes its kind 6: count 0, the date, value
1 and place 0. Into an empty group it took entry 0; a second 780 changed nothing; an entry of kind 0x19 counted 3 was
written again; past kind 5 it took entry 1. It goes on in its own frame. Run on its own against the whole section,
it changed only that entry (the bytes after +0x0C of the entry hold what the routine had on its stack, as with 566)
and the section's last halfword (`likely` its check). Its one use is file 1104 entry 7.

**Command 696** (`confirmed` by `tools/harness/script_member_record.py`, from the test-bed script: a Pokémon given by
150 at slot 0, then `696 0x8005` with 0x8005 at 0 and a cry; the explainer named the routine and the fields). Its
operand is a value, a party slot. It writes a record of kind 10 into group 2 as 566 writes its kind 6 (the same
writer): count 0, the date, at +8 the member's species, then a byte each for its gender (0 male, 1 female, 2 none:
seen for species 175, 396 and 81 with one personality), its language (2) and its game (12), and from +0xE its name with
its 0xFFFF. The byte at +0xD and the words after the name's 0xFFFF hold what the game's stack held, not a field of the
member (the same bytes for each species). A second 696 changes nothing, as for 566. The script goes on in the same
frame. The engine keeps the record in `ScriptState::group2` (`Record`'s gender, language, version and name), from
`Input::memberNote`, which play answers from the party; 696 fails without it, without the date or for a slot past the
party.

**Command 445** (`confirmed` by `tools/harness/script_facing.py`, from the test-bed script: `445 0x8004` and a cry of
0x8004, with the player's facing word changed before 73 starts; the explainer named the routine and the word). Its
operand is a variable, which gets the low halfword of the player's facing word (person record + 0x28): 0 as found,
facing her (up), and 1, 2 or 3 as the word is set; 0x10002 gives 2. The script goes on in the same frame. 0 up, 1 down,
2 left, 3 right is the field's facing ([field-movement.md](field-movement.md)).

**Command 328** (`confirmed` by `tools/harness/script_shop.py`, from the test-bed script: `328 list` and a cry,
with the shop routine in overlay 7 (0x0224CDA4) hooked; the explainer named the routine and the table). Its operand is
a value (a variable works in its place), a shop list 0-19. The ARM9 holds at 0x02100B1C twenty words, each pointing to
a list of u16 item numbers ended by 0xFFFF (2 to 12 items in this ROM). 328 calls the routine in its own frame with r2
the word for its list and r3 0 (the bag's kind, the explainer says), and the script waits while the shop is open: with
no key the next command does not run in 300 frames; with B pressed every 20 frames from frame 60 the shop closes and
the script goes on (at frame 141 for lists 8 and 2). The shop buys and sells on the bag and the money itself; the
script reads nothing back. That lists 8-13 and 19 are flagged as plain marts is the explainer's reading (`likely`,
not seen). The engine sets `ScriptState::shop` to the list and waits (`Until::Shop`) until whoever runs the shop clears
it; in play the mart's screen does it ([shop-screen.md](../design/shop-screen.md)).

**Commands 329 and 330** (`confirmed` by `tools/harness/script_goods_shop.py`, from the test-bed script: the command
and a cry, with the shop routine hooked as for 328; the explainer named the table). Shops of goods. Each has a value,
a list of its kind; the ARM9's word table at 0x02100AF8 holds 329's 2 lists and then, from 0x02100B00, 330's 7, each
a list of u16 numbers ended by 0xFFFF (5 and 6 numbers for 329, 7 for each of 330's). Each calls 328's routine in its
own frame with r2 the list's word and r3 the shop's kind, 1 for 329 and 2 for 330, and waits while the shop is open:
with no key the next command does not run in 300 frames; with B pressed every 20 frames from frame 60 the shop closes
and the script goes on (frame 140). That 329's numbers are Underground goods (bank 626, furniture and dolls) is the
explainer's reading (`likely`); what 330 sells, and whether its 7 lists are by weekday, is a `guess`. 329 has 2 uses
and 330 has 14 (survey_script_commands.py). The engine sets `ScriptState::goodsShop` to the kind and list and waits
(`Until::GoodsShop`) until whoever runs the shop clears it; play runs the shop of goods (shop-screen.md, Shops of
goods; `tools/harness/shop_goods_buy.py`), with what it does not do yet in O125.

**Command 728** (`confirmed` by the same run of `tools/harness/script_goods_shop.py`). A byte as written, a list: it
calls the same shop routine in its frame with r3 3, a shop paid in Battle Points by the explainer's reading (`likely`),
and r2 the list's word from the table at 0x02100AF0, of 2 lists (15 and 26 numbers, ended by 0xFFFF); it waits while
the shop is open, and B closes it as for 329. The game does not check the list (by the explainer's reading 2 would
read 329's first list); the engine refuses one past 1. Its 4 uses are in files 365 and 374, with 0 and 1; the 4 entries
that stopped at 728 now end. The engine sets `ScriptState::goodsShop` to kind 3 and the list, and play runs it as it
does 329's and 330's (O125).

**Command 437** (`confirmed` by `tools/harness/script_records_screen.py`, from the test-bed script: `437 V` and a
cry; the explainer named the routines). A value V opens a screen of records, a menu asking which record to
show, and the script waits while it is open: with no key it has not gone on 600 frames later. B, or A on the
menu's last option, closes it, and the script goes on 6 frames after the press's sound (0x5DC); A on another
option opens that record, and the script still waits. V modulo 3 picks the menu: 7 options for 0 and 3 (battles, read
off the screen), 5 for 1 and 4 (Pokémon) and 4 for 2 and 5 (contests). V is a value: 0x8004 holding 2 gave the menu
of 4. 6 calls the game's error routine and still opens the menu of 7. What V divided by 3 changes is not known; by the
explainer's reading the game keeps it beside the list (`guess`: two places with the same lists). The ROM's 6 uses
(files 16 and 17, entries 0-2 each, V 0-5) each stopped the pass and now end. The engine sets
`ScriptState::recordsScreen` to V and waits (`Until::Records`) until whoever runs the screen clears it; it refuses V
past 5. Play closes the screen in the frame it opens and draws none yet (`apps::serveAtOnce`, O138).

**Command 712** (`confirmed` by `tools/harness/script_frontier_record.py`, from the test-bed script: `712 A B C` and
a cry; the explainer named the routines). Three values, of which the game keeps A and B cut to a byte. It opens a
screen of one Battle Frontier record and waits while it is open: with no key the script has not gone on 400 frames
later. B closes it, and the script goes on 22 frames after the press; that held for A 0-3 and B 0-7, and for C 1 and
9, with the game's error routine not called. A, B and C are values: the same with them in 0x8001, 0x8000 and 0x8003,
as the ROM's one use (file 500, entries 0-5) has them. Read off the screen (`likely`): A picks the rules, 0 single, 1
double, 2 multi, and 3 multi with both kinds of partner; B picks the facility, 1 the Tower, 2 and 3 the Factory, 4
the Castle, 5 the Hall, and 0, 6 and 7 the Arcade. C changed nothing seen. A 3 with B 0 did not close with B in 280
frames and is not explained. The engine sets `ScriptState::frontierRecord` to the three (A and B cut to a byte) and
waits (`Until::FrontierRecord`) until whoever runs the screen clears it. Play draws its pages and closes them with B
(`FrontierRecordPlay`, [records-screen.md](../design/records-screen.md#the-battle-frontiers-record)); only A 3 at a facility
other than the Tower still closes in the frame it opens, none drawn (`apps::serveAtOnce`, O140).

**Command 473** (`confirmed` by `tools/harness/script_tower_record.py`, from the test-bed script: `473 A B` and a cry;
the explainer named the routines and the app's overlay, 90). Two values. It opens a Battle Tower record screen and
waits while it is open: with no key the script has not gone on 400 frames later. B closes it, and the script goes on
24 or 25 frames after the press (the frame varies from run to run); that held for A 0 with B 0-3 and A 1 with B 0
and 1. A 1 calls the game's error routine and the screen still opens; A 0 does not. A and B are values: the same with
them in 0x8000 and 0x8001, as the ROM's one use (file 367, entries 9-11) has them. Read off the screen (`likely`): A
0 shows two kinds of battle room's win streaks, B 0 single and double, B 1 multi and link; A 1 shows a list of
leaders. A 2 with B 0 did not close with B in 280 frames and is not explained. The engine sets
`ScriptState::towerRecord` to the two and waits (`Until::TowerRecord`) until whoever runs the screen clears it. Play
draws A 0's streaks (`TowerRecordPlay`); A other than 0 closes in the frame it opens, none drawn (`apps::serveAtOnce`,
O142).

**Command 621** (`confirmed` by `tools/harness/script_other_glyphs.py`, from the test-bed script: `621 N` or `44 n`
and a cry, the text routine hooked and the top screen read 40 frames on; the explainer named the routines). A u16 as
written, a message number of the script's bank. It shows the message as 44 does: the text routine (overlay 5,
0x021DD444) is called in its frame with r2 the number, but r3 0 where 44 gives 1, and by the explainer's reading
(`likely`) a parameter block whose byte + 2 is 3. The box drawn differs from 44's for the same number: other glyphs,
which read off the screen as the Unown's (`likely`). It waits while the message prints: with no key the test-bed's
message of several pages did not end in 1,000 frames, and with A pressed every 4 frames it ended at frame 704 where 44
ended at 372. Its 3 uses (files 249, 250 and 264, zones 225 and 226, entry 0 or 1, each `621 0` then 49) now end. The
engine sets `ScriptState::message` with `otherGlyphs` set and waits as for 44 (`Until::MessageOut`); play draws it in
the usual glyphs (O143).

**Command 805** (`confirmed` by `tools/harness/script_hall_species.py`, from the test-bed script with 727's byte
written as 73 starts: `40 0x800C 7`, 726 first in some cases, `805 0x800C` and a cry of 0x800C; the explainer named
the routines). One variable. With bit 0 of save section 10 + 0x74D clear (the extra save data not made, Command 727)
it gets 0 in the command's frame and nothing is loaded. With the bit set, the game loads chunk 0x20 of the extra save
data (0x020308A0, r1 0x20): with no data made it wrote 0 and the script went on a frame later; after 726 made the
data, the cell reader (0x020308BC) was called 1,479 times (493 species, 3 columns each) and 0 written, 2 frames after
the load. With 0x40 bytes of 1 written over the record as the first read starts, the count was 30: it counts the
species whose cells are not all 0 (by the explainer's reading, the sum of the three; `likely`). That the chunk holds
the Battle Hall's records is the explainer's `guess` (file 377). Its 3 uses (file 377, entries 17, 18 and 21) now end.
The engine gives 0 when `Input::extraSaveMade` is clear, else `Input::hallSpecies`, in the command's frame; it fails
when either is not given (O144).

**Command 596** (`confirmed` by `tools/harness/script_transfer_full.py`, from the test-bed script: the first N of save
section 32's 6 entries of 0xEC bytes overwritten with a party member from another state as 73 starts, then `40 0x800C
7`, `596 0x800C` and a cry of 0x800C; the explainer named the routine and the section). One variable, which gets 1
when all 6 entries hold a Pokémon and 0 otherwise: 0 and 5 entries gave 0, 6 gave 1, in the command's frame. By the
explainer's reading (`likely`) an entry counts when its field 0xAC (read through the Pokémon field routine) is not 0;
that the section holds the Pal Park transfer is its `guess`. Its 1 use (file 479, entry 1) now ends. The engine gives
`Input::transferFull`, and fails when it is not given (O145).

**Command 693** (`confirmed` by `tools/harness/script_escape_point.py`, from the test-bed script: `693 Z X Y` and a cry,
save section 6's record 4 read as the cry comes; the explainer named the routine and the record). Three values: a
zone, an x tile and a z tile. Save section 6 + 0x50 becomes (Z, 0xFFFFFFFF, X, Y, 1): the zone, no warp, the tile, and
facing 1, in the command's frame. Both ROM uses, (33, 58, 714) and (266, 762, 714), gave that, and the same with the
three in 0x8004-0x8006. Record 4 is the same record as the last outdoor spot (Commands 512 and 284); that Dig and the
Escape Rope lead there is the explainer's `guess`. Its 2 uses (file 47 entry 2, file 288 entry 0) now end. The engine
asks the field to keep the three as its escape point in `ScriptState::escapePoint`; play makes the tile the field's
escape location, facing down. Whether Dig and the Escape Rope lead there is O146.

**Command 627** (`confirmed` by `tools/harness/script_backdrop_name.py`, from the test-bed script; the explainer named
the routine and the bank). 609's operands, a buffer (a byte) and a backdrop (a value): `627 0 0x8004` with 0x8004 at 2
called the routine that fills a buffer from the backdrops' bank (0x0200C01C) once in 627's frame with buffer 0 and
backdrop 2, and `627 1 5` with buffer 1 and backdrop 5. Unlike 609 the script goes on in the next frame. That the bank
is 388, whose 18 entries are the dress-up backdrops' names, is the explainer's reading (`likely`). Its 2 uses (file
211, entries 36 and 45) now end. The engine names the buffer `Text::BackdropName` (bank 388), which play prints as it
does the other banks' names.

**Command 658** (`confirmed` by `tools/harness/script_percent.py`, with the field generator pinned as 658 starts; the
explainer named the routine). A chance P (a byte as written), then a variable. One draw from the field generator
(docs/re/rng.md, G1): with r the new state's high half % 101, the variable gets 1 when r <= P and 0 otherwise, so the
chance is (P + 1) in 101. Run with P 10 and 25 (the ROM's) and 0, each with r at P, at P + 1 and above, and P 100 and
150 with r 100, the highest r: from P 100 on it always gives 1 (the explainer reads a cut to 100, which nothing can
show). The generator steps once and the script goes on in the command's frame. Its 2 uses (files 333 and 339, entry 0)
now end. The engine draws as 439 does (`Input::fieldSeed`, handed back in `ScriptState::fieldSeed`).

**Command 791** (`confirmed` by `tools/harness/script_player_place.py`, from the test-bed script: `791 V V+1 V+2` and a
cry, with the player's record + 0x64, + 0x68 and + 0x6C written as 791 starts; the explainer named the routine and the
fields). Three variables, which get the player's tile x (+ 0x64), height (+ 0x68) halved toward zero, and tile z
(+ 0x6C), in the command's frame: heights 7, 8, 0 and -3 gave 3, 4, 0 and 0xFFFF. Its 2 uses (file 382, entries 1 and
2) now pass it: entry 2 ends, and entry 1 stops later, at movement action 106. The engine reads the tile from
`Input::playerAt` (as 105) and the height from `Input::playerGridHeight`, and fails when either is not given; play
gives both.

**Command 43** (`confirmed` by `tools/harness/script_message_at_once.py`, from the test-bed script: `43 n` or `44 n`
and a cry; the explainer named the routines). A byte, a message of the script's bank, as 44's. 43 and 44 read the
same bank and entry, expand it into the same buffer and print that buffer; 43's printer draws the whole text at once,
not a glyph at a time, and does not wait for A. For entries 1 and 5 the game is held 11 or 12 frames inside the print
(the next command runs then, and the game's ROM read routine ran 10 or more times in each frame between), and the box
does not change after: by the explainer's reading the glyphs load from the card a little at a time (`likely`), a load
time and not a rule of the game. An entry of several pages is drawn whole, so the box shows its last page (`likely`;
the box matched none of 44's first pages). Entry 9, past the test bed's bank, printed nothing and the script went on
in 43's frame. Its 10 uses (survey_script_commands.py) print entries 9-33, most between sounds; file 273's entry 1 now ends, and
file 44's entry 1 and file 201's entries 0 and 13 run on past the pass's 64 frames. The engine sets the message with
`Message::atOnce` and goes on in the same frame, without the load time; play opens it on its last page, fully
printed.

**Command 651** (`confirmed` by `tools/harness/script_variable_target.py`, from the test-bed script: event
variable 0x4043 + N written, then `651 N 0x4080` and a cry; the explainer named the routines and the table). A byte N
and a variable: it writes 1 when event variable 0x4043 + N holds its target, else 0, in the command's frame. The targets
are the ARM9's u16 table at 0x020EFA7C: 4617, 4370, 4387 and 4355 for N 0-3; for each N the variable at its target
gave 1, and one past it or 0 gave 0. By the explainer's reading the game checks N past 4 only with a routine that
returns in a retail build, and N 4 reads a fifth word past the table (`likely`); the engine refuses N 4 or more. Its 2
uses (file 83 entry 6, file 238 entry 2) now end.

**Command 614** (`confirmed` by `tools/harness/script_clear_flag_97c.py`, from the test-bed script; the explainer named
the routine). No operands: it clears event flag 0x97C in its frame, and no other flag; its one use, file 212 entry
3, now ends.

**Command 388** (`confirmed` by `tools/harness/script_tree_pose.py`, from the test-bed script: `388 M` and a cry,
with the player's form request hooked; the explainer named the routines). A mode M (a value), the player's pose at a
berry tree. 388 0 asks the player for form 0x10 the frame after it, and the script goes on 185 frames after the 388,
from below and from the left of the person alike, with no key or A or B pressed every 20 frames. 388 1 asks for form
1, walking there, in its frame (by the explainer's reading, the form for walking, the bicycle or surfing, whichever
the player is in, `likely`), and the script goes on the next frame. By the explainer's reading another mode goes to
the error routine (`likely`). Its use, file 413 entry 2, poses the player around a message; with the pose's 185
frames it now runs past the pass's 64. The engine asks whoever draws the player for the pose in
`ScriptState::treePose`, holds the script as the game does and refuses another mode (O152).

**Commands 169, 170, 800 and 738** (`confirmed` by `tools/harness/script_screens.py`, from the test-bed script: the
command and a cry, with no key or A or B pressed every 20 frames from frame 120; the explainer named the routines and
the screens). No operands: each opens a screen and holds the script until it is left; none writes a variable.
- 169 opens the Ball Capsule editor (overlay 76, by the explainer's reading, `likely`); 170 opens the Town Map to look
  at (mode 2 of the map's buffer; Fly uses mode 1, by the explainer's reading, `likely`). For both, with no key or A
  the cry did not come in 700 frames; with B it came after the first B, within 120 frames of it.
- 800 opens a screen of overlay 121, not named, that ends by itself: the cry came 266 frames after the command with no
  key, A or B alike.
- 738 opens a screen of overlay 111 with three cards to pick from; with no key, A or B the cry did not come in 700
  frames. By the explainer's reading it keeps a work block in script slot 0x13 that no command in the sample frees
  (`guess`); how its screen is left is not looked at.
Each has one use (file 211 entry 23; file 1 entry 8; file 237 entry 1; file 374 entry 23), between a fade out (188,
189) and 161; all four now end. The engine sets `ScriptState::screen` to the screen and waits (`Until::Screen`)
until whoever runs it clears it; play closes 169, 170 and 738 at once, none drawn (O153). The runner ends 800's
screen itself after 266 frames, and play draws its swirl until then ([field-menus.md](../design/field-menus.md#the-swirl)).

**Commands 278 and 634** (`confirmed` by `tools/harness/script_key_screens.py`, from the test-bed script: the command
and a cry, with one key pressed for 2 frames at a set frame; the explainer named the routines). No operands: each opens
a screen and holds the script until it is left with A or B; neither writes a variable. Frames count from the command.
- 278 shows the player's link contest record (read off the screen). With no key or up, no cry; A at frame 14 was not
  taken and A at 17 was, the cry 2 frames after; B at 30 was taken too. Its one use is file 212 entry 12, a sign in
  zone 117.
- 634 opens a screen of which nothing was seen drawn: the frames rendered black or white, in the test bed and in zone
  164 alike (the harness renders only the frames asked for, so a 3D view may not show). A at frame 100 was not taken
  and A at 104 was, the cry 106 frames after; B at 120 the same. Its one use is file 171 entry 2, a sign in zone 164,
  after a message. What it shows is not known.
Both now end. The engine opens `Screen::ContestRecord` or `Screen::Unnamed634` as for 169 and waits until whoever runs
the screen clears it; play closes it at once, none drawn (O153). The frames before a key is taken and after it are not
modelled.

**Command 517** (`confirmed` by `tools/harness/script_geonet.py`, from the test-bed script: 517 and a cry, with keys
pressed for 2 frames at set frames; the explainer named the routines and the overlay, 92). No operands: it opens
Geonet, a grid behind a box of text and then a menu (read off the screen), and holds the script until it is left; it
writes no variable. With no key, with A five times or with B only twice, the cry did not come in 800 frames; B at
frames 200, 260 and 320 (through the text, then on the menu) brought it within 30 frames of the last B. Its one use is
file 211 entry 25, between a fade out (188, 189) and 161, which now ends. The engine opens `Screen::Geonet` as for 169;
play closes it at once, none drawn (O153). What the screen shows past its first text, and whether it writes the save,
is not looked at.

**Command 165** (`confirmed` by `tools/harness/script_phrase_interview.py`, from the test-bed script: 165 and a cry,
with A or B pressed every 40 frames from frame 100; the explainer named the routines and the message bank, 105). No
operands: a man's lines ask the player a question, and a phrase screen as 782's opens for the answer (read off the
screen); the script waits throughout. With no key, or A every 40 frames, the cry did not come in 2,000 frames: once a
phrase is confirmed the man asks another question. With B every 40 frames the man says the player changed their mind
and the cry came; save block 0 was then the same as in a run without 165, but for the play time. Where answered
phrases are saved, and how many questions there are, is not followed. Its one use is file 211 entry 33, which now
ends. The engine opens `Screen::PhraseInterview` as for 169; play closes it at once, the B path, none drawn (O153).

**Command 428** (`confirmed` by `tools/harness/script_hatch.py`, from the test-bed script: `151 387 11` for an egg, 428,
then a 40 whose handler marks the script going on, the scene playing the hatched Pokémon's cry; keys pressed every 30
frames from frame 450; the explainer named the routines and the check). No operands: the party's first egg whose
hatch counter (friendship, section A + 0x0C) is 0 hatches. With the counter as 151 gives it, the game's check routine
(0x02022974) was reached with 0 in 428's frame and the script did not go on: the game halts. With it set to 0 as 428
starts, a scene plays, then a question whether to nickname it; with no key the script did not go on in 3,000 frames,
with B it went on, with A later (the naming screen). Slot 0's egg bit (section B + 0x10, bit 30) was then clear and its
friendship 120, the species the same; what else the hatch writes is not compared. By the explainer's reading (`likely`)
its one use, file 211 entry 31, is started by the field's egg check after a step when an egg's counter is 0 on an egg
cycle; no event names it. The engine takes `Input::eggReady` and fails without it or with false, as the game halts;
otherwise it opens `Screen::Hatch` and waits until whoever runs it clears it. Play runs no egg cycles and gives no
`eggReady`, so 428 does not run there (O108). The pass gives true, and the entry now ends.

**Command 735** (`confirmed` by `tools/harness/script_field_nibble.py`, from the test-bed script: `735 V` and a cry,
the field generator set to a seed as 735 starts; the explainer named the routine). A variable. One draw from the field
generator ([rng.md](rng.md), G1): V gets the new state's high half & 15, 0-15, and the generator has stepped once, the
script going on in the same frame; seeds 0x12345678, 0, 0xFFFFFFFF and 0x89ABCDEF gave 1, 0, 10 and 15. Its one use is
file 274 entry 0 (zone 512's, by the explainer's reading), which now ends. The engine draws as
for 439 and 658, from `Input::fieldSeed` or the step's earlier draw, and fails without the generator.

**Command 299** (`confirmed` by `tools/harness/script_autograph.py`, from the test-bed script: 299 and a cry, touches
held 6 frames; the explainer named the routines and the overlay, 72, and gave the buttons' rectangles). No operands: it
opens a screen to draw an autograph by touch, with DONE; DONE asks whether it is right, YES the top button and NO below
it (read off the screen). The script waits: with no touch, or DONE alone, the cry did not come in 900 frames. YES ends
it: with nothing drawn the 0x600 bytes at save block 0 + 0x5BA8 were all 0 (block 0 + 0x5000-0x6FFF filled with 0xFF
first), and with a stroke drawn block 0 differed from that run only inside those bytes. By the explainer's reading
(`likely`) the canvas is kept 1 bit a pixel, YES adds 1 to game record 0x72, and NO asks whether to redo it; A, B
and the pad do nothing. Its one use is file 213 entry 11, between a fade out (188, 189) and 161, which now ends. The
engine opens `Screen::Autograph` as for 169; play closes it at once, writing nothing, none drawn (O153).

**Command 574** (`confirmed` by `tools/harness/script_mystery_gift.py`, from the test-bed script: a gift planted in
save block 0x1F's first slot, or none, then a run of 574 modes and a cry; the explainer named the routines and the
layout). Mystery Gift delivery. A mode (as written), then what the mode takes, and every mode goes on at once. Block
0x1F holds 8 slots from + 0x100, 0x104 bytes each: a u16 type (1-13 for a gift waiting, by the explainer's reading),
u16 flags and 0x100 bytes of data.
- 0 loads the block, 7 and 8 drop it (by the explainer's reading; the engine keeps nothing for them).
- 1 v: 1 when a gift waits, else 0; 2 v: its type; 3 v: whether it can be received (for an item gift, type 3 with the
  item at the data's start, 1 after the bag's room check for that item).
- 4: gives the gift (an item gift: the bag's add for its item) and leaves the slot's type 0.
- 5 v w and 6 v w: the bank and entry of the line for a gift received and for one not (379 and 9, 379 and 5 for an
  item gift); the script shows them with 507. By the explainer's reading they also fill the message's words (not
  looked at).
With no gift, modes 1 and 2 wrote 0 and nothing was called. A mode past 8 does nothing (the explainer); the engine
refuses it. Its 12 uses are in file 407; entries 0 and 1 now end. The engine reads the waiting gift from
`Input::mysteryGift` (type, whether it can be received and the two lines), fails modes 1-6 without it and modes 3-6
with no gift waiting, and asks whoever keeps the save to give it in `ScriptState::mysteryGiftGiven` (O154).

**Command 283** (`confirmed` by `tools/harness/script_return_point.py`, from the test-bed script; the explainer named
the routines and the record). Five values, a zone, a warp, an x and a z tile and a facing: in its frame, save section
6 + 0x3C (0x14 bytes) becomes the five as u32 words, and nothing else in the section changes; `283 11 2 18 2 1` (its
first use, file 18) and the same through 0x8004-0x8008 alike. By the explainer's reading it is a special return
point, also written by other routines (`likely`); what reads it is not looked at. The engine asks whoever keeps the
save to write it in `ScriptState::returnPoint` and goes on at once; play puts it in the field's return point
(`sim::FieldState::returnPoint`) and clears it.

**Command 285** (`confirmed` by `tools/harness/script_floor_box.py`, from the test-bed script; the explainer named the
routines). Two bytes x and y, then a variable and a value, as written (0x40CE for both in its uses): in its frame the
game's box routine is called with x and y and a window is added on background 3 at x, a box of two lines whose first
is a lift's title; the second was empty there, whatever the variable (1234, 56) and the value (0x40CE, 7), and by the
explainer's reading shows the variable (`likely`). The next command ran 2 frames after 285, the game's ROM read
routine running in each frame between: a load time, as for 43. At the next command the variable read 0xEEEE, whatever
it held. `tools/harness/field_floor_box.py`, in the TV station's lift, confirms that the box's window goes in the frame
the variable first reads 0xFFFF, which the lift script sets after the ride ([field-menus.md](../design/field-menus.md),
Floor box). Its uses, with 283's, are the lifts' entries (file 18 and file 147 entry 0, file 1111 entry 0); they now
run on past the pass's 64 frames. The engine sets the variable to 0xEEEE and `ScriptState::floorBox` and goes on at
once; play draws the box and closes it when the variable reads 0xFFFF.

**Command 524** (`confirmed` by `tools/harness/script_talker_message.py`, from the test-bed script, the person talked
to being object record 1; the explainer named the routines). No operands. It shows a message of the script's bank as
44 does: the text routine is called in its frame with r2 the talked-to person's object record word at + 0x18 and r3 1,
as 44 gives; written to 3 or 7 before 524, that word named the entry. It waits as 44 does: with A every 30 frames the
next command ran in the same frame after 524 as after 44 for entries 0 and 3. The record's words from + 0x08 held the
test-bed person's event fields in order, each as a u32 (id, the zone, look, movement, event word 6, flag, script,
facing), so + 0x18 is her event word 6 (`likely`: her word 6 is 0, and no event with another value was run). Its one
use is file 211 entry 26, which now ends. The engine shows `Input::talkerKind` (the event's word 6,
`formats::Person::kind`) as 44 would, and fails without it; play gives it from the talked-to person's event. That the
record's + 0x18 is word 6 stays `likely` (O158).

**Command 540** (`confirmed` by `tools/harness/script_roamer.py`, from the test-bed script: `540 S` and a cry, save
section 25's records read as the cry comes; the explainer named the routines and the tables). A byte S, 0-5: it starts
roaming Pokémon S. Its 20-byte record at section 25 + 0xD0 + 0x14 x S gets the species (+ 0xC) and level (+ 0x10) of
S: 481 and 50, 488 and 50, 491 and 40, then 146, 145 and 144 at 60; byte + 0x11 is 0 and + 0x12 is 1; the
personality (+ 8) and, by the explainer's reading (`likely`), the IVs (+ 4) and HP (+ 0xE) of a Pokémon made for it;
and its zone (+ 0), one of the 29 of the ARM9's table at 0x020EFB44 and not the player's, drawn from the field
generator. No other record changed. The cry came 3 frames after 73's (the making takes that long). The game asserts
on S past 5 (the explainer). Its use is file 90, entry 0: 540 3, 4 and 5, which now ends. The engine asks whoever
keeps the save to start each S in `ScriptState::roamersStarted`, in order, and goes on at once (O148).

**Command 74** (`confirmed` by `tools/harness/script_stop_sound.py`, from the test-bed script; the explainer named the
routine). A sound (a value), the pair of 73: the game's stop routine (0x020057A4) is called once in 74's frame with
it and 0, after `73 0x5DC` with 0x5DC, and with 0x8004 holding 0x602 with 0x602; the script goes on at once. Its 3
uses (files 201 and 331) follow a 73 of a sound; file 331's entry 1 now ends, and file 201's two go on to 43 (Command 43).
The engine asks whoever plays sounds to stop it in `ScriptState::soundsStopped`, in order, and quiets its sound
player (`ScriptState::playing`) when `Input::soundOf` gives the player. Play takes them in `Game::heard()` and drops
the voice playing each.

**Command 387** (`confirmed` by `tools/harness/script_plant_berry.py`, from the test-bed script, mom standing in for
the tree; the explainer named the routines and the record). An item (a value): it plants that berry in the tree the
script runs for (by the explainer's reading, the tree is field 0 of that person, `likely`). Outside the game records
(save section 20, kept encrypted), only the tree's 14-byte record changed: the berry, item - 148 (+ 0); stage 1 (+ 1);
the u16 180 (+ 2), by the explainer's reading minutes to the next stage from a routine of the berry and the mulch
(`likely`); zeros (+ 4 to + 9); 100 (+ 0xA, moisture by the explainer's reading); 5 (+ 0xB); its byte + 0xC kept
(mulch); and 1 (+ 0xD). With items 149 and 150 (through 0x8000) alike, and the script went on at once. The explainer
reads that game record 4 is raised by 1 (`likely`; the records are encrypted, so not checked) and that the game
takes any item, wrapping below 149. Its one use, file 413 entry 1, plants the berry the bag picked into 0x8000; the
pass picks none, so it stops there. The engine refuses an item that is not one of the 64 berries (149-212) and asks
whoever keeps the save to plant the berry in `ScriptState::berriesPlanted`, in order (O150).

**Command 327** (`confirmed` by the same run). Its operand (a value) is read and changes nothing (0 and 9 tried). It
calls the same routine with r3 0 and a list it builds from the badges: with the badge byte (block 0 + 0x82) at 0, 0b111
and 0xFF the list holds 4, 13 and 19 items, each holding the one before. It waits and closes as 328 does. The list
is the items of the ARM9's 19 pairs at 0x020EBAFC (`script::kBadgeMart`, ARM9 offset 0xEBAFC; a u16 item, then a u16 level) whose level is at most the one the
badge count gives (1 for none, 2 for 1-2, 3 for 3-4, 4 for 5-6, 5 for 7, 6 for 8), in table order (`confirmed` by
`tools/harness/script_badgemart.py`: for 0 to 8 badges the list is exactly that; badges 0b10000001 give the list of
two, so the count decides; with the first pair's level set to 6 its item leaves the list of no badge, and with the
last pair's set to 1 its item joins it). The engine sets `shop` to the badge mart; `script::shopItems` gives either
shop's items, 328's through `formats::item::readMartList` (items.md).

**Command 812** (`confirmed` by `tools/harness/script_spots.py`, from the test-bed script: `40 0x8004 mask`, `812
0x8004 table x y` and a cry of 0x8004; the explainer named the routine, in overlay 5, and the tables). Its operands are
a variable (the mask) and three values: a table, x and y. Tables 588, 590 and 592 each list seven (x, y) spots:

| Table | Spots 0-6 |
|---|---|
| 588 | (4, 7) (5, 5) (5, 9) (7, 7) (9, 5) (9, 9) (10, 7) |
| 590 | (3, 7) (5, 7) (7, 5) (7, 7) (7, 9) (9, 7) (11, 7) |
| 592 | (5, 5) (5, 7) (5, 9) (7, 7) (9, 5) (9, 7) (9, 9) |

When (x, y) is spot k of the table, the sound routine is asked for 0x5CF (as for 73) and bit k is set in the mask; a
mask that becomes 0x7F becomes 0x104. Every spot of the three tables was run on an empty mask; (6, 6), (7, 4) and table
589 change nothing and ask for no sound. The script goes on in the same frame. That the spots are a floor puzzle is
the explainer's guess.

**Command 813** (`confirmed` by `tools/harness/script_hold.py`, from the test-bed script: `813` and a cry; the
explainer named the routine, in overlay 5). No operands. It adds 0x2000 to the status word (+0) of every person in use
but the player: the test-bed person's goes from 0xC021 to 0xE021, and nothing else of the first 0x80 bytes of the test-bed person's record or the
player's changes. A person whose status also has 0x1000 takes the player's height: with the player's +0x74 set to
0x10000, hers becomes 0x10000 and her +0x68 2. The script goes on in the same frame. What the bits mean is the
explainer's reading (`likely`, not run): 0x1000 marks a person under whom no ground was found, who is hidden and does
not move while it lasts, and 0x2000 only keeps such a person shown. **814** and **825** take 0x2000 off again
(`confirmed` by the same run): after 813, 814 leaves the test-bed person's record as it was, and so does 825 with her id set to
0xF; 825 leaves it on another id, and 814 alone changes nothing; each goes on in the same frame. 818 clears it too
(Commands 817 and 818). The engine places a
person with no ground at the event's height, shown and free to move, so 813, 814 and 825 change nothing in it while every
person has ground (2 of the 3,555 people of a new game have none), and fails otherwise (O61).

**Command 824** (`confirmed` by `tools/harness/script_lift.py`, from the test-bed script: `824` and a cry, with her
id set to 0xF and her tile x (+0x64) changed before 73 starts; the explainer named the routine, in overlay 5). No
operands. The first person with id 0xF goes up to a height chosen by their tile x: x 0x1C gives 6 tiles, 0x26 5, 0x28
3, 0x30 2, and any other x (5 here) 4; +0x74 becomes the height << 16 and +0x68 twice the tiles, and 0x2000 is added
to the status (Command 813), and nothing else of the first 0x80 bytes of the person or the player changes. With no
person 0xF nothing changes. The script goes on in the same frame. The engine asks the field (`ScriptState::lift`),
which sets the person's height after the step.

**Command 390** (`confirmed` by `tools/harness/script_template.py`, from the test-bed script: `390 id x z` and a
cry; the explainer named the routine and the event data). Three values (a variable works in their place): a local id,
a tile x and a tile z. It writes x and z to +0x18 and +0x1A of the first person template with that id in the zone's
event data (the field system, at script context +0x80, holds the event data at +0x14: the person count at +4 and the
templates, 0x20 bytes each with the id at +0, at the pointer at +0x14). Nothing else of the templates changes, and the
person already placed does not move. With an id that no template has, nothing changes and the script goes on. Run
with her id, her tile x + 2 and z + 1, through a variable too, and with id 0x7E. The script goes on in the same
frame. The explainer's reading (`likely`): the change lasts until the zone's event data is read again (a warp,
walking into another zone, or a game load), and command 100, which places one person from the templates, places them
at the new tile; that a battle or a menu keeps it is a `guess`. The engine asks the field
(`ScriptState::templateMoves`), and `FieldWorld::place` keeps each move for a template of the zone in
`FieldState::templates` until the zone's people are placed again; 100 reads them (Command 100).

**Command 787** (`confirmed` by `tools/harness/script_heap.py`, from the test-bed script: the case's commands and a
cry; the explainer named the routine and the store). One value M (a variable works in its place). With M 0 the game
stores three numbers of its heaps (`guess`: free bytes) at 0x021C07E0 + 4, + 8 and + 0xC; with another M it compares
two of them again and, by the explainer's reading, calls the error routine on a difference. In a run nothing shows:
`787 0` then `787 1` and `787 0x8004` leave block 0's flags as they were and both screens as after `787 0` alone,
and the script goes on in the same frame. The engine reads M and does nothing else, since it keeps no heaps.

**Command 754** (`confirmed` by `tools/harness/script_slots.py`, from the test-bed script: `754` and a cry, with save
section 10 + 0x6FC to + 0x727 filled with 0xA5 first; the explainer named the routine and the slot). No operands: the
special slot at section 10 + 0x700 gets the u32 tag 9, and + 0x704 to + 0x723 are cleared; the bytes on either side
stay. The script goes on in the same frame. 527 reads the slot (by the explainer's reading, tag 6 and a level at
+ 0x704). The engine keeps the slot in `ScriptState::specialSlot`, none until 754 writes it, since the save's is not
read (O73).

**Commands 343 and 344** (`confirmed` by `tools/harness/dex_records.py`, from the test-bed script: 343 into a
variable, then a cry of it, before and after 344). 344 has no operands and sets the Pokédex section's byte + 0x31A
(the player has the Pokédex, [pokedex.md](pokedex.md), The save) to 1, and nothing else in block 0; 343 writes that
byte to its variable: 0, then 1. Each goes on in the same frame. The engine keeps `ScriptState::dexGiven`.

**Commands 345 and 346** (`confirmed` by `tools/harness/script_shoes.py`, from the test-bed script: the case's
commands, `345 0x8004` and the variable + 16 as a cry, save section 6 read at the cry, and then B and left held while
the frames to two tiles are counted; the explainer named the routines and the u16). 346 has no operands: the u16 at
save section 6 + 0x8E becomes 1 (from 0, or from 0x0100), and the script goes on in the same frame. With it at 1,
set by 346 or by hand, B held makes the player run: two tiles in 21 frames, against 37 at 0, a walk. 345 writes the
u16 to a variable. A house script (zone 414) runs 346 between two of the player's mother's messages: the running shoes. The
engine keeps `ScriptState::runningShoes`, and the field runs on B only with it (O80).

**Command 643** (`confirmed` by `tools/harness/script_volume.py`, from the test-bed script: the case's 643 and a
cry, with the volume byte + 0x40 of each sound player handle (the words at 0x021BDA90 + 4 × slot) read at the cry;
the explainer named the routines and the handle table). Two values: a sequence and a volume. The player that plays
the sequence gets the volume, at most 127, in 643's frame: `643 1004 50` sets the house music's slot 0 from 125 to
50, 200 gives 127, the TV sequence 1030 (the bedroom's 643 1030 50) also slot 0, and the talk sound 1500 slot 4. By
the explainer's reading the player comes from the sequence's record in the sound archive, and with no handle nothing
is written (`likely`). The engine sets `ScriptState::sequenceVolume` to the last one asked for, for whoever plays
sounds (O80).

**Commands 360-364**, a door a script opens and closes (`confirmed` by `tools/harness/script_prop.py` and
`tools/harness/script_door.py`, from the test-bed script: a 190 warp to Twinleaf Town below the house's door, a
wait, then the case's commands and a cry, with the prop routine (overlay 5, 0x021D41C8), the error routine, the sound
routine (0x02005748) hooked and both screens compared with the same script without the case's commands; the
explainer named the routines, the search, the door table and the sounds). In the ROM they come as 360 with a tag,
363, 361, a walk, 364, 361 and 362 with the same tag (77 or 78).
- 360: block x and block z (2 bytes each, read as they are), tile x and tile z in the block (2 bytes each, values or
  variables), and the tag (a byte). The tile is block × 32 + tile. At the house's door (105, 875), as a Twinleaf
  script names it, the prop routine runs; with no door near, the error routine, which returns, and nothing more. The
  next command comes a frame later when a door is found, in the same frame when not. By the explainer's reading the
  game looks among the loaded map blocks' props for one whose model is in the table at overlay 5 0x021F8A94
  (`guess`: doors) within tiles x - 1 to x + 2 and z to z + 1, and keeps it under the tag in a table of 16 doors;
  tag 0 or a full table goes to the error routine (`likely`).
- 363: opens the tagged door: the door's box on the top screen changes from the next frame and stays changed, and
  sound 1541 starts in 363's frame. The script goes on in the same frame.
- 364: closes it, with sound 1543; on a shut door the door moves and is shut again 30 frames on.
- 361: holds the script until the door's animation is over: 13 frames after an open, 14 after a close (O75).
- 362: frees the door; the script goes on in the same frame.
- By the explainer's reading the sounds go by the door's model: models 70, 75, 298, 427, 456, 484 open with 1544 and
  close with none, model 442 opens with 1492 and closes with none, the others 1541 and 1543 (`likely`; the house's
  door is of the others). With no door under a tag, 363, 364, 361 and 362 work on whatever lies near address 0.
The engine asks `Input::doorAt` for a door's model at the tile, keeps the door in `ScriptState::doors` with its
animation and the frames since it started, asks for the door's sound, waits `doorFrames` (`Until::Door`) and fails
for a tag no door has (O79).

**Command 557** (`confirmed` by `tools/harness/script_section7.py`, from the test-bed script: the case's 557, then
the variable + 16 as a cry, with save section 7 and the profile (section 1 + 4) read before and at the cry; the
explainer named the routines and the bytes). A byte mode, then a variable, which is set to 0 first. Mode 1 sets
section 7's byte + 0x31B to 1 and bit 0x02 of the profile's byte + 0x1D, the profile's other bits kept, and nothing
else in either; the variable stays 0. Mode 2 writes the byte + 0x31B to the variable (0 as found, 5 when set to 5,
1 after a mode 1). Mode 3 goes to the error routine (0x02022974), which returns, and writes nothing. Section 7 starts
with the word 0xBEEFCAFE (by the explainer's reading the game checks it, `likely`). The script goes on in the same
frame. The byte is the national Pokédex flag: set, the Pokédex lists the national order
([pokedex.md](pokedex.md), The list). The engine keeps `ScriptState::section7Mark` and `profileMark`; any mode but 1 and 2
writes only the 0 (O78).

**Command 302** (`confirmed` by `tools/harness/script_slots.py`, from the test-bed script: `302 X 0x8004` and a cry
of 0x8004, with 0x8004 at 0x77 first and save section 14 written; the explainer named the routine and the record
size). A record number X read as it is, then a variable: 1 if the u32 at section 14 + 0x74 X is 0x2345, else 0. As
found, record 0 gives 0; with 0x2345 at record 0 or 3, X 0 or 3 gives 1; X 2 with record 3 marked gives 0, and
0x2344 gives 0. The script goes on at the next frame. By the explainer's reading X of 11 or more goes to the error
routine (not run). What the records hold (received gifts) is a `guess`. The engine takes `Input::usedRecords`, a bit
per record, and fails without it; play does not give it yet (O73).

**Command 303** (`confirmed` by `tools/harness/script_slots.py`, as 302; the explainer named the routine). 302's
twin over a second group of 5 records in save section 14, 0x98 bytes each from + 0x4FC: 1 if the u32 at section 14 +
0x4FC + 0x98 X is 0x2345, else 0. As found, record 0 gives 0; with 0x2345 at record 2 or 4, X 2 or 4 gives 1; X 1
with record 2 marked gives 0, and 0x2344 gives 0. The script goes on at the next frame. By the explainer's reading X
of 5 or more goes to the error routine (not run), and the records are the contest photos (`guess`). The Contest Hall
(zone 117, file 119) uses it in entries 1-5, X 0-4. The engine takes `Input::usedPhotos`, a bit per record, and
fails without it; play does not give it yet (O73).

**Command 72** (`confirmed` by `tools/harness/script_menu_columns.py`, from the test-bed script: `64 x 2 0 1 V`, six
66 options, `72 N` or 67, and a cry; the explainer named the routines). A byte, the columns: it shows the menu 64-66
built as 67 does, its options in N columns filled down each column first (2 columns of 3 rows for N 2, 3 of 2 for N 3,
read off the screen, `likely`). The keys agree: with N 2, down moves to the next option and right to the option 3 on
(A gives 1 and 3); with N 3 right twice gives 4; with N 1 right does nothing. It waits like 67: no key, no answer
(0xEEEE) 370 frames on; A gives the option's value, B 0xFFFE, and the script goes on as many frames after the key as
with 67. N 0 draws an empty, thin box (not explained). 72 3 at x 7, whose box runs past the screen's right edge, writes
the answer and never goes on (not explained; at x 1 and 4 it goes on). Left, and right past the last column, were not
run. Its one use, file 31 entry 10, has N 2. The engine shows the menu as 67 with `Menu::columns`; left and right move
the cursor a column's height, stopping at the first and last column; N 0 is refused. Play draws the columns
([field-menus.md](../design/field-menus.md#script-menus)).

**Command 782** (`confirmed` by `tools/harness/script_phrase_screen.py`, from the test-bed script: `782 V` and a cry,
V a saved variable set to 0x1234 first; the explainer named the routines). A variable. It opens a screen to edit a
phrase of words, with CONFIRM and CANCEL (read off the screen), and waits while it is open: no key, no cry 600 frames
on and V unchanged. B, then YES to the question that follows, quits it and V gets 0; CONFIRM (down, then A twice) gives
1. Confirming the phrase unchanged changed nothing else in save block 0 but the play time; with its first word changed
(a STATUS word), the u16 at block 0 + 0x281C (section 10 + 0x758) changed and nothing else. Which phrase that is, and
what reads it, is not looked at. Its one use is file 28 entry 18, which shows one message for 0 and another for
anything else. The engine sets V to 0 as quitting leaves it, opens `Screen::Phrase` with `ScriptState::screenVariable`
and waits (`Until::Screen`) until whoever runs it clears `screen`, writing 1 to V on CONFIRM. Play draws no screen and
closes it at once, a quit (`apps::serveAtOnce`, O162).

**Commands 826 and 827** (`confirmed` by `tools/harness/script_edge.py`, from the test-bed script: `64 20 12 0 1
0x8004`, the case's 826 or 827, two or three options, `67` and a cry, the menu's box on the top screen measured
against the same script with a wait in place of 67; the explainer named the routines and the bits). One byte
operand each, of which bit 0 counts; both act on the choice menu that 64 or 65 set up, between it and 67. With 826 1
the menu's x is its right edge, not its left: the box (frame included) moves left a whole number of tiles, about its
width (72 pixels for 154-237), keeping its size. With 827 1 its y is its bottom edge: the box moves up 2 tiles a row
(32 pixels for two options, 48 for three). 0 leaves the menu in place. By the explainer's reading they set bits 0x40
and 0x80 of the menu object's byte + 0x97 (script-manager slot 0), the x moves by the menu's width in pixels / 8
rounded up, and with more than 8 rows y moves by 16 tiles (`likely`; not run). Each holds its script for a frame (O75).
The engine sets `Menu::fromRight` and `fromBottom` and goes on at the next step; with no menu it fails, where the game
writes through whatever slot 0 holds.

**The SAVE script** (common script 2005, member 211, entry 5, which the field menu's SAVE entry starts). Its commands
start in the order 300, 705, 300, 600, 397, 301, 398, 601, 400, 706, 399 on a first save (`confirmed` by
`tools/harness/script_save.py`: X, Down three times and A from grass-jit.dst, then A every 40 frames, a copy of the
battery written; the explainer named the routines, the environment's words and the handle's words). The menu starts
it with a result word (environment + 0x34) set to 0. The engine's fields are named under each command below.

**Command 300** (`confirmed` by `tools/harness/script_savequery.py`, from the test-bed script: `300 0x8004` and a cry
of 0x8004, with 0x8004 at 0x77 and the save handle's words changed first). A variable gets what saving would be, from
the handle (the pointer at 0x021C0794): 1 if word + 4 is 0 (no save on the card), else 0 if + 8 is not 0, else 2 if
+ 0xC is not 0, else 3. The script goes on in the same frame. By the explainer's reading + 8 asks for both copies to be
erased first and + 0xC for a full save (`likely`). The engine takes `Input::saveStatus` and fails without it.

**Command 301** (`confirmed` by `tools/harness/script_save.py`). A variable gets 1 if the game was written and 0 if
not. The write happens inside the command: the next command starts 1,254 frames later on a first save, while only
the V-blank work runs (the count at 0x021BF6AC goes up by the same 1,254 and the clock of 397 turns). After it the
handle's + 4, + 8 and + 0xC go from 0, 1, 1 to 1, 0, 0. By the explainer's reading it also writes the player's place
into the field's location record first, and with no backup chip writes nothing and gives 0 (`likely`; not run). The
engine sets `ScriptState::saveAsked` and waits (`Until::Save`) until whoever saves clears it and sets `saveWritten`;
the script goes on at the next step with the variable set. How long the write takes is the saver's matter (O77).

**Commands 397 and 398** (`confirmed` by `tools/harness/script_saveinfo.py`, from the test-bed script: the test-bed person's message
11, the case's commands and a wait for A, both screens measured against the same script without them; the explainer
named the routines). No operands. 397 draws a turning clock at the message box's bottom right corner, inside
(240, 174)-(249, 183) of the top screen, and holds its script for a frame (O75); 398 takes it away and the script goes
on in the same frame. By the explainer's reading 397 uses the window the script's message set up and, with none, would
read a null pointer (`guess`; not run). The engine sets and clears `ScriptState::saveClock`; 397 fails with no message
box open.

**Command 399** (`confirmed` by `tools/harness/script_save.py` and `tools/harness/script_saveinfo.py`). A value or
variable is written to the starter's result word: 1 at the end of a written save. In a talk there is no such word
(environment + 0x34 is 0) and nothing is written; the script goes on in the same frame. The engine writes
`ScriptState::reply` when it holds a value; whoever starts the SAVE script sets it to 0.

**Command 400** (`confirmed` by `tools/harness/script_savequery.py`). A value N: the script waits 2N + 1 frames, or
less after a press of A or B, which ends the count at its next lowering: a press 9 frames after 400 lets the next
command start at 11, at 10 or 11 at 13. X does not end it. The engine waits with `Until::Timer`, the count in the
context's `answer`; N of 0 is not run and fails (O76).

**Commands 600 and 601** (`confirmed` by `tools/harness/script_saveinfo.py`; the explainer named the routines and the
look kind). No operands. 600 gives the player the saving look: the player's record (0x022A1A18) changes look from 0
to 198 by the next command, and the picture changes where the player stands; 601 gives the usual look back. Each holds
its script for a frame (601 for two in the run; O75). By the explainer's reading the look is kind 0x15 of the player's
gender, and another one on a bike (`likely`). The engine sets and clears `ScriptState::savingLook`, for the field to
pick the look.

**Commands 705 and 706** (`confirmed` by `tools/harness/script_saveinfo.py`). No operands. 705 draws the SAVE info
window at (2, 2)-(117, 77) of the top screen and holds its script 5 frames (6 when it starts 3 frames later; O75);
706 takes it away and the script goes on in the same frame. What the window shows (place, player, badges, play time,
the Pokédex with one) is in [field-menus.md](../design/field-menus.md), Save. The engine sets and clears `ScriptState::saveInfo` and
waits `saveInfoFrames`.

**Command 82** (`confirmed` by `tools/harness/script_restart.py`, from the test-bed script: `82`, a 76 and a cry,
the handlers of 82 and 76 hooked and the current music (sound slot 0x0A, u16 at 0x021BEB04), slot 0x0B (0x021BEB06)
and the sound mode (0x02101DF0) read; the explainer named the routines and the slots). No operands. It starts the
zone's field music again at full volume: at the cry the current music is the house's 1004, slot 0x0B 0 and the
mode 1, as found (mode 2), with the current music set to 0 first, and after an 84 fade. The script goes on in 82's
frame; after `81 0` the next command runs 5 frames after 82's, while the current music and the mode stay 0, since
82 reads the music's data from the card again inside its own call (the explainer's reading, `likely`; O74). By the
explainer's reading the music is the zone header's day or night music (the night one in periods 3 and 4, Command
438), replaced for some zones by story overrides, and the sequence starts again even when it already plays (`likely`;
only the house's day music was run). It does not touch an 84 fade's countdown. The engine clears `musicStopped`, sets
the volume to full keeping a running countdown, and counts `musicStarts` up; play's audio starts the field's music
again from its beginning when the count changes.

**Commands 84 and 85** (`confirmed` by `tools/harness/script_fade.py`, from the test-bed script: the case's commands
and a cry, each frame the fade countdown (u32 at 0x021BEAF8), the current music (u16 at 0x021BEB04) and the sound mode
(0x02101DF0) read; the explainer named the routines, the addresses and the volume call). 84 takes two numbers read
as they are, a volume V (0-127) and a count F; 85 takes F alone and fades back to 127. Unless a countdown already
runs, the current music's player starts moving to the volume over F and the countdown is set to F; the mode becomes
4 (84) or 3 (85), and 2 again when the countdown ends. The countdown falls by 1 on every other frame (in the house,
on each odd frame after 84's), and the script goes on 2 frames after it reaches 0: with 84's frame on a frame with no
fall, at 2F + 1 frames after it (F 1, 2, 3 and 30); 84 then 85 goes on 4F + 3 frames after 84, since 85 starts on a
frame with a fall. The music stays the same number all along. A count of 0x8004 is not read as a variable. That the
volume moves in a straight line is a `guess`; what the player does with no current music (the explainer: nothing,
and the wait ends at once) was not run. The engine keeps the fade in `ScriptState::musicVolume`, lowered on the
steps `soundTick` marks, and play's audio scales the field's music by it (O72).

**Command 87** (`confirmed` by `tools/harness/script_loop.py`, from the test-bed script: `87 n` and a cry, each
frame the sound players' counts and the playing bits read and compared with a run of the cry alone; the explainer
named the routine and the player check). One operand, a sequence number read as it is (0x8004 is not read as a
variable). It plays sequence n only if the archive puts n on player 7: n 1138 and 1200, both on player 7 and never
ending, raise player 7's count in 87's frame and keep it up for the 120 frames checked, with one more playing bit; n
1155 (player 2) and 0x8004 play nothing. The script goes on in the same frame. All five uses in the ROM (1138, 1139,
1142, 1143, 1200) name never-ending sequences on player 7; three follow an 81. By the explainer's reading the game
keeps n in a sound slot (0x0A) for a later command (`likely`; not looked at). The engine plays it as 73 does, on
player 7 only, and fails without the sounds' lengths.

**Commands 776 and 777** (`confirmed` by `tools/harness/script_standin.py`, from the test-bed script: the case's
commands and a cry, the people's records read at the cry and later; the explainer named the routines and the slot).
776 has two values, a tile's x and z: Route 202's scene runs `776 189 818`, then 94 on 0xF1, 95 and 777. 776 takes the
first free person record (the third in the rival's house) and makes a person there with look 0x2000, the tile given
(also as its drawn tile), and status bits 0x200 and 0x40000 set besides the in-use bit; 0x8004 at 4 in x's place
gives the same tile. Special object 0xF1 then names it: 94 on 0xF1 with one walk left moved it to (3, 9), with no
error, and the cry came 21 frames after the 73 as for a walk of the test-bed person, whose record did not change.
777 has no operands and frees the record again. Both go on in their own frame. The explainer reads 0x200 as hidden
and 0x2000 as no sprite. 776 leaves the camera on the player; **102** makes the same person and puts the camera
on it, and **103** frees it and puts the camera back on the player (`confirmed` by `tools/harness/script_camera.py`:
the camera's followed address, at the field system's camera (+0x24) +0x54, is the player's record after 776 and the
record two on after 102, and its x and z (+0x48, +0x50) are the stand-in's tile after a walk of 0xF1 three tiles left;
after 103 it follows the player again). 777 with no 776 before it stopped the test-bed script
(no cry in 40 frames); the explainer reads a stale pointer there. The engine keeps `ScriptState::standIn` and
passes each change to the field, which adds a hidden person with look 0x2000 at the tile, moves it for 94 on 0xF1 and
removes it at 777; after 102 the scene's focus is that person until 103. 94 on 0xF1 or 777 with no stand-in fails.

**Commands 817 and 818** (`confirmed` by `tools/harness/script_raise.py`, from the test-bed script with the test-bed
person's id set: the case's commands and a cry). No operands. 817 raises every person
whose id is 0x20 or 2: her height (+0x74) becomes 9 tiles (9 << 16), her +0x68 18, and 0x2000 is added to her status;
nothing else of her first 0x80 bytes changes, nor the player's, and a person with another id is left as she was. 818
takes 0x2000 off again and leaves the height. Each goes on in its own frame. The engine
sets the height of those people to 9 tiles at 817 and treats 818 as 814.

**Command 213** (`confirmed` by `tools/harness/script_number.py`, from the test-bed script: `213 b v` and a cry
after its 73, the routine that puts a string in a message buffer watched). A byte, the buffer, and a value (a number
or a variable's). The buffer gets the value's decimal digits, codes 0x121 + digit, with no leading zeros: 0 gives one
digit and 65535 five. It goes on in the same frame. 213 is in 60 places; the lab's script runs it after 286. The
engine sets the buffer to `Text::Number` with the value, and play shows the digits.

**Command 757** (`confirmed` by `tools/harness/script_number.py`, run as for 213; the explainer named the routine). A
byte, the buffer; a 4-byte number; a byte style; a byte count of digits. With style 1 the buffer gets spaces (code
0x1E2) before the digits up to the count (1234 in 6: two spaces, then 1234; 120,000 in 6: no space); with style 2,
zeros (0x121): 001234. With style 0 it gets the digits alone whatever the count (1234 with 6; 0 with 3), and with style
3 too (7 with 4). With more digits than the count (1,234,567 in 3, style 1) it got a code that is no digit (0xE2) and
then 6 and 7. It goes on in the same frame. All 20 uses in the ROM are in one file, with counts of 6. The engine sets
the buffer to `Text::PaddedNumber` with `ScriptState::bufferNumbers` (value, count, padding), and fails on more digits
than the count or a style past 3, whose text is not known. Play does not show such a buffer yet (O136).

**Commands 408 and 286** (`confirmed` by `tools/harness/script_party_dex.py`, from the test-bed script with
Turtwig and Piplup given by 150 first, and a cry of the result plus 1 after its 73, or the result copied to a saved
variable; the explainer named the routines). **408** has two variables: the first holds a party index, the second
gets that member's species, 0 for an egg (the section B +0x10 bit 30 set): 387 and 390 for members 0 and 1. A number
in the first variable's place (`408 1 0x8001`), an index past the party or an empty party reach the error routine and
give 0; the engine fails there. **286** has one variable, which gets how many species the Pokédex has seen (the bits at
the Pokédex + 0x44, block 0 + 0x136C) that have a regional number ([species.md](species.md), Regional Pokédex): 7
for 387-393, 2 for 387, 25, 1 and 151, 0 for 1, 151 and 493, 100 for 387-493 and 210 for all 493. Both go on in their
own frame, but 286 takes CPU time for each seen bit: with 29 bits set the script goes on 2 frames later, with 33 3,
with 107 11, with all 493 42. The engine answers 286 in its own frame (O89). In play, 408's party is the played party
(no eggs yet) and 286 counts play's seen bits.

**Command 375** (`confirmed` by `tools/harness/script_watch.py`, from the test-bed script with 0, 1 or 2 Pokémon given
by 150 first and a cry of the variable after; the explainer named the routine). One variable, which gets the party's
size: the word before party entry 0 (save section 2 + 4, RAM 0x0227E24C), eggs counted by the explainer's reading
(`likely`, not run with an egg). It goes on in its own frame. Jubilife City's arrival script (file 2, entry 1) runs it
after 333 and compares the size with 4 and 3. The engine answers from the party's species list, and fails with no
party.

**Commands 154, 214 and 197: field moves** (`confirmed` by `tools/harness/script_fieldmove.py`, from the test-bed
script with Turtwig and Piplup given by 150 first; the explainer named the routines). The field-move scripts are the
common file 409 (numbers 10000 on): facing scripts for Cut, Rock Smash, Strength, Rock Climb, Surf, Defog and Waterfall,
and the party menu's. They find the member with the move (154), name it (214) and show it (197) before the move's own
command. The field starts 10003, 10004 and 10006 from the faced tile ([field-movement.md](field-movement.md), Facing a
field move's tile).

| Id | Operands | Does |
|---|---|---|
| 154 | variable, value M | The variable gets the lowest party slot whose Pokémon knows move M, eggs skipped, or 6 for none (also with no party). M may be a variable. Fainted members are not skipped by the explainer's reading (`likely`, not run) |
| 214 | u8 buffer, value V | The buffer gets the name of the Pokémon in party slot V, a number or a variable. V past the party calls the error routine and reads the empty slot |
| 197 | value V | Shows the cut-in of the Pokémon in slot V, a number or a variable, plays its cry 73 frames after 197 and lets the script go on 122 frames after it. One run in six went on at 121, its cry at 72, and the same case with V from a variable did not: a frame of jitter, not a rule (O92). V past the party calls the error routine and cries species 0 |

154 and 214 go on in their own frame. The engine answers 154 from `Input::partyMoves` and `partySpecies` (an egg is
species 0) and fails with no moves given; 214 puts `Text::MemberName` with the slot in the buffer; 197 keeps
`ScriptState::cutIn` (slot, species, frames) for whoever draws it, asks for the cry at frame `cutInCryFrame` and holds
its script `cutInFrames`. 214 and 197 fail on a slot past the party. Play gives the played party's moves and shows
the member's nickname for 214's buffer.

**Command 670: the break of Cut and Rock Smash** (`confirmed` by `tools/harness/script_break.py`, from the
test-bed script with 0x8005 at 0xBEEF before 670, read each frame at RAM 0x022A6572; the explainer named the routines).
Operands a kind K (a value) and a variable V. Cut's script (file 409, entry 0) gives K 0, Rock Smash's (entry 1) 1,
and file 215 gives 2. 670 sets V to 0 (with K 1 and 2 in the next frame, before the script goes on), lets the script go
on the next frame, and sets V to 1 92 frames after 670, for every K. K 3 calls the error routine and leaves V alone.
The scripts then wait on V themselves, counting a frame (command 3) between looks, and remove the tree or rock with
101. By the explainer's reading (`likely`, not run) K picks the effect from a table and the effect is placed on the
tile the player faces (a `guess`). The engine keeps `ScriptState::breakEffect` (kind, variable, frames) for whoever
draws it and sets the variable `breakFrames` (92) frames after 670; it fails on K past 2. Nothing draws the break (O92).

**Command 192: Surf** (`confirmed` by `tools/harness/script_surf.py`, from the test-bed script: Turtwig given, the
player warped by 190 to Twinleaf beside its pond, facing a tile of behaviour 0x10, then `192 0`; the explainer named
the routines). One operand, the party slot, a value or a variable (the scripts give 0x8000 or 0x8004). Frames from 192:
the cut-in's cry, of the slot's species, at 75; the player's state, two words that read 2 from then on (RAM 0x0227F4C0
in the save's block, and 0x022A6454, the player record + 0x1C by the explainer's reading), at 125; the player on the
faced tile at 141; the script going on at 143. The movement on the water that follows is in
[field-movement.md](field-movement.md), Surfing.
The engine runs 192: `ScriptState::mount` (slot, species, frames, kind) starts the cut-in (`cutIn`) 2 frames in, so its
cry falls at 75, sets `surfAsked` at 125 for the field to make the player surf and hop onto the faced tile, and holds
the script `mountFrames` (143); it fails on a slot past the party.

**Command 191: Rock Climb** (`confirmed` by `tools/harness/field_climb.py`, from the game's own facing script 10003
at walls of 1, 2, 4 and 8 tiles in zones 132, 262, 336 and 469, A pressed to start it and answer YES; the explainer
named the routines and gave the rule, `likely` by its reading, which every run fits). One operand, the party slot, as
192's. The cut-in's cry at 75 (76 in zone 132), then the player moves a tile at a time along the facing: the first tile
at frame F, the second 10 frames later whatever its behaviour, then a tile 8 frames later for as long as the tile ahead
is a climb wall for the facing (0x4B up or down, 0x4C left or right), and last the tile past the wall 16 frames later
(15 in zone 132). The script goes on the frame after the last tile. So a wall of L tiles moves the player L + 1 tiles,
and a wall of 1 moves them 3. F is 141 in two runs, 142 in two and 144 in zone 132 (cry at 76): the engine takes 141.
The player is never surfing. By the explainer's reading (`likely`) no move checks collision. Facing down, and left
along 0x4C, give the same frames. The engine: `MountKind::Climb`, the cut-in at 2, `climbAsked` at 125, when the field
starts `FieldState::climb` (`climbFirst` 16, `climbSecond` 10, `climbStep` 8, `climbLast` 16 frames), each tile on the
ground nearest the player's height; the field drops the mount on the last tile, which 191's wait (`Until::Mount`)
ends on. Nothing draws the climb (O94).

**Command 193: Waterfall** (`confirmed` by `tools/harness/field_climb.py`, from the game's own facing script 10006 at
the waterfall of zone 172, the player surfing on the tile before it, A pressed to start the script and answer YES; the
explainer named the routines). One operand, the party slot, as 192's. Frames from 193: the cut-in's cry at 75; the
player on the tile two ahead, past the waterfall, at 316, going up (from (843, 570) to (843, 568)) or down (the
reverse), with no tile between on the record, still surfing; the script going on in frame 316. Between, in one run going up (`likely`, read once and
not checked by the script): the drawn height (record + 0x74) rises 3.5 units every 2 frames from frame 126 to 252, 14
tiles in all, while the drawn position moves a unit every 4 frames toward the far tile from frame 190, and lands on it
at 316. Nothing draws this yet (O94). Called from the house, with no waterfall, 193 calls the error
routine. The engine runs 193 as 192 with the kind `Waterfall`: the cut-in at 2, `waterfallAsked` at `waterfallFrames`
(316), when the field puts the player two tiles ahead on the ground there nearest their height, and the script held
315 frames, so that it goes on in frame 316.

**Commands 195 and 196: Flash and Defog** (`confirmed` by `tools/harness/script_weather.py`, from the test-bed script:
a warp (190) to a zone's first warp tile, then 195 or 196; the explainer named the routines). No operands. Both write 0
to the zone's weather word, the u16 at block 0 + 0x53A (RAM 0x0227F496, the record of the zone word + 0x66), and go on
the next frame (one frame, in the house). Entering a zone by a warp sets that word to the zone header's byte 0x14
([encounter-tables.md](encounter-tables.md)): 12 zones with values 1 to 29 checked, and 0 in the house. After 195 or 196
in zones 219 (14) and 212 (29) it reads 0. What each value draws (darkness, fog, rain and so on) is not read, nor
whether walking into another zone's cell sets the word as a warp does, nor how flags 0x97A and 0x97B (464, 465) act on
entering a zone again (O95). The engine: `FieldState::weather`, set from the header by `FieldWorld::enter`, and 195
and 196 set `ScriptState::clearWeather`, on which the field sets the weather to 0; nothing draws the weather (O95).

**Commands 659, 646, 647, 648 and 638** (`confirmed` by `tools/harness/script_event_counts.py`, from the test-bed
script with `40` setting the event variable first and the answer cried after its 73; the explainer named the
routines). Each has one variable out and goes on in the same frame. **659** gets event variable 0x4049 as it is: 0,
7 and 300 came back as set. **646**, **647** and **648** get event variables 0x4054, 0x4047 and 0x4048 the same way:
0, a small number and 300 came back as set. **638** gets 1 when event variable 0x4042 is 5 or more, else 0: 0 and 4
gave 0, 5 and 9 gave 1. By the explainer's reading the Underground adds to 0x4049 and 0x4054, and the shop adds 1 to
0x4042 after some purchases (`guess`: the department store's); the engine adds to none of them yet. 659, 646, 647
and 648 are Hearthome City's (zone 86, file 93, entry 14, which now ends; by the explainer's reading a person who
gives an item for each of 11 milestones, `guess`); 638 is the Veilstone Store's (zones 138-140).

**Command 572** (`confirmed` by `tools/harness/script_prop_animation.py`, from the test-bed script: a warp (190) to
zone 105, a Hearthome City zone, then `572 A 4` and a cry; the explainer named the routines). Two values, an
animation A (0 or 1) and a set B (4 in six of its seven uses, 3 in the Battle Tower's), of which the game uses the
low bytes. It plays animation A of the zone's prop of model 0x1F2 and holds the script: sound 0x612 started 4 frames
after the 572 and sound 0x5F1 250 frames after the 572, and the next command ran 316 frames after the 572, for A 0
and A 1 alike. By the explainer's reading the wait is the animation and then sound 0x5F1 to its end, a map without
the prop goes to the error routine, and so does an A other than 0 or 1 (`likely`, not run). In every zone that uses it
(`confirmed` by `tools/harness/field_prop_zones.py`, for A 0 and 1): zones 18, 105, 114, 142, 463 and 516 with set 4
as above; the Battle Tower's zone 327 with set 3, 0x612 at 4 frames, 0x5F1 at 188 and the next command at 254. The
prop's poses go round B times, 62 frames a round, so 0x5F1 starts 2 + 62 x B frames after the 572 and the script goes
on 66 frames after that (`likely` for a set other than 3 and 4, which no script uses). The engine keeps the animation
and its set in `ScriptState::propAnimation` for that many frames and holds the script as long; it refuses an A other
than 0 or 1 and a set of 0. Play draws the prop's poses, B rounds, and the script asks for both sounds
(overworld-view.md, 572's prop).

**Commands 606 and 607** (`confirmed` by `tools/harness/script_prop_rounds.py`, from the test-bed script: a warp to
zone 494, then the case's commands and a cry; the explainer named the routines and the animation, 0x1F0). No operands.
606 starts a looping animation of the zone's prop and goes on in the same frame; zone 494's level script (file 347
entry 1) runs it as the zone loads, in frame F, and a 606 while one runs starts nothing. 607 waits for the end of a
round and parks the animation there: the first round ends at F + 131 and each later one 122 frames after the last,
and a 607 that runs 8 or more frames before an end goes on at that end, 6 or fewer frames before at the next (7 not
run): 607 at F + 0, 157, 241, 245, 249 and 407 went on at F + 131, 253, 253, 253, 375 and 497. A 607 after the park
goes on 6 frames later, and a 606 after the park starts nothing. Their uses are file 347 entries 1 and 9 (zone 494).
The engine keeps the rounds in `ScriptState::propRounds` (the frames since 606, and whether parked), advanced each
frame until parked; 607 fails with no 606 before it, a case no script reaches (`likely`: zone 494's level script
always runs 606 first). Entry 1 now ends; the pass runs entry 9 without the level script, so it stops at its 607.
606 keeps the zone it ran in (`Input::zone`), and entering another zone ends the rounds (`sim::FieldWorld::entered`;
that the game frees them with the zone's props is `likely`, not run). Play draws no animation (O166).

**Command 671** (`confirmed` by `tools/harness/script_shake.py`, from the test-bed script: `671 K`, then a cry; the
explainer named the routines). One value, a shake K, 0 or 1 in all 9 uses (Pastoria City's, zone 120, entries 19 and
20, among them). It shakes the camera with sound 1749 and holds the script: sound 1749 started on the 671's frame,
and the cry ran 131 frames after the 671 for K 0 and 297 frames after it for K 1. The engine holds the script for
those frames and refuses a K other than 0 or 1 (`guess` for the game, not run); it does not shake the camera or play
the sound (O116).

**Command 717** (`confirmed` by `tools/harness/script_weather_set.py`, from the test-bed script; the explainer named
the routines). No operands. The drawn weather becomes effect 26: the weather controller (the field system's +4, then
+0xC) had id 0 (its +4) as 73 started and 26 at the end of the 717's frame, and kept it to frame 120. The zone's
weather word stayed 0, and the script went on the next frame. By the explainer's reading it sets the effect through a
task that waits for the controller to exist (`likely`). What effect 26 draws is not known. Its uses are the T.G.
Eterna Bldg's (zone 75, file 82, entry 0) and one more. The engine keeps the effect in `ScriptState::drawnWeather`;
nothing draws or clears it yet (O95).

**Commands 305-308: the Pokétch** (`confirmed` by `tools/harness/script_watch.py`, from the test-bed script, reading
save section 5 at block 0 + 0x1160, RAM 0x0227F310, after each run; the explainer named the routines and the layout).
Byte 0 holds flags, byte 1 the count of apps, byte 3 + N app N (0 or 1), for N 0-24. The house state, as the states
from the title screen on, has app 0 and a count of 1: a new game starts with it (`likely`, not run from the new game's
first frame).

| Id | Operands | Does |
|---|---|---|
| 305 | none | Gives the Pokétch: sets byte 0 bit 0, and the script goes on 18 frames later than without it, while the touch screen fades out, changes to the Pokétch and fades back (the explainer's reading, `likely`). A second 305 held the script past 240 frames |
| 306 | variable | Gets byte 0 bit 0: 0 before 305, 1 after |
| 307 | value N | Adds app N: byte 3 + N to 1 and the count up by 1, unless the app is there already (307 1 twice counts once). App 3 also sets byte 0 bit 1. N may be a variable. N of 25 calls the error routine, still raises the count, and the script goes on |
| 308 | value N, variable | Gets byte 3 + N: 1 for an added app, 0 for another; N of 25 gave 0 |

306-308 go on in their own frame. Jubilife City's file 2, entry 17 takes the three coupons (124 of items 0x1CC-0x1CE),
runs 305, sets 0x4077 to 2 (the east exit's trigger then lets the player by) and adds apps 0, 1, 3 and 4. The engine
keeps the flags in `ScriptState::watch` and the apps as bits of `watchApps`, app 0 set at the start; it fails on a
second 305 and on N past 24, and holds 305's script `watchFrames` (18) frames. Nothing draws the Pokétch, and play's
save does not carry it (O91).

**Command 80** (`confirmed` by `tools/harness/script_music.py`, from the test-bed script: `80 n` and a cry after its
73, the current music (u16 at 0x021BEB04) read each frame; the explainer named the routine). One u16, a sequence's
number taken as it stands: with 0x8004 at 1098, `80 0x8004` leaves the house's music, 1004. `80 1098` and `80 1002`
make the sequence the current music in 80's frame, for the 60 frames checked, and the script goes on in the same
frame. After a 190 warp, to zone 411 or to the house's own 412, the current music is the zone's again. The 8
sequences 80 names in the ROM (1002, 1069, 1095, 1098, 1144, 1150, 1197, 1198) are all on player 1, the music's, by
the archive's INFO records. On player 7 the explainer reads a fanfare that pauses the music (`likely`, not run); no
script does it. The engine sets `ScriptState::music`; play's audio plays it in place of the zone's music and play
drops it when the player is in another zone (O88); a sequence on another player stops the script.

**Command 81** (`confirmed` by `tools/harness/script_quiet.py`, from the test-bed script: `81 v` and a cry; the
explainer named the routine). One operand, read and not used. The field's music stops in 81's frame: of the bits of
the sequences playing (the word at [0x021CEB80] + 4), the music's (0x10 in the house, the one set as found) clears
at once and stays clear for the 120 frames checked, with v 0 and 0x1234. The script goes on in the same frame. After
81 and a 190 warp to zone 3 a sequence played from the warp to the end of the run (260 frames), most likely the new
zone's music (`likely`: the sequence was not named); the bits of a warp within music of the same kind were not clear
enough to read. The engine sets `ScriptState::musicStopped`; play's audio drops the field's music while it is set,
and play clears it when the player is in another zone.

**Command 100** (`confirmed` by `tools/harness/script_add.py`, from the test-bed script: the case's commands and a
cry, with her template and record changed before 73 starts; the explainer named the routines and the record's
fields). One value (a variable works in its place), a local id. It places one person from the zone's person
templates: the first template with that id whose script (+0xA) is not 0xFFFF. A free object record (status bit 0x1
clear) takes the id (+8), the template's tile x in +0x4C, +0x58 and +0x64 and z in +0x54, +0x60 and +0x6C, positions
+0x70 and +0x78 of tile << 16 + 0x8000, the template's facing (+0xC) in +0x28, and status bits 0x1 and 0x4. Run:
- `100 0` places a second test-bed person at her template's tile; her own record does not move;
- after `390 0 6 7` it places her at (6, 7);
- `100 0` twice places two;
- with her template's flag (+8) set as a flag, or its script at 0xFFFF, or with id 0x7E, nothing is placed;
- the script goes on in the same frame.
A record already in use is taken back instead only when it has status bit 0x02000000, the id at +8 and the zone at
+0x1C: the bit is cleared, +0xC becomes the zone, +0x20 the template's script and +0x1C its flag, and the person does
not move (run on the test-bed person's record with +0x1C 0x19C and +0xC 0x19D; with +0x1C 0x19D a new record was taken). The
explainer's reading (`likely`): a template whose script is 0xFFFF sets that state on a person of another zone that
crosses into the map, which the engine does not model (O69). The engine asks the field (`ScriptState::additions`,
each after the 390 and 392 changes asked before it), and `FieldWorld::place` adds the person as the zone's entry
places them, with the tile and movement of those changes to that template.

**Command 393** (`confirmed` by `tools/harness/script_add.py`: `393 0 2`, `100 0` and a cry; the explainer named the
routine). As 392, for the template's facing (+0xC): the test-bed person's record keeps her facing (+0x24), and the person 100
places from the template has +0x24 and +0x28 2. The engine keeps it with 390's moves (`TemplateMove::What::Facing`).

**Command 439** (`confirmed` by `tools/harness/script_random.py`, with the field generator pinned as 439 starts; the
explainer named the routine). A variable, then n (a value; a variable works in its place). One draw from the field
generator (docs/re/rng.md, G1): the state steps once, and the variable takes the new state's high half % n. Run with
n 10, 7, 1 and 10 through a variable. The script goes on at the next frame. n 0 is not run (the explainer: the
division routine's answer, `guess`); the engine fails on it. The engine draws as 645 does (`Input::fieldSeed`, handed
back in `ScriptState::fieldSeed`).

**Command 440** (`confirmed` by `tools/harness/script_random.py`, as 439; the explainer named the routine). The same
as 439: run with n 10, 7, 100 and 0xFFFF, and 100 through a variable, the generator stepping once and the script going
on at the next frame. Its one use is file 417 entry 1. The engine gives it 439's meaning.

**Command 45** (`confirmed` by `tools/harness/script_random.py`; the explainer named the routine). 44 with the
message's number in a u16 value (a variable works in its place), of which only the low byte counts: `45 0x8004` with
0x8004 at 0x0105 asks the text routine for message 5 and shows the same top screen 120 frames on as `44 5`. It waits
as 44 does.

**Command 392** (`confirmed` by `tools/harness/script_add.py`, from the test-bed script: `392 0 0x0F`, `100 0` and a
cry; the explainer named the routine). Two values (a variable works in their place): a local id and a movement code.
It writes the code to +4 of the first person template with that id, like 390; the person already placed keeps their
own (record +0x14 stays), and the person 100 places from the template has +0x14 0x0F. The script goes on in the same
frame. The engine keeps it with 390's moves (`ScriptState::templateMoves`, `FieldState::templates`).

**Command 335** (`confirmed` by `tools/harness/script_nothing.py`, as 505; the explainer read the routine as empty).
No operands. It changes nothing of the saved flags and variables, and the script goes on in the same frame. Its one
use is file 1117 entry 0, a level script.

**Command 505** (`confirmed` by `tools/harness/script_nothing.py`). One value (a variable works in its place), read
and not used: with 0, 0x1234 and 0x8004, the saved flags and variables do not change, 0x8004 keeps its value, and the
script goes on in the same frame.

**Command 411** (`confirmed` by `tools/harness/script_fit.py`, from the test-bed script: `411 0x8004 s` and a cry of
0x8004, with a party written to save section 2 before 73 starts; the explainer named the routine and the party's
layout). A variable, then a value s (a variable works in its place): the variable takes the count of the party's
Pokémon, slot s left out, that are not eggs and have HP above 0; s of 6 or more leaves none out. The party in save
section 2: +0 the capacity, +4 the count, slots of 0xEC bytes from +8; a slot whose u16 +4 has bit 0 set is read
unencrypted, the HP is the u16 at +0x8E, and with PID 0 the egg bit is bit 30 of the word at +0x38; bit 2 of +4
(a slot marked bad) also reads as an egg. Run with slots (HP 20), (HP 0), (egg, HP 15): s 6 gives 1, s 0 gives 0,
s 1 gives 1; with the second at HP 5, s 6 gives 2 and s 1 gives 1; with the first marked bad, 0; with no party, 0; s
through a variable. The script goes on in the same frame. The engine takes `Input::fitSlots`, one bit per slot, which
play gives from the party's HP (no eggs are played yet).

**Command 281** (`confirmed` by `tools/harness/script_virus.py`, from the test-bed script: `281 0x8004` and a cry
of 0x8004, with 0x8004 at 0x77 and a party written to save section 2 as for 411 before 73 starts; the explainer named
the routine and the byte). One operand, a variable: 1 if any slot within the party's count has a non-zero byte at
slot +0x82, else 0. Run with three plain slots: 0; slot 0 or slot 2 at 1: 1; a single slot at 0x10: 1; the marked
slot an egg, or at HP 0: 1; a marked slot past the count: 0; no party: 0. The script goes on in the same frame. With
PID 0 the slot's sections are stored in the order A-D, so +0x82 is section D +0x1A; that it is section D +0x1A in
every order is `likely` (saves.md has seen one order). That the byte is the Pokérus mark is a `guess`. The engine
takes `Input::infected`, which play reads from the save's party (section D +0x1A); caught Pokémon have no mark.

**Command 354** (`confirmed` by `tools/harness/script_virus.py`, from the test-bed script: `354` and a cry; the
explainer named the flag). No operands: it clears flag 0x961. With flags 0x960, 0x961 and 0x962 set, 0x961 is clear
at the cry and the other two stay set; with 0x961 clear it stays clear. The script goes on in the same frame.

**Commands 352, 353, 463, 464 and 465** (`confirmed` by `tools/harness/script_moveflags.py`, from the test-bed script
with chosen flags set as 73 starts and a cry of 0x800C plus 1 after; the explainer named the flags). Each works on one
saved flag and goes on in its own frame. 463, 464 and 465 take a mode byte: 0 clears the flag, 1 sets it, 2 reads it
into the variable that follows (1 or 0), and 3 calls the error routine and changes nothing; their flags are 0x962
(463, the Strength script's), 0x97A (464, Flash's) and 0x97B (465, Defog's). 352 reads flag 0x961 into a variable, and
353 sets it (354 clears it). By the explainer's reading (`guess`): 0x962 lets the player push boulders, 0x97A and 0x97B
keep a zone lit or clear, and some part of the field clears them on a zone change. 0x961 is set while a partner
trainer walks with the player (`likely`, the explainer's reading: the scripts that start and end a walk together set
and clear it, the white-out clears it, the party is healed after each battle while it is set, and Teleport and the
Escape Rope are refused, which `field_party_use.py` confirms for Teleport); the engine names it `kCompanionFlag`. The engine sets
and reads the flags as the game does and fails on a mode past 2; the field does not read them yet (O93).

**Commands 358 and 359** (`confirmed` by `tools/harness/script_flag964.py`, run as `script_moveflags.py` runs 352 and
353; the explainer named the flag). 358 reads flag 0x964 into the variable that follows (1 or 0), and 359, with no
operands, sets it; neither changes flags 0x963 or 0x965, and each goes on in its own frame. The ROM uses 358 in 7
entries of files 48, 236, 239, 240, 286 and 456. 0x964 is set once the player has entered the Hall of Fame: the
trainer card shows its Hall of Fame fields only with it set (trainer-card.md, `confirmed`), and by the explainer's
reading (`likely`) the Hall of Fame's own command sets it and nothing clears it, no script uses 359, and the 358s
are in places open after that. The engine names it `kFameFlag`.

**Command 438** (`confirmed` by `tools/harness/script_period.py`, from the test-bed script: `438 0x8004` and a cry of
0x8004, with the hour changed before 73 starts; the explainer named the routine, the hour and the table). One
operand, a variable, which takes the period of the day of the game clock's hour (the word at save section 0 + 0x24),
by the byte table at ARM9 0x020E5418:

| Hours | Period |
|---|---|
| 0-3 | 4 |
| 4-9 | 0 |
| 10-16 | 1 |
| 17-19 | 2 |
| 20-23 | 3 |

Run for each hour 0-23. The script goes on in the same frame. The names morning, day, evening, night and late night
are a `guess`. The engine takes the hour from `Input::hour`, and play gives its clock's hour.

**Command 394** (`confirmed` by `tools/harness/script_movewarp.py`, from the test-bed script: `394 w x z` and a cry;
the explainer named the routine). Three values (a variable works in their place): warp w of the zone's event data
(the warp list at the pointer at event data + 0x18, 12 bytes each) gets x at +0 and z at +2, every other byte kept.
Run with `394 1 7 9` and through variables (warp 0 to 3, 4) in the house, whose event data has 2 warps (the count at
+8). The script goes on in the same frame. After a `190` to the house's own zone the warp is back where the event
file has it: the move lasts until the zone's events are read again. By the explainer's reading w is not checked
against the warp count, as for 645 (O68). That a walk onto the new tile takes the warp, and not one onto the old, is
`likely` (the game looks warps up in that list); the engine keeps the moves in `FieldState::movedWarps` and the
field rules take moved warps 0-7 there (O71).

**Command 645** (`confirmed` by `tools/harness/script_warps.py`, from the test-bed script: `645 a b` and a cry, with
the player's tile set in the location record before 73 starts and the field generator pinned as 645 starts; the
explainer named the routine, the table and the cases). Two values (a variable works in their place), a and b. It
picks one destination zone D and writes it to the zone field (+4) of warps 0-3 of the zone's event data (the warp
list at the pointer at event data + 0x18, 12 bytes each), all but one warp S kept by the player's tile (the field
system's location record, at +0x1C: tile x at +8, z at +0xC):

| Player's tile | Warp kept |
|---|---|
| x 11, z 1 | 0 |
| x 11, z 20 | 2 |
| x 11, other z | none |
| x 20 | 1 |
| other x | 3 |

D: a of 3 or more gives 270 with no draw; else b of 30 or more gives 268 with no draw; else a draw from the field
generator (docs/re/rng.md, G1) % 100 below 25 gives 269 after one draw; else a second draw % 6 picks from row a of
the table at ARM9 0x020EABFC (3 rows of 6 u16: 271, 272, 273, 518, 519, 520; 521-526; 527-532). Run with a 0 and 1,
the draws pinned to each case, a 3, b 30, each of the five tiles, and a and b through variables; the table was read
from memory. The script goes on in the same frame. The game writes the four records whether the zone has them or not
(the house has two warps, and the bytes after them changed); the engine changes only the zone's own warps (O68). The
explainer's reading (`likely`): the change lasts until the zone's event data is read again, as with 390; that D is a
zone the warp leads to, from the same arrival, is how the engine reads the field (+4 is the zone in
[events.md](events.md)). The engine draws from `Input::fieldSeed` and hands the new state back in
`ScriptState::fieldSeed`, which play puts in the field generator; it asks the field (`ScriptState::warpChanges`), and
`FieldWorld::place` keeps the changes in `FieldState::warps` until the zone's people are placed again, which the
step's rules read as `warp0`-`warp3`.

**Command 484** (`confirmed` by `tools/harness/script_frontier_byte.py`, from the test-bed script: `484 0x8004` and a
cry of 0x8004, with the byte written before 73 starts; the explainer named the routine and the byte). One operand, a
variable, which takes the byte at save section 23 + 0xBDB (0xADC + 0xFF), whole: 0 as found, and 0, 1, 2, 5, 0x80 and
0xFF written there each came back. The script goes on in the same frame. Its one use, file 367 entry 12, branches on
0 against the rest. What the byte means is not known; that it marks a saved Battle Frontier challenge is a `guess`.
The engine takes the byte from `Input::frontierByte` and fails without it; play gives the byte of the save it
started from, or a new game's 0 (`apps::giveFrontier`).

**Command 480** (`confirmed` by `tools/harness/script_frontier_prize.py`, from the test-bed script: `480 0x8004` and
a cry of 0x8004, with save section 23 changed before 73 starts; the explainer named the routine, the values and the
decision). One operand, a variable, which takes 0 to 6 from N, the u16 at section 23 + 0 (record 0, the Battle
Tower's best streak by rule 0; saves.md), and the bits of the u16 at section 23 + 0x95C. The streak has three tiers,
from 20, 50 and 100, each with a bit that ends it (13, 0 and 1) and a bit that picks its second answer (14, 2 and 3):
- with all three ending bits set, or N below 20, the answer is 0;
- otherwise the first tier whose ending bit is clear gives 1, 2 or 3, or 4, 5 or 6 with its second bit set, as long
  as N reaches the tier; a tier N has not reached gives 0.
Run: N 19 with no bits, 0; 20, 1; 20 with bit 14, 4; 20 with bits 13, 0 and 1, 0; 49 with bit 13, 0; 50 with bit 13,
2, and with 2 as well, 5 (and N 0xFFFF the same); 99 with bits 13 and 0, 0; 100, 3, with bit 3 as well, 6, and with 1
and 3 as well, 0; 100 with bits 13, 0, 14 and 2, 3; 200 with bits 0 and 1, 1. The script goes on in the same frame.
That the tiers are prizes for the streak, the ending bits marking one given, is the explainer's `guess`. Its uses
are file 367 entry 21, twice, branching on 0, 1 and 2. The engine takes N from `Input::towerBest` and the bits from
`Input::frontierMarks`, and fails without them; play gives those of the save it started from, or a new game's
zeros (`apps::giveFrontier`).

**Commands 709 and 721** (`confirmed` by `tools/harness/script_frontier_clear.py`, from the test-bed script: the
command and a cry, with every byte of save section 23 at 0xFF before 73 starts, and the save's blocks compared at 73
and at the cry; a run with no command between changes no byte; the explainer named the routines). Values, not
variables only (a variable works in their place). Record id n is the u16 at section 23 + 2n (saves.md).
- 709 A B, with A 0-2 and B 0 or 1, zeroes records 0x0B + 8A + 4B and 0x0D + 8A + 4B, the Battle Factory's last
  streak and trades for A and B ([records-screen.md](../design/records-screen.md), The Battle Frontier's record), and
  clears bit A + 4B of section 23 + 0x1618.
- 721 A, with A 0-2, zeroes record 0x23 + 12A, the Battle Hall's last streak, and clears bit A of section 23 + 0x161C.
- Neither changes any other byte of the blocks, and the script goes on in the same frame.
- With A 3 neither reached the cry in 60 frames, with the section at 0xFF, 0 or 1. The explainer's reading
  (`likely`, not run): A 3 clears records of id 100 or more (0x66 or 0x68, 0x6A, and one from 0x72-0x7B), whose
  routine calls an address that holds that routine only while a Battle Frontier overlay is loaded; on the field it
  lands in another routine's exit and the game goes astray, before section 23 is read.
That the bits mark a challenge under way is the explainer's reading (`likely`; records-screen.md). Their uses are
file 376 entry 2 (709, A and B in 0x40B8 and 0x40B9) and file 377 entry 2 (721, A in 0x40BB), each after a save and
a message. The engine keeps what they clear in `ScriptState::frontierClears` (a bit per record id below 0x64, and the
bits cleared from + 0x1618 and + 0x161C), and refuses A 3 and B past 1. Play shows the Battle Frontier's records with
the clears made (712, the trainer card's stars) and writes them, and the bits, into the save (`Game::saveBytes`).

**Commands 725 and 732** (`confirmed` by `tools/harness/script_frontier_clear.py`, as 709 and 721; the explainer
named the routines). One value each, A, 0-2:
- 725 A zeroes records 0x47 + 8A and 0x48 + 8A, the Battle Castle's last streak and points (records-screen.md),
  sets records 0x4B + 8A, 0x4C + 8A and 0x4D + 8A to 1, and clears bit A of section 23 + 0x1620;
- 732 A zeroes record 0x5F + 2A, the Battle Arcade's last streak, and clears bit A of section 23 + 0x1624;
- no other byte of the save's blocks changes, and the script goes on in the same frame; with A 3 neither reached the
  cry in 60 frames, as 709 and 721 (the explainer reads the same overlay call, `likely`).
Their uses are file 378 entry 2 (725, A in 0x40BD) and file 379 entry 2 (732, A in 0x40BE), each after a save and a
message. The engine keeps them in `ScriptState::frontierClears` with 709's and 721's (`ones` for the records made 1),
and play shows and saves them as it does those.

**Command 803** (`confirmed` by `tools/harness/script_clock_passed.py`, from the test-bed script: `803 0x8004` and a
cry of 0x8004, with the stamp written before 73 starts; the explainer named the routine, the clock and the stamp).
One operand, a variable, which takes 1 when two minutes have passed since a stamp: the clock in seconds since
1 January 2000 (as the save's clock fields count; 0x30E91FDB, 2026-01-01 12:06:51, in the house state) less the u64
at the field system (the script context + 0x80) + 0xC4 is 120 or more, and 0 otherwise. Run: the stamp as found, 0,
gives 1; the clock less 120 and 121, 1; less 119, 0, and -5, 0. The script goes on in the same frame. What writes the
stamp is not known (O171). Its one use is file 423 entry 4, which branches on 0. The engine answers from
`Input::clockSeconds` with a stamp of 0 and fails without the clock; play gives its date and hour as seconds.

**Command 522** (`confirmed` by `tools/harness/script_vs_seeker.py`, from the test-bed script in the house: the
charge set, then 522 and a cry of its answer; the explainer named the routine). A variable for the answer. It is the
Vs. Seeker's check: file 498 entry 0 (script 8950), which the game runs when item 443 is used. Variable 0x4033 is the
charge. Under 100 (0 and 99 run) the answer is 1 and the charge is kept; at 100 with no trainer near (the house) the
answer is 2 and the charge stays 100. Either way the script goes on 7 frames after 522. By the explainer's reading
(`likely`, not run): the game counts the field's people within 7 tiles across and from 7 tiles up to 6 down whose
kind is a trainer's; with any it gives 0, plays field effect 0x200 and sound 0x620, and resets the charge to 0. Then
each trainer not yet beaten reacts, and each beaten one reacts and is set for a rematch when one draw mod 100 is
under 50, and the answer is 3 if none reacted. The charge gains 1 for each step the player takes with the item in
the bag, up to 100. The engine makes the answers 1 and 2 (`Input::seekerTrainers` counts the trainers near) and
fails with trainers near or no count (O175).

**Command 556** (`confirmed` by `tools/harness/script_dex_genders.py`, from the test-bed script: 556 and a cry,
with save section 7 + 0x318 at 0 and the save's blocks compared at 73 and at the cry; the explainer named the routine
and the byte). No operands. It sets the byte at section 7 + 0x318 (block 0 + 0x1640) to 1, the Pokédex's gender page
([pokedex.md](pokedex.md), The save), changes no other byte, and goes on in the same frame; a second 556 leaves the
same. Its one use is file 476 entry 1. The engine sets `ScriptState::dexGenders`, which play loads from the save and
writes back.

**Command 702** (`confirmed` in part by `tools/harness/script_stars.py`, from the test-bed script: `702 0x8004` and a
cry of 0x8004, with flags and save section 23 changed before 73 starts; the explainer named the routine and the
counts). One operand, a variable, which takes a count of 0 to 5, one for each of:
1. flag 0x964 set;
2. 482 or more species marked in the Pokédex (`likely`, not run);
3. any of the u16 values at save section 23 + 0, 4, 8, 12 and 16 (indexes 0, 2, 4, 6 and 8) at 100 or more;
4. any of flags 0x968 to 0x96C set;
5. the record at save section 12 + 0x50 at 4, by the game's own test (`likely`, not run).
Run: as found, 0; flag 0x964, 1, and with 0x96A as well, 2; each of 0x968 to 0x96C alone, 1; 100 at index 0, 2, 4, 6
or 8, 1, and at index 1 or 9, 0; 99 at index 4, 0; flags 0x964 and 0x969 with 100 at index 4, 3. The script goes on
in the same frame. That these are the stars of the trainer card is a `guess`. The engine counts the flags from the
script state and takes the other three from `Input::savedStars`, and fails without it (O67).

**Commands 582, 93, 396 and 794** (`confirmed` by `tools/harness/script_spear_pillar.py`, from the test-bed script in
the house: `40 0x800C 7`, the command and a cry of 0x800C; the save's blocks and both facings read at 73 and at the
cry; the explainer named the routines). Spear Pillar's scripts (file 236 entries 3 and 4) use all four.

| Id | Operands | Does |
|---|---|---|
| 582 | variable | Gives 12, whatever the state; in its frame, no byte of the save changed |
| 93 | none | Calls the sound-scene routine (0x02004550) with 0x3F, which by the explainer's reading loads a set of sounds and plays none; the script goes on at the next frame, no byte changed. The engine keeps no sound scenes (O176) |
| 396 | id, facing (values) | The person with the id, 255 the player, faces that way at once, with no step: `396 0xFF 2` turned the player from up to left, `396 0 3` the test-bed person from down to right, in its frame |
| 794 | species (a value) | Marks the species seen: `794 483` set bit 2 and `794 484` bit 3 of Pokédex + 0x80 (the seen bits at + 0x44, [pokedex.md](pokedex.md)) and changed no other byte; the next command runs 3 frames later. The game makes a level-50 Pokémon of the species to register it, by the explainer's reading; for species with genders or forms the first-seen bytes would be written too (not run: the ROM uses 794 only for 483 and 484, which have neither) |

The engine gives 12 for 582 and waits a frame for 93. 396 adds to `ScriptState::turns`, which the field applies
after the step, and fails on an id no one present has. 794 adds to `ScriptState::seenSpecies` for play to set in the
Pokédex's seen bits, which play does not do yet (O177), and the script waits 3 frames. With them, Spear Pillar's entries 3 and 4 no
longer stop at a refused command; they run past the pass's 64 frames, at 525's effect.

**Command 391** (`confirmed` by `tools/harness/script_place.py`, from the test-bed script: `391 id x y z facing` and
a cry; the explainer named the routine). Five values (a variable works in their place): an id (255 the player), a
tile x, a height y in half tiles, a tile z and a facing. It puts the person there at once: tile x and z (+0x64, +0x6C)
take the values and +0x70 and +0x78 each value << 16 + 0x8000, the facing (+0x28) takes the value with the old one in
+0x30, and the height stays on the floor. Run on her and on the player with x + 2 and z + 1 and facing 3. The script
goes on in the same frame. That y is written as y << 15 and then moved to the ground under the tile, that it ends a
walk in progress, and that the game does not check the id names someone, are the explainer's reading (`likely`).
The engine asks the field (`ScriptState::placements`, made by `FieldWorld::place`), which fails for an id no one
present has and does not end a scripted walk (O62).

**Command 568** (`confirmed` by `tools/harness/script_room.py`, from the test-bed script: `568 kind 0x8004` and a
cry of 0x8004, with save section 27 changed before 73 starts; the explainer named the routine, the group and the
table). Its operands are a kind (a value) and a variable. It reads group 1 of section 27, four entries of 0x30 bytes
from +0x18C, with 566's layout (kind at +0, count at +1), and writes the variable; the script goes on in the same
frame. The group has room when: no entry of the kind has count 0, and either an entry of the kind has count 3 or more,
or, with no entry of the kind, some entry is empty (kind 0) or has count 3 or more. With no room the variable gets 0. With
room it gets 1, except for kinds 2, 7, 11, 13, 14 and 19, which give the byte at section + 0xB7C, 0xB4C, 0xB7A,
0xB56, 0xB88 and 0xBA6 as it is (5 gives 5). Kind 6 gives bit 0 of save section 5's byte 0, the Pokétch given (305
sets it): 1 set, 0 clear. Kind 9 gives 1 when section 14's record 0 is in use (its u32 0x2345, as 302 asks) and 0
when it is empty (0x1234); with no room both give 0 whatever the bit or record (the explainer named both checks).
Kind 0 or past 19 reads outside the game's table (the explainer's reading, `likely`); the engine fails on those. What
writes the six bytes is not known. The engine answers kind 6 from `ScriptState::watch` and kind 9 from
`Input::usedRecords`, which play does not give yet (O73), so Jubilife TV's level script (file 12 entry 3) still
fails in play; the Pokétch Co.'s (file 8 entry 4) works.

**Command 210** (`confirmed` by `tools/harness/script_names.py`, as for 209). Its operands are those of 209, the
second a bag pocket, 0-7, as 128 gives it. It puts entry `pocket` of message bank 396, the pockets' names, into buffer
n: 210 with 3 reads entry 3, and with a variable 128 set from a Potion, entry 1. It goes on in the same frame. That
each name starts with the pocket's sign between two colour commands is the explainer's reading (`likely`); the engine
draws the sign and the letters, not the colour (O35).

**Command 211** (`confirmed` by `tools/harness/script_names.py`, as for 209 and 828). Its operands are those of 209.
It puts into buffer n the name of the move a TM or HM teaches, entry `move` of message bank 647 (the moves' names). The
move is the item's halfword in the ARM9's table at 0x020F0BFC, one for each item from 328 (TM01) to 427 (HM08): TM01
gives 264, TM02 337, item 420 15, item 427 431; another item (17) gives 0; with the table's first halfword set to 1, TM01
gives 1. It goes on in the same frame. Play takes the move from that table (`sim::wild::World::machineMoves`).

**Command 679** (`confirmed` by `tools/harness/script_bag.py`, as for 127): an item (a value; a variable works in its
place) and a variable. The variable gets 1 for items 298-313 and 0 for others (297 and 314 give 0), written even when
it held 0xFFFF; the script goes on in the same frame. That 298-313 are the sixteen Plates is the explainer's reading of
the item names (`likely`).

**Command 674** (`confirmed` by `tools/harness/script_mark.py`, from the test-bed script: `674 v` and a cry; the
explainer named the routine and the byte). Its operand is a value (a variable works in its place). With 135 or 136 it
sets byte +0x9D of save section 12 to 1 (section 12 at block 0 + 0x3C60 here: the save's section table at save +
0x2002C, 16 bytes a section); nothing else of the section's first 0xA0 bytes changes. 134 and 137 change none of them.
The script goes on in the same frame. What reads the byte, and what 135 and 136 stand for, is not known.

**Command 133** (`confirmed` by `tools/harness/script_underground.py`, from the test-bed script: `133 a b 0x8004` and a
cry of 0x8004, with save section 12 changed before 73 starts; the explainer named the routine and the bytes). Three
operands: two values (a variable works in their place) that change nothing, and a variable, which takes 1 if any of
the 200 bytes at save section 12 + 0x810 (block 0 + 0x4470) is 0, and 0 if none is. Run: as found, 1; all 200 at 1,
0, with either pair of values; the first or the last of them back at 0, 1. The script goes on in the same frame. That
section 12 is the Underground's and the 200 bytes its goods store is a `guess`; Eterna City's zone 84 uses it. The
engine takes the answer from `Input::storeRoom`, which the play reads from the
save, or gives 1 for a new game.

**Command 586** (`confirmed` by the same run; the explainer named the routine). One operand, a variable, which takes
the low 20 bits of the word at save section 12 + 0x88 (block 0 + 0x3CE8, the trainer card's star word), cut to 16
bits. Run: as found, 0; 0x123, 0xFFF00123 and 0x10123 each give 0x123. The script goes on in the same frame. The game
stops the count at 999,999 (`likely`, read, not run); what it counts is a `guess` (the Underground). The engine takes
the word from `Input::section12Count`, which the play reads from the save, or gives 0 for a new game.

**Commands 713 and 714** (`confirmed` by `tools/harness/script_gym.py`, from the test-bed script: variable 0x404B set
to k, a warp (190) into the Eterna Gym, zone 67, then the command and a cry; the explainer named the routines and the
gym's machinery). The gym keeps a count of turns, 0 to 4, at save section 10 + 0x704, after a kind word of 8 at + 0x700.
- On entering the zone, its level script (file 573, type 2) runs 713, and the gym's set-up then copies variable
  0x404B into the count. Run: with k 0 and 2, 713 runs at frame 15 after the warp, and the block then holds kind 8 and
  count k.
- 713, no operands: sets the kind to 8 and the count to 0; 0x404B is not changed. The script goes on in the same frame.
  Run: in the gym with k 2, the count is 0 and 0x404B 2.
- 714, no operands: below 4, adds 1 to the count and writes it to 0x404B, and the script waits for the gym's turn: the
  player walks to tile (11, 13), the clock's hand turns, and for counts 2 and 3 the player walks on to a side door,
  which opens, a message shows until A or B, and the player walks back (`likely`, read, not run step by step). Run
  from tile (11, 21): k 0 to 1 takes 942 frames and k 3 to 4 338; k 1 and 2 wait for a key. At 4, nothing changes and
  the script goes on 2 frames later.
- Which tiles of x 5-17, z 7-19 can be walked follows a 13 × 13 grid of bytes for each count, rows by z, in overlay 8
  (0x0224CCE8 + 169 × count, the overlay's file offset 0x3388); a non-zero byte blocks the tile. The hook at 0x0224B110
  reads it for the tile ahead. Run: walking up from (11, 21), the player stops at z 19 with count 0 and at z 12 with
  count 1, below the first non-zero byte of column 11. Every tile the map's bit 15 blocks inside the square is
  non-zero in every grid, so whether the hook replaces the map's test there or adds to it cannot be seen.
The engine keeps the count as 0x404B alone: the set-up overwrites what 713 writes on every entry, so 713 changes
nothing. 714 asks the field for the turn (`ScriptState::gymTurn`), and the script goes on in the frame the field ends
it. The field shows it at once (O107). The step rules block a tile the grid for 0x404B blocks, as well as by the map
(`FieldWorld::gymBlocks`; `field_test` walks the ROM's gym as the run above).

**Commands 208, 215 and 448** (`confirmed` by `tools/harness/script_partynames.py`, from the test-bed script: a
Turtwig (387) and a Chimchar (390) given with 150, then the commands and a cry; the explainer named the routines).
- 208: a buffer (a byte) and a party slot (a value; a variable works in its place). The buffer gets the slot's species
  name, message bank 412. Run: `208 3 1` puts entry 390 in buffer 3, and slot 0 through a variable entry 387.
- 215: a buffer (a byte) and a value (a variable works in its place). The buffer gets that entry of message bank 457;
  that the bank names the Pokétch's apps is a `guess`. Run: entries 5 and 7, the second through a variable.
- 448: a variable, then a species (a value). The variable gets 1 if a party member that is not an egg is of that
  species, else 0. Run: 390 gives 1, 393 0, and 390 with that member made an egg 0.
Each command's script goes on in its frame; two 208s or 215s with a 40 between them ran a frame apart, as the
game's pass ran over its frame (`likely`). The engine buffers `Text::SpeciesName` for 208 from `Input::partySpecies`
and `Text::AppName` for 215, and 448 reads the party's species (an egg is 0 there); 208 fails on a slot past the party,
and 208 and 448 with no party given.

**Command 101** (`confirmed` by `tools/harness/script_remove.py`, from the test-bed script: the test-bed person's record's flag word
(+0x1C) set to 1,000 as its 73 starts, then `101 id` and a cry; the explainer named the routines). The operand is a
person's local id (a value; a variable works in its place). The first person present with that id (the test-bed person's record's +0x08,
0 here) has their flag set (flag 1,000 is set after it) and is removed: bit 0 of the record's first word, in use, is
clear. An id no one has changes neither. The script goes on in the same frame. That the sprite goes with the record,
and that the person stays away when the zone is entered again (their flag is set), is the explainer's reading
(`likely`; not run).

**Command 109** (`confirmed` by `tools/harness/script_movetype.py`, from the test-bed script: `109 id code` and a cry
written after its 73, the test-bed person's record read at the cry). The first operand is a person's local id (a value; a variable
works in its place), the second a movement code, taken as it stands (0x8005 is written as 0x8005, not the
variable's value). The person's movement code, their record's +0x14 (the one 685 reads), becomes the code. Codes
14-17 also face her up, down, left or right by the end of the 109's frame; code 48 leaves her facing as it was. The
script goes on in the same frame. With an id no one has (77), the cry does not come in 40 frames: what the game does
then is not known, and the engine fails there. On the player (255) it is not run; the engine fails there too. The
person's own movement by the new code (the people do not move by their codes in the engine) is not modelled.

**Commands 98 and 99** (`confirmed` by `tools/harness/script_pause.py`, from the test-bed script: `98 0` and `99 0`
after its 73, the test-bed person's record read after each). One u16 operand each, a person's local id taken as it stands. 98 sets bit
0x40 of the person's record +0 (0xc021 becomes 0xc061), 99 clears it. Both go on in the same frame. With an id no
one has (77) nothing changes and the script goes on in the same frame. The explainer reads the bit as a pause of the
person's own movement by their code (`likely`, not run); the engine keeps it as `Person::paused`, which nothing reads
yet, since the people do not move by their codes in the engine.

**Command 108** (`confirmed` by `tools/harness/script_keep.py`, from the test-bed script, her person record read
before and after). A u16, a person's local id taken as a value (a variable works), then a byte. 1 sets bit 0x400 of
the person's record +0 (0xc021 becomes 0xc421), 0 clears it; the script goes on in the same frame. With an id no one
has, what the game does is not known; the engine changes no one. The explainer reads the bit as "keep this person
when the zone changes": the zone-change sweep near 0x0206187C removes the people without it (`likely`, not run). A
190 warp removes everyone, the kept person too (seen in the harness). The engine carries kept people across a walk of
one tile into another zone and places everyone anew on a warp. In the ROM the command comes after a 109 that
gives the person movement 0x30, a follower (Movement 0x30).

**Command 701** (`confirmed` by `tools/harness/script_wildbattle.py`: `701 0x8004 0x8005` with 425 and 0x10F in the
variables gives a wild Drifloon at level 15; the battle itself in battle.md, A scripted wild battle). Two values, a
species and a level (its low byte), and a wild battle with that Pokémon; the script waits until it is over. The
result is for 236: in the engine a run or a catch is not a loss, a `likely` (the game's own codes for them are not
measured). A loss neither heals nor whites out: the Valley Windworks' script (file 216, entry 6) runs 235 when 236
gives 0, and sets flag 0xAA8 otherwise. `tests/play_test.cpp` runs that script from the talk: Drifloon at level 15,
a run away, then flag 0xAA8.

**Command 792** (`confirmed` for its operands by `tools/harness/script_wild_special.py`: `792 0x8004 0x8005` with 492
and 0x11E in the variables gives a wild Shaymin at level 30). Two values, a species and a level (its low byte), and a
wild battle with that Pokémon, as 701; the script waits until it is over, and 236 and 700 read the result. By the
explainer's reading (`likely`, not measured) it differs from 701 in marking the foe: party field 0x6E set to 1 (a
fateful encounter, `guess`) and bit 8 of the battle setup's word + 0x18C. Its one use is file 310 entry 2 (zone 562),
with 492 and 30, which now ends. The engine asks for the battle as for 701, without the marks (O165).

**Command 441** (`confirmed` by `tools/harness/script_friendship.py`, from the test-bed script with two Turtwig given
and the second one's friendship, section A +0x0C, set as 441 starts). A variable, then a party slot (a value): the
variable gets that member's friendship. As given it is 70, Turtwig's base friendship; set, it is 160, 60 and 10. It
goes on in the same frame. Floaroma's friendship checker (file 1088, entry 4) runs `583 0x8000; 441 0x800C 0x8000`
and compares the result with 150 and 50. The engine refuses a slot past the party. Play gives the party's friendship,
read from and written to the save's A +0x0C; `tests/play_test.cpp` runs the checker with 160, 150, 60, 50 and 10,
which give three different messages.

**Command 583** (`confirmed` by `tools/harness/script_firstnotegg.py`, from the test-bed script with two Turtwig given
and the egg bit of the first members set as 583 starts). A variable, which gets the first party slot that is not an
egg: 0 with no egg, 1 with an egg in slot 0, and 0 when both are eggs (none found). It goes on in the same frame.
Floaroma's friendship checker (file 1088, entry 4) runs it before 441.

**Commands 550-554, 677 and 403** (`confirmed` by `tools/harness/script_trade.py` and `tools/harness/trade_swap.py`,
from the test-bed script with a level-17 Turtwig given first; the order of a trade's script is the explainer's reading
of Oreburgh's, script file 60 entry 1). An in-game trade ([trade.md](trade.md)):

- 550 has one byte, the trade's number (0-3), and loads its record; 554, no operands, lets it go.
- 552 has a variable, and gives it the species the record's trainer wants: 308 for trade 2.
- 677 has no operands. It opens the party screen to pick a member, and the script waits until it closes. 403 has a
  variable, and gives it the slot picked: 0 with A on the first member, 1 with Right then A, and 0xFF when B leaves
  the screen. In each case 403 starts 23 frames after the press.
- 553 has a party slot (a value). It makes the trade at once (trade.md, The swap), and the next command starts 2929
  frames after 553 starts: 30 to the demo, the demo's 2825, and 74 back to the field.

The trade's script compares 408's species of the slot picked with 552's and runs 553 only when they are equal; 553
does not check. In the engine, 552 or 553 with no trade loaded, and 553 with a slot past the party, fail: the game
then reads a freed block or a member that is not there, and what follows is not known. Play makes the swap on the
step that sees 553 and keeps the request, with the two species and the names the demo shows, until the script goes
on. 677 opens the field menu's party screen, its own prompt and any menu on A not read, and play does not show the trade demo (O104). The traded Pokémon's
save entry is written as trade.md, The swap, has it, and the test saves after the trade and reads the entry back. `tests/play_test.cpp` runs
Oreburgh's trader from the talk to the end with the pick made by the test: with a Machop the trade is made and flag
0x85 set; with a Turtwig there is no trade.

**Commands 180 and 181** (`confirmed` by `tools/harness/script_starter.py`, from the test-bed script: `180`, `181`
and a cry of 0x4030 after its 73; the explainer named the screen, its close and the routine that maps its cursor).
Neither has operands. Route 201's script 12 runs them, once in the ROM, after a fade out and a 101 that takes the
case away. 180 opens the starter screen (overlay 78, `likely`) and the script waits while it is open: with no key
pressed the cry does not come in 600 frames. A pressed every 40 frames takes the screen to its close, and the
script goes on. As it closes the screen maps its cursor to a species: cursor 0 gives 387, 1 gives 390, 2 gives 393
(with the cursor argument set to 1 or 2 as the mapping runs, 181 writes 390 or 393). 181 writes that species to the
saved variable 0x4030 and goes on at once. That the game's screen takes no other cursor (it stops at an assertion),
that 181 without a 180 reads a freed block, and that 180 also reads the text speed and window frame from save
section 1, are the explainer's reading (`likely`; not run). In the engine, whoever runs the screen calls
`script::chooseStarter` with the cursor (O83).

**Command 222** (`confirmed` by `tools/harness/script_starterread.py`, from the test-bed script: 0x4030 set, then
`222 0x8004` and a cry of 0x8004; the explainer named the routine). One operand, a variable, which gets the saved
variable 0x4030 (the starter 181 wrote): 390, 393 and 5 came back as set. It goes on in the same frame. Route 201
runs it before the starter is given and before the rival's battle, whose trainer it picks.

**Command 150** (`confirmed` by `tools/harness/script_gift.py`, from the test-bed script with an empty party: `150
species 5 0 0x800C` and a cry of 0x800C after its 73, the field generator pinned; the explainer named the routines and
the Pokémon's fields). Operands: species, level and item (values), then a variable. It builds a Pokémon of that species
and level holding the item and adds it to the party: 387 became the party's only member, species 387 in its first
entry. The variable gets 1 when it was added and 0 when the party was full (count set to 6: it stayed 6; the
explainer: the Pokémon goes to no box). The next command runs 3 frames after 150, full party or not. The field
generator (0x021BFB14) steps 4 times. What the draws become (the personality value and the IVs) and the entry's
other fields (the player as its trainer, the zone as its met place, ball 4, the Pokédex marks) are
`confirmed` in [saves.md](saves.md), A given Pokémon's entry. Route 201 gives the starter with it. The engine sets
`ScriptState::gift` and holds the script `giftFrames`; play builds the entry with `sim::wild::receive` and lets the
script go on with `script::giftTaken`. The Pokémon holds the item ([saves.md](saves.md), A given Pokémon's entry).

**Command 151** (`confirmed` by `tools/harness/script_egg.py`, from the test-bed script with an empty party, the
field generator pinned; the explainer named the routine and the fields). Operands: a species and a place (values;
species 447 from 0x8004 was given). It gives an egg of the species: built as 150 builds a level-1 Pokémon, with the
same four draws, then made an egg from 2000 and the place ([saves.md](saves.md), An egg's entry). File 71 gives
Togepi from 11 and file 329 Riolu from 10. The next command runs 3 frames after 151. With six in
the party nothing is built or drawn, the count stays 6 and the script goes on in the same frame; no variable is
written either way. The engine reads the party's size from `Input::partySpecies` (151 fails without it), sets
`ScriptState::gift` with the place and holds the script `kGiftFrames`, then until play has taken the egg with
`sim::wild::receiveEgg`. An egg never fights (`battle::able`), and 408 and 410 count it as an egg.

**Command 187** (`confirmed` by `tools/harness/script_naming.py`, from the test-bed script: a Pokémon given by 150
to slot 0, then `187 0 0x800C` and a cry of 0x800C; the explainer named the routines and the fields). Operands: a
party slot (a value; the scripts use 0x4000, 0x8005 or 0) and the variable for the answer (always 0x800C). It opens
the naming screen for that member's nickname, at most 10 letters, and the script waits until the screen has closed.
The screen's prompt is bank 422 entry 1 with the species' name in buffer 0, beside the Pokémon's icon and gender
sign; the name starts empty. The first press only shows the cursor. Its fades and keys (`confirmed` by
`tools/harness/menu_naming_fade.py`, master brightness read each frame, and A pressed from frame 73 or 74; frames
after 187's): both screens are 15 sixteenths toward black 25 frames after 187 (before then the display shows no
picture) and a sixteenth lighter every 2 frames, clear from 55; the screen first reads keys 73 frames after 187 (an A
held over frames 69-72 is lost, over 70-73 taken; the old figure of about 130 was a first press that came later).
After the OK press the top screen darkens a sixteenth every 2 frames from 3 frames on, black from 33, then the bottom
one from 37, black from 67; the field is left black for the script's own fade (every 187 in the ROM follows a 189
and is followed by a 188 or a 17, `tools/re/survey_script_commands.py`). OK with nothing typed gave 1 in the variable, and the nickname and bit 31 of the IV word
(the has-nickname bit) stayed as they were; one letter typed, then OK, gave 0, the nickname that letter and the end
mark, and the bit set. The next command ran 127 frames after the OK press when the name was kept and 128 when it was
written. The explainer reads that a name of only spaces, or the same as the one it started with, is kept too, and
that a name equal to the species' name is written with the bit cleared (`likely`, not run); that kinds other than a
Pokémon's (186's player name, 541 and 625) take other paths; and that the screen has no way to cancel. The game
copies 11 code words from the screen, so the words after the end mark are whatever its buffer held. The engine
sets `ScriptState::naming` for the slot (187 fails for a slot past `Input::partySpecies`) and holds the script until
`nameChosen`, then writes kNameWritten or kNameKept and goes on kNameWrittenFrames or kNameKeptFrames after the frame
that closed it. Play opens its naming screen over the field (`FieldMenus::naming`), and `Game::nameMember` writes a
name with a letter other than a space into the member, the end mark then 0 after it; the save writes it with the bit
([saves.md](saves.md#saving-from-play)). Files 65, 84, 117, 153 and 1064 use it (Eterna's and Hearthome's among them).
The screen's fades, its key timing, icon and gender sign are field-menus.md's (Naming a member).

**Command 369** (`confirmed` by `tools/harness/script_hearthome_lift.py`, from the test-bed script; the explainer named the
routines and the block). No operands. It zeroes the map block in save section 10 (+ 0x700, as for the Eterna Gym,
Commands 713 and 714) and writes kind 2 into its first word: with kind 7 and data bytes of 0x5A written first, the
kind was 2 and the 0x20 data bytes 0 after it, and the script went on in the same frame. Files 96, 97, 99 and 100
(Hearthome) run it alone as a level script. The explainer reads kind 2 as a lift: on entering the zone, the field's
set-up for kind 2 reads data byte 0, which 370 sets to 1 when it raises the lift and 0 when it lowers it (`likely`).
The engine keeps that byte as `ScriptState::liftUp`, which 369 clears; 370's ride is not made (O110).

**Command 752** (`confirmed` by `tools/harness/script_hearthome_lift.py`, as 369; the explainer named the routine).
No operands. It zeroes the map block and gives it kind 10: from kind 7 and data bytes of 0x5A, the kind was 10 and the
data 0, in the same frame. By the explainer's reading (`likely`), the field's next start picks overlay 8 for any kind
but 0 and 9, and nothing reads kind 10 otherwise. Its one use is file 1112 entry 0, a level script. The engine empties
the block, as for 372.

**Commands 367 and 372** (`confirmed` by `tools/harness/script_hearthome_lift.py`, as 369; the explainer named the
routines). No operands; each zeroes the same map block and goes on in the same frame. **367** writes kind 1 and data
byte 0 as 1: with kind 7 and 0x5A data written first, the kind was 1, byte 0 was 1 and the other 0x1F bytes 0.
**372** writes kind 4 and leaves every data byte 0. By the explainer's reading kind 1 is the Pastoria Gym's water
(zone 122, file 125, entry 0 runs 367 on every entry; entries 1-3 run 368, Command 368), and 372 is Veilstone City's
(zone 133, file 137, entry 0; what kind 4 does is not read). The engine keeps the level as `ScriptState::waterLevel`,
which 367 sets to 1 and 369 and 372 clear; the water's drawing and the tiles it covers are not made (O115).

**Command 371** (`confirmed` by `tools/harness/script_hearthome_lift.py`, as 369; the explainer named the routines and
the table). No operands; it zeroes the same map block and goes on in the same frame. It writes kind 3, and data word 0
becomes the 24 bytes of an ARM9 table (at 0x020F04CC in RAM) read as bits, bit i set where byte i is not 0; the other
data bytes are 0. Its one use is file 38 entry 0, zone 35's command file; what reads kind 3 is not looked at. The
engine keeps the word as `ScriptState::mapBlockBits`, from `Input::mapBlockBits`, and fails without it; 367, 369 and
372 clear it (O160).

**Command 368** (`confirmed` by `tools/harness/script_water_switch.py`, from the test-bed script: a warp (190) into
the Pastoria Gym, zone 122, onto a tile, then 368 once or twice and a cry; the explainer named the routines). No
operands. The game searches the player's own tile, not the one in front, for a map prop of model 0xF1, 0xF0 or 0xEF,
the gym's switches, which set the water level byte (save section 10 + 0x704) to 0, 1 and 2. Entry set the level to 1
each time (367). On (9, 15), with no switch, the level stayed 1 and the cry came 2 frames after the 368. On 0xF1 (9,
14) the level became 0 and on 0xEF (3, 6) 2, with the cry 96 frames after the 368; a second press there kept the
level and took 34 frames. On 0xF0 (17, 9) the level stayed 1 and the cry came after 30 frames. Sound 1626 started 2
frames after each 368 and stopped 2 frames before the cry, but not on 0xF0 at level 1. By the explainer's reading
the switches' animation is the 30 frames, then the water's model 0xF2 moves 1.0 a step, 32 steps a level, to the new
height (0, 32.0 or 64.0), and a second press at 0 or 2 moves it one step out and back (`likely`; 2 frames a step
fits the 96 and 34). The engine sets the level at once and holds the script 30 frames, and 2 more a step and 2 at
the end when the water moves; level 0 to 2 or back, 64 steps or 160 frames, is not measured (`guess`). Play finds
the switch on the player's tile (`FieldWorld::propOn`); the field walks the water (field-movement.md, The Pastoria
Gym). Nothing draws the switches or the water or plays the sound (O115).

**Command 401** (`confirmed` by `tools/harness/script_partypick.py`, from the test-bed script with a Turtwig given
first; the explainer named the routines). No operands. It opens the party screen to pick a member, as 677 does, and
the script waits until it closes; 403 then gives the slot picked. B gave 0xFF and A on the first member 0; with an
egg in slot 1, Right then A gave 1, so an egg can be picked. 403 started 22 frames after the press, where it starts 23
after 677. The explainer reads that 401 is 677's screen in another mode: the same prompt, no menu on A, and without
677's check that refuses a member by one of its fields (`likely`; the engine makes no such check for 677 either).
The engine opens the same screen as for 677 ([field-menus.md](../design/field-menus.md), Picking a member), and the
script goes on at the next step after the pick, not 22 frames later (O104). Files 15, 46, 84, 150, 154, 181,
367, 458, 493 and 1103 use it.

**Command 409** (`confirmed` by `tools/harness/script_owner.py`, from the test-bed script: a Pokémon given by 150,
then `409 0x8005 0x800C` with 0x8005 at slot 0 and a cry of 0x800C, the player's trainer id changed as 409 runs; the
explainer named the routine). Operands: a variable holding a party slot, then a variable for the answer. It gives 0
when the low half of the slot's original trainer's id (section A +0x04) equals the low half of the player's
(block 0 + 0x78), else 1: as found 0, with the player's low half changed 1, with only the high half changed 0. The
script goes on in the same frame. The engine reads `Input::playersSlots`, a bit for each slot that play sets the same
way; 409 fails without it or for a slot past the party.

**Command 485** (`confirmed` by `tools/harness/script_records.py`, from the test-bed script: the case's 485s and a
cry, with a record set first in save section 20, decrypted and encrypted again; the explainer named the routine and
the caps' table). One operand, a record id (a plain number: 0x30, 0x31, 0x33, 0x36, 0x39, 0x3A, 0x46 and
0x73-0x75 in the ROM). Game record n
([trainer-card.md](trainer-card.md#records)) counts one more: it becomes n + 1, or the record's cap when n + 1 is not
below it, so a record past its cap falls to it. A record below 0x47 (u32) stops at 999,999,999 when its byte in the
ARM9 table at 0x02100984 (one byte a record) is 1 and at 999,999 when it is 0; a u16 record at 65,535 and 9,999. Seen:
0x31 and 0x46 stop at 999,999, 0x3A stays at 999,999,999 and record 1 went past 999,999; 0x73, 0x74 and 0x75 stop at
9,999. The script goes on in the same frame. The engine keeps the records in `ScriptState::records` (record 1 is
`score`), read from the save when play starts and written back when play saves ([saves.md](saves.md#saving-from-play)),
and the caps from the table (`script::recordCaps`).

**Command 821** (`confirmed` by `tools/harness/script_records.py`, run as for 485 with an 821; the explainer named the
routine). A record id (a plain number), then a 4-byte amount (a plain number). Game record n gains the amount, under
485's caps: record 0x23 from 5 with 100,000 became 100,005, and from 999,999,000 with 999,999 stopped at 999,999,999;
0x31 from 999,000 with 1,000 stopped at 999,999; 0x73 from 9,950 with 100 at 9,999. The sum is taken in 32 bits with no
check: 0x23 from 5 with 0xFFFFFFFF became 4. A record of 0x94 or more calls the game's error routine. It goes on in the
same frame. The ROM's 22 uses all add to record 0x23. The engine adds as the game does and fails on a record past
0x93.

**Command 293** (`confirmed` by `tools/harness/script_rivalbattle.py`, from `battle-jit.dst`, the opening's battle on
Route 201, which script 12 started with `293 0x353`; the explainer named the routines and the steps). One operand, a
value: the trainer, 850-852 in the ROM (Route 201 picks it by the starter 222 read: 387 gives 851, 390 852, any other
850). It starts a single battle with that trainer, and the script waits for the whole battle. With the player's
Pokémon at 1 HP the battle's result is 2 (lost) and the script goes on in that frame: its 236 gives 0, a 161 two
frames later starts the map again, and the script's own fades, 334 and 190 take the player home (zone 414); the zone
stays Route 201 until then, so the game's white-out does not run. With the rival's at 1 HP the result is 1 (won) and
the script goes on 83 frames later, 293 having started the map again and faded in first; its 236 gives 1 and no
161 runs. That 293 also counts a game record (8) and writes the battle back to the save is the explainer's reading
(`likely`). The engine asks for the battle as 229 does (`BattleRequest` with `enemy1` the trainer), and play lets the
script go on after a loss; the 83 frames after a win are not kept (O42).

**Command 235** (`confirmed` by `tools/harness/script_whiteout.py`, from `battle-jit.dst`, the opening's battle lost,
with the script after its 236 rewritten to 235 and an end; the explainer named the routines and the task's steps).
No operands: the game's white-out in place of the script, as a lost wild battle's (battle.md, Losing). Jubilife's
script 4 and Route 203's script 6 run it on the branch a lost scripted battle takes, with no 161 before it. It ran 2
frames after the 236 and the zone became the respawn's inside zone 6 frames after 235: home 414 at (8, 8) with respawn
id 1, the Pokémon Center 420 at (8, 6) with id 2. Then common script 2020 (0x7E4) or 2021 (0x7E5) started, after the
black screen's A press. The party's HP stayed 0 until that script's 334, and 235 took no money (the battle's 2,960
throughout). That it also clears flag 0x961 and sets variable 0x403F to 0, as a lost wild battle does, is the
explainer's reading (`likely`). Run from the field with the map running (the test-bed house), the same task showed its
black screen and started the common script, but the player was not moved: the game runs 235 only after a battle. The
engine sets `ScriptState::whiteOut`; play makes the same white-out as a lost battle's (`Game::whiteOut`) in that frame,
so the 6 frames and the black screen are not kept, as after a lost battle (O44).

**Commands 466 and 469** (`confirmed` by `tools/harness/script_fashion.py`, from the test-bed script; the explainer
named the routines and the layout). The Fashion Case: a block in the save at 0x0202A750's result + 0x7F4 (RAM
0x02282FE8 in the test bed). 466 has two values, an accessory id and a count. Ids 0-60 have 4-bit counts, eight to a
word, id *i* at bits (*i* % 8) × 4 of word *i* / 8. The count is added and capped at 9: id 4 went 0, 1, then 9 after
adding 9. Ids 61-99 change nothing (70 ran); 100 or more stops the game (the explainer's reading, `likely`). 469 has
one value, a backdrop id 0-17. The 18 bytes at the case + 0x28 are by backdrop: 0x12 means not owned, and a new one
gets the number already owned, so the bytes record the order they came in. Backdrop 0 became 0, backdrop 5 became 1,
and a second 469 (0) changed nothing. 18 or more stops the game (`likely`). Jubilife's script 4 gives ten accessories
and three backdrops this way after its battle. The engine keeps both in `ScriptState` (`accessories`, `backdrops`)
and refuses the ids that stop the game. The case is block 0 + 0x4E38 in the save file; play reads it at the start and
writes it when it saves ([saves.md](saves.md#saving-from-play)).

**Command 348** (`confirmed` by `tools/harness/script_badge.py`, from the test-bed script; the explainer named the
routine). One value, a badge 0-7: it sets that badge's bit in the badge byte (block 0 +0x82, 0x0227E232, the
trainer record's +0x1A), which 347 and the money a loss costs read. From 0, badge 0 gave 0x01 and badge 3 0x08; 0 then
7 gave 0x81; a variable holding 5 gave 0x20. Badges 8 and 15 left the byte as it was; the explainer reads 8 or more as
stopping the game (`likely`), and the engine refuses them. Roark's script (file 52, entry 1) gives badge 0 after his
battle. The engine sets the bit in `ScriptState::badgesGiven`, which 347 counts at once; play adds it to the player's
badges in that frame.

**Command 332** (`confirmed` by `tools/harness/script_respawn.py`, from the test-bed script; the explainer named the
routine). One value (a variable works in its place): it writes it as the respawn id ([battle.md](battle.md), Losing;
RAM 0x0227F498), and the script goes on in the same frame. `332 9` changed the id from 1 to 9, and a variable holding
5 wrote 5. Its one use in the ROM is the Cycle Shop's (zone 71, file 78, entry 0), with 9: a loss then wakes the player
in zone 69 at (8, 6), the Eterna City Pokémon Center, with common script 0x7E5 (`confirmed`, the same run). The
explainer reads no check of the id (`likely`). The engine puts it in `ScriptState::respawnGiven`; play makes it the respawn id in that frame.

**Commands 349, 288 and 199** (`confirmed` by `tools/harness/script_counts.py`, from the test-bed script with the
answer cried after its 73; the explainer named the routines). Each has one variable and goes on in its own frame.
**349** gets how many badges the badge byte (block 0 +0x82) holds: 2 for 0x05, 8 for 0xFF, 0 for none. The engine
counts the save's badges with those 348 gave. **288** gets how many species 1-493 the Pokédex has seen (the seen bits
at block 0 +0x136C), with or without a regional number: 2 for species 1 and 6, 493 for all; caught bits alone give 0.
Play counts its seen bits. **199** gets 1 when the player record's state word (the field system +0x3C, then +0x1C) is
1, the bike, else 0: 0 on foot and 0 with 2, surfing. The engine gives 1 while `FieldState::ride` is the bike.

**Command 644** (`confirmed` by `tools/harness/script_unown_seen.py`, from the test-bed script: the list written as
73 starts, then `644 V` and a cry; the explainer named the routines). A variable V gets how many Unown forms the
Pokédex has seen: the count of bytes before the first 0xFF in the 28-byte list at save section 7 + 0x10C, the forms
in the order they were first seen (the explainer's reading). All 0xFF gave 0; 0, 1, 2 gave 3; 27 alone gave 1; 27
bytes gave 27 and 28 with no 0xFF gave 28; 0, 0xFF, 5 gave 1. The script goes on in the same frame, and the game's
error routine was not called. The ROM's 5 uses (files 320, 321, 466 and 467) each stopped the pass and now end.
The engine takes the count from `Input::unownSeen` and refuses 644 with none. Play keeps no Unown forms and gives
none yet (O139).

**Command 113** (`confirmed` by `tools/harness/script_money.py`, from the test-bed script with the answer cried after
its 73; the explainer named the routine). A variable, then an amount of four bytes that is never read as a variable:
the variable gets 1 if the money (save block 0 +0x7C) is at least the amount, else 0, and the script goes on in the
same frame. With an amount of 500, money 499, 500 and 501 gave 0, 1 and 1; with 0x4000, 0x3FFF and 0x4000 gave 0 and
1; with 0x10000, 0xFFFF and 0x10000 gave 0 and 1. It has 48 uses, among them Floaroma Meadow's (zone 256, file 277,
entry 4). The engine reads the money from `Input::money`, which play fills from the player's money each frame.

**Commands 114, 115 and 116** (`confirmed` by `tools/harness/script_moneybox.py`, from the test-bed script, reading
the top screen's BG3 map and the box's tiles 12 frames on; the explainer named the routines). **114** has two
values, a tile x and y: it opens the money box there at once, 10 x 4 tiles numbered from 1 in palette 13 (`114 20 1`
at (20, 1), and 21 and 3 from variables at (21, 3)), in a frame one tile out all round, palette 11 from tile 0x3D9,
the same frame as 705's SAVE info window. The explainer reads that it shows bank 543's entry 18 on the top line and
the money with entry 19 in six digits on the next (`likely`). **115** closes it (BG3 empty again). **116** draws the
amount again: money changed after 114 left the box's tiles as they were, and after 116 they were those 114 draws
with that money from the start. Each goes on in its own frame. The explainer saw scripts use x 20 or 21 and y 1 to
7. The engine keeps the box's tile in `ScriptState::moneyBox`, with a count of 116s; it refuses a box that leaves
the screen and 115 or 116 with no box. The field menus draw it with the menu's window, reading the money as 114
opens it and at each 116.

**Commands 117, 118 and 119** (`confirmed` by `tools/harness/script_coinbox.py`, with script_moneybox.py's run). The
coins box, the money box's twin. **117** has two values, a tile x and y: it opens a box of 10 x 2 tiles there at
once, numbered from 0x29 (after the money box's 40) in palette 13, in the money box's frame one tile out all round
(`117 20 1` at (20, 1), `117 21 3` at (21, 3)); it can stand beside an open money box. **118** closes it (BG3 empty
again). **119** left the map as 117 drew it; that it draws the coins again, as 116 does the money, is a `guess` (the
coins were not changed). Each goes on in its own frame. The ROM's two uses of 117 have x 20 or 21 and y 1 or 2; one
is in file 150, entry 0 (Veilstone City). The engine keeps the box in `ScriptState::coinBox` as the money box,
refusing a box that leaves the screen and 118 or 119 with no box; nothing draws it yet (O117).

**Commands 839 and 835** (`confirmed` by `tools/harness/script_buffer_floor.py`, from the test-bed script; the
explainer named the routines and the banks). Each names a thing into a buffer and goes on in its frame. **839** has
two bytes, a buffer and a floor: `839 1 n` for floors 0 to 5 calls the game's floor-name routine with buffer 1 and
floor n. By the explainer's reading it writes entry 121 of text bank 361 for floor 0 and entry 116 + n - 1 for the
others (`likely`; the text was not read back). **835** has a buffer byte and a u16 value: `835 2 7` calls the
accessory routine with buffer 2 and accessory 7, which by the explainer's reading writes the accessory's name with
its article from bank 387 (`likely`). The engine keeps the kinds as `Text::FloorName` and
`Text::AccessoryWithArticle`, with their banks in `script::textBank`, and refuses a floor past 5 or a buffer past the
last; play takes their banks from `script::textBank` and shows them.

**Command 641** (`confirmed` by `tools/harness/script_condition.py`, from the test-bed script: two Pokémon given
with 150, then 641 and a cry of its variable, with the game's party-field getter hooked). A party member's contest
condition. Operands: a party slot and a condition n (values), then a variable. It calls the getter once, with the
slot's party entry and field 0x13 + n, and the variable gets what the getter returns: n 0, 4 and 2 asked fields 0x13,
0x17 and 0x15 and gave 0 for a new Pokémon, and with the field changed to 5 (the species) as the getter was called,
slots 0 and 1 gave 387 and 390. It goes on in its own frame. That fields 0x13-0x17 are cool, beauty, cute, smart and
tough is the explainer's reading (`likely`); by it, the game checks neither the slot nor n. The engine refuses a slot
past the party or n past 4. It has 5 uses (survey_script_commands.py); one is file 135, entry 0. The engine reads
the conditions from `Input::partyConditions`; play gives a traded member its record's contest values
(`tools/harness/trade_condition.py` confirms they are the fields 641 reads) and others 0.

**Commands 514 and 795** (`confirmed` by `tools/harness/script_marsh.py`, from the test-bed script: the Marsh's
fields set to known values as 73 starts, then the command and a cry; the explainer named the fields). A Great Marsh
visit. Its state is save section 6's balls left (u16 at + 0x98) and steps (u16 at + 0x96, steps by the explainer's
reading, `likely`), the 8 bytes at save section 27 + 0xB80, and flag 0x967. **514** has one byte. With 0 it starts a
visit: 30 balls, 0 steps, record byte 0 = 1 and byte 7 = 0 (the other bytes kept), flag 0x967 set. With 1 it ends
one: 0 balls, 0 steps, the record kept, the flag cleared. With 2 nothing changed. By the explainer's reading, an end
with catches also makes a TV topic from the record and adds a journal entry (`likely`; neither was checked, and the
engine does neither). **795** has a variable, which gets record byte 7, the visit's catches (0, 1, 3 and 200 each
came back). Each goes on in its own frame. By the explainer's reading, a battle that ends in a catch adds 1 to byte 7
and the first catch fills bytes 2-6 (`likely`). 514 has 7 uses and 795 has 2 (survey_script_commands.py). The engine
keeps them in `ScriptState::marsh` (`script::Marsh`); nothing walks the Marsh, counts its steps or its catches yet
(O123).

**Command 594** (`confirmed` by `tools/harness/script_free_box_slots.py`, from the test-bed script: a Pokémon given
with 150, then 594 and a cry of its variable, with the given Pokémon's boxed form copied into box slots as 594
starts; the explainer named the routine and the section). One variable, which gets the PC's empty box slots: 540 (18
boxes of 30) less those that hold a Pokémon. No slot filled gave 540, slot 0 gave 539, slots 0, 31 and 539 gave 537,
and the 30 slots of box 0 gave 510. The boxes lie at save section 37 + 4, 0xFF0 bytes a box and 0x88 a slot. The cry
came 3 or 4 frames after 594 (4 after 150, 3 without it); the walk over 540 entries is likely longer than a frame, so
the gap is lag and not a wait (`guess`). The engine goes on in the command's frame. It has 3 uses
(survey_script_commands.py); one is file 129, entry 1. The engine reads the filled slots from
`Input::filledBoxSlots`, which play counts from `sim::wild::State::boxFilled` (`apps::filledBoxSlots`).

**Command 447** (`confirmed` by `tools/harness/script_egg_waiting.py`, from the test-bed script with the answer
cried; the explainer named the record). One variable, which gets 1 when the Day Care has an egg waiting, else 0, in
the command's frame. The game reads the u32 at save section 8 (the Day Care's record, RAM 0x0227F804) + 0x1D8: 0
gave 0, and 1, 0x80000000 and 0x12345678 gave 1. By the explainer's reading that word is the waiting egg's
personality, written when the Day Care makes an egg and cleared when it is taken, after two slots of 0xEC bytes
(`likely`). Its one use is file 1076, entry 9. The engine reads it from `Input::eggWaiting`; play
does not give it yet, so 447 fails there (O118).

**Command 525** (`confirmed` by `tools/harness/script_screen_effect.py`, from the test-bed script, with a warp (190)
into zone 220 or 221 first for some cases; the explainer named the routines). A mode byte and a variable; the ROM
uses modes 0 and 1 (file 236, zone 220) and 4 and 6 (file 237, zone 221). **4** starts an effect of overlay 6 and **6**
polls it: polled in a loop as file 237 does (525 6, 17, 28 back), the poll gave 1 about 102 frames after 525 4, in
zones 220 and 221 and in the house. **0** starts another, polled by **1**: about 423 frames in zone 220; in zone 221
and in the house 525 0 calls the game's error routine. With no effect started neither poll gave 1 in 300 polls. Each
525 holds the script: the next command ran 1 or 2 frames later, and the poll loop ran 525 every 2 frames. 525 10 calls
the error routine. By the explainer's reading modes 2, 3, 5, 7, 8 and 9 start or free other effects (`likely`). What
the effects show is not looked at. The engine keeps the effect in `ScriptState::screenEffect` with its frames, gives
the poll's 1 once `kEffectZeroFrames` or `kEffectFourFrames` have passed, yields a step per 525, and refuses the
unused modes; effect 0 outside zone 220 is not refused (O161). File 237's entry 0 now runs on past the pass's 64
frames.

**Commands 526 and 528** (`confirmed` by `tools/harness/script_tram.py`, from the test-bed script with save section
10's map block filled as 73 starts, then the command and a cry; the explainer named the routines and the zones). The
Great Marsh tram (zones 504-509, script file 497, by the explainer's reading). **526** has no operands: when the map
block (+ 0x700) holds another kind, it clears the block's first 0x24 bytes and writes kind 6 and stop 2 (the u16 at
+ 4); when it already holds kind 6 it changes nothing. **528** has a stop as written (not a variable: 0x8004 holding 1
was read as 0x8004) and then a variable, which gets 5 when the tram is at that stop and 6 otherwise (stops and values
0-2). Each goes on in its own frame. 526 has 1 use (file 497, entry 0, a zone's level script by the explainer's
reading) and 528 has 6 (entries 3-8, the stops' signs). The engine keeps the stop in `ScriptState::tramStop`, emptied
with the other kinds of the block.

**Command 527** (`confirmed` by `tools/harness/script_tram_ride.py`, from the test-bed script: a warp (190) into zone
504, whose level script runs 526, a ride to the starting stop when it is not 2, then `527 V 3` and a cry; the explainer
named the routines). A variable V holding the stop asked for, then a mode as written: 3 moves the tram alone and 4 with
the player aboard (the explainer's reading; only 3 was run). V is a variable: `527 0 3` from stop 2 went to 1, as for
any stop asked for but 0. The stop has changed by the next frame: from stop 0, 1 gives 1 and anything else 2; from
1, 0 gives 0 and anything else 2; from 2, 0 gives 0 and anything else 1. So the tram never stays at its stop. The
script goes on when the ride is over: with mode 3, 262 frames after 527 from stop 2 to 1, 430 from 2 to 0, 292 from 1
to 2, 326 from 1 to 0, 356 from 0 to 1 and 460 from 0 to 2. Sound 0x6DA (the brake, by the explainer's reading) plays
82, 250, 80, 146, 144 and 248 frames in.
By the explainer's reading (`likely`) the tram moves along z between rows 40, 82 and 108, speeding down and braking by
tables in the code, and with mode 4 the player walks with it. The game's error routine was not called. The engine sets
the new stop at once and asks the field for the ride in `ScriptState::tramRide` (from, to, aboard), waiting until the
field clears it (`Until::TramRide`); it refuses a mode other than 3 or 4. Play ends the ride at once and moves or draws nothing yet (`apps::serveAtOnce`, O128).

**Command 573** (`confirmed` by `tools/harness/script_sail.py`, from the test-bed script: `573 K B C D E` and a cry,
for kind 3 after a warp (190) into zone 33; the explainer named the routines). A kind K and a facing B, a byte each,
then a zone C and a tile D, E, each a u16 as written. The script goes on when the trip is over, with the player in
zone C at tile (D, E) facing B. Kinds 0 and 1 move no prop: from the house the zone changed 229 frames after 573 and
the script went on 307 or 311 frames after it, with sound 0x6DC at 27 frames. Kind 3 moves the ship: at tile (44,
750) of zone 33 the zone changed 909 frames in and the script went on at 982, with sounds 0x6DD, 0x6DE and 0x6DC at
2, 397 and 707 frames. By the explainer's reading (`likely`) kind 3 looks for a prop of model 0x22 in an area 3 by 6
tiles near the player and kind 2 for model 0x21A in 6 by 3; with none, the game calls its error routine and makes no
trip. That was seen for kind 3 at tile (40, 740) of zone 33 and for kind 2 by the ship: the zone and tile did not
change, and the script went on in the frame after the error routine. Kind 2 with its prop was not run. The ROM's 8
uses have kinds and facings 0-3; the 6 entries that stopped at 573 (files 36, 201, 281, 324 and 362, kinds 0, 1 and
3) now end in the pass. The engine asks the field for the trip in `ScriptState::sail` (kind, facing, zone, x, z) and
waits until the field clears it (`Until::Sail`). For kind 2 or 3 it takes from `Input::sailProps` whether the prop is
near; with the bit clear it holds one frame and goes on with no trip, and with no answer it refuses. It refuses a kind
or facing past 3. Play makes each trip at once as a warp, with no prop near, and moves or draws nothing yet
(`apps::serveAtOnce`, O137).

**Commands 373 and 374** (`confirmed` by `tools/harness/script_walkways.py`, from the test-bed script: a warp
(190) to tile (0, 0) of zone 154, 155 or 156, whose entry 0 runs 373 as the map loads, and for 374 a 60-frame count,
`374 T` and a cry; the explainer named the routines). The walkways of three rooms, zones 154-156 (command files
158-160). **373** takes a u8 room N, 0-2. It makes save section 10's map block (+ 0x700) kind 5 (+ 0), with a
rotation at + 4 and N at + 8: the rotation is 2, 1 or 0 for rooms 0, 1 and 2, or 0 when the player's z (the location
record + 0xC) is 14, 21 or 25 for those rooms. In each zone the room's own N is given. It goes on in its own frame.
**374** takes a u8 turn T: 0 adds 1 to the rotation, 1 takes 1 away (0 becomes 3) and 2 adds 2, all mod 4. The new
rotation is in the block by the frame after 374, and the script goes on 34 frames after 374 for T 0 and 1 and 66 for
T 2, the same in each room, and 374 asks the sound routine for sound 0x63F once, in its own frame. 374 needs the
zone's field overlay (8), so the record runs it only once the map is up. By the explainer's reading (`likely`): N 3
or more and T 3 or more call the error routine; 374 turns the room's 3, 6 or 13 props a quarter or a half turn, a
1/64 turn every 2 frames, which fits the 34 and 66 frames. The engine keeps the room and the rotation in
`ScriptState::walkways`, emptied with the other kinds of the block, and fails on a room or a turn past 2, or a 374
with no walkways. 374 asks for the sound and keeps the turn in progress in `ScriptState::walkways` (its kind and the
frames since, gone once its 34 or 66 frames are over) for the drawing. The field blocks tiles by the rotation
(field-movement.md, Walkways), and play draws the walkways at their rotation and their turn on the game's frames
(overworld-view.md, The Sunyshore Gym's walkways).

**Commands 603 and 604** (`confirmed` by `tools/harness/script_lift_ride.py`, from the test-bed script: a warp (190)
onto a lift's zone, whose level script runs 603, then 604 once or twice and a cry; the explainer named the routines
and the table). The lifts of Iron Island (zones 291, 293 and 294) and the Pokémon League (176, 178, 180, 182, 184
and 185), by the explainer's reading. **603** has no operands. It writes save section 10's map block (+ 0x700) with
kind 7, the zone's row of a table of nine at ARM9 0x020F03F4 in data halfword +2, and the floor in +0: 0 when the
player arrived at the row's z, else 1. Zone 291 from (11, 23) gave row 0, floor 1, and from (11, 26) floor 0; zone
294 from (9, 11) row 2, floor 1; zone 176 from (8, 15) row 3, floor 0, and from (8, 16) floor 1. **604** has no
operands. It writes the other floor at once and the script waits while the lift's prop (model 0x102) rides between
the row's two heights: down from floor 1 or up from floor 0 in zone 291 took 262 frames to the next command, with
sound 0x611 from 2 frames after the 604 to 4 before the end and 0x61A 2 before it. The League's lift in zone 176
went up from 0 to 160.0 in 166 frames, with 0x614; at floor 1 it stays (one-way), no sound, and the script went on
after 2 frames. A player on the lift's tile ended at its height (144.0 up, 16.0 down in zone 291, 160.0 in 176); one
off it, at (11, 26), stayed at 16.0. By the explainer's reading the prop moves 1.0 a step (2.0 the League's) and the
rows' heights are 16.0 and 144.0 on Iron Island, and 0 and 160.0, 80.0 (zones 178-184) or 240.0 (185) at the League;
2 frames a step and 6 more fit the 262 and 166 (`likely` for the rows not run). The engine keeps
`ScriptState::rideLift` (row and floor), sets it from `Input::zone` and the player's tile, and holds the script
those frames; the field rides the lift with the player and plays its sounds (field-movement.md, Lifts; O119). 370, a lift of Hearthome's zones 93
and 95 (Command 369), cannot end there: no 0x102 prop stands in them, and run there it did not go on in 900 frames
(`likely` a leftover, by the explainer's reading). Their map block, 232 (both zones' only one), places only model
0x104 (`confirmed` by reading the block's placements from the ROM, as `tools/re/check_maps.py` parses them), so no
0x102 prop is ever loaded there and the engine leaves 370 refused.

**Commands 512 and 284** (`confirmed` by `tools/harness/script_zones.py`, from the test-bed script with the answer
cried after its 73; the explainer named the routines and the records). Each has one variable and goes on in its own
frame. Both read save section 6's location records (block 0 + 0x1280, five of 0x14 bytes: zone, warp, x, z, facing).
**512** gets record 2's zone, the zone the last map change left: 411 in the house entered by Twinleaf's door, 412
after a 190 warp out of the house (which set record 2 to the house's tile and left records 1, 3 and 4), and 0x1234
when that is written there. The explainer reads that every warp, 190, Fly, Dig, Escape Rope, Teleport and a
white-out set record 2, and a walk across a zone's border does not (`likely`; only 190 and a door were run). **284**
gets the floor that record 3's zone is in a lift's building, counted down to 0 at one end: zones 11-14 give 3-0, 103
1, 104 0, 112 1, 113 0, 137-141 4-0, 150 1, 164 0, 461 1, 462 0, 566 5 and any other zone 1 (8 of them run: 139,
566, 1, 11, 103, 164, 141 and 461). By the explainer's reading record 3 is set when the player arrives through a
warp that leads back (destination 0x100), from record 1, the last warp tile stepped on, and by command 283
(`likely`). The lift scripts (files 107 and 116) run 284 between 3 and 283. The engine keeps the zones in
`sim::FieldState::previousZone` and `returnPoint` (record 3), read from the save and saved; each warp, 190, party move
and white-out sets the previous zone, and warps that lead back follow record 3
([field-movement.md](field-movement.md#warps-that-lead-back)).

**Command 608** (`confirmed` by `tools/harness/script_score.py`, from the test-bed script; the explainer named the
routines and the table). One plain number, never a variable: an event. It adds that event's points to the trainer
score, game record 1 (save section 0x14, which the game keeps encrypted), and caps the sum at 99,999,999. The points
are a table of 51 u16 in the ARM9 code (`script::kScorePoints`, RAM 0x020E5C68). Since the block is encrypted, the run
read the score where the adding routine (0x0202CFEC) gets it back from its read of record 1 (the return at
0x0202D002, r0). With 608 (23), (0), (26), (23) the score read was 0, 30, 31 and 531, so events 23, 0 and 26 give 30,
1 and 500. With the first read made 99,999,980, the next two reads were 99,999,999. An event of 51 or more stops the
game (the explainer's reading, `likely`); the engine refuses it. Roark's script gives event 23 after his battle. The
engine keeps the score in `ScriptState::score`, and play gives the runner the table read from the ROM. Play reads the
score from the save's record 1 and writes it back there ([saves.md](saves.md#saving-from-play)).

**Command 778** (`confirmed` by the same run of `tools/harness/script_score.py`). It does what 608 does, through the
same routine and table: one plain number, an event, whose points go to the trainer score, capped at 99,999,999. 778
(0x2A), (0x26), (0x29) read 0, 1000 and 1007, so 0x2A gives 1000 and 0x26 and 0x29 give 7; with the first read made
99,999,980 the next was 99,999,999. The next command starts in 778's frame. By the explainer's reading (`likely`) an
event of 51 or more calls the error routine and the add still runs, reading past the table; the engine refuses it, as
for 608. Its 6 uses (files 211, 376-379 and 1112) have events 0x26-0x2A; the 4 entries that stopped at 778 (files
376-379, entry 3 each) now end. The engine runs 778 with 608's meaning.

**Command 595** (`confirmed` by `tools/harness/script_timed_run.py`, from the test-bed script: `595 S`, a count of W
frames (3), `595 1` and a cry; the explainer named the routines and the record at RAM 0x021C07FC). A value: 0 starts a
timed run, 1 ends it. 0 sets flag 0x979 and writes the tick count at + 0x40. 1 clears the flag, writes at + 0x48 the
bonus (1000 - s) x 2 for s the whole seconds since 0, and adds event 17 to the trainer score (the adding routine of
608 is given 17); the script goes on in the same frame. 1996 came after 123 frames and 1960 after 1203, which fits s =
frames x 560,190 / 33,513,982 (the ARM9's cycles a frame over its clock; the game counts its clock's ticks, so the
seconds are the DS's). 0 calls the game's error routine all the same, in the house and in file 273's zone 251, and the
run still starts; what it checks is not known. 1 with no run before it leaves the bonus 0. 2 calls the error routine
and sets nothing. By the explainer's reading (`likely`) 0 also fills the record's first 0x40 bytes from the field
system, and the bonus is 0 from 1000 seconds on; what reads the bonus is not known. Its 2 uses are in file 273 (entry 1
starts the run, entries 2-5 end it); the 4 entries that stopped at 595 now end. The engine counts the run's frames in
`ScriptState::timedRun` in each step, keeps the bonus in `ScriptState::timeBonus`, and refuses values other than 0 and
1; it keeps none of the record's other bytes (O141).

**Command 624** (`confirmed` by `tools/harness/script_event_marks.py`, from the test-bed script: the four variables
written 0xFFFF as 73 starts, then `624 V B` and a cry; the explainer named the routines and the table at 0x020EFA74).
A value V, 0-3, then a byte B as written. With B not 0 it writes V's mark into variable 0x4036 + V: 520, 553, 786 and
4136 for V 0 to 3; with B 0 it writes 0 there. The other three are not changed, and the script goes on in the same
frame. V is a value (0x8004 holding 2 gave the same as 2). 4 calls the game's error routine; the engine refuses it. By
the explainer's reading (`likely`) another routine builds a mask of the four by whether each variable holds its mark
(`guess`: four one-time events). Its 5 uses (files 198, 281, 362, 389 and 485) all have B 1; the 3 entries that
stopped at 624 now end. The engine keeps the marks as `kEventMarks`.

**Commands 217, 340-342, 668, 836 and 838: the look chooser** (`confirmed` by `tools/harness/script_looks.py`, from
the test-bed script; the explainer named the routines and the tables). Oreburgh's person 0 of zone 48 (file 53,
entry 4) lets the player change their look, the profile's byte +0x1B (block 0 +0x83), which a new game sets
(new-game.md). The tables are the new game's: row *id* & 7 of `kLookTable` (four u32) gives four indices k, and record
gender × 8 + k of `kLookRecords` (12 bytes) has the look's id at +0 and the trainer class that names it at +4.
- 340, no operands: buffers 0-3 name the four rows' classes.
- 341 and 668: a row (a value) and a variable out, which gets the row's class (341) or its look (668).
- 342: a value, written as the look.
- 217: a buffer (a byte): it names the class of the player's look, the gender's record whose id is the look.
- 836: a buffer and a class (a value): it names that class. 838: a buffer, which it empties (`likely`, the
  explainer's reading; the run did not read the buffer back).
Run, with the id's low byte 0 and 5 and gender 0 and 1, rows 0-3: 341, 668 and 342 gave each row's class and look
as the tables give them, and 217 named the class of the look 342 wrote. As found (id & 7 = 5, gender 0, look 51):
217 named class 14, 341 on row 2 gave 49 and 668 70, 341 on a variable holding 3 gave 60, and 836 with a variable
holding 49 named 49. The names come from message bank 620, the classes of bank 619 after "a" or "an" (the explainer's
reading, `likely`; the banks' entries were compared, the bank was not seen in the run). The engine reads both tables
(`script::readLooks`), gives the runner the gender's looks and the four offered, and keeps the look in
`ScriptState::look`, loaded from and saved to the profile's +0x1B. A look that is not the gender's makes 217 fail,
and a row past 3 makes 341 and 668 fail; what the game does then was not run.

**Commands 564 and 616** (`confirmed` by `tools/harness/script_clock.py`, from the test-bed script; the explainer
named the routines). Each has a variable out. 564 gives the weekday, 0 for Sunday: the word at +0xC of the RTC's date
cache (RAM 0x021BF5D8). The harness clock's 2026-01-01, a Thursday, gave 4, and that word written to 5 gave 5. 616
gives the hour of the game clock, save section 0 +0x24, the word 438 reads: 12 as found, and 3 and 20 when it was
written so. Valley Windworks' level script (file 216, entry 1) sets flag 0x20B on a Friday (5) and clears it on
other days. The engine answers from the date and hour play gives the runner; play gives the date with its
weekday, counted from 1 January 2000, a Saturday.

**Command 395** (`confirmed` by `tools/harness/script_signmove.py`, from the test-bed script; the explainer named the
routine and the layout). Three values: a sign's index in the zone's events and a new x and y. It writes them at +4 and
+8 of that sign's 20-byte record in the loaded events (the field system +0x14, whose +0 counts the signs and +0x10
points to them), so only the loaded copy changes. The house has no signs, so the run gave its events a made-up array
of two: 395 (1, 0x8004 = 243, 650) made record 1 (243, 650) and left record 0 as it was. With no signs the game writes
through a null pointer (seen: the count 0 and the pointer 0); the ROM's scripts move only signs their zone has.
Valley Windworks' subroutine moves sign 1 to (243, 650). The engine keeps each sign's latest tile in the field state
for the zone, as 394's warps, and drops them with the zone's events; nothing reads signs yet.

**Command 609** (`confirmed` by `tools/harness/script_fashion.py`, from the test-bed script; the explainer named the
routine and the bank). A buffer (a byte) and an accessory (a value): the buffer names that accessory, an entry of
message bank 386 (its 100 entries are the accessories 0-99). With 0x8004 at 95, `609 1, 0x8004` gave buffer 1 and
entry 95 to the routine that copies a bank's entry, and `609 2, 7` buffer 2 and entry 7. That the bank is 386 is the
explainer's reading (`likely`). Floaroma Meadow's person 10 (file 218, entry 4) names accessory 95 so.

**Command 200** (`confirmed` by `tools/harness/script_getoff.py` for 0, on foot, and `tools/harness/field_bike.py`
for both; the explainer named the routines). A byte: 1 gets on the bike, 0 gets off. With 0 the zone's music routine
ran for zone 412 and played its music, 1004. After `80 1098` the current music was 1004 again, and after 81 the
music stayed quiet, so the zone's music only starts when it is not already the current one. With 1 the player
record's state word becomes 1, the map object's look 0x15 (the boy's), save section 6's music override (+0x64)
0x480, and the music 0x480 once a warp's fade is over; 0 after it gives the state 0, the look 0, an override of 0
and the zone's music. Nothing refuses 1 (the explainer's reading: it skips the Bicycle's own check; `likely`).
Eterna Forest's trigger (file 219, entry 1) gets the player off as it starts. The engine sets 80's music to 0x480
for 1 and drops it for 0, and asks the field (`ScriptState::bikeAsked`) to put the player on or off the bike at
once, standing ([field-movement.md](field-movement.md), The bicycle).

**Command 161** (`confirmed` by `tools/harness/script_maprestart.py`, from the test-bed script after the starter
screen of 180 and 181; the explainer named the routines). No operands. It follows a screen that took the field's
place (117 uses, most before a 188 fade-in) and starts the field map again; the script goes on when the map runs.
After the starter screen the next command ran 53 frames after 161 in the house, 63 after a warp to Twinleaf and 64
after a warp to Route 201, where the opening runs it; with no 161 the script went on in 181's frame. With the map
already running 161 reaches the game's error routine and the script goes on the next frame. The engine holds the
script `fieldRestartFrames` (64) whatever the map (O85).

**Command 504** (`confirmed` by `tools/harness/script_mapclose.py`, from the test-bed script; the explainer named the
routines). No operands; 161's partner. It closes the field map, and the next command runs 7 frames later in the house.
161 right after it starts the map again and takes 53 frames, as after the starter screen. With the map closed already
a second 504 calls the game's error routine and the script goes on 2 frames later. By the explainer's reading
(`likely`) it clears the field's ready flag (field system + 0x68) and waits until the map process has ended, with no
fade of its own. The engine sets `ScriptState::fieldClosed`, which 161 clears, and holds the script 7 frames, or 2
with the map closed already; play does not close the map yet (O135).

**Command 337** (`confirmed` by `tools/harness/script_blank.py`, from the test-bed script: `337` and a cry; the
explainer named the routine and its V-blank work). No operands; the whole level script of the lake's files 398 and
399, entry 0. From the next frame both screens show only their backdrop: both engines have window 0 on (DISPCNT bit
13), WININ is 0x3F, WINOUT 0x20 and window 0 is empty, so nothing is drawn outside it; it stayed so for the 300
frames run. The backdrop is black (it was already, as found). The script goes on in the same frame. A fade (188) after
it turns window 0 off again on both engines, with WININ and WINOUT 0 (run with a fade out and then in). That 337
also builds communication records when a link is up is the explainer's reading (`likely`). The engine sets
`ScriptState::screensBlank`, play draws both screens black while it is set, and a 188 clears it.

**Commands 123 and 124** (`confirmed` by `tools/harness/script_bag.py`, as for 125 and 126 below, with the item's
pocket read as the cry comes; the explainer named the routines and the rules). The operands are those of 125 and 126:
item, n (values) and a variable that gets 1 or 0. Both go on in the same frame and play no sound.
- 123 gives n of the item by 125's rule: to the first slot holding it, which must stay at or under the limit (a Potion
  at 5 becomes 8; at 998, 2 more give 0 and change nothing, 1 more gives 999), or else to the first empty slot when no
  slot holds it (slots Antidote, empty, Burn Heal: the Potion goes in the empty one). A new slot takes n as asked:
  1,000 Potions into an empty bag store 1,000. In the TMs' pocket the slots are then sorted by item: TM01 given beside
  TM51 comes first. Given beside an item 2 higher, an item of each pocket lands in that pocket, sorted first in the
  TMs' and berries' pockets (3 and 4) and after it in the other six.
- 124 takes n from the first slot holding the item: Potion slots of 2 then 5 give 0 for 3 and change nothing. An
  emptied slot is closed up, the slots after it moving up in order: (Potion 1, Antidote 4, Burn Heal 2) less 1 Potion
  is (Antidote 4, Burn Heal 2).

**Commands 127 and 128** (`confirmed` by `tools/harness/script_bag.py`, as for 125 and 126 below; the explainer named
the routines). Each takes an item (a value; a variable works in its place) and a variable, writes a number and goes on
in the same frame; neither touches the bag.
- 128 writes the item's bag pocket, 0-7, from its record in pl_item_data.narc, the record named by the ARM9's item
  table (0x020F0CC4, 8 bytes an item, the record number in its first halfword): Potion (17) 1, Poké Ball (4) 2, TM01
  (328) 3, item 428 7. With 17's record number changed to 4's, a Potion gives 2. Items 0x1D4 and up give item 0's
  pocket, 0.
- 127 writes 1 for items 328-427 and 0 for the others (327 and 428 give 0): whether the item is a TM or HM, by its
  number alone (the explainer's reading of what the range means, `likely`).

**Commands 125 and 126** (`confirmed` by `tools/harness/script_bag.py`, from the test-bed script: the bag at block 0 +
0x630 written as 73 starts, then `125` or `126 item n 0x8004` and a cry of 0x8004; the explainer named the routines and
the rules, saves.md, The bag). Item and n are values (variables work in their place); the variable gets 1 or 0, and the
script goes on in the same frame (the cry comes in the test's frame).
- 126 tests whether the bag holds at least n: it looks in the item's own pocket only, at the first slot holding the
  item. A Potion slot of 5 in Medicine gives 1 for n = 5 and 0 for 6; slots of 3 then 10 give 0 for 5; no Potion gives
  0, for n = 0 too; a Potion slot of 5 written in the Items pocket gives 0.
- 125 tests whether n more fit. With a slot holding the item, the first such slot must stay at or under 999, or 99 in
  the TMs' pocket: a Potion at 998 takes 1 and not 2, a Potion at 999 takes none even with a second Potion slot, and
  TM01 (328) at 98 takes 1 and not 2. With none, a free slot in the item's pocket is enough, whatever n: 1,000
  Potions or 100 TM01s in an empty bag give 1. Medicine full of other items gives 0; one free slot gives 1.

**Home's white-out script** (`confirmed` by `tools/harness/script_home.py`, from `whiteout-home.dst`, made by
harness-rng's white-out runs: the player has lost, woken at home in zone 414 with respawn id 1, one Pokémon at 0 HP,
and pressed A; A then pressed for 2 frames every 20). The script that runs is common script 2020 (0x7E4): its 26
commands, from 96 to the end, are those the engine reads in 0x7E4, in that order (`script_test` runs it from the ROM
and checks the order). The game does not start it as the player lands, but after the A press on the black screen
(battle.md, Losing). Frames from the first command: two fades (188, 189) at 9 and 529, a message (44) from 25, 52, 78
and 79 at 545, then 334 at 695, which heals the party (HP 0 to 23, PP 33 to 35), a second message from 711, 49 at 1633
and the end at 1645. 79 lets the script go on 150 frames after 78; the engine gives 149, within a frame (O54). How long
each message stays up is the box's (O34): the engine, with A every 20 frames, ends the script at frame 341, the game at
1645.

**Commands 188 and 189** (`confirmed` by `script_commands.py`: 188 with its operands changed, then 189, then a cry,
after the test-bed script's 73, and each alone; the word at 0x021BF5B4 +0x0C, which the explainer names as the fade's busy
flag, and the master brightness registers 0x0400006C and 0x0400106C read each frame):

| Id | Operands | Does |
|---|---|---|
| 188 | u16 steps, u16 step frames, u16 kind, u16 colour (values, not variables) | Fades both screens and goes on in the same frame. The busy word is set from 188's frame through 2 × steps × step frames frames after it. Kind 0 goes to the colour, kind 1 back from it. Colour 0x7FFF is white (master brightness 0x4010 at the end of a fade out), 0xFFFF keeps the last colour (black in the house state), 0 and 0x001F are black (0x8010) |
| 189 | none | Waits: the script goes on 3 frames after the busy word's last set frame, or 3 frames after 189 when no fade runs |

The brightness moves in steps: with 6 steps of 1 frame it reads 2, 5, 7, 10, 13 and 16 sixteenths on the frames after
188 numbered 1, 3, 5, 7, 9 and 11; with 4 steps, 4, 8, 12, 16 on frames 1, 3, 5, 7; with 1 step of 2 frames, 16 on frame
3, and of 4 frames, 16 on frame 7. A fade in starts from the full colour on 188's frame. Both screens change alike. Kinds
2 and 3 also run (twice as long for 1 step of 1 frame, the brightness changing only at the end); no script uses them,
and the engine refuses them. A step count or step frames of 0 stops the game at an assertion (the explainer's reading,
`likely`; not run), and the engine refuses them. The ROM's scripts use kinds 0 and 1 only (the ROM pass refuses no 188).
How the brightness moves between steps is in [field-menus.md](../design/field-menus.md), Screen fades, which draws
`ScriptState::fade`.

**Commands 75, 78 and 79** (`confirmed` by `tools/harness/script_sound.py`, from the test-bed script, each frame
logging the sound player's count at 0x021CB3AC + 0x24 × player and the sequence bits in the sound work; the explainer
named the routines and addresses, sound.md, Length). The waits are on a sound **player**, not on one sound:
- 75 (a value) waits while the player of that sound's record has a sequence. The script goes on 2 frames after the
  frame the count drops to 0, for every one of 26 effects; on a player that is quiet it goes on 3 frames after the 75
  (`75 1539` after `73 1500`: 1500 is on player 4, 1539 on player 3). A sound that never ends (1625) holds it for good.
- 78 (a u16 number, 1153-1221 in the ROM's 96 uses, never a variable; all on player 2) starts a jingle on player 2 and
  a countdown of 15, and pauses the field's music: its tick count stops from the 78 until 79 lets the script go, then
  goes on from where it stopped, not from the start.
- 79 (no operands) waits as 75 does on player 2, then the countdown on every other frame: for 5 jingles the script
  goes on 32 frames after player 2's count drops. With no 78 before it, it goes on 3 frames after the 79.

**Commands 76 and 77** (`confirmed` by `tools/harness/script_sound.py`, from the test-bed script as for 75: 76 S,
77, then a cry of 25 as the marker, for 14 species from 1 to 493). 76 plays the cry on player 0; 77 (no operands) waits
as 75 does on player 0: the script goes on 2 frames after the frame its count drops to 0, and 3 frames after the 77
when no cry plays. How long a cry plays is in sound.md, Cries.

**Command 3** (`confirmed` by `script_commands.py`: 3 counting a saved variable down, then a cry, after the test-bed script's
73): a u16 count (a value) and a variable. The variable gets the count; then it is lowered by 1 on every other frame
(frames 1, 3, 5 after the 3), and the script goes on 2 × count + 1 frames after the 3: 3, 5, 21 and 61 frames for
counts of 1, 2, 10 and 30. The wait reads the variable each time: 1 written on the fifth frame of a count of 30 ends it
2 frames later (the cry at frame 7), 3 written then at frame 11. That a count of 0 wraps to 65535 is the explainer's
reading (`likely`; not run).

**Command 523** (`confirmed` by `script_commands.py`: 523 and then a cry after the test-bed script's 73): no operands. The
person the event's environment points to at +0x2C (the person talked to; the test-bed person's record here) gets the movement code 14 +
their facing in their record's word +0x14 (the word 685 reads), and their facing at +0x30; her facing set to 0-3 as 523
starts gives 14-17. With +0x2C cleared nothing changes. The script goes on in the same step. Codes 14-17 read as
standing still facing that way (`guess`). The explainer reads a second path, taken when a save value (block 0xA
+0x700) is 2 and code in overlay 8 is loaded, that moves the person to another position and faces them right
(`likely`, not run; O47). It comes after 230 in the trainers' routine of file 1114.

**Commands 785 and 786** (`confirmed` by `tools/harness/script_listed_people.py`, from the test-bed script: a warp
(190) to zone 579, a 60-frame count and the case's commands, with the people in use read as the command starts and at a
cry after; the explainer named the routines and the table). Each takes a value, a local id. In zones 573-583 the game
keeps a list of people for each zone outside its event file (table 0x02252EB4, `likely`); in zone 579 ids 128-130 are
up after the warp. **785** adds the person of the zone's list with that id (131 and 132, or 131 through a variable),
and the script goes on a frame later; with the person already up it adds no one and goes on in its own frame; an id not
in the zone's list (140) calls the error routine. **786** takes away a person 785 or the zone's own load put up (129,
or 130 after `785 130`) and goes on in its own frame; with no such person up (131) it calls the error routine. By the
explainer's reading (`likely`), a record whose flag is set is not added (zone 579's record for 131 has flag 0, so this
was not tried) and 786 takes away only people from the zone's list. The engine asks the field for the changes in
`ScriptState::listedPeople`, in order, at most 19, and goes on in the same frame for both. Play puts the listed people
up and makes the changes ([field-movement.md](field-movement.md#listed-people)); 785's extra frame for a new person is
not kept (O131).

**Command 797** (`confirmed` by `tools/harness/script_orb_back.py`, from the test-bed script: gifts (150) of Giratina
and Turtwig, each holding the same item, `808 0`, then 797; the explainer named the routines). A variable. When party
members hold item 112 (the Griseous Orb), they all go to the bag's Items pocket (two members gave x2), each held item
becomes 0, Giratina's form goes back to 0, and the variable gets 0; the next command ran 1 frame after 797. With no such
item the variable gets 0 and the next command ran in 797's frame. When the pocket had no room (its first slot made
item 112 x999), the variable got 0xFF, both members kept the item and Giratina kept form 1, in 797's frame. By the
explainer's reading the forms of Rotom (479) and Shaymin (492) go back too, and only members marked by a party field
(`likely`; only Giratina was run). The engine asks the party's held items (`Input::partyHeldItems`), adds the orbs as
an item change through `Input::itemRoom`, and asks whoever keeps the party to clear them and set the forms back
(`ScriptState::orbsBack`; O157).

**Command 808** (`confirmed` by `tools/harness/script_form.py`, from the test-bed script: gifts (150) of Giratina
(487) and Turtwig (387) holding the same item, `808 V` once or twice and a cry, with each member's form, section B +
0x18 bits 3-7, decoded at the cry; the explainer named the routines and the field). V is a value. With V 0 each
Giratina in the party, in either slot, takes form 1 if it holds item 112 and form 0 if not; with V 1 or 2 it takes form
1 whatever it holds. Other species keep form 0, and nothing calls the error routine. Each 808 holds the script 1
frame. By the explainer's reading (`likely`): the stats are worked out again, and each Giratina that is not an egg is
then recorded in save section 7 (`guess`: the Pokédex records the form seen). The engine asks for the forms in
`ScriptState::giratinaForms`; play applies them to the party's Giratina, with their stats and ability
([saves.md](saves.md#forms)), but makes no Pokédex record of the form (O130).

**Command 610** (`confirmed` by `tools/harness/script_has_species.py`, from the test-bed script: gifts (150), `610 S V`
and a cry of V plus 1, V first 7; the explainer named the routine). S is a value, then a variable V. With Turtwig (387)
and Piplup (390) in the party, S 390 and S 387 give 1 and S 25 gives 0; with no gift (an empty party) 0; 0x8004
holding 390 gives 1. The cry comes a frame after 610, so 610 holds the script 1 frame. Eggs were not tried; the engine
reads the party's species as 448 does, where an egg is 0, so an egg never counts (`guess`).

**Command 811** (`confirmed` by `tools/harness/script_event_member.py`, from the test-bed script: gifts (150) of two
Pokémon, `811 V` and a cry of V plus 1; as 811 starts, members may get bit 0 of section B + 0x18 or the egg bit, their
checksums made again; the explainer named the routine and the bit). One operand, a variable. It gets 1 when a party
member of species 486, in either slot, has bit 0 of its section B + 0x18 set and is not an egg; else 0: no bit, the egg
bit with it, or the bit on species 485 or 387 all give 0. It goes on in its own frame. That the bit marks a Pokémon
from an event is the explainer's reading (`guess`). The engine reads the bits from `Input::partyEventSlots`; play gives
them from the started save's members, by personality (`apps::partyEventSlots`, O132).

**Command 148** (`confirmed` by `tools/harness/script_seals.py`, from the test-bed script: save section 21's count of
seal 5 set as 73 starts, seals placed on capsules, the case's 148s and a cry; the explainer named the routine and the
capsules). A seal S (1-80) and a count N, both values; N is signed. N below 0 takes from the seal's count in the case
(section 21 + 0x120 + S - 1) unless that would go below 0: 3 less 5 stayed 3, 3 less 2 gave 1, 3 less 3 gave 0. N of 0
or more gives N unless the seal's count with those placed on the ball capsules would pass 99: 97 and five gives of 1
gave 99; 97 and one of 3 stayed 97 (refused whole); 96 with two placed on capsules and five of 1 gave 97. S through a
variable (0x8004 at 5) gave 2 of seal 5. The script is told nothing and goes on in its own frame. A count such as
0xFFFE names no variable and is the number (Variables and flags). File 1085 entry 1 gives five of a seal through 0x8007.
The engine checks against `Input::sealCase` and the changes still waiting in `ScriptState::seals`, which play applies
to the shops' holdings after each step.

**Command 756** (`confirmed` by `tools/harness/script_draw_picks.py`, from the test-bed script: `756 0x8004 0x8005
0x8006 0x8007` and a cry of each, with the field generator pinned as 756 starts; the explainer named the routine and
its tables). Four variables, A to D. All four first get 0xFFF (none). Then, each draw being the field generator's
next high half: A gets entry (draw & 7) of the list 0x7E-0x85, 0x01 (0x020EAB96); B gets entry (draw % 9) of the same
list, drawn again while it equals A's index, where 8 is none; C the same, avoiding A's and B's indexes; D gets entry
(draw % 6) of 0x8D-0x91 (0x020EAB8C), where 5 is none. For 40 seeds the four answers and the generator's state after
them were those of this reading, B or D none among them. A pick gives up as none after 8 draws by the explainer's
reading (`likely`: no seed run needs it). It goes on in its own frame. Its one use is file 1101 entry 3, into
0x4065-0x4068.

**Command 758** (`confirmed` by `tools/harness/script_wifi_app.py`, from the test-bed script in the house state,
whose save has no Nintendo Wi-Fi Connection settings: `758 A B 0x800C` and a cry of 0x800C plus 1; the explainer named
the routine). Values A and B, then a variable. With A 0x8005 and B 0x8004 (its use, file 211) or both 0 the variable
got 0 and the cry came a frame after 758: no app opened. By the explainer's reading (`likely`), the game first tests
the save's Wi-Fi settings, and when they pass the variable gets 1 and an app (overlay 61) opens with A and B, the
script waiting until it closes; that is not run. The engine always gives 0 and goes on at the next step (O173).

**Command 559** (`confirmed` by `tools/harness/script_ribbons.py`, from the test-bed script: gifts (150), `559 0x800C`
and a cry of 0x800C plus 1, with bytes of the members' sections set as 559 starts; the explainer named the routine and
its table of 80 ribbons). One operand, a variable, which gets how many of the 80 ribbons at least one party member
that is not an egg holds, each counted once. The ribbons are bits 0-27 of the u32 at section A + 0x1C, the whole u32
at B + 0x14, and bits 0-19 of the u32 at C + 0x18: each of those bytes at 0xFF gave 8 (4 for A + 0x1F and C + 0x1A,
whose bits 0-3 gave 1 each and bits 4-7 none), and a scan of every other byte of the four sections gave 0. Three of
A + 0x1C's ribbons on one member and two of the same plus B + 0x14's first on another gave 4; an egg's ribbon gave 0;
no party 0. Boxes are not read (the explainer's reading). The cry came 2 frames after 559 for each member, the scan's
own time; the engine goes on at once. Its one use is file 1109 entry 6. Play counts the ribbons of the members it
finds in the started save by personality (`apps::partyRibbonCount`); a member caught or given in play holds none (O132).

**Command 796** (`confirmed` by `tools/harness/script_event_member.py`, as 811: gifts (150) of two Pokémon,
`796 0x800C S` and a cry of 0x800C plus 1, with bits set as 796 starts; the explainer named the routine). A variable,
then a species S (a value). The variable gets the first party slot whose member is of species S, has bit 0 of its
section B + 0x18 and is not an egg, else 0xFF: Regigigas (486) with the bit in slot 1 gave 1; in both slots, 0; in
slot 1 only of two Regigigas, 1; no bit, or the bit with the egg bit, 0xFF; Turtwig asked with the bit in slot 0, 0;
species 485 absent, 0xFF. It goes on in its own frame. Its one use is file 1068 entry 10, with species 492. The engine
reads `Input::partySpecies` and `Input::partyEventSlots`, as 811 does.

**Command 695** (`confirmed` by `tools/harness/script_bad_egg.py`, from the test-bed script: gifts (150) of Turtwig and
Piplup, `695 V` and a cry of V plus 1; as 695 starts, the second member may get the egg bit, a broken checksum (the
word at + 6 plus 1) or bit 2 of its word at + 4; the explainer named the routine). One operand, a variable. It gets 1
when a member's checksum fails or bit 2 of its word at + 4 is set, egg or not; with neither, or the egg bit alone, 0.
By the explainer's reading (`likely`) the game asks each member's egg bit and then its "bad" mark, and a member whose
checksum fails reads as an egg; it scans the party 80 times. When it finds one the next command came in 695's frame;
with none it came 2 or 3 frames later (the scan's time). The engine reads the marks from `Input::partyBadSlots` and goes
on at once in both cases. Play does not give them yet, so 695 stops there (O134).

**Commands 433 and 434** (`confirmed` by `tools/harness/script_person_bit.py`, from the test-bed script: the case's
commands and a cry, with the test-bed person's flag word and the top screen read 30 frames on, the last 3 rendered).
Each has a person's id, a value. 434 sets bit 0x200 of that person's flag word (+ 0; 0xC021 became 0xC221) and 433 clears it; 434 then 433
left the word as it was, so the game still finds the person by id with the bit set. An id no one has changed nothing.
Each goes on in its own frame. With the bit set the top screen changes: she is not drawn; 434 then 433 leaves the
screen as with neither. (An earlier run rendered only the last frame, whose 3D scene was stale, and saw no change.)
engine-core's `tools/harness/field_hidden_person.py` (`confirmed`) shows her render object's visible byte (+ 0x24)
going from 1 to 0, and that with the bit set she still blocks the player's step into her tile and A still starts her
script: 434 hides her from drawing only. 433 has 6 uses and 434 has 13 (survey_script_commands.py). The engine asks
the field to hide (434) or show (433) the person, in order, in `ScriptState::peopleShown`.

**Command 700** (`confirmed` by `tools/harness/script_not_caught.py`, as 236 and 237 were run: the result word set as
700 starts, then a cry of its variable; the explainer named the routine). One variable, which gets 0 when the last
battle's result is 4, else 1 (0-5 tried). The script goes on in the next frame: the cry came a frame after 700. 4 is
the word after a catch and 5 after running (`confirmed` by engine-core's `tools/harness/view_battle_caught.py`, from
`balls-wild-interp.dst`: a Master Ball catch and a run), so 700 asks "not caught"; the engine names them
`battleEnd::kCaught` and `battleEnd::kRan`. Play gives these words (`apps::battleResult`). It has 14 uses (survey_script_commands.py).

**Command 727** (`confirmed` by `tools/harness/script_save_bit.py`, from the test-bed script with the byte written as 73
starts). One variable, which gets bit 0 of the byte at save section 10 + 0x74D in the command's frame: 0, 1, 0xFE and
0xFF gave 0, 1, 0 and 1. That the bit marks the extra save data made is the explainer's `guess`. It has 1 use
(survey_script_commands.py), reached from 11 entries of the pass. The engine reads the bit from `Input::extraSaveMade`,
which play reads from the battery save (block 0 + 0x2811, saves.md), 0 in a new game.

**Command 726** (`confirmed` by `tools/harness/script_save_bit.py`, run as for 727 with 726 before it; the explainer
named the routines). No operands. With bit 0 of section 10 + 0x74D clear (the byte 0 or 0xFE), it makes the extra save
data and sets the bit (the byte became 1 and 0xFF, and 727 then gave 1). The game does this inside the command: the
explainer reads it as making and storing each of 6 entries of a table (0x020E5834, count at 0x020E582C), each written
to the battery save, and the next command came 436 frames later. With the bit set (the byte 1) nothing changed, and the
next command came in 726's frame. That the data is the extra save of records is the explainer's `guess`. The engine
does nothing when `Input::extraSaveMade` is set; when it is clear it asks in `ScriptState::extraSaveAsked` and waits
until whoever keeps the save has cleared it (`Until::ExtraSave`). Play counts the data as made at once and makes none (`apps::serveAtOnce`, O133). The pass
serves it at once.

**Commands 236 and 237** (`confirmed` by `script_commands.py`: each then 76 on its variable, after the test-bed script's 73,
with the event environment's word +0x0C set as they start): one operand each, a variable. 236 gives 0 when the word is
2 or 3, else 1; 237 gives 0 when it is 1 or 4, else 1 (0-5 tried). The word is the last battle's result; that 1 is a
win, 2 a loss and 3 a draw is the explainer's reading (`likely`); 4 is a catch and 5 running (Command 700). So 237
asks "not won or caught".

**Commands 20 and 21** (`confirmed` by `script_commands.py`: 20 1 and then 76 25 written after the test-bed script's 73; the
script 20 starts is her own again, sent at its 73 to a stub that cries 54 and then runs 21, or does not):

| Id | Operands | Does |
|---|---|---|
| 20 | script number | Start that script in a new context, which runs in the same frame (its cry comes in the frame of the 20), and wait. The environment's byte +0x07 goes from 0 to 1 and the context count at +0x09 from 1 to 2 |
| 21 | none | +0x07 back to 0; the caller goes on. The called script itself goes on to its end |

Without the 21 the caller is still waiting 300 frames later, with +0x07 at 1. With the 21 held behind a press of A,
pressed on frame 30 or 31, the 21 runs on frame 32 or 34 and the caller's next command 4 frames after it, both times
(when the 21 ran in the talk's first frame, 3 frames after). Why 4 (`confirmed` by
`tools/harness/script_waitframes.py call`, which logs each command with its context and the pad read that starts each of
the game's passes): in the field the game makes a pass every other frame. The 21 runs in the called context in one
pass, after the caller has polled; the caller's next poll, a pass later, finds +0x07 at 0 and ends that pass there; its
next command runs in the pass after. That a wait found over ends the pass is the explainer's reading of the runner
(`likely`), and both waits measured here, and 96's (O34), do it. Every 20 in the ROM names a common script, 2000 or more
(`survey_script_commands.py`); the game also takes a zone's own number (the run's 20 1). (The explainer pointed at
+0x07; [README.md](README.md).)

**Command 685** (`confirmed` by `script_commands.py`: 685 0x8001 *id* and then 76 0x8001 written after the test-bed script's
73): the first operand is a variable, which gets the movement code of the person with the local id that the second
operand names (a number, or a variable's value). Her id (the test-bed person's record's +0x08) is 0: with the test-bed person's record's +0x14 set to 51
or 7 first, 685 on id 0 gives 51 or 7, and on a variable holding 0 gives 51. With bit 0x02000000 set in her flag word
it gives 0, as it does for id 77, which no one has; on 255, the player's id, it gives 1, the player's +0x14 there.
+0x14 is the event's word 4: `field_people.py` matches the eight people of a route state to their event file by id
and tile, and each record's +0x14 equals the event's word 4 (codes 0, 2, 5, 9, 12 and 16). In file 1114 the result is
compared with 51, 53 and others (what those codes are is a `guess`). (The explainer said where to look,
[README.md](README.md).)

**People in RAM** (`confirmed` in the rival's house, by the 104 and 96 cases): the people's records follow the
player's (0x022A1A18 in that state), 0x128 bytes each, in the order of the zone's event file. A record's flag word is
at +0, its facing at +0x28 (0 up, 1 down, 2 left, 3 right, as for the player), and its tile x and z at +0x58 and
+0x60. As placed, the test-bed person's record holds her event's tile (4, 6) and facing word (1). (The layout and where the
records start were pointed out by the explainer, [README.md](README.md); the runs above are what show it.)

The reading of 96, 97 and 104 is why the people state exists ([field-movement.md](field-movement.md)): running them
needs people to hold and turn.

## Harness questions

1. Each reading in [The queue, read statically](#the-queue-read-statically), one change a case, in the order of
   the runner's table: 96 (does bit 0x40 stop a person who walks about? is the pad read while a script runs?), 54-56 (what ends in 0x800C), 188 and 189, 20 (does the named script run, and the caller wait?), 105,
   645, 568 and 394.
2. Confirm the rest of [Variables and flags](#variables-and-flags): 18, 31, 35-42, conditions 0, 2, 3 and 5, and
   the sizes at their edges. `script_commands.py` shows how: a script that uses them, one change a case.
3. Command 461: does its target run beside the calling script?
4. Which flag a person's word 8 names (events.md), and where in the save the flag and variable bytes are.
5. The movement actions (0-153) and counts.
6. The fallback file for script number 0.
