# A new game's fresh state

ROM `CPUE` rev 0, DeSmuME `b549f71b`. What the game holds in its two save blocks ([saves.md](saves.md)) when NEW
GAME is chosen, before the intro (Rowan, the name and the look) writes anything. The engine builds the same bytes in
`src/sim/new_game.cpp`; `pt_new_game` writes them to a file.

**Evidence.** `tools/harness/title_new_game.py` starts a new game from `title-jit.dst` with an empty battery, reads
both blocks from RAM at the second run of 0x021D0D80 (the intro's first frame, after the "new game" step) and
compares them with `pt_new_game`'s. Three runs (two clocks, 2026-01-01 12:00:42 and 2031-03-07 07:05:51, and two
frame counts at A): every byte equal but the [seeded ranges](#not-built). `confirmed` for what is built.

## Where the blocks are in RAM

Block 0 moves with the heap between runs. The Pokédex's mark (0xBEEFCAFE, bytes `FE CA EF BE`) sits at block 0 +
0x1328 and is found near 0x0227D000; block 1 follows at block 0 + 0xCF2C. `likely` (three runs).

## Sections

Block 0 is 37 sections at fixed offsets, listed in `sectionOffset` and `sectionSize` in `src/sim/new_game.cpp`. A
fresh block is zero but for these, `confirmed` by the comparison:

| Section | What a new game writes |
|---|---|
| 0 | The clock at the start: +0x10 = 1; then year − 2000, month, day, weekday, hour, minute and second as u32s; then the days since 2000-01-01 (u32) and the seconds since 2000-01-01 00:00:00 (u64). Weekday = (6 + days) mod 7 |
| 1 | Options byte 1, money 3,000 at +0x18, +0x1D = 2, +0x20 = 12 |
| 2 | The party: count 6 and six blank entries from +8 (a blank entry is an empty Pokémon encrypted as [saves.md](saves.md) says) |
| 4 | Flag 0x960 set |
| 5 | Bytes +1, +3, +0xA8, and twelve bytes from ARM9 0x020EC538 at +0xA9 |
| 6 | The start location's 20 bytes from ARM9 0x020EA12C, and +0x68 = 1 |
| 7 | The Pokédex mark and its 0xFF runs |
| 8–36 | Record headers, 0xFF and 0x12 runs and a few single bytes; the code lists each |

Sections 27, 28, 30, 31, 33, 34 and 35 end with the save's CRC-16 ([saves.md](saves.md)) of their data and the four
zero bytes after it, stored at data size + 4. Block 1 holds 18 boxes of 30 blank box entries, the box names (text
bank 18, entries 6–23) at 0x11EE4, 0x28 bytes each, and the wallpapers (box i has i mod 16) at 0x121B4.

## The first step

After the intro the field starts in zone 415, the bedroom, at tile (4, 6): `likely`, as `newgame-jit.dst` (made by
playing a new game to its first frame in the field) stands there ([saves.md](saves.md)). `pt_play --save FILE
--new-game NAME` writes a chip image to FILE and starts from it: the fresh blocks with their footers in half 0
(block 1 ends in eight zero bytes before its footer, as in every save seen), and in half 1 the same with the name,
the gender and that start written as a save writes them ([saves.md](saves.md#writing)).

## Not built

Five ranges of block 0 differ from run to run and are drawn from the game's seed (the clock and the frame count at
the new game): 0x3CF4 (4 bytes), 0x61B4 (0x1B8), 0x7F24 (8), 0x9BFC (12) and 0x9C34 (4). The engine leaves them zero
([O82](../open-items.md)). Nor is the intro (Rowan, the naming screen, the choice of look) or what the step after it
writes but the name, gender and start: the trainer id stays 0, the console's data, the look and the play time are not
written, and the facing at the start is left as the fresh block has it.
