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

What a condition byte tests is a `guess`: a comparison result left by an earlier command.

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

## Variables

Many operands go through one lookup (ARM9 0x0203F118, read from the code, `likely`):

| Operand | Is |
|---|---|
| below 0x4000 | a plain number |
| 0x4000-0x7FFF | a saved variable, kept in the save data |
| 0x8000 and up | a temporary variable, kept with the running scripts |

A second helper returns the variable's value, or for a plain number the number itself. Which operands of which
commands go through it is not listed yet. **Flags** are not found yet: no command has been shown to test or set one.

## In the engine

`src/formats/gamescript.*`:
- `operandLength` gives the length of any command, modes included.
- `readScriptFile` walks a command file from its entries the way the checker does. It refuses jumps outside the
  commands, overlaps and unended lists.
- `readLevelScripts` reads level scripts.
- `resolveScript` turns a number into a file, a message bank and an entry.

`tests/gamescript_test.cpp` builds files in the test. With `PT_ROM` set, it also walks every command file of the ROM.

## Harness questions

1. What each command does. Start with the most used commands reached from entries: 17 (4,983 uses, 4 bytes;
   guess: compare a variable with a value, setting what 28 and 29 test), 44 (4,766 uses, one byte; guess: show
   message *n* of the script's bank), 52 and 97 (no operands, 2,988 and 2,608 uses; guess: wait for a button, close
   the box).
2. What the condition byte of 28 and 29 tests, and which commands set the result it reads.
3. Command 461: does its target run beside the calling script?
4. Level script types 1-4: when each runs.
5. Where flags live and which commands read or write them. A person's word 8 is a likely flag (events.md).
6. The movement actions (0-153) and counts.
7. The fallback file for script number 0.
