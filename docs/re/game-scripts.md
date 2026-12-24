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
| 0 | none | Nothing: the script goes on in the same frame (`confirmed` by `tools/harness/script_nop.py`: five 0s before a cry in the test-bed script left the cry's frame and value as with none). The Game Corner's file 141 has some after a 630 |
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
| 24-27 | face the direction, not moving, for a while | 66 |
| 28-31 | the same, shorter | 34 |
| 32-35 | the same, shorter | 18 |
| 36-39 | the same, shorter | 10 |
| 40-43 | the same, shortest | 6 |
| 106, 107 | slide a tile without a walk: 106 down in height, facing right; 107 toward +z, facing down (not in the engine, O272) | 16 |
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
earlier run with action 12). What 24-43 and the waits show on screen is not read here. 24-31, 106 and 107 are `confirmed` by
`tools/harness/script_movement_slides.py` (the explainer read 24-31 as twice the step count plus 2). In 106 and 107
the position (+0x70 to +0x78, in tiles, 16.16) moves 1/8 tile every second frame from the 94's frame; the tile
(+0x58 to +0x60; the height in half tiles) changes on the 14th frame after the 94, with the last step. Only script
382.1 (Distortion World, zone 575) uses them. Action 116 was seen to step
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
Variables and flags, and every other command `src/script/command_ids.h` names. Run from a fresh state
for up to 64 frames, with each movement counted done at once, each sound, volume fade (84, 85), screen fade, count down (3) and healing machine (571) over at once, each battle won at once (229, 239, 672, 293), each shop (and shop of goods), records screen (437, 712) and screen of 169, 170, 800, 278, 634, 517, 165, 428, 299, 738 and 763 closed at once, each starter screen closed at once on the first starter, each naming screen closed at once with the name kept, each start of the field map (161) over at once, each Pokémon given (150) taken at once, each warp (190) and trip (573, with its prop near the player) made at once, each save (301) ended at once unwritten with a save present (300 gives 3), a door wherever 360 looks, A pressed each step (so YES
at every 62, and the first option of every choice menu, but the last option of a menu shown again in the same entry, by
its variable, bank and options), no Pokémon in the party (none marked for 281), no record of save section 14 in use, no badge, zone 0 with place 0, the player facing down, the clock at Monday 1 January 2024, none of 702's saved counts, the field generator at 0, the clock at 12 o'clock, no money, no Day Care egg waiting, no Unown form seen, empty PC boxes, no Mystery Gift waiting, no Great Marsh visit (its balls, steps and record 0), bit 0 of save section 10 + 0x74D clear, an empty bag with room for anything and every item in pocket 0 and no one present (101 removes no one), the looks a boy of trainer id 0 is offered, 608's points and the trades' records as the ROM gives them, each party screen left with no member and each trade made and over at once, save section 12 as a new game's (an empty store and a count of 0), each gym turn (714) shown at once, save section 23 + 0xBDB at 0 (484), section 23's u16 at + 0 and + 0x95C at 0 (480), of the 4,079 entries of the ROM's command
files 3,493 end,
12 stop at a command with no meaning yet (9 different commands), 521 at another error, most of them (394) at a
230 whose trainer has no line of that kind (the pass starts the trainers' shared routine with every trainer's number;
trainers without such a line have scripts of their own, `guess`), the rest at a 187, 208, 214, 408 or 632 naming a party slot past an
empty party, a 441 or 641 with no party given, a 567 of topic 4 with no party, people not present, a 233 whose number names a trainer past the archive (event
number 3927), a 368 with no water level, a 527 or 528 with no tram, a 374 with no walkways or a 604 with no lift (each entry runs alone, without the zone's 367, 526, 373 or 603), a 603 in zone 0, a 387 of item 0 (no berry chosen), a 378 with no bag, a 382 with no berry tree and a missing signboard, and 53 still run (A at every choice menu, 602's prop animation, the lifts' rides after 285, 525's effect 4, 43's messages between sounds, 388's pose, a 572's or 671's wait past the pass's 64 frames, or file 213's entries
12-15, not looked at). With `PT_SCRIPT_STOPS` naming a file, the pass writes each entry's outcome there, a line each. The commands that stop the most entries:

