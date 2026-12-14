# Battle Frontier scripts

ROM as in [rom.md](rom.md). The Battle Frontier's facilities run a second script language with its own 204
commands. Script command 708 starts it ([700-799.md](script-commands/700-799.md), Command 708). This page covers
the files, how a command is encoded and how long it is, flow, lists and movement lists, and the scene table that
picks a file. What most commands do is not here yet.

**Evidence.** `tools/re/check_frontier_scripts.py ROM.nds` (static, 2026-12-14) passes every claim marked
`confirmed` here. The lengths come from the explainer's reading of the 204 handlers
(`~/pt-explainer/out/sweep-08.txt`, `likely`). The checker walks every file with them, from every entry, through
every jump and call, and finds:
- every command id reached is in the table;
- no two commands share a byte;
- no command shares a byte with a movement list;
- every movement list ends.

The checker also reads the command table's size and its 204 handlers from overlay 104. `frontier_script_test`
walks the same files with the engine's reader (`src/formats/frontier_script.cpp`).

Results: 6,357 commands, 179 of the 204 ids. Of the bytes no command or movement list owns, the checker marks the
list bodies, and the rest are 257 runs of zero padding and 11 runs it does not explain. The 11 are movement lists
and record lists named by no command it reaches, and code that no entry reaches. So the lengths of the 179 ids used
are `confirmed`. The 25 unused ids (9, 21, 24, 30, 38, 39, 46, 48, 59, 60, 77, 79, 82, 83, 91, 110, 116, 117, 129,
131, 150, 164, 165, 168, 203) are `likely`.

## Where

`frontier/script/fr_script.narc` (FAT id 340): 11 members, 252 to 13,492 bytes, none compressed. `confirmed`.

## Files

`confirmed`. Commands are 2-byte little-endian ids followed by their operands, unaligned.
- **Entry table** at the start: s32 offsets, each relative to the end of its own 4 bytes, ended by the u16 0xFD13.
  Files have 1 to 4 entries. The 0xFD13 is followed by 2 zero bytes in every file.
- **Commands.** Each command's operands are a fixed list of kinds (below). Ids 204 and up are not commands.

| Kind | Bytes | What |
|---|---|---|
| h | 2 | a number as it is |
| w | 4 | command 40 only: the movement list's offset, relative to the end of the command |
| b | 1 | a number as it is |
| x | 2 | a value: below 0x8000 the number itself, else a variable's content (`likely`) |
| v | 2 | the variable the command writes (`likely`) |
| W | 4 | s32 offset relative to the end of this operand: a jump target, or for 34, 36, 42 and 44 a list |

The kinds of each command are `kOperands` in `src/formats/frontier_script.cpp`.

## Flow

`confirmed` by the walk: these commands end a straight run of code, and the targets of 10, 11, 12 and 14 are
commands.
- **1** ends the script; **2** ends it and closes the Frontier screen (`likely`); **4** (x x) ends it after setting
  a scene (`likely`).
- **10** jumps (W).
- **11** (b W) jumps if the last comparison matches condition b. **14** (b W) calls if it matches. The conditions
  are as the field scripts' (`likely`).
- **12** calls (W); **13** returns.

## Lists

`likely`. Commands 34, 36, 42 and 44 take a W that names a list of records. A list is not code. Each record starts
with a u16 id, and the list ends at the id 0xFD13. Padding to 4 bytes follows. The checker marks a list as the
bytes from its start to the first 0xFD13. Command 36's records are 11 bytes in files 6 and 7 and 12 bytes in file
10 (`guess`: a field that differs by scene; not read yet).

## Movement lists

`confirmed` by the walk. Command 40 (x w) names a movement list: steps of a u16 action and a u16 count, ended by
the u16 0xFD13 alone. The next command may follow at once. Movement lists that another follows are padded to 4
bytes.

## Scenes

The scene table is at overlay 104 + 0x116B4 (RAM 0x0223F394): 17 rows of 0x28 bytes, one per scene K, which
command 708 names.
- +0x0C: the script file (u16, a member of fr_script.narc).
- +0x0E: the message bank (u16, a member of pl_msg.narc).

The other fields are not read yet. `confirmed`: every row names a file of the archive and a bank that exists, and
row 3 names file 1. What each scene is comes from the explainer's reading of each bank's text (`likely`):

| K | File | Bank | Scene |
|---|---|---|---|
| 0-2 | 4, 0, 5 | 204, 204, 206 | not a facility; unknown use |
| 3, 4 | 1 | 365 | Battle Factory |
| 5-8 | 6, 7, 8, 9 | 304, 304, 305, 306 | Battle Tower rooms |
| 9, 10 | 3 | 549 | Battle Hall |
| 11-13 | 0 | 200 | Battle Castle |
| 14 | 10 | 15 | `guess`: the multi or Wi-Fi lobby |
| 15, 16 | 2 | 537 | Battle Arcade |
