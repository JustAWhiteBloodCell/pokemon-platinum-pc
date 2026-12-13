# A new game's save

What the save holds when NEW GAME's introduction ends and play begins, built by `sim::new_game::newGameBlocks`
(`src/sim/new_game.h`) from the tables `readRomTables` reads. The layout of blocks and sections is in
[saves.md](saves.md). Offsets below are block-0 offsets unless a block-1 offset is named.

## Evidence

`tools/harness/save_new_game.py` plays a new game from `title-jit.dst` without the JIT and dumps both blocks from RAM
when the play time starts. Hooks record the frame counter and seed at each reseed and the frame counter when section
12 is filled. Two runs:

| Run | Clock at boot | Frames waited at the title | Reseeds (frame counter, seed) |
|---|---|---|---|
| newgame1 | 2026-01-01 12:00:00 | 0 | 2,421 → 722,209,167; 16,066 → 638,336,732 |
| newgame2 | 2031-07-19 15:43:27 | 37 | 2,459 → 3,138,324,922; 16,104 → 3,037,675,271 |

With PT_ROM and PT_NEWGAME set, `tests/new_game_test.cpp` builds both runs from their inputs and compares
**every byte of both blocks** with the game's: 0 differ in either run. That makes every rule below `confirmed` for
the values these runs vary: the clocks, the frame counters, the seeds and what they draw, the trainer id's look,
section 20's key and the online id. Where the two runs hold the same value, the explainer's reading of the section's
initialisation (ROM tables and constants) agrees with the bytes, and the rule is `likely`: one value seen, from the
named table. Both runs use the boy
and seven-letter names (A typed until full), and both use DeSmuME's firmware (MAC 00:09:BF:12:34:56, birthday 6/23,
RTC offset 0). The game's code was read by the explainer session (rule 2). Its answers named the sections'
initialisation and are `likely` until the runs above.

Between the two runs, only these bytes of block 0 differ: section 0's clock, the trainer id and its look (0x78-0x7B,
0x83), section 12's word, section 17's seeds, section 20, section 23's seed, section 25's draws, and 8 bytes of section
29. Block 1 is the same in both.

## Inputs

Every input is a field of `NewGame`. The engine takes none of them from the host: a front end chooses them from the
game's own clock and frame counter.

| Input | Where it goes |
|---|---|
| Name, rival's name (8 codes as stored), gender (0 the boy, 1 the girl) | 0x68, 0x27E8, 0x80; the look at 0x83 |
| Firmware: RTC offset, MAC, birthday | Section 0 |
| `start`: the clock when NEW GAME starts its game, and the frame counter then | Section 25's seed; section 12 |
| `section12Frames`: the frame counter when section 12 is filled (two frames later in both runs) | Section 12 |
| `section20Key`: the high half of section 20's key | Section 20 |
| `afterIntro`: the clock when the introduction ends, and the frame counter then | Section 0's clock; the seed of the trainer id, sections 17 and 23 |
| `onlineId`: 12 bytes of the Wi-Fi library's login id | Section 29 +0x04 |

- **Seeds** ([rng.md](rng.md) G3): `frames + ((month × day + minute + second) << 24) + (hour << 16) + year`, year 0-99.
  Both generators are reseeded with it at both moments.
- **Section 20's key**: the explainer read it as `(vblank × 0x101) & 0xFFFF` from the console's vblank counter at
  0x027FFC3C. That does not fit run 2 (counter 2,606, key 0x2E2E), so where it comes from is a `guess`. The key only
  encrypts an empty record, so any value gives a valid save.
- **Online id**: the explainer says it is built from hardware entropy and is an identity for online play, not game
  state. Run 1 and run 2 differ only in its last word, +0x0C.

## Block 0