Of the 720 command ids the ROM's command files use (every entry walked as `tools/re/check_game_scripts.py` walks it,
following each jump and call), 688 have a meaning in the engine (`src/script/command_ids.h` and the flow commands),
1 more is in the table Link-only and out of scope, and 31 have none yet (counted 2026-12-24). By the explainer's reading
(`likely`) a player alone reaches none of those 31: they need another player, a friend's records or a move from a GBA
game (597, 598), and 414 is run by nothing.

| Command | Entries stopped |
|---|---|
| 477 | 11 |
| 478 | 5 |

Most of the entries 101 held stopped at 674, 828, 679, 210 and 461 in turn, and now end. So do the 284 entries 566
and then 34 held. The 29 that stopped at 813, and then the 27 of
them that stopped at 824, stopped at movement actions 22 and 23 and then
391, movement action 70, 814 and 825; they now end. The 22 that stopped at 390 now stop at later commands, and the 19 that stopped at 702 stop at 438. The 20 that stopped at 645 now end. Of the 28 that stopped at 438, 9 now end and the others stop at later commands. Of the 19 that stopped at 100, 6 now end, and of the 18 that stopped at 190, 14. Those that stopped at 505 and 392 now stop at later commands, mostly 45 and 393. The 18 that stopped at 411 now end, and the 17 that stopped at 81 stop at 87. Of those that stopped at 393, 45 and 439, most now end; one more reaches movement action 71. Of those that stopped at 281 and 354, 22 now end and the others stop at later commands; the 14 that stopped at 394 now end. Of the 21 that stopped at 87, 7 now end and most of the others stop at 84; those now stop at 82. The 11 that stopped at 302 and the 11 at 754 now end. The 12 that stopped at 787 now stop at later commands, mostly 826. Of the 16 that stopped at 82, 14 now end. The 24 that stopped at 826 now stop at later commands, mostly 300, or still run. The 12 that stopped at 300 now go on: one more entry ends, and 727 and 485 now stop 11 and 9. Of the 17 that stopped at 557, 12 now end. The 18 that stopped at 360 and then at 363 now go on: 7 more end. The one that stopped at 643 (the bedroom's) and the one at 346 now end. Of the 5 that stopped at movement action 71, Twinleaf's two among them, 4 end and 1 stops at action 41. The 9 that stopped at 109 now stop there for want of a person. The one that stopped at a 94 on 0xF2 (the lake's) now ends. The 4 of the Eterna Gym's file 73 that stopped at 713 and 714 now end, and 17 that stopped at 208, 215 and 448. With 102, 103, 817 and 818, 4 more end, and with 485 another 4. The Cycle Shop's entry 0, which stopped at 332, now ends, and the 5 that stopped at 113, and the T.G. Eterna Bldg's that stopped at 717. Of the 4 that stopped at 659 and 638, 3 now end and Hearthome's ends after 646, 647 and 648. The 5 of the Contest Hall that stopped at 303 now end, and the 6 that stopped at 572 now wait past the pass's end. The ones that stopped at 367 and 372 now end. The 3 that stopped at 671 now wait past the pass's end, the Pastoria Gym's 3 that stopped at 368 stop for want of the level the zone's 367 sets, and the one that stopped at 117 stops at 678. The Day Care's that stopped at 447 now ends. The 18 that stopped at 603 and 604 still stop there, 603 in the pass's zone 0, which has no lift, and 604 with no lift set up. Of the 7 that stopped at 669, 6 now end and one still runs at the pass's end. The 7 that stopped at 358 now end. Of the 8 that stopped at 373 and 374, 3 now end and 5 stop at 374 with no walkways. Of the 4 that stopped at 808, 3 now end and 1 stops at 693. Of the 8 that stopped at 785 and 786, 7 now end. The 4 that stopped at 610, the 5 at 811 and the 4 at 50 now end; of the 4 that stopped at 69, 2 now stop at 821, 1 at 757 and 1 still runs at the pass's end. Of the 11 that stopped at 726, 10 now end and 1 stops at 336; of the 5 at 695, 1 now ends, 1 stops at a 408 with an empty party and 3 at later commands. The 6 that stopped at 504 now stop at later commands, 4 of them at 708. The 2 that stopped at 821 now stop at 112, and the one at 757 at 783. The 11 that stopped at 527 now stop there for want of the tram that their zone's 526 sets up: 527 works, but the pass runs each entry alone, without its zone's level script, so these 11 do not count as ending. The 6 that stopped at 573 now end, the 6 at 437 and the 5 at 644. The 5 of file 500 that stopped at 712 then still ran at the pass's end, as their menu The Veilstone Store's entry (file 148 entry 7), which stopped at 427, now ends with 427, 820 and 419. Veilstone's prize counter (file 150 entry 0), which stopped at 678 and then at 774, now ends. Sunyshore Market's (file 164 entry 0), which stopped at 560, now stops there for want of a party member. Snowpoint City's (file 181 entry 0), which stopped at 639, now ends, the 3 signs of the move tutors' moves (file 211 entries 51 to 53) that stopped at 742, ROTOM's Room's (file 83 entry 8), which stopped at 771, Jubilife TV's draw of id numbers (file 11 entry 3), which stopped at 590, and its secret phrases (file 13 entry 3), which stopped at 580 (the pass leaves 580's screen at once, as a cancel). The Contest Hall's 5 that stopped at 404, and its 2 that then stopped at 336, now end, and so does file 406's entry, which stopped at 541. The Pokédex rating's 4 (file 411), which stopped at 291 and 289, now end. Of the 3 that stopped at 520, zones 353's and 456's now end and zone 282's goes on to 618. File 211's two that stopped at 131 go on to 830, and file 1112's that stopped at 112 goes on to 762. The TV interviewer's 11 (file 1116) that stopped at 567 go on, past 507: past 507 and 579 all end but topic 4's, which stops with no party. Of those that stopped at 793, 488, 631, 823 and 737, the Distortion World's (file 389) goes on to 788, file 480's to 632, file 1051's to 642, Amity Square's to 736, and the rest end. With 788, 736, 632 and 830, the Distortion World's entry ends, Amity Square's goes on to 829, file 480's stops at 632 with no party, and file 211's two go on to 223. With 223, 829, 453, 366, 530 and 619, those of file 211 and Amity Square's end, and file 412's goes on to 592, file 501's to 365 and 412, and file 1082's to 380. With 135, 143, 224 and 225, file 211's entries 13 and 14 end, and with 783 file 1112's entry 43 goes on to 807. With 676, file 423's entry 2 goes on to 675. With 592 and 635, file 412's entry (script 9600) ends.
came back after each record; since the pass takes the last option of a menu shown again, they end, and 6 more that
ran with menus (files 92, 209, 344, 375, 423 and 440) end too; file 479's entry 1 now stops at 596. The 4 that stopped at 778 now end, the 4 at 595, the 4 at 728, the 3 at 624, the 3 at 473, the 3 at 621, the 3 at 805, the 1 at 596, the 2 at 693, the 2 at 627, the 2 at 658 1 of the 2 at 791 the 1 at 540, 1 of the 3 at 74, the 2 at 651, the 1 at 614 and the 4 at 169, 170, 800 and 738, and the 2 at 574.

`script_test` prints the full list.

## Screens

The screen commands each open a screen and hold the script until it is left. The engine sets `ScriptState::screen`,
counts the frames since in `ScriptState::screenFrames` for whoever draws it, and waits (`Until::Screen`) until whoever
runs the screen clears it, or the runner does for 800. Play draws 800's swirl until the runner ends it, serves 782's phrase screen in the field menus (Command 782),
and runs none of the others, clearing each in the frame it opens, none drawn (O153). Each command's paragraph below has the evidence.

| Command | `Screen` | The screen, and how it is left | Record |
|---|---|---|---|
| 169 | `BallCapsules` | The Ball Capsule editor; B | `script_screens.py` |
| 170 | `TownMapView` | The Town Map to look at; B | `script_screens.py` |
| 171 | `Boxes` | The PC's boxes in a mode, its byte operand ([boxes.md](boxes.md)) | none: the explainer's reading, `likely` |
| 800 | `Overlay121` | Not named, a swirl that play draws; it ends by itself after 266 frames, which the runner counts | `script_screens.py` |
| 738 | `CardPick` | Three cards to pick from; not with A or B | `script_screens.py` |
| 782 | `Phrase` | A phrase of words; CONFIRM writes 1 to its variable, a quit leaves 0 | `script_phrase_screen.py` |
| 278 | `ContestRecord` | The player's link contest record; A or B | `script_key_screens.py` |
| 634 | `Unnamed634` | Not named; A or B | `script_key_screens.py` |
| 517 | `Geonet` | Geonet: text, then a menu; B | `script_geonet.py` |
| 165 | `PhraseInterview` | Questions answered with phrases; B when the player changes their mind | `script_phrase_interview.py` |
| 428 | `Hatch` | The party's first egg whose counter is 0 hatches; the nickname question | `script_hatch.py` |
| 299 | `Autograph` | An autograph drawn by touch; YES after DONE saves it | `script_autograph.py` |
| 763 | `Legend` | Pages of text over a scene, an app of its own; A through the pages | `script_legend_scene.py` |
| 176 | `GameClear` | The Hall of Fame entry (A ends its group scene), the save, the credits, then the title; never left to the script | `script_fame_write.py` |

## Link-only and out of scope

These commands need another DS or the Nintendo Wi-Fi Connection, which this port does not make. The engine refuses
them, and `tools/re/rank_refused.py` reads this table and leaves them out of its ranking. Each reason is from the
explainer's reading of the handler (`likely`); none was run.

| Command | Why |
|---|---|
| 246 | Starts the Colosseum's link battle from a work block the link set-up leaves in script slot 0x13 (file 213 entry 2, started by no script) |

## The link desks with no link

The Pokémon Center's upstairs desks (scripts 9001 and 9003) and the downstairs Wi-Fi desk (9202, zones 474-491)
lead to a link only through the commands below. With no other DS and no Wi-Fi profile, play answers each as a player
with neither would see it, so the desks end their talk and the commands past them are not reached:

| Command | Play's answer | Evidence |
|---|---|---|
| 569 | 2 at once: the player backed out of the rules, and 9001 ends | `confirmed`: B at 569's first menu gave 2 in the harness (house test-bed, `20 9001`), and 9001 ended with its goodbye |
| 242, 243 | 1 at once: the search ended, and 9001's list comes back | `likely`: the explainer's reading of 9001 (1 goes back to the list, 3 and 4 end, others go to the door and 515); not reached in a run, as 569's 2 ends 9001 before them |
| 675 | 0: no Wi-Fi profile | `confirmed`: 0 on the house save (`desk` run, 675 alone) |
| 759 | Nothing, and the script goes on | `confirmed`: its variable kept its value and the script went on, on the house save |
| 178 | 0: no Wi-Fi profile, and the script goes on a frame later | `confirmed` by `tools/harness/script_story_screens.py` on the house save; with a profile the game gives 1 and opens the Global Terminal's Wi-Fi feature (the explainer's reading) |
| 179 | Nothing: its variable keeps its value, and the script goes on at once | `confirmed` by `tools/harness/script_wifi_menu.py`: on the house save it opens the Wi-Fi menu (overlay 65, the explainer's reading) and waits; B ends it, and the script goes on about 22 frames later with the variable as it was. Play opens no menu |
| 339 | Nothing: no warp, and the desk's script goes on to its end | A choice of play's, not the game's: the game warps to the Union Room (zone 466), which with nobody else is empty; play does not enter it (O216) |

With those answers 515 (9001's walk to the Colosseum, only after 242 or 243 gives 2) is not reached; `pt_story`
counts it as unreachable, not refused. 163 (no operands; in the game it runs the Wi-Fi task in its mode 2, the Wi-Fi
menu and what it starts, the explainer's reading) is reached: 9202's first choice and YES save, fade out, close the
map and run 163 with no Wi-Fi profile (675 0) and no friends (676 0). Play goes straight on, to the 161 and the fade
in after it (`tests/play_scripts_test.cpp`, wifiDesk).
339 (9003's warp to the Union Room) is reached after a save with no link test; play stays at the desk instead.
The Battle Tower's link messages, 481 and 482, are reached only past 242 or 243 giving 2 too, and `pt_story` counts
them the same way ([400-499.md](script-commands/400-499.md), Commands 481 and 482).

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

Each command's paragraph, with its evidence, is in [script-commands/](script-commands/), a file per hundred
ids by the first id in the paragraph's heading (`script-commands/500-599.md` for 568).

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
