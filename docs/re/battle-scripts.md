# Battle scripts

ROM as in [rom.md](rom.md). The scripts that moves and battle events run: the three archives, how a command is
encoded and how long each one is, jumps, messages, and how scripts name each other. The battle AI's scripts
(`battle/tr_ai/tr_ai_seq.narc`) are another format, not covered here.

## Evidence

All evidence is static: `tools/re/check_battle_scripts.py ROM.nds`, 2026-12-06. As for game scripts
([game-scripts.md](game-scripts.md)), it checks two independent things against each other. Both pass.

| Check | What it tests |
|---|---|
| The code | For each of the 223 commands it follows the code that runs the command, along every path and into the battle overlay's functions it calls, and counts the words taken from the script. The result must equal the table in `src/formats/battlescript.cpp` |
| The code: messages and jumps | It reads from the code how many arguments a message takes by its tag, and which operands reach the step helper as a jump. It counts reads; it writes out no code |
| The data | Every file of the three archives (1,075; it prints the counts) is walked with those tables. Every word must belong to exactly one command, from the first word to the last |
| The data: jumps and script numbers | Every jump must land on a command of its file or on its end, and every script number that commands 35 and 60 take must exist |

It also tests the archive paths, the loader's size check, the read helper's two offsets, the last command of every
file, and the loads of 35, 36, 37 and 60. A `confirmed` row below that it does not test says so.

So every command's length is `confirmed`. **What a command does is mostly unknown**: only the commands whose effect on
the flow shows in the code are named below. The rest are numbers with a length until a harness run shows their effect
([Harness questions](#harness-questions)).

## Files

The code loads a script with an archive number and a member number. The game's table of archive paths (ARM9
0x02100498, [moves.md](moves.md)) gives the archives: `confirmed` (the checker reads the three paths there and prints
the member counts). The FAT id column: `confirmed`; no checker tests it (O315).

| Archive number | File | FAT id | Members | Started by (guess unless said) |
|---|---|---|---|---|
| 0 | `battle/skill/waza_seq.narc` | 163 | 501 | A move, by its number. 480 hold only command 36 |
| 1 | `battle/skill/sub_seq.narc` | 162 | 297 | Commands 35 and 60, by operand 1 (`confirmed`); battle events |
| 30 | `battle/skill/be_seq.narc` | 161 | 277 | Command 36: the effect number of the running move (`likely`: the move record's effect is below 277, [moves.md](moves.md)) |

| Fact | Confidence |
|---|---|
| A script is loaded whole into the battle's state, as words | |
| The loader checks the file's size against 1,600 bytes (400 words), and every file is within it | `confirmed`, static |
| What the loader does with a larger file | not followed |

## Encoding

A file is a list of little-endian 4-byte words. A command is a word below 223, then its operand words. Each file is
commands from its first word to its last (`confirmed`). The ROM holds 6,210 commands of 219 kinds. Commands 10, 53,
217 and 219 are never used.

**How the code reads operands** (`confirmed`, as read by the checker). Each handler first steps past its own command
word.

| What | Where |
|---|---|
| Command table: 223 Thumb code addresses | battle overlay (overlay 16), 0x0226E72C |
| Script position, in words | battle state +0xB4 |
| Script's words | battle state from +0x2700 |
| Read helper: reads the word at the position and steps past it | 0x02248AD0 |
| Step helper: steps by its second argument | 0x02248AF0 |

### Command lengths

The table `words` in `src/formats/battlescript.cpp`, in words with the command word: 1-6. It is our own table, built
from the two checks above.

| Case | Commands | What the handler does | Confidence |
|---|---|---|---|
| Waiting | seven | A path steps nothing, so the same command runs again on the next pass | `confirmed`, static; what they wait for is a harness question |
| Waiting | Commands 30 and 218 | The same, by stepping back their own two words | |
| End | Command 222 | Steps nothing and hands over to code outside the script | `confirmed` |
| End | 222 | Ends a script, or returns to the one that called it | `guess` |

### Messages

A tag word follows the message number, then as many argument words as the tag takes (`confirmed`, from the code's
switch on the tag).

| Commands | Message number at |
|---|---|
| Commands 18, 19 and 21 | operand 1 |
| 22 | operand 2 |

| Tag | Arguments |
|---|---|
| 0, and any tag above 60 | 0 |
| 1-8 | 1 |
| 9-30 | 2 |
| 31-51 | 3 |
| 52-59 | 4 |
| 60 | 6 |

The table is `messageArguments` in the same file. Which message bank the number reads, and what the arguments fill
in, are harness questions.

## Flow

### Jumps

A jump is a value read from the script: in words, signed, counted from the end of the command. The table `jumps`
lists the jump operands of each command.

| Fact | Confidence |
|---|---|
| 83 commands step by a value read from the script | |
| Most take one jump operand; 51, 99, 127, 173 and 176 take two or three (several targets) | |
| For 79 of them the code shows which operand reaches the step helper | `confirmed` |
| For 121, 133, 151 and 203 the checker cannot follow the value through the code. The data shows one operand that lands on a command in every use (one use each), and no other operand does | `likely` |
| All 1,165 jumps in the ROM land on a command or on their file's end | `confirmed` |
| Whether a command jumps on a condition, and which | harness question |

### Other scripts

| Command | What it does | Confidence |
|---|---|---|
| 35 | Replaces the running script by script *operand 1* of archive 1 | `confirmed`: the load helper receives archive 1 and the operand |
| 60 | Runs script *operand 1* of archive 1 and comes back | `confirmed`: the call helper receives archive 1 and the operand |
| 35 and 60 | All 274 such operands name a script that exists | |
| 36 | Replaces the running script by script *n* of archive 30, *n* read from the battle's state | `confirmed`; the checker tests that the load helper receives archive 30; where *n* is read: no checker tests it (O315) |
| 36 | *n* is the running move's effect | `likely` |
| 37 | Replaces the running script with a fixed one | `confirmed` |
| 23, 24, 61, 62, 90, 91, 117 and 147 | Load or call scripts named by the code, not by an operand | |

Every file ends with 222, 36, 35, 37 or a jump, so no script runs past its end (`confirmed`).

Reader: `formats::battlescript::read` (`src/formats/battlescript.h`) checks all of the above for one file.

## Harness questions

1. What each command does. Run a move with each command's handler watched; the waits, the conditions of the jumps.
2. Messages: the bank, and what each tag's arguments fill in.
3. What 222 returns to, and the depth of calls (60).
4. The battle state's fields the scripts read and write (the variables of commands with a variable number).
5. Which members of archive 0 a move number reads (501 members, 471 move records).
