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
| 94 | 2: a person, 4: offset | Give a movement list to a person (`likely`: the target is always a movement list) |
| 461 | 6, then 4: offset | Its target is commands, the next command too (guess: start another script beside this one) |

What a condition byte tests is in [Variables and flags](#variables-and-flags).

Commands that cannot be reached from any entry are counted, and checked to decode, but nothing runs them. That is
4,863 bytes of commands, often a lone end after a jump, and 2,128 bytes of movement lists.

## Level scripts

Run when a zone loads or at fixed moments (guess). `confirmed` for the layout:

| Part | What |
|---|---|
| Entries | A type byte (1-4) and a 4-byte value, until a zero byte |
| Table | For the type 1 entry (at most one): its value is an offset from the end of the value to rows of three 2-byte words, variable, value and script number, until a zero word |
| Zero bytes | To the end |

Types 2-4 carry a script number. Every row's variable is a saved variable, 0x4000-0x7FFF
([events.md](events.md) checks it). Guess: a row runs its script when the variable equals the value. What sets
types 2-4 apart is unknown.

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
`tools/harness/script_commands.py`, which runs the friend's mother's script in the friend's house and changes one thing
each time: a flag, a variable, or command 73's operand as its handler starts. The rest are `likely`: read off the code,
not yet run with a change (question 2).

**The block** of saved variables and flags is at RAM 0x0227EF5C in that state (`confirmed`: setting a flag or a
variable there changes the branch the script takes).

**Lookup.** An operand that may name a variable goes through one lookup (ARM9 0x0203F118):

| Operand | Is |
|---|---|
| below 0x4000 | not a variable: the lookup gives nothing |
| 0x4000-0x411F | one of 288 saved variables, 2 bytes each in the save data; a higher id calls what is likely an assertion |
| 0x8000-0x800D | one of 14 temporaries, fields of the running scripts' shared environment (ids map to its fields 41-54) |

A second helper (0x0203F150) gives a variable's value, or for an operand below 0x4000 the operand itself.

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

## In the engine

`src/formats/gamescript.*`:
- `operandLength` gives the length of any command, modes included.
- `readScriptFile` walks a command file from its entries the way the checker does. It refuses jumps outside the
  commands, overlaps and unended lists.
- `readLevelScripts` reads level scripts.
- `resolveScript` turns a number into a file, a message bank and an entry.

`tests/gamescript_test.cpp` builds files in the test. With `PT_ROM` set, it also walks every command file of the ROM.

`src/script/` runs scripts ([script-runner.md](../design/script-runner.md)) with the meanings of Flow and of
Variables and flags. Run from a fresh state, of the 4,079 entries of the ROM's command files 289 end, and 3,790 stop
at a command with no meaning yet (82 different commands). The commands that stop the most entries:

| Command | Entries stopped | Seen in its handler |
|---|---|---|
| 96 | 3,017 | No operands; reads the field, then waits. First after 73 in people's scripts (guess: stop the people around) |
| 75 | 284 | One value; then waits |
| 54 | 147 | Two 2-byte operands; text and window routines (guess: a message box) |
| 188 | 32 | Four 2-byte operands |
| 55 | 25 | One 2-byte operand |
| 20 | 20 | One 2-byte operand; then waits |
| 645 | 20 | Two values |
| 44 | 14 | One byte; then waits |
| 568 | 13 | A value and a variable |
| 394 | 12 | |

`script_test` prints the full list.

## Harness questions

1. What each command does, in the order of the runner's table in [In the engine](#in-the-engine): the commands that
   stop the most scripts first (96, 75, 54, ...). 96 and 104 (face the player, a guess) act on people. Also 44 (4,766 uses, one byte; guess: show message *n* of the
   script's bank) and 52 and 97 (no operands, 2,988 and 2,608 uses; guess: wait for a button, close the box).
2. Confirm the rest of [Variables and flags](#variables-and-flags): 18, 31, 35-42, conditions 0, 2, 3 and 5, and
   the sizes at their edges. `script_commands.py` shows how: a script that uses them, one change a case.
3. Command 461: does its target run beside the calling script?
4. Level script types 1-4: when each runs.
5. Which flag a person's word 8 names (events.md), and where in the save the flag and variable bytes are.
6. The movement actions (0-153) and counts.
7. The fallback file for script number 0.