| Where | What | Confidence |
|---|---|---|
| 0x00 | u64 RTC offset; 0x08 the MAC, 6 bytes; 0x0E birth month, 0x0F birth day; 0x10 u32 1 | `confirmed` for the values the firmware holds |
| 0x14 | The after-intro clock as seven u32: year (0-99), month, day, weekday, hour, minute, second | `confirmed` |
| 0x30 | u32 days since 2000-01-01: `year × 365 + (year + 3) / 4 + T[month] + day − 1`, plus 1 from March of a year divisible by 4; T = 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 | `confirmed` for 9,497 and 11,522; the leap-day rule is `likely` |
| 0x34 | u64 `days × 86,400 + hour × 3,600 + minute × 60 + second` | `confirmed` |
| 0x64 | Options, u16 1 | `likely` |
| 0x68 | The name, 8 codes | `confirmed` for full names |
| 0x78 | Trainer id: the 2nd twister draw after the after-intro reseed | `confirmed` |
| 0x7C | Money, 3,000 | `likely` |
| 0x80, 0x81, 0x84 | Gender; 2; 12 | `likely` |
| 0x83 | The look: the u32 at ARM9 0x020ED770 + 16 × (id & 7) (column 0 of row id & 7) is v; record gender × 8 + v of the 12-byte records at 0x020ED7F0 gives its first word | `confirmed` for the boy (records 2 and 1); `likely` for the girl. Script command 342 can change it later |
| 0x98 | Party: capacity 6, count 0, six empty party slots from 0xA0 ([saves.md](saves.md), Empty slots) | `confirmed` |
| 0x1118 | Bit 0: flag 0x960 | `likely` |
| 0x1161, 0x1163 | 1 each | `likely` |
| 0x1208 | 1, then the 12 bytes of ARM9 0x020EC538 | `likely` |
| 0x1280 | The location record, the 20 bytes at ARM9 0x020EA12C: zone 415 (the bedroom), warp −1, x 4, z 6, facing 0; the respawn id at 0x12E8 is 1 ([saves.md](saves.md)). The running shoes' flag at 0x130E is clear | `likely` |
| 0x1328 | Pokédex: magic 0xBEEFCAFE; 0xFF over 0x1430-0x144F, 0x1644-0x1649, 0x136B and 0x13AB | `likely` |
| 0x1654, 0x1740 | Empty box slots | `confirmed` |
| 0x183C | u16 0xFFFF every 0x88 bytes, 16 times | `likely` |
| 0x20C4 | Berry patches: see below | `confirmed` |
| 0x27E8 | The rival's name, 8 codes; then 0xFF over 0x27F8-0x2803 | `confirmed` for full names; the 0xFF run is `likely` |
| 0x2818 | u16 4; at 0x281C the bank word of bank 0x1B9 entry 0x63 (below), 0x0501; 0xFF over 0x281E-0x2847 | `likely` |
| 0x3CF4 | `section12Frames + second + (((((year × 32 + month) × 32 + day) × 32 + hour) × 32 + minute) × 32)`, from the `start` clock | `confirmed` |
| 0x4610 | 1 | `likely` |
| 0x4644 | u16 0x1234 every 0x74 bytes 12 times, then at 0x4BD8 every 0x98 bytes 4 times; 0x12 over 0x4E60-0x4E71 | `likely` |
| 0x4E80 | 20 records of 0x38 bytes: +5 = 2, +6 = 0x0C, 0xFF over +0x07-+0x1D, +0x20-+0x21, +0x24-+0x29, +0x2C-+0x31, +0x34-+0x37 | `likely` |
| 0x52E8 | 0x1E every 8 bytes, 100 times | `likely` |
| 0x5610 | u16 0xFFFF at +0 and +0x10 of six 0x2C-byte entries | `likely` |
| 0x5660 | The 1st twister draw after the after-intro reseed; 0x5664 = draw × 0x6C078965 + 1 | `confirmed` |
| 0x5B88 | u32 0x8C, 8 times | `likely` |
| 0x61B4 | Section 20: 0xDA u16 of the LCG stream from the key; the key at 0x6368: low half 0, high half `section20Key` | `confirmed` |
| 0x7237 | 1; 0x7238 = (0x5664's value) × 0x5D588B65 + 1 | `confirmed` for the seed |
| 0x739C | Four records of four u16 from the 10-byte records at ARM9 0x020E54A2 (byte b0, byte b1, s16 bank, u16 index, s16 bank, u16 index): b0, b1, then each bank word, or 0xFFFF for bank −1 | `likely` |
| 0x7F24 | The 1st and 2nd twister draws after NEW GAME's reseed; 0x7F30 and 0x7F32 u16 0xFFFF; 0x7F34 u32 0x15 | `confirmed` |
| 0x8D50 | 156 records of 0x18 bytes, 0xFF over +8-+0x17 | `likely` |
| 0x9BF8 | Wi-Fi user data: u32 0x40, the online id at +4, u32 0x4144414A at +0x24, CRC-32 (zlib's) of +0-+0x3B at +0x3C; then 32 records of 0x38 bytes from +0x1C0 with u16 0xFFFF at +0 and +0x10 and 2 at +0x2E | `confirmed` |
| 0xC7F0 | Six empty party slots | `likely` |
| 0xCEB0, 0xCEF4 | 2; 1 | `likely` |
| 0xCF08 | u32 0xFFFFFFFF | `likely` |
| Sections 27, 28, 30, 31, 33, 34, 35 | Each ends in its CRC-16 ([saves.md](saves.md)) over its slot before it | `confirmed` |

Every other byte is 0.

A **bank word** is the sum of the sizes of the banks listed before `bank` in the u16 list at ARM9 0x020E550C (sizes
in the u16 list at 0x020E5522), plus the index; 0xFFFF for a bank not listed.

### Berry patches

128 records of 14 bytes from 0x20C4. Record i takes the pair (item, value) i of the u16 pairs at 0x021D0FA0 in
overlay 57:

- byte 0 = (item − 0x94) mod 256, the berry;
- byte 1 = 5;
- u16 +2 = 240 × byte 4 of the berry's member of `itemtool/itemdata/nuts_data.narc` (member berry − 1), or 0 for a
  berry outside 1-64;
- u16 +8 = the value;
- u16 +0xA = 0x364.

Overlay 57 holds 118 pairs and then two zero pairs before it ends, so 120 pairs. The loop runs while i < 128 or i
< 0x76, so the last 8 records read past its end, where the introduction's overlay 73, loaded at the same address
0x021D0D80, left its bytes 0x400-0x41F. Both runs match this. +0xA and +0xB are 100 and 3.

## Code tables

The tables above that the engine reads from the game's code, as `src/sim/new_game.cpp` names them: the overlay
(none for ARM9) and the offset in it. ARM9 loads at 0x02000000; overlays 57 and 73 both load at 0x021D0D80.

| Constant | Code | Offset | Table |
|---|---|---|---|
| `kLookTable` | ARM9 | 0xED770 | the look table (0x83) |
| `kLookRecords` | ARM9 | 0xED7F0 | the look records (0x83) |
| `kMarkers` | ARM9 | 0xEC538 | section 5's twelve bytes (0x1208) |
| `kStartLocation` | ARM9 | 0xEA12C | the location record (0x1280) |
| `kSection23Records` | ARM9 | 0xE54A2 | section 23's records (0x739C) |
| `kBankIds`, `kBankSizes` | ARM9 | 0xE550C, 0xE5522 | the bank word's lists |
| `kBerryPairs` | overlay 57 | 0x220 | the berry pairs |
| `kBerryPairsPast` | overlay 73 | 0x400 | the 8 pairs read past overlay 57's end |

The values a new game writes where they stand (the `likely` rows of Block 0) are the tables `kWords` and `kFills`;
each row names its section, and its meaning where saves.md or this page gives one.

## Script 9600

When the new game's field starts, before the first map, the game runs script 9600 (file 412, entry 0) to its end in
one call; Continue does not run it (the explainer's reading, `likely`). `tools/harness/script_new_game.py` reads every
flag and variable as that call starts, two frames on, and at first control: before it only flag 0x960 is set and no
variable; after it 112 more flags (371 to 716, 1106 and 1252), variables 0x4035 0x8200, 0x4040 9, 0x4070 1 and 0x4093 1,
and two from the field generator: 0x403C the second of three draws (Command 592) and 0x4041 the third % 98 + 2
(Command 635), the generator three draws on (`confirmed`). Flag 497's person stands in the first floor's way out until
the story clears it, and 0x4070 at 1 is what makes Twinleaf's trigger at (108-115, 867) of zone 411 turn the player
back from the way north. By first control the flags are the same and variable 0x40F9 is 1 as well: zone 415's
level-script row runs file 1056's entry 2 while 0x40F9 is 0, which sets it.

Play runs 9600 for a new game (`PlayOptions::newGame`) before its zone's scripts; with `PT_NEWGAME` set to the
directory of the harness's dumps, `tests/play_saves_test.cpp` compares every flag and variable it sets with the game's
from the game's generator state: 0 differ. The bits past flag 2911 that a list of the save's flags would show
(2984, 3000, 4320 and up) are the other bytes of block 0 above, not flags: the flags end at 0x1158.

## Block 1

The current box 0, 540 empty box slots, the box names from 0x11EE4 (`msgdata/pl_msg.narc` bank 18 entries 6-23, then
0xFFFF, then zeros, 0x28 bytes each), and the wallpapers at 0x121B4 (box i gets i mod 16). `confirmed`: equal to
the game's in both runs.

## A file to start from

`newGameFile` makes the file `pt_play --new-game` starts from: the blocks at a clock with frame counters 0, an empty
rival's name and firmware of zeros, in `firstSaveChip`'s chip, then saved as [saves.md](saves.md#writing) writes, with
the player on the start location's tile. The game writes that tile (0x287E, 0x2882) at its first save, not in the
new game; in the dumps it is 0.

The game loads a new game play saved: [saves.md](saves.md#saving-from-play) (n1), with the player's record that
`writeSave` adds to section 11.

## Before the introduction

At the intro's first frame the blocks are the same but for what the introduction and the step after it write: the
names, section 0's firmware and clock, the trainer id and look, sections 17 and 23's seeds and section 29's online id.
Three earlier runs (two clocks, two frame counts at A) compared them, with block 0 found by the Pokédex's mark, which
moves with the heap between runs. `likely`.

## Not verified

- The girl, and names shorter than seven letters: what follows the 0xFFFF in a name, the look, and 0x27F8-0x2803.
- A front end that takes the inputs from its own clock and frame counter.
- Where section 20's key comes from.
