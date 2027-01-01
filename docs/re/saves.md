# Battery saves

The game's own save in the cartridge's backup memory: its layout, blocks and checksums, and where some of the game's
state sits in it. ROM `CPUE` rev 0, DeSmuME `b549f71b`. Offsets are in hexadecimal, little-endian.

**Saves.** Three saves made in the harness (`.harness/battery/`, never in the repository), each the first save of its
game, by the in-game menu:

| Made from | Place |
|---|---|
| `grass-jit.dst` | the first route, tile (115, 854) |
| `grass-jit.dst` after one step left | |
| `newgame-jit.dst` | the bedroom, tile (4, 6) |

Findings come from comparing the three files with each other and with RAM values already confirmed
([battle.md](battle.md), [encounters.md](encounters.md)). A claim from the saves is:

| Confidence | When |
|---|---|
| `likely` | the three files and RAM agree on it |
| `guess` | otherwise |
| `confirmed` | an edited save, loaded by the game, does what it predicts ([Proof by the game](#proof-by-the-game)) |

## The file

| Fact | Value |
|---|---|
| Size | the `.dsv` file holds the chip's 524,288 bytes (4 Mbit, DeSmuME's log says so), then a 122-byte footer of DeSmuME's own |
| Where DeSmuME on Linux writes it | `$XDG_CONFIG_HOME/desmume/<rom name>.dsv`, not the battery folder the harness names |
| What the harness does | `tools/harness/nds.py` sets that variable to the run's battery folder, so the save lands in `<battery>/desmume/` instead of being lost with the Flatpak sandbox |

## Halves and blocks

The chip is two halves of 0x40000 bytes, and each half has room for one copy of each block. A half holds two blocks,
one after the other:

| Block | Offset in the half | Size | Holds |
|---|---|---|---|
| 0 | 0x00000 | 0xCF2C | The game's state: player, party, position, flags ([Block 0](#block-0)) |
| 1 | 0x0CF2C | 0x121E4 | The PC boxes ([Boxes](#boxes)) |

**Footer.** The last 0x14 bytes of each block:

| Offset | Size | Field | Confidence |
|---|---|---|---|
| 0x00 | 4 | A: goes up by one when both blocks are saved. A block 0 and a block 1 with the same A belong together | `confirmed` ([Which copy loads](#which-copy-loads), [Where a save goes](#where-a-save-goes)) |
| 0x04 | 4 | B: goes up by one at each save of this block | `confirmed` (the same) |
| 0x08 | 4 | The block's size, footer included | `likely` |
| 0x0C | 4 | 0x20060623 | `likely` (in all six footers) |
| 0x10 | 2 | Block number (0 or 1) | `likely` |
| 0x12 | 2 | CRC-16/CCITT (polynomial 0x1021, start 0xFFFF, no final XOR) of the block without its footer | `confirmed` for block 0: matches all six blocks; an edit with the CRC fixed loads, the same edit without is refused ([proof](#proof-by-the-game)) |

### Which copy loads

The game chooses each block's copy on its own, so the two it loads may lie in different halves.

All `confirmed` by `tools/harness/save_halves.py rule`, which boots the game on chips with random footers and reads
the blocks loaded and the load's result from RAM: 14 random chips (seed 33) and the 27 of [Writing](#writing), none
against the rule, after 60 more with the probe it was made from. The explainer's reading (`save-halves.txt`) gave the
result's values.

| Term | Rule |
|---|---|
| Valid copy | its size, magic, block number and CRC hold |
| Newer of two valid copies | the larger A, then the larger B, unsigned; 0 is newer than 0xFFFFFFFF |
| Both words equal | the lower half's is taken |

| Valid copies | A of the newest block 0 and the newest block 1 | Loaded | Result |
|---|---|---|---|
| none of block 0 or none of block 1 | | nothing | lost |
| two of block 0 | equal | the newest of each | whole |
| two of block 0 | not equal | the older block 0, the newest block 1 (their A is not compared) | older |
| one of block 0, two of block 1 | equal | the newest of each | older |
| one of block 0, two of block 1 | not equal | block 0 and the older block 1 if their A are equal, else nothing | older, or lost |
| one of each | not compared | both | whole in the same half, older in different halves |

What the player sees before the main menu (`confirmed`, the screens of 28 chips, not kept):

| Result | Shown |
|---|---|
| whole | nothing, even when a newer copy with a wrong CRC was passed over |
| older | bank 406's entry 0, which says that the save is corrupted and the one before it is loaded |
| lost | bank 406's entry 1, which says that the save is erased. The chip was not changed up to that message; what the game does with it afterwards was not run |

The save object is at 0x0227E19C:

| Word | Meaning |
|---|---|
| + 0x10 | the result: bit 0 older, bit 1 lost |
| + 0xC | 1 makes the next save write both blocks; it is 1 after an older or a lost load |

### Where a save goes

`confirmed` from the chips the game wrote with command 301 and with the field menu's SAVE:

| Case | Written | A | B |
|---|---|---|---|
| The first save of a game | both blocks, to the upper half | 1 | 1 |
| **Boxes unchanged** | block 0 alone, over its copy that was not loaded or saved last. The next such save goes to the other half again, and block 1 stays where it is | stays | one up |
| **Boxes changed** (seen with command 585's change to block 1), or an older load before | each block over its own other copy | both the same, one up | each its own, one up |

So a game saved twice without touching the boxes has its newest block 0 in the lower half and its only block 1 in the
upper, both with A 1.

### Section CRCs

Seven sections of block 0 end in a CRC of their own, of the same kind as the footer's, then two bytes it does not
cover:

| Section | Block 0 + | Bytes |
|---|---|---|
| 27 | 0x8180 | 0xBD0 |
| 28 | 0x8D50 | 0xEA8 |
| 30 | 0xA4C0 | 0x1000 |
| 31 | 0xB4C0 | 0x1330 |
| 33 | 0xCE80 | 0x30 |
| 34 | 0xCEB0 | 0x10 |
| 35 | 0xCEC0 | 0x48 |

| Rule | Confidence |
|---|---|
| Neither the load nor the save checks or makes them again: a wrong one stayed as it was through both | `confirmed` |
| The routine that changes section 27 makes its CRC, seen in the frame of the change | `confirmed` |
| The same for the other sections | `likely` (the explainer) |

`writeSave` makes one again when the section's bytes differ from the loaded ones (`renewSectionCrcs`).

## Sections

The game's table of sections is in RAM, 16 bytes a section, the section's offset in its block at + 0:

    table = block 0's start - 0x14 + 0x2002C

It has 38 sections: 0-36 in block 0, section 0 at + 0 to section 36 at + 0xCF08, and 37, the boxes, in block 1. Read
in the house state of `tools/harness/script_commands.py`, `confirmed` for the offsets the tables below use.

The README's row counts the sections settled, 38 of 38: the engine reads and writes 30, and keeps 8 byte for byte that
only hardware a PC lacks fills.

| Sections | Count | Engine |
|---|---|---|
| 0-8, 10, 11, 12, 14-23, 25, 27, 29, 30, 31, 33, 34 and 37 | 30 | read and written. Many are read only in part, and their other bytes kept; the tables below give each field. Which of them play changes as the game does: [O251](../open-items.md) |
| 9, 13, 24, 26, 28, 32, 35 and 36 | 8 | kept as they are, [below](#sections-only-other-hardware-fills) |

Evidence:

- `save_sections_test` fills the sections without other tests with a pattern and gets every byte back.
- `tools/harness/save_load.py --sections`, on such a save written by the engine: in the game's RAM 36 sections are
  the file's byte for byte; sections 0 and 1 differ by 3 bytes, the clock and the play time (`confirmed`).

## Block 0

Block 0 is a copy of RAM from 0x0227E1B0 (`likely`): in `grass-jit.dst`, the 0xCF18 bytes there differ from the save
made from that state in 213 bytes only (play time, position and object records among them), and the variables and
flags are byte for byte the same. So the script runner's block at RAM 0x0227EF5C is block 0's offset 0xDAC.

The tables below give offsets from block 0's start, grouped by what they hold.

### The clock

Section 0 (block 0 + 0). Play reads and writes 0x0010, 0x0014 and 0x0030.

| Offset | Size | Field | Confidence and evidence |
|---|---|---|---|
| 0x0010 | 4 | The game clock runs: 1 once a new game starts it | `likely` (the explainer's `game-clock.txt`); 1 in every harness state |
| 0x0014 | 28 | The game clock's last reading, a u32 each: year − 2000, month, day, weekday (0 Sunday), hour, minute, second | `confirmed` by `tools/harness/berry_clock.py`: the field's tick stores each whole-minute reading here, and an earlier one when the clock goes back ([berries](../design/berries.md#the-state-clock)) |
| 0x0030 | 4 | The game clock's day count, days since 2000-01-01 (9497 for 2026-01-01) | `confirmed` by `tools/harness/berry_clock.py`: a day forward moves it and clears flags 0xAA0-0xB5F |
| 0x0034 | 8 | The adventure's start, in seconds from 2000-01-01 | `confirmed`: the trainer card shows it as a date ([trainer-card.md](trainer-card.md), c1) |
| 0x003C | 8 | The first Hall of Fame entry, as 0x34 | `confirmed` the same way, with flag 0x964; command 176 writes the clock's time on a first clear and leaves it on a later one (script_fame_write.py) |
| 0x0048 | 1 | Section 0 + 0x48: 1 once command 684 has run | `confirmed` set by 684 in RAM (`tools/harness/script_tv_phrases.py`; section 0 at block 0 + 0 by the section table); not changed in a save file and loaded |
| 0x0048 | | Its reader: the title's app (overlay 97) | the explainer's, `likely` |

### The player

Section 1 starts at block 0 + 0x64.

| Offset | Size | Field | Confidence and evidence |
|---|---|---|---|
| 0x0064 | 2 | The options word: text speed, sound, battle style and scene, button mode and frame ([options.md](options.md#the-word)) | `confirmed`: 1 in a new game; written before the options screen opens, the screen shows its values; YES writes the screen's values back (o1, o2, o9) |
| 0x0068 | 16 | Player name, the game's character codes, 0xFFFF after the last | `confirmed`: the same codes as the battler's name in RAM; three codes and 0xFFFF in the save, the field menu's trainer-card entry shows three characters after Continue (n1) |
| 0x0078 | 4 | Trainer id (two u16) | `likely`: equals the trainer id in the party entry and the battler (+0x74) |
| 0x007C | 4 | Money | `confirmed`: 3,000 in the new game, 3,500 after the first battles; set to 123,456, the game's RAM holds it ([proof](#proof-by-the-game)) |
| 0x0080 | 1 | The player's gender: 0 the boy, 1 the girl | `confirmed`: 0 in the three saves; set to 1, the girl stands on the field after Continue (g1) |
| 0x0081 | 1 | The region byte the trainer card copies: 2 here | `confirmed` as copied (trainer-card.md); its meaning is a `guess` |
| 0x0082 | 1 | Badges, one bit each: a loss's money counts the set bits ([battle.md](battle.md#losing)) | `confirmed` in RAM (block 0 + 0x82, 0x0227E232, and the battle's copies): written 3 and 0xFF, a loss cost the rate of 2 and of 8 badges; the save's byte is read as a copy of RAM, `likely` |
| 0x0085 | 1 | The profile's byte + 0x1D: bit 0 set by the game clear (script-commands/100-199.md, Command 176); bit 1 is 247's mark | `confirmed` for bit 0 by `tools/harness/script_fame_write.py` (0 before 176, 1 by the save) |
| 0x0088 | 2 | The coins (section 1 + 0x24), which 681 reads, 680 takes from, 121 adds to and 630 tests (script-commands/600-699.md, Commands 680 and 681; 100-199.md, Command 121) | `confirmed` (script_coins.py and script_coins_add.py: written at the address the section table gives, which is block 0 + 0x88, and the commands read and change them) |
| 0x008A | 4 | Play time, [below](#play-time) | `confirmed` in RAM |
| 0x27E8 | 16 | The rival's name, codes as the player's | `confirmed`: written in the save, the same codes are at RAM 0x02280998 after Continue (r2); written there before the first rival battle, the battle opens with a three-character name, seven in the control (r1) |

### Play time

Block 0 + 0x8A (RAM 0x0227E23A), 4 bytes: hours u16, minutes u8, seconds u8. `confirmed` in RAM: from
`grass-jit.dst`, 5,983 frames added 100 s and 59,826 frames 1,000 s (`.harness/work/playtime0.py`).

The explainer reads that:

- it counts the CPU's tick, not frames or the clock: a second is 33,513,984 cycles and a frame 560,190, about 59.83
  frames;
- it runs from Continue or New Game in every state, battles and menus included, but not on the title screen;
- it stops at 999:59:59 (not run).

`sim::wild::advance` counts it so.

### Party count

| Offset | Size | Field | Confidence and evidence |
|---|---|---|---|
| 0x009C | 4 | Party count | `likely`: 1 with one Pokémon, 0 before the first |
| 0x00A0 | 6 × 0xEC | Party, entry [below](#party-entry) | `likely` |

### The bag

Block 0 + 0x630, 0x770 bytes: eight pockets of 4-byte slots (`confirmed`, evidence below). A slot is an item number
(u16) and then a count (u16); item 0 is an empty slot. The pockets, by offset from block 0 + 0x630, in the order of
the bag screen's tabs:

| Tab | Pocket | Offset | Slots |
|---|---|---|---|
| 0 | Items | 0x000 | 165 |
| 1 | Medicine | 0x51C | 40 |
| 2 | Poké Balls | 0x6BC | 15 |
| 3 | TMs & HMs | 0x35C | 100 |
| 4 | Berries | 0x5BC | 64 |
| 5 | Mail | 0x4EC | 12 |
| 6 | Battle Items | 0x6F8 | 30 |
| 7 | Key Items | 0x294 | 50 |

| Claim | Confidence | Evidence |
|---|---|---|
| Offsets | `confirmed` | In `grass-jit.dst`, RAM from block 0 + 0x600 was filled with Potions (item 17), the slot at +0x600 + 4*i* with count *i* + 1. Then the bag was opened. Each tab's first line showed the count of its offset: 13, 340, 444, 228, 380, 328 and 459. The Key Items tab shows no counts |
| Save | `confirmed` | A copy of p1e (bag3) was edited with one slot at the start of each pocket: Potions with counts 21-27 and a Poké Ball in Key Items. After Continue, RAM held the same words, and each tab showed its slot. `tests/save_test.cpp` with `PT_SAVE` on that file reads the same eight slots |
| The bag does not check what kind of item is in a pocket | | the Potions showed in every tab |
| Slot counts | `likely` | Each pocket ends where the next starts. Battle Items, the last, ends at 0x770; that end was not tested |

Not known: what the game does with an empty slot between full ones, and the largest count it keeps.

**The registered item**, the one Y uses: block 0 + 0x0DA0, 4 bytes (section 3 + 0x770); 0 for none; only its low 16
bits are written.

| Claim | Confidence | Evidence |
|---|---|---|
| The word and its values | `confirmed` in RAM | written 450, Y runs the Bicycle's check, and with 0 bank 7 entry 99 (`tools/harness/field_bicycle.py`; field-movement.md, The bicycle) |
| The bag's REGISTER writes it | `likely` | the explainer's reading |

### Variables and flags

| Offset | Size | Field | Confidence and evidence |
|---|---|---|---|
| 0x0DAC | 288 × 2 | The script's saved variables 0x4000-0x411F, in order ([game-scripts.md](game-scripts.md#variables-and-flags)) | `confirmed`: variable 0x411F set to 0xBEEF in the save is 0xBEEF in the script's block after loading ([proof](#proof-by-the-game)); variable 0x4030 holds 387, the first Pokémon's species |
| 0x0FEC | 364 | The saved flags 0-2911, flag *n* at bit *n* mod 8 of byte *n* / 8 | `confirmed`: flag 2911 set in the save is set in the script's block after loading |

### The Pokétch

Block 0 + 0x1160, 0x118 bytes, section 5: flags, the apps held and the one shown, the pedometer, the alarm, the dot
picture, the calendar, the marks and the history ([design/poketch.md](../design/poketch.md), What the game keeps).

| Part | Confidence and evidence |
|---|---|
| Bytes 0-27 | `confirmed` in RAM by `tools/harness/script_watch.py` (script-commands/300-399.md, Commands 305-308) |
| The rest of the layout | `likely` (the explainer's reading) |

Not changed in a save file and loaded. The save reader copies it and writes it back as it is;
`script::watch::readSection` reads its fields.

### The location

Section 6.

| Offset | Size | Field | Confidence and evidence | Play |
|---|---|---|---|---|
| 0x1280 | 4 | Zone id the game continues in; the game's live zone word is this word of block 0 in RAM (0x0227F430) | `confirmed`: set to 343 alone, the live zone is 343 after Continue; set to 415 with the tiles below, the bedroom loads (z1, t5) | |
| 0x1284 | 4 | The location's warp number, 0xFFFFFFFF for none | `confirmed` by `tools/harness/map_block_save.py`: the game's own save writes 0xFFFFFFFF, also after loading a file with 0; with 0 in the Canalave Gym, Continue lets the player off the slider at (22, 12) but not back on. That a number of 0 or more names a warp is a `guess` | writes 0xFFFFFFFF |
| 0x1288 | 4 | Tile x of the location the map is loaded around: 115, 114 after one step left, 4 in the bedroom | `confirmed` with 0x128C: the bedroom loads only when these and the zone agree (t5). Changed alone it does not move the player (p1e) | |
| 0x128C | 4 | Tile y of that location: 854; 6 in the bedroom | `confirmed` with 0x1288 | |
| 0x1290 | 4 | Facing kept in the location: 3 right, 2 left, 0 in the bedroom | `likely` as a copy; changed alone it does not turn the player (f1) | |
| 0x1294, 0x12A8 | 0x14 each | Two more records of the same shape (zone, -1 or 0, x, y, facing): zone 311 at (46, 54), and zone 311 or 415 | `guess`: other remembered places | |
| 0x12A8 | 4 | Zone of section 6's record 2, the location the last map change left (records of 0x14 bytes: zone, warp, x, z, facing) | `confirmed` in RAM: 411 in the house entered from Twinleaf, 412 after a warp out of it, read by command 512 (script-commands/500-599.md, Commands 512 and 284) | |
| 0x12BC | 0x14 | Record 3, the return point: zone, warp, x, z, facing as u32; zero in the house state | `confirmed` in RAM: command 284 maps its zone to a lift's floor (script-commands/500-599.md, Commands 512 and 284), and a warp that leads back goes to its warp (`tools/harness/field_warp_back.py`, field-movement.md, Warps that lead back) | reads it and writes it back |
| 0x12BC | | With flag 0x966 set (176 sets it after the game clear), Continue clears the flag and starts here, entering the zone as a warp does | `likely`, from the explainer's reading of the load; play from the game-clear state continues in zone 415, not the League | |
| 0x12E4 | 2 | Section 6 + 0x64, the music override: 0x480 after 200 1, 0 after 200 0, 0x4A5 after 703. A Continue plays it: on the Bicycle with 0 here, the zone's own | `confirmed` in RAM (field-movement.md, The bicycle), and in the file by `tools/harness/script_ride_save.py` | read and written for these two values |
| 0x12E8 | 2 | Respawn id, 1-20: where a lost battle wakes the player ([battle.md](battle.md#losing)); 1 in a new game | `confirmed` in RAM (0x0227F498): written 2, a loss woke the player in zone 420; written 3, walking back into zone 420 set it to 2; the save's word is read as a copy of RAM, `likely` | |
| 0x12EA | 1 | Section 6 + 0x6A: the zone header's + 0x15 byte (`formats::readZoneBytes`), written at each map entry | `confirmed` for the value: the game's first save in the bedroom holds 4, zone 415's byte, and play's save with it loads (`tools/harness/save_new_game_load.py`); with 0 the game still reached the field in the same runs | |
| 0x12EA | | CONTINUE compares it with its zone's and calls the game's error routine when they differ | the explainer's reading (`likely`) | |
| 0x130C | 2 | Section 6 + 0x8C, the bike's gear: 0 steady, 1 speeding up; a new B press on the bike switches it | `confirmed` in RAM (field-movement.md, The bicycle) | |
| 0x130E | 2 | The running shoes, 1 once given (section 6 + 0x8E; script-commands/300-399.md, Commands 345 and 346) | `confirmed` in RAM by `tools/harness/script_shoes.py`; not changed in a save file and loaded | reads it and writes it back |
| 0x1310 | 2 | Section 6 + 0x90: how the player rides, 0 on foot, 1 on the Bicycle, 2 on the water. A Continue puts it in the player's state and gives the look; 3 gives state 3 with the look on foot | `confirmed` by `tools/harness/script_ride_save.py`: set in the file and continued, and read in RAM after 200; 2 on Surf by `script_surf.py` | read and written; another value is on foot |
| 0x1314 | 2 | Section 6 + 0x94: the field poison's step count, 0 to 3 ([field-movement.md](field-movement.md#poison)) | `confirmed` in RAM by `tools/harness/script_poison_count.py`; not changed in a save file and loaded | reads it and writes it back |

### Pokédex

Section 7. That the save holds section 7 at 0x1328 is from the mark at 0x1328, `likely`.

| Offset | Size | Field | Confidence and evidence | Play |
|---|---|---|---|---|
| 0x1328 | 4 | 0xBEEFCAFE, the Pokédex's mark | `likely`: in RAM (0x0227F4D8, c1) | |
| 0x132C | 0x40 | The Pokédex's caught bits: species *n* at bit (*n* - 1) mod 8 of byte (*n* - 1) / 8 | `confirmed` in RAM: Starly's (396) bit went from 0 to 1 when it was caught, after the throw and before any save (c1) | |
| 0x136C | 0x40 | The seen bits, the same way | `confirmed` in RAM: a wild Pokémon met and not caught is marked seen when the battle ends (s1, below), and a caught one with its caught bit (c1, c2) | |
| 0x1434 | 28 | Section 7 + 0x10C, the Unown forms seen, in the order first seen, 0xFF after the last; 644 counts them | `confirmed` in RAM by `tools/harness/script_unown_seen.py` ([script-commands/600-699.md](script-commands/600-699.md), Command 644) | |
| 0x1640 | 1 | Section 7 + 0x318: the Pokédex's gender page, which 556 gives ([script-commands/500-599.md](script-commands/500-599.md), Command 556) | `confirmed` (`tools/harness/script_dex_genders.py`) | loads and saves it |
| 0x1641 | 1 | Section 7 + 0x319: the Pokédex's other languages' entries, which 555 gives ([script-commands/500-599.md](script-commands/500-599.md), Command 555) | `confirmed` (`tools/harness/script_dex_genders.py`) | loads and saves it |
| 0x1642, 0x1643 | 1 each | The Pokédex given (commands 343 and 344) and the national order (557) | `confirmed`: see [pokedex.md](pokedex.md), The save | |

**When the Pokédex changes.** The battle marks a Pokémon seen as it comes out and caught at the catch, in its own copy
of the Pokédex, which goes back over block 0's when the battle ends, whatever the outcome (the explainer's reading).

| Run | Set-up | Found |
|---|---|---|
| s1 (`.harness/work/seen0.py`) | Starly's seen bit cleared in RAM before the encounter, the battle fought and won without a catch | the bit at 0x0227F51C stayed 0 for the first two turns and was 1 once the battle had ended, the caught bit still 0 |
| c2 | the catch | both bits went from 0 to 1 together after the catch |
| s2 (`.harness/work/seen1.py`, from `ai-trainer-interp.dst`) | a Rattata added as the trainer's second Pokémon | the trainer's first (390) and Rattata, both unseen in the save, stayed unseen through the battle, Rattata's sending in included, and were both seen once the player had won |

The engine marks the species seen as it comes out (wild or a trainer's) and caught at the catch; it cannot be saved
mid-battle, so the time of the mark does not show.

### The Day Care

Section 8.

| Offset | Size | Field | Confidence and evidence | Play |
|---|---|---|---|---|
| 0x1654 | 2 × 0xEC | Section 8: the two slots ([script-commands/400-499.md](script-commands/400-499.md#the-day-care), The Day Care) | `confirmed` in RAM by `tools/harness/script_day_care.py` | reads and writes it |
| 0x182C | 4 | Section 8 + 0x1D8: the Day Care's waiting egg, not 0 while one waits, which 447 tests ([script-commands/400-499.md](script-commands/400-499.md), Command 447) | `confirmed` in RAM by `tools/harness/script_egg_waiting.py` (0x0227F9DC) | reads it and keeps it |
| 0x1830 | 1 | The egg cycle's step count, 0-254 (section 8 + 0x1DC; field-movement.md, Egg cycles) | `confirmed` in RAM by `tools/harness/field_eggs.py` (block 0's copy at 0x0227E1B0: 250 written there made the cycle on the fifth step); the byte has not been changed in a save file and loaded | |

What the game takes a slot's entry for (`confirmed` by `tools/harness/day_care_empty.py`, command 366 asked):

| The entry | The game | Play |
|---|---|---|
| empty, encrypted as any entry: personality and checksum 0, data the keystream of seed 0; the game's own before use and after a Pokémon is taken back | empty | the same; writes it |
| plain zeros, as play wrote until this was found | a Pokémon; sets the u16 at + 4 to 4 | empty |
| zeros with 4 at + 4, as the game then saves it | a Pokémon | empty, whatever + 4 to + 7 hold |
| other data that fails its checksum | not run | an error |

### Section 10

Section 10 lies at block 0 + 0x20C4 in RAM in `grass-jit.dst` (the section table, as `tools/harness/script_marsh.py`
reads it; `tools/harness/script_slots.py` checks it too).

| Offset | Size | Field | Confidence and evidence | Play |
|---|---|---|---|---|
| 0x20C4 | 0x700 | Section 10 + 0, the 128 berry patch records of 14 bytes ([berries.md](../design/berries.md#state)) | `confirmed` by `tools/harness/berry_growth.py` and `berry_garden.py` (a new game's patches from overlay 57's table) | reads them and writes them back |
| 0x27C4 | 0x24 | Section 10 + 0x700, the map block, also 754's special slot: a u32 kind, then its data ([map-blocks.md](map-blocks.md), In a save) | `confirmed` for kind 3 by `tools/harness/map_block_save.py`: Continue takes the kind and the lifts' bits as the file has them | reads it and writes it, but for the Distortion World's own words |
| 0x27F8 | 0x16 | Section 10 + 0x734, the stone's word: up to 10 letters, then 0xFFFF; command 625 writes it and 626 reads it ([script-commands/600-699.md](script-commands/600-699.md), Commands 625 and 626) | `confirmed` in RAM by `tools/harness/script_stone_word.py` (625's letter and end mark there, 626 reading it back); not changed in a save file and loaded | reads it and writes it back |
| 0x2811 | 1 | Bit 0: the bit command 727 gives (section 10 + 0x74D; [script-commands/700-799.md](script-commands/700-799.md), Command 727) | `likely`: section 10's place by the section table (above), and 727 reads + 0x74D, `confirmed` by `script_save_bit.py`; the byte has not been changed in a save file and loaded | reads it and does not write it |
| 0x2818 | 8 | Section 10 + 0x754, the phrase command 782 edits: u16 kind (0 to 4; a new game's 4), sentence, two words (0xFFFF none) ([field-menus.md](../design/field-menus.md#the-phrase-screen)) | `confirmed` by `tools/harness/script_phrase_screen.py`: a phrase written there opens and is saved, and a turned sentence and a changed word change it there alone | reads and writes it |

### The map's people

Section 11, block 0 + 0x2858-0x3C57 (0x1400 bytes): 64 records of 0x50, the people active at the save, then zeros.

| Record + | Field |
|---|---|
| 0 | u32 status word: bit 0 in use, 0x10000000 on a bridge (field-movement.md, Bridges) |
| 8 | its id |
| 9 | its kind (1 the player) |
| 0x0D | facing ([below](#the-players-place-at-continue)) |
| 0x26, 0x2A | the tile (below) |

CONTINUE makes the player of the first record of kind 1, and with no record in use it never reaches the field (a white
screen). The game's first save in the new game's bedroom holds one record:

| Record + | Value |
|---|---|
| 0 | 0x2000E431 |
| 8 | id 0xFF |
| 9 | kind 1 |
| 0x0A, 0x0B | 0xFF |
| 0x10 | 1 |
| 0x12 | 0xC6 |
| 0x20, 0x24 | the tile (4, 6), as at + 0x26 and + 0x2A |

Evidence: `confirmed`: an all-zero section never reaches the field and that record alone does
(`tools/harness/save_new_game_load.py`). The explainer read the layout and the player lookup. What + 0x0A to + 0x12
hold is a `guess`.

#### The player's place at Continue

| Offset | Size | Field | Confidence and evidence |
|---|---|---|---|
| 0x2865 | 1 | The player's facing at Continue: 0 up, 1 down, 2 left, 3 right | `confirmed`: set to 2 alone, the player's record in RAM faces left after Continue (fa); 0x2866 beside it holds the same value and changes nothing (fb) |
| 0x287E | 2 | Tile x the player stands on at Continue | `confirmed`: set to 118 alone, the player starts at (118, 854) |
| 0x2880 | 2 | The height in half tiles | `confirmed`: with 0x2884 cleared and this kept at 40, the player stands at height 0; with this cleared and 0x2884 kept, at 20 tiles (`tools/harness/map_block_save.py`) |
| 0x2882 | 2 | Tile y beside it (854) | `confirmed` with x: set to (4, 6) with the bedroom's location, the player stands at (4, 6) (t5) |
| 0x2884 | 4 | The height, s32 16.16, a tile 0x10000 | `confirmed` by the same runs: the player stands on the Canalave Gym's floor 20 tiles up, and a slider there rides |

Play once wrote saves with 0x2880, 0x2884 and the map block (0x27C4) at zero. How play tells one from the game's:

| The save | Read as | Play |
|---|---|---|
| in a zone whose entry sets a map block, with another kind or none there | not the game's: its entry script has set the zone's kind before a save can be made there (`likely`: from the entry scripts) | enters the zone again: at the way in where the saved tile may be a wall, so the player is never shut in ([map-blocks.md](../design/map-blocks.md), In a save) |
| elsewhere, height 0 where the ground is not at 0 | it cannot be told apart | the ground nearest height 0, as before: under a bridge, not on it |
| elsewhere, height 0 where the ground is at 0 | the game's or an old one, the same | stands there |

### Section 12

| Offset | Size | Field | Confidence and evidence |
|---|---|---|---|
| 0x3CE8 | 4 | Section 12's count that gives a trainer-card star at 50 (low 20 bits) | `confirmed` with three other star tests together ([trainer-card.md](trainer-card.md#stars)); its meaning is a `guess` |
| 0x4470 | 200 | Section 12 + 0x810: the bytes command 133 tests for a 0; the store of Underground goods ids, 329's purchase written into its first 0 | `confirmed` ([script-commands/100-199.md](script-commands/100-199.md), Command 133; `tools/harness/shop_goods_buy.py`) |
| 0x4538 | 40 | Section 12 + 0x8D8: command 135's list, its entry in the first 0 | `confirmed` ([script-commands/100-199.md](script-commands/100-199.md), Commands 135 and 143; `tools/harness/script_store_lists.py`) |
| 0x45B0 | 40 | Section 12 + 0x950: command 143's list, its first byte in the first 0 | `confirmed` (as above) |
| 0x45D8 | 40 | Section 12 + 0x978: the bytes paired with 0x45B0's, 143's second byte at the same index | `confirmed` (as above) |

### Section 14

Section 14 is at block 0 + 0x4644 by the section table in RAM, which `script_slots.py` checks (0x4E38 is its
+ 0x7F4).

| Offset | Size | Field | Confidence and evidence | Play |
|---|---|---|---|---|
| 0x4644 | 11 × 0x74 | Section 14's first records: one is in use when its first u32 is 0x2345, which command 302 asks ([script-commands/300-399.md](script-commands/300-399.md), Command 302) | `likely`: the section's place (above), and the mark `confirmed` by `script_slots.py`; not changed in a save file and loaded | reads it |
| 0x4644 + 0x40 | | Record 0's block at + 0x40 takes command 304's word | Command 304, `confirmed` by `tools/harness/script_gift_word.py` | writes it |
| 0x4B40 | 5 × 0x98 | Section 14 + 0x4FC: the photos, in use as the records are, which command 303 asks (Command 303 in the same file) | As 0x4644 | |
| 0x4E38 | 0x40 | Section 14 + 0x7F4: the Fashion Case, [below](#the-fashion-case) | | |

### The Fashion Case

Block 0 + 0x4E38, 0x40 bytes (section 14 + 0x7F4). `confirmed`: in RAM, 466 and 469 changed these bytes as predicted
([script-commands/400-499.md](script-commands/400-499.md), Commands 466 and 469); written by play, the game loaded
them byte for byte (o102, [Saving from play](#saving-from-play)).

| From | Holds |
|---|---|
| + 0 | A 4-bit count for each accessory 0-60, eight to a u32: id *i* at bits 4 × (*i* mod 8) of word *i* / 8 |
| + 0x20 | An owned bit for each accessory 61-99, bit *i* - 61 (`confirmed` by `tools/harness/script_fashion_case.py`: 466 sets it and 467 reads it in RAM; play reads and writes it) |
| + 0x28 | A byte for each backdrop 0-17, 0x12 when not owned, else the order it was got in |

### Group records

Section 17, block 0 + 0x5610, 6 × 0x2C bytes: the group records 541 keeps. A record is in use when neither name
starts with 0xFFFF.

| Record + | Field |
|---|---|
| 0 | the group's name, 8 characters |
| 0x10 | its leader's name, 8 characters |
| 0x20 | the gender |
| 0x21 | a byte 541 sets to 2 |
| 0x24 | an id |
| 0x28 | a word |

`confirmed` in RAM by `tools/harness/script_group_records.py` (541 read and wrote the records there; the section's
place by the section table in RAM); not changed in a save file and loaded. Play reads it and writes it back.

### The Battle Frontier

Section 23, block 0 + 0x68E0, 0x1630 bytes.

| Offset | Size | Field | Confidence and evidence | Play |
|---|---|---|---|---|
| 0x68E0 | 0x1630 | Section 23. Record id n below 0x64 is the u16 at + 2n; the first ten are the Battle Tower's best (even) and last (odd) streaks by rule, then four for each Battle Factory rule 2 mode + level (its best and last streak, best and last trades; `tools/harness/frontier_factory_save.py`), the even ones tested for a trainer-card star at 100 | `confirmed`: the size from the game's table of sections in RAM, the ids by `tools/harness/records_frontier_values.py` ([records-screen.md](../design/records-screen.md#the-battle-frontiers-record)); the star test with three others together | |
| 0x71C0 | 0x74 | Section 23 + 0x8E0: the Frontier's challenge record, laid out by the facility ([below](#the-challenge-record)) | the length 0x74 is the Castle's, the longest, and + 0x954 follows it | written back |
| 0x7234 | 2 | Section 23 + 0x954: the Battle Points, which 728's purchases spend and 663-666 read and change (up to 9,999) | `confirmed` (`tools/harness/shop_goods_buy.py`, `tools/harness/script_frontier_points.py`) | |
| 0x7238 | 4 | Section 23 + 0x958, the Battle Tower's day seed: a new day makes it from today's number, x 0x5D588B65 + 1 | `confirmed` by `tools/harness/day_change.py` | kept with the Tower's points record |
| 0x723C.. | 0x18 from 0x7234 | Section 23 + 0x954, the Tower's points record past the BP: + 8 flags (bit 8 + mode: a streak runs; bits 0xD, 0, 1 the streak gifts given and 0xE, 2, 3 no room for them), which 475 reads and 479 writes back, + 0xA a counter per mode, which 475 reads | `confirmed` for 479's flags (`tools/harness/script_tower_gift.py`); the rest `likely` (the explainer's reading) | |
| 0x739C | 32 | Section 23 + 0xABC, command 165's answers, a phrase for each of its four topics, as at 0x2818: kind (a new game's 0, 1, 2, 1 by topic; the player can turn to another), sentence, two words (0xFFFF none) | `confirmed` by `tools/harness/script_phrase_interview.py`: a word changed on the phrase screen changes there alone, and a new game's are ARM9's ([script-commands/100-199.md](script-commands/100-199.md), Command 165) | Read; written back |
| 0x723C | 2 | Section 23 + 0x95C: the bits 480 tests (script-commands/400-499.md, Command 480) | `confirmed` (`tools/harness/script_frontier_prize.py`) | read only |
| 0x74BB | 1 | Section 23 + 0xBDB: the byte 484 gives (script-commands/400-499.md, Command 484) | `confirmed` (`tools/harness/script_frontier_byte.py`) | read only |
| 0x74BE | 2 | Section 23 + 0xBDE and + 0xBDF: the bytes 483 gives (script-commands/400-499.md, Command 483) | `confirmed` (`tools/harness/script_tower_judge.py`) | read only |
| 0x7EF8 | 1 | Section 23 + 0x1618: bit A + 4B cleared by 709 (script-commands/700-799.md, Commands 709 and 721); bit mode + 4 level set by the Battle Factory's save after a set won (frontier-factory.md, The save) | `confirmed` (`tools/harness/script_frontier_clear.py`, `tools/harness/frontier_factory_save.py`) | written back |
| 0x7EFC | 1 | Section 23 + 0x161C: bit A cleared by 721 | `confirmed` (`tools/harness/script_frontier_clear.py`) | written back |
| 0x7F00 | 1 | Section 23 + 0x1620: bit A cleared by 725 (script-commands/700-799.md, Commands 725 and 732) | `confirmed` (`tools/harness/script_frontier_clear.py`) | written back |
| 0x7F01 | 1 | Section 23 + 0x1621: 1 once the Battle Castle's 160 39 has run (frontier-castle.md, 160's cases) | `confirmed` (`tools/harness/frontier_castle_rest.py`) | written back |
| 0x7F04 | 1 | Section 23 + 0x1624: bit A cleared by 732 | `confirmed` (`tools/harness/script_frontier_clear.py`) | written back |
| 0x8D27 | 1 | Section 27 (block 0 + 0x8180) + 0xBA7: byte 1 of the record the Frontier's link play leaves, which 809 reads (script-commands/800-899.md, Command 809) | `confirmed` for 809's answers (`tools/harness/script_frontier_points.py`); the record's meaning `likely` | read only |

#### The challenge record

Block 0 + 0x71C0 (section 23 + 0x8E0), laid out by the facility. Written back.

| Facility | Bytes | Layout | Confidence and evidence |
|---|---|---|---|
| Battle Tower (script-commands/400-499.md, Commands 474, 475 and 476) | 0x3C | + 0 bits 2-4 the mode, bit 1 saved; + 2 the battle; + 8 the party slots; + 0xC the trainers; + 0x28 the Tower's generator | `confirmed` for 475's clearing and mode (`tools/harness/script_tower_work.py`); the fields 475 1 reads are the explainer's reading, `likely` |
| Battle Factory (frontier-factory.md, The save) | 0x58 | + 0 0x10 \| mode << 1 \| level; + 1 the battle; + 4 the 14 trainers; + 0x20 the player's set ids, + 0x28 a byte each, + 0x2C personalities; + 0x3C, + 0x44 and + 0x48 the same for the foe | `confirmed` for the rule, battle, trainers and set ids (`tools/harness/frontier_factory_save.py`); the personalities are the explainer's reading, `likely` |
| Battle Castle | 0x74 | frontier-castle.md, The saved challenge | `confirmed` (`tools/harness/frontier_castle_rest.py`) |
| Battle Arcade | | frontier-arcade.md, The saved challenge | |

### Section 0x19

Section 0x19 (25), from block 0 + 0x7F24. The honey trees in it: [below](#the-honey-trees).

| Offset | Size | Field | Confidence and evidence | Play |
|---|---|---|---|---|
| 0x7F24 | 4 | Today's number again (section 0x19 + 0) | `confirmed` by `tools/harness/day_change.py` ([berries.md](../design/berries.md), A new day) | reads it and writes it back |
| 0x7F28 | 4 | The word that picks today's swarm (section 0x19 + 4): entry W mod 22 of overlay 6's swarm zones (script-commands/200-299.md, Command 227) | `confirmed` by `tools/harness/script_sandgem_swarm.py` (W written, 227's zone followed it) | |
| 0x7F30 | 2 × 2 | The Pokémon Mansion garden's picks, today's then the previous (section 0x19 + 0xC): an index into its 16 species, 0xFFFF for none, as a new game has (script-commands/400-499.md, Commands 492 and 493) | `confirmed` by `tools/harness/script_garden.py` (written in RAM, 493 followed today's; 492 moved them on) | |
| 0x7FE0 | 3 × 4 | The Poké Radar's best chains: a species and a length each (section 0x19 + 0xBC; [encounters.md](encounters.md), The Poké Radar) | `confirmed` by `tools/harness/encounter_radar.py` (in RAM) | reads it and writes it back |
| 0x8074 | 1 | The Poké Radar's charge, 50 at most (+ 0x150) | as 0x7FE0 | reads it and writes it back |
| 0x7FEC | 4 + 4 | The player's zone as the roaming Pokémon last saw it, and the one before (section 0x19 + 0xC8 and + 0xCC; [encounters.md](encounters.md), Roaming Pokémon) | `confirmed` by `tools/harness/encounter_roamer.py` | reads both and writes them back |
| 0x7FF4 | 6 × 0x14 | The roaming Pokémon's records (section 0x19 + 0xD0); at 0x806C a byte for each, its entry of their zones' table | as 0x7FEC | |
| 0x8072 | 1 | 539's mark, 1 once it has run (section 0x19 + 0x14E; script-commands/500-599.md, Command 539) | `confirmed` by `tools/harness/script_sandgem_swarm.py` | |
| 0x8073 | 1 | A repel's steps left, 0 for none (section 0x19 + 0x14F) | `likely`: block 0's copy in RAM starts at 0x0227E1B0, and the RAM byte 0x02286223 is the repel's count, `confirmed` by `tools/harness/bag_use.py` (field-menus.md, Repel); the byte has not been changed in a save file and loaded | |

### Section 30

Block 0 + 0xA4C0, Geonet (script-commands/500-599.md, Command 517); its size is 7 + 16 a country bytes.
`formats::Save::geonet` keeps the section and writes it back.

| Section 30 + | Field | Confidence and evidence |
|---|---|---|
| 4 | a byte read and not used | |
| 5 | the player's country (0 for none) | `confirmed` by `tools/harness/menu_geonet_register.py` (the first country registered: 1, 0, 3), at the offset the section table gives |
| 6 | its region | `confirmed` (as + 5) |
| 7 on | 16 bytes a country from country 1, a 2-bit mark a place, four regions a byte, low bits first; registering marks the place 3 | `confirmed` for the mark 3 (as + 5) |
| 7 on | the other marks' meaning: places met by link | the explainer's `guess` |

### Section 33

Block 0 + 0xCE80, 40 bytes: the link contest record, a u16 by category (Cool, Beauty, Cute, Smart, Tough) and place
(first to fourth); 278 shows it (field-menus.md, The contest record).

    offset = 8 x category + 2 x place

`confirmed`: counts written there in RAM showed in their cells on 278's screen
(`tools/harness/menu_contest_record.py`); not changed in a save file and loaded. `formats::Save::contestRecord` reads
it and writes it back.

### Other sections

| Offset | Size | Field | Confidence and evidence | Play |
|---|---|---|---|---|
| 0x0E20, 0x0E40, 0x1830 | | Each went up by one with the one step | `guess`: step counters | |
| 0x52E8 | 0x320 | Section 16 + 0, the Poffin case: 100 slots of 8 bytes, a slot empty when its first byte is 0x1E ([script-commands/400-499.md](script-commands/400-499.md), Command 472) | `confirmed` by `tools/harness/script_poffin_house.py` (472's answer from the slots written in RAM); not changed in a save file and loaded | reads and writes the slots, with 649's Poffins (script-commands/600-699.md, Command 649) |
| 0x5B88 | 0x620 | Section 19: the badges' polish (8 u32), then the trainer card's signature at + 0x20 | `confirmed` ([trainer-card.md](trainer-card.md)) | |
| 0x61B0 | 0x1BC | Section 20: the records, encrypted; it changes at each step, as a record counts steps | `confirmed` ([trainer-card.md](trainer-card.md#records)) | |
| 0x6374 | 0x120 | Section 21: the 12 Ball Capsules, 8 placements of 3 bytes each: a seal id, x and y ([ball-capsules.md](../design/ball-capsules.md)) | `confirmed` in RAM (`tools/harness/ball_capsules.py`) and in a file (`ball_capsules_save.py`; the count toward 148's limit: `script_seals.py`) | reads and writes it |
| 0x6494 | 80 | Section 21 + 0x120: the count of each seal in the case, by id - 1; 330's purchase adds to it, refused past 99 | `confirmed` (`tools/harness/shop_goods_buy.py`) | |
| 0x64EC | 4 + 1000 | Section 22, Chatot's recorded cry: a u32, 1 for one, then 2000 samples of 4 bits ([sound.md](sound.md), Cries; [below](#chatots-cry)) | `confirmed` in RAM by `tools/harness/audio_chatot_cry.py`; the samples' form `likely` | reads it |
| 0x9C38 | 384 | Section 29 + 0x40: 32 entries of 12 bytes, in use when bits 11 and 12 of the first u32 are not both 0 (command 676 counts them) | `confirmed` ([script-commands/600-699.md](script-commands/600-699.md), Command 676; `tools/harness/script_friend_count.py`) | |
| 0xC7F0 | 6 × 0xEC | Section 32: six party entries; command 596 answers 1 only when all hold a Pokémon (the Pal Park transfer, the explainer's `guess`) | `confirmed` by `tools/harness/script_transfer_full.py`, at the offset the section table in RAM gives for section 32 (0xC7F0 in the house state); not changed in a save file and loaded | reads it (`readTransferFull`) |
| 0xCEB0 | 8 | Section 34: u32 bits of the greetings unlocked (bank 441's first six), then u32 bits of the trendy words unlocked | `likely`: section 34 at block 0 + 0xCEB0 by the section table in RAM; setting the words there opened the words in `menu_phrase.py`'s cases "greetings-all" and "trendy-one"; not changed in a save file and loaded | reads and writes it |

### Party entry

236 bytes (0xEC), the same as the game keeps in RAM:

| Offset | Size | Field |
|---|---|---|
| 0x00 | 4 | Personality value |
| 0x04 | 2 | Flags, 0 seen |
| 0x06 | 2 | Checksum: the sum of the 64 u16 of the decrypted 0x08-0x87 |
| 0x08 | 0x80 | Four 32-byte sections, encrypted, in an order chosen by the personality value |
| 0x88 | 0x64 | Battle values, encrypted: level u8 at +4, HP u16 at +6, max HP at +8, then attack, defence, speed, special attack and special defence, u16 each, from +0x0A |

**Encryption.** Each u16 is XORed with the high half of the next value of the LCG of [rng.md](rng.md), started from
the checksum for 0x08-0x87 and from the personality value for 0x88-0xEB:

    x' = x × 0x41C64E6D + 0x6073

**Evidence** (`likely`, one entry): decrypted with the checksum as the seed, the 64 u16 sum to the stored checksum
(0xDA2A); the sections hold species 387, moves 33 and 110 and the trainer id, and the battle values hold level 6,
HP 23 of 23 and stats 14, 13, 9, 11, 13, all equal to the same Pokémon's battler in RAM ([battle.md](battle.md)).

**Section order** (`confirmed` for A and B). The sections:

| Section | Holds |
|---|---|
| A | species u16 at +0 |
| B | moves, four u16 at +0; PP, four u8 at +8; IVs at +0x10 |
| C | (below) |
| D | (below) |

The sections are stored in the order of the index-th of the 24 permutations of ABCD listed alphabetically (0 ABCD,
1 ABDC, 2 ACBD, …, 23 DCBA):

    index = ((personality >> 13) & 31) mod 24

For the save's own entry the index is 20 (DBAC): D (starting with the trainer's name), B, A, then C (the Pokémon's
name). `tools/harness/save_party.py` gives the entry a personality with each index 0-23 in turn, lays its sections in
that index's order, fixes the checksum and the CRC, boots, and starts a wild battle: in all 24 runs the player's
battler has species 387, moves 33 and 110 and PP 35 and 40. A control that kept index 20's layout under index 5 gave
species 33 and move 299. Which of C and D is which is only `likely`, from that one layout: no run reads them.

**Experience and effort** (`confirmed`). Section A holds the total experience (u32 at +0x08) and six effort values
(u8 at +0x10, in the IVs' order: HP, attack, defence, speed, special attack, special defence). The party entry in RAM
has the save's layout and encryption; after a win its +0x08 rose by the gain battle.md (Experience) predicts, and
+0x10-0x15 by the foe's effort yield; values written there before a battle (experience 235 and 200, effort values
100-200) gave the predicted level-ups and stats.

**Trainer id and name** (`likely`, one entry):

| Where | Holds | In the party entry in RAM (`wild-jit.dst`) |
|---|---|---|
| A +0x04 | the original trainer's id (u32) | the trainer id at battler +0x74 |
| C +0x00 | the Pokémon's name: up to 11 character codes, 0xFFFF after the last | C's first seven codes and 0xFFFF are the name the battler holds at +0x36 |
| D +0x00 | the trainer's name | the battler's +0x54 |

Not changed and seen again: no run writes them. The engine keeps both in the party's battlers, and the save's trainer
id in `sim::wild::State`.

### A caught Pokémon's entry

Run c1 (`.harness/work/caught0.py`, from `balls-wild-interp.dst`): a Master Ball catches the wild level-2 Starly on
Route 201 (zone 342) with two in the party, and the third entry is decoded. Each field below is the explainer's
reading of the code that builds the entry, and the run's value agrees with it: `confirmed` by c1 as far as one catch
shows.

| Field | Where | c1 |
|---|---|---|
| Header flags | +0x04 | 0 |
| Held item | A +0x02 | 0 |
| Experience | A +0x08 | 9, level 2's |
| Friendship | A +0x0C | 70, the species' base friendship (personal byte 0x14) |
| Ability | A +0x0D | 51: the species' second ability when it has one and the personality is odd, else the first |
| Markings, effort values | A +0x0E, A +0x10-0x15 | 0 |
| Language | A +0x0F | 2 |
| Moves, PP | B +0x00, +0x08 | the level's moves, full PP |
| PP ups | B +0x0C | 0 |
| IVs | B +0x10 | bits 30 (egg) and 31 (nicknamed) clear |
| Gender bits | B +0x18 | 0x02 |
| Met location (copy) | B +0x1E | 16 |
| Name | C +0x00 | the species' name, 0xFFFF after it |
| Origin game | C +0x17 | 12 |
| Trainer's name | D +0x00 | the player's |
| Met date | D +0x13-0x15 | year − 2000, month, day: 26, 1, 1 (the harness's clock) |
| Met location | D +0x18 | 16 |
| Pokérus | D +0x1A | 0 |
| Ball | D +0x1B | 1, the Master Ball; the save's own Pokémon has 4, the Poké Ball |
| Met level, trainer's gender | D +0x1C bits 0-6, bit 7 | 2, 0 |
| Terrain | D +0x1D | 2; 0x18 for the save's own Pokémon ([Terrain](#terrain)) |

The battle values from +0x14 to the end (0x50 bytes: an empty mail and the seal places) are byte for byte those of
the save's own Pokémon.

**Met location.** The low byte of the zone header's u16 at +0x12 ([encounter-tables.md](encounter-tables.md)), the
place whose name the map shows: `confirmed` by c2, the same catch with zone 342's +0x12 written 0x0311 in RAM before
the encounter, which met it at 17 in D +0x18 and B +0x1E.

#### Terrain

The terrain comes from the behaviour of the tile the player stood on, the first row that matches:

| Tile behaviour | Terrain |
|---|---|
| 0x20 | 8 |
| 0x02, 0x03 (grass) | 2 |
| 0x21 | 1 |
| 0xA1-0xA3, 0xA8 | 6 |
| 0xA4-0xA7 | 0x0A |
| 0x08 | 5 |
| a water behaviour (bit 0 of the tile attributes, [encounters.md](encounters.md#encounter-tiles)) | 7 |
| else | the u32 at 0x020EC294 (ARM9 offset 0xEC294, `kTerrains` in `src/sim/wild.cpp`) + 4 × the zone's battle background (the header's u16 at +0x16, bits 7-11; 23 entries, 0, 7, 9, 2, 4, 6, …) |

The list is the explainer's reading (`likely`). `confirmed`:

- grass gives 2 (c1);
- with behaviour 0x00 made an encounter tile in the attribute table and the step taken onto it, a catch on Route 201
  (background 0) got terrain 0, and with the header's background bits written 4, terrain 4 (t1, t2,
  `.harness/work/terrain0.py`).

Of the land encounter behaviours, 0x05, 0x06, 0x0B, 0x24, 0x25, 0x72, 0x77 and 0x7B take the background's
(`sim::wild::terrainOf`).

### A given Pokémon's entry

Command 150 ([script-commands/100-199.md](script-commands/100-199.md), Command 150) builds its Pokémon from four draws
of the field generator (0x021BFB14), each the high half of the next value. The IVs are in the IVs' order (HP, attack
and defence in the first word):

    personality = draw 1 | draw 2 << 16
    IVs = (draw 3 & 0x7FFF) | (draw 4 & 0x7FFF) << 15

| Rule | Value |
|---|---|
| Unlike a wild Pokémon ([battle.md](battle.md), The wild Pokémon) | no nature draw and no redraw |
| Built as for a catch | the ability by the personality's bit 0, the player's trainer id, the experience of its level, the level's moves, full HP |
| Ball | 4, the Poké Ball |
| Terrain | 24 |
| Met place | that of the zone the script runs in (the zone header's +0x12 low byte, as for a catch; 1 for zone 412) |
| Pokédex | the species' caught and seen bits are set |
| Six in the party | the four draws are still made, nothing is added and the Pokédex is not changed |

The explainer read this rule from the code (`likely`). `confirmed` by `tools/harness/save_gift.py`, which pins the
generator, runs `150 species level 0` from the test-bed script and decodes the entry:

| Case | Found |
|---|---|
| Turtwig at level 5 from seed 0x12345678 | personality 0x84EA0B71, IVs 0x3A70598A |
| Meowth at 10, an even personality | its first ability, 53 |
| Meowth at 30, an odd personality | its second ability, 101 |
| the full party | (as the rule above) |
| "held": `150 387 5 17` | a Turtwig holding a Potion (A + 2 = 17), with the same personality and IVs as without it |

`sim::wild::receive` builds it (`battle::givenPokemon`) and records it in `State::caught` with ball 4, the zone's
place and terrain 24, so the save writes it as a caught entry. A held item is kept (`confirmed`, `save_gift.py`,
case "held"): the battler holds it, and the save writes it.

### An egg's entry

Command 151 ([script-commands/100-199.md](script-commands/100-199.md), Command 151) builds its egg as 150 builds a
level-1 Pokémon (the same four draws, personality, IVs, moves and stats). The entry then differs from a given one in
these fields (`confirmed` by `tools/harness/script_egg.py`, `151 175 11` against `150 175 1 0` from seed 0x12345678;
the explainer named the fields):

| Field | Where | Value |
|---|---|---|
| Friendship | A +0x0C | the species' egg cycles (personal byte 0x13): 10 for Togepi, where the gift has 70 |
| IVs | B +0x10 | bit 30 (egg) set |
| Egg place | B +0x1C | 2000 and 151's place: 2011 for 11, 2010 for 10 |
| Met place (copy) | B +0x1E | 0 |
| Name | C +0x00 | entry 494 of the species' names (bank 412) with its 0xFFFF, written over the species' name, so the rest of that name stays after it |
| Egg date | D +0x10-0x12 | the date, as a gift's met date |
| Met date | D +0x13-0x15 | 0 |
| Egg place (copy) | D +0x16 | the egg place up to 2010, 3002 above it: 3002 for 2011 |
| Met place | D +0x18 | 0 |
| Ball | D +0x1B | 4 |
| Met level, terrain | D +0x1C bits 0-6, D +0x1D | 0, 0 |

The level byte of the battle values is 1. Nothing else of block 0 changes: no Pokédex bit, no record. That the copy at
D +0x16 is the place itself up to 2010 and 3002 past it held for places 0, 1, 4, 9 and 10 and for 11, 12, 13, 20 and
50 in a probe run the same way; 10 and 11 are in the checker.

`sim::wild::receiveEgg` builds the egg (`Battler::egg`, friendship the egg cycles) and records it in `State::caught`
with its place; play writes the entry from it.

## The mailbox

Section 15 (block 0 + 0x4E80, 0x460 bytes): 20 records of 0x38. The layout is the explainer's
(`save-section-layouts.txt`), `likely` where not marked.

| Offset | Size | Field | Confidence |
|---|---|---|---|
| 0x00 | 4 | The writer's trainer id | `likely` |
| 0x04 | 3 × 1 | The writer's gender (its colour in the list), language and game version | `confirmed` for the gender, else `likely` |
| 0x07 | 1 | The mail's kind, 0-11; from 12 on the record is empty (the game writes 0xFF) | `confirmed`: command 436 counts 0 and 11, not 12, 0xFE and 0xFF |
| 0x08 | 8 × 2 | The writer's name | `confirmed`: shown in the list and on the letter |
| 0x18 | 3 × 2 | Up to three party icons: the number in bits 0-11, the palette above; 0xFFFF none | `confirmed`: every pixel on twelve letters |
| 0x1E | 2 | Three forms of 5 bits, for the icons of Rotom, Giratina and Shaymin | `confirmed`: letters written for each (`mail_letter.py`) |
| 0x20 | 3 × 8 | Three phrases, as section 10's | `confirmed`: read on twelve letters |

The party screen's TAKE puts a mail here (`confirmed`, `mail_letter.py`), and the mailbox (command 435) gives it to a Pokémon or throws it away
(`confirmed`, [mail.md](../design/mail.md)). An emptied record: zeros, language 2, version 12, kind 0xFF, 0xFFFF in the name,
the icons, and each phrase's kind and words, 0 in its sentence (`confirmed`). A Pokémon that holds a letter has the same
0x38 bytes at battle value + 0x14 of its party entry (`confirmed`).

## The journal

Section 18 (block 0 + 0x5720, 0x460 bytes): ten pages of 0x70, the newest first. Nothing is written while flag 0x963,
set by command 460, is clear. The explainer gave the layout and the writers (`journal-writers.txt`).

| Confidence on this section | Evidence |
|---|---|
| `confirmed` | `tools/harness/save_journal.py`, 20 cases that set the pages, the clock, the zone or a battle and read the section; for command 461's words, `script_journal.py` |
| `likely` with "seen" | seen in runs whose scripts were not kept |

| Offset | Size | Field | Confidence |
|---|---|---|---|
| 0x00 | 4 | The day: year − 2000 (bits 0-6), month (7-10), weekday (11-13), day (14-18), and the zone the page was begun in (19-31). Month 0: an empty page | `confirmed` |
| 0x04 | 4 × 4 | The list, oldest first: a kind (bits 0-5, 0 for none), a second value (6-15), a value (16-31) | `confirmed` |
| 0x14 | 1 | The last wild Pokémon: 1 caught, 2 beaten, 0 none | `confirmed` |
| 0x15 | 1 | Bits 0-1 the wording, 2-5 the time of day, 6-7 its gender | the wording `confirmed`; the others `likely`, seen |
| 0x16 | 2 | Its species | `confirmed` |
| 0x18 | 2 | The last trainer beaten: 1 + 2 × the trainer; 0 none | `confirmed` |
| 0x1A | 2 | The zone of that battle | `confirmed` |
| 0x1C | 2 × 0x2A | Two lines of link play: a kind, a byte, names | `likely`; no writer found for a player alone |

**A new page** comes only when the field starts from a save (Continue). All `confirmed`:

| Page 0 | At Continue |
|---|---|
| its day, weekday included, is not the clock's, earlier or later | the pages move down one, the tenth is lost, and page 0 gets the day and the zone |
| empty | written in place |
| the same day | nothing changes, another zone included |

Midnight in play changes nothing (`confirmed`). The journal's screen comes first after Continue when page 0 is empty
or two or more days from today, either way (`likely`, seen on 21 dates); the day is written once it is closed.

**The list.** `confirmed` unless marked:

| Kind | When | Value, second |
|---|---|---|
| 1, 2 | Leaving home, or the lab, for outdoors | 0 |
| 3 | A PC's box used (`likely`) | 0 |
| 4, 5 | A mart left after buying once, or more than once or two at a time (`likely`, seen) | 0 |
| 6, 7 | The same for selling (`likely`, seen) | 0 |
| 8 | Both bought and sold (`likely`, seen) | 0 |
| 9 | Going from outdoors into a gym whose badge is not held | the gym, 0-7 |
| 10 | A gym's leader beaten | the gym, the trainer |
| 11, 12 | An Elite Four member, the Champion beaten (`likely`) | 0, the trainer |
| 13 | The first time in a town | the zone |
| 14, 15 | From a cave, or one of 27 kinds of building, to outdoors | the place name left |
| 16-19, 21-26, 36-40 | Command 461 | [461](script-commands/400-499.md) |
| 20, 28-30, 32, 33 | Fly, Teleport, Dig, Sweet Scent, Milk Drink, Softboiled (all `likely`) | the zone; 0 for the last two |

How a word goes in. `confirmed`: the moving down, 14, 15, 16 and 19 twice, and 10 after 9; the rest `likely`.

| Rule | Kinds |
|---|---|
| A word goes in the first empty place, or with four taken they move down and it goes last | all |
| Passed over after a last word of the same kind | 1-8, 16, 17 and 34-40 |
| Passed over after one of the same kind and value | 13-15 and 18-33 |
| First take out an earlier 9 of their gym | 9 and 10 |

**The Pokémon's line** is written at each catch, and at each win from the fifth on the same map. Its wording comes from
the tens digit d of the play time's minutes, not the last one (`confirmed`: the digit, caught at 0, 1 and 5, beaten at
0, 1 and 2):

| d | Caught | Beaten |
|---|---|---|
| 0 | 0 | 2 |
| 1 | 1 | 0 |
| 2 | 0 | 1 |
| 3 | 1 | 0 |
| 4 | 0 | 1 |
| 5 | 2 | 0 |
| 6-9 | 2 | 2 |

The trainer's line is written at each win over one not in the list's table (`confirmed`).

In the engine: `script/journal.cpp` has the page's rules and the ROM's two lists (gyms and buildings), and
`play_journal.cpp` writes the lines. The newest page is `ScriptState::journal`, which 461 writes too; the others stay
as the save had them. Not written: 3, 32 and 33 (O251).

## Chatot's cry

Section 22 (block 0 + 0x64EC, 0x3EC bytes): a u32, 1 when a cry is recorded; then 1,000 bytes, 2,000 samples of 4
bits, the low half of each byte first.

| Claim | Confidence |
|---|---|
| Command 92 writes it | `confirmed` (script-commands/000-099.md, Commands 89 to 92) |
| A sample is worth (n − 8) × 16, at 2,000 a second | `likely` (the explainer) |
| The word goes back to 0 when the party has no Chatot left | `likely` (the explainer) |

Play saves the recording of `ScriptState::chatter`.

## The honey trees

In section 25, from block 0 + 0x7F34 (`confirmed` by 210 random runs of command 295 and 12 of 296):

| Offset from 0x7F34 | Size | Field |
|---|---|---|
| 0 | 3 | The number of the tree slathered last |
| 3 + 8 × tree | 8 | One of 21 records, one a tree: the minutes left (s32), the slot, the list, the group and the kind of shaking, a byte each |

All the minutes go down as the game's clock goes on, never below 0 (`confirmed` for 1, 60, 360 and 720 minutes).

## The television

Section 27 (block 0 + 0x8180, 0xBD0 bytes with its CRC). The explainer's layout, `likely` where not marked:

| Offset | Size | Field | Confidence |
|---|---|---|---|
| 0x000 | 4 × 1 | The kinds shown in this quarter hour, 0 none | cleared with + 8 when + 4 runs out: `confirmed` |
| 0x004 | 4 | The minutes to the clock's next quarter hour: down one a minute, then 15 − minute mod 15 | `confirmed` |
| 0x008 | 1 | Something of this quarter hour, watched to its end (`guess`) | |
| 0x00C | 4 × 0x30 | Group 2 | `confirmed` (command 566) |
| 0x0CC | 4 × 0x30 | Group 3 | `confirmed` (two kinds at a day's change) |
| 0x18C | 4 × 0x30 | Group 1 | `confirmed` (commands 567, 779) |
| 0x24C, 0x6CC, 0x90C | 16, 8, 8 × 0x48 | Other players' groups 2, 3 and 1: link play | `likely` |
| 0xB4C | 0x7C | Notes that records are made from | [567](script-commands/500-599.md) for some |
| 0xBC0 | 4 | The day's sum: 30 or more at a day's change adds a group 3 record of kind 10; then 0 | `confirmed` (30, not 29) |
| 0xBC6 | 2 | The day's Wi-Fi trades: 10 or more, kind 11; then 0 | `confirmed` (10, not 9) |

A record: a kind, a count, two bytes, the date (weekday, day, month, year − 2000), then 0x28 bytes by kind.

## Sections only other hardware fills

Filled with a pattern and played in the game, Continue, a walk and a save from the menu change none of their bytes
(`confirmed`). Who writes them is the explainer's reading (`likely`). The engine keeps them as they are, through any
load and save; on a PC nothing fills them, so they count as settled.

| Section | Block 0 + | Bytes | Holds | Needs |
|---|---|---|---|---|
| 9 | 0x183C | 0x880 | 16 people met | wireless |
| 13 | 0x461C | 0x20 | A battle rule set | Mystery Gift |
| 24 | 0x7F10 | 0x0E | Where 14 special ribbons came from | Mystery Gift |
| 26 | 0x8080 | 0xF8 | The Pokémon left at the GTS | Wi-Fi |
| 28 | 0x8D50 | 0xEA8 | 26 ranking boards of six; a player alone can only delete a line | record mixing |
| 32 | 0xC7F0 | 6 × 0xEC | The Pokémon for Pal Park; command 596 reads it ([pc.md](../design/pc.md), R6) | a second cartridge |
| 35 | 0xCEC0 | 0x48 | A Wi-Fi mail address and its registration | Wi-Fi |
| 36 | 0xCF08 | 8 | An event of the Wi-Fi Plaza (`guess`) | Wi-Fi |

## The Hall of Fame

The Hall of Fame is extra save block 0, kept outside the two halves: two copies of 0x2AB0 bytes, at 0x20000 and
0x60000 of the chip, each followed by a 16-byte footer. The explainer gave the layout (`likely` where not marked).

| Tool | Does |
|---|---|
| `tools/harness/script_fame_chunk.py` | writes made copies over the game's buffer as it loads them and reads command 655's answer |
| `tools/harness/script_fame_write.py` | runs command 176 with such copies and reads the block as the game writes it |
| `src/formats/save_fame.cpp` | reads the count (`readFameEntries`) and the entries (`readFameRecords`), and adds one (`addFameEntry`); save_test covers all three |

The game clear (command 176):

1. Loads the newer valid copy, or clears the block on a first clear (flag 0x964 clear before 176) or where no copy
   holds.
2. Unless the count is 9,999 or more: fills the entry at the ring position with the party's members that are not
   eggs, packed from record 0 with the rest zero, and the date; moves the position on, back to 0 after 29; and adds 1
   to the count.
3. Writes both copies with the loaded copy's counter plus 1 (5 over a loaded 4, below; `src/formats/save_fame.cpp` adds 1).

`confirmed` by script_fame_write.py, with 387, an egg and 390 in the party:

| Before | Found |
|---|---|
| a first clear over a copy of count 7 | entry 0 with 387 and 390, position 1 and count 1 |
| flag 0x964 set, count 7 at position 3 | entry 3, position 4 and count 8, with the footer's counter 5 over the loaded 4 and a CRC that holds |
| position 29 | wrapped to 0, with count 41 |
| count 9,999 | nothing added |

The counter where no copy loads (the engine writes 1) is a `guess`.

| Offset | Size | Field | Confidence |
|---|---|---|---|
| 0x0000 + n × 0x16C | 0x16C | Entry n of 30, in a ring: six records of 0x3C, then the date | `confirmed` for the records' species and level (script_fame_write.py) |
| entry + r × 0x3C | 0x3C | Record r: u16 species, u8 level, u8 form, u32 personality, u32 trainer id, 11 u16 of nickname at +0xC, 8 u16 of the trainer's name at +0x22, 4 u16 moves at +0x32 | `confirmed` species (+0) and level (+2); the others `likely` (explainer); form, which the engine takes from B +0x18 >> 3, `guess` |
| entry + 0x168 | 4 | The date: u16 year from 2000, u8 month, u8 day | `confirmed` (script_fame_write.py: 1A 00 01 01 on 2026-01-01) |
| 0x2AA8 | 4 | The ring's position, below 30, where the next entry goes; the game stops on a larger one | `confirmed` where it goes and wraps (script_fame_write.py); the stop `likely` |
| 0x2AAC | 4 | The count of entries ever made, which 655 gives | `confirmed` (script_fame_chunk.py: 7 and 9 given) |
| 0x2AB0 | 4 | The magic 0x20060623 | `likely` (copies with it are read; others not run) |
| 0x2AB4 | 4 | A counter: of two valid copies the higher wins, 0 after 0xFFFFFFFF, and a tie keeps the first | `confirmed` (script_fame_chunk.py: 2 over 1, 0 over 0xFFFFFFFF, tie) |
| 0x2AB8 | 4 | The size, 0x2AB0 | `likely` (copies with it are read; others not run) |
| 0x2ABC | 2 | The block id, 0 | `likely` (copies with it are read; others not run) |
| 0x2ABE | 2 | CRC-16/CCITT of the 0x2ABE bytes before it; a copy with a wrong one is not valid | `confirmed` (script_fame_chunk.py: one off gives 0) |

## Extra block 1

Extra save block 1, which command 805 counts, is kept like the Hall of Fame: two copies of 0xBA0 bytes at 0x23000 and
0x63000 of the chip, each followed by a 16-byte footer of the same form (magic, counter, size 0xBA0, id 1, CRC). The
explainer gave the layout and the routines (`hall-species-block.txt`).

| Tool | Does |
|---|---|
| `tools/harness/save_hall_block.py` | runs 726 and reads the battery the game wrote, then writes cells into the copy 805 reads as it reads it |
| `src/formats/save_extra.cpp` | gives the cells (`readHallCells`); save_test covers it |

| Offset | Size | Field | Confidence |
|---|---|---|---|
| 0x000 | 4 | A key, which section 10 names the copy by: + 0x75C holds the current copy's, + 0x770 the one's before it, and the byte + 0x784 the current copy's half | `confirmed` (chips with the keys and the half changed; probe not kept); both 0xFFFFFFFF in the new block 726 made (save_hall_block.py) |
| 0x004 + 2n | 2 | Column 0, single battles: cell n is species n's wins | `confirmed` (script_frontier_counters.py: 734 lists species 24, 386, 389 and 392 for cells 24, 386, 389 and 392; 806 adds this column) |
| 0x3E2 + 2n | 2 | Column 1, cell n | `confirmed` (cell 24 counted) |
| 0x7C0 + 2n | 2 | Column 2, cell n | `confirmed` (cell 0 counted) |
| 0xBA0 | 16 | The footer | `confirmed` (save_hall_block.py: magic, counter 1, size, id 1 and a CRC that holds, in both copies) |

| Rule | Confidence |
|---|---|
| 726 writes both copies at once: the key 0xFFFFFFFF and every cell 0 | |
| 805 counts the cells 0 to 492 not 0 in any column: three cells set, one in each column, gave 3; cell 493, the last species', is not counted | `confirmed` |
| The copy in the current half loads when its key is the current one | `confirmed` (as above) |
| If not, the other half's loads: with both copies valid its key must be the previous one, and as the only valid copy the current one | `confirmed` (as above) |
| No such copy counts as 0 | `likely` |
| The cells hold the Battle Hall's wins by kind of battle and species: 734 lists the species by them and 804 pays for them (script-commands/700-799.md and 800-899.md) | `confirmed` for who reads them |
| Each is at most 9,999, and the Hall's battles write them | the explainer's reading (`likely`) |

The engine only reads them.

## Boxes

Block 1 holds the PC's boxes. In RAM it sits at 0x0228B0DC, right after block 0's copy (0x0227E1B0 + 0xCF2C), as
the two blocks follow each other in a half. Offsets are from the block's start.

| Offset | Size | Field | Confidence |
|---|---|---|---|
| 0x0000 | 4 | The current box, 0-17 | `confirmed` (runs b2, b3) |
| 0x0004 + box × 0xFF0 + slot × 0x88 | 0x88 | Box `box` (0-17), slot `slot` (0-29): a [party entry](#party-entry)'s first 0x88 bytes, the same personality, checksum and four encrypted sections, without the battle values | `confirmed` (runs b1-b3) |
| 0x11EE4 | 18 × 0x28 | The boxes' names: character codes, 0xFFFF, zeros; a new game's come from `pl_msg.narc` bank 18 ([new-game.md](new-game.md)) | `confirmed` for a new game |
| 0x121B4 | 18 | The boxes' wallpapers; a new game gives box i wallpaper i mod 16 | `confirmed` for a new game; what a value draws is not read |
| 0x121C6 | 1 | The wallpapers command 585's phrases unlocked, a bit each (script-commands/500-599.md, Command 585) | `confirmed` in RAM (block 1 at 0x0228B0DC) by `tools/harness/script_tv_phrases.py`; not changed in a save file and loaded |

The 18 × 0xFF0 bytes leave 0x1C after each box's 30 entries (their meaning is not read); a new game's block 1 is in
[new-game.md](new-game.md). `formats::Save` reads the names and wallpapers (`boxNames`, `wallpapers`) and writes them
back (`save_test`, `boxes`; src/formats/save_boxes.cpp); play does not change them yet.

### Empty slots

`confirmed`. An empty slot, in a box or in the party past its count, holds an all-zero entry with personality 0 and
checksum 0, encrypted as any entry is: its sections are the generator's stream from seed 0.

- All 6 party slots and all 540 box slots of `newgame-jit.dst` are exactly that, and so are the box slots of the p0
  and b10 saves.
- The reader takes such a slot as empty (species 0); `writeSave` writes it into every empty slot, and in p1 the game's
  RAM after Continue holds all 540 box slots as the file has them.

### Where a catch goes

With six in the party, a caught Pokémon goes to the first empty slot, searching from the current box's first slot on
and from box 17 on to box 0, and the box it goes to becomes the current box.

Runs from `balls-wild-interp.dst` (`.harness/work/box0.py`):

1. The party copies in RAM made six (0x0227E250 and its count).
2. Boxes filled by writing entries in RAM.
3. A Poké Ball thrown at the wild Pokémon, which is caught.
4. RAM read after the screens that follow.

| Run | Before | Found |
|---|---|---|
| b1 | current box 0, all empty | The Pokémon's personality at 0x0228B0E0 (box 0, slot 0) and nowhere else in the party; its sections decrypt with the checksum right |
| b2 | current box 3, slots 0 and 1 filled | Box 3, slot 2 (0x0228E1C0); current box 3 |
| b3 | current box 17, all 30 filled | Box 0, slot 0; current box 0 |

Not run: every slot filled (the engine refuses the ball), a box other than the current one with room but the current
one full apart from b3's wrap, and a save written by the game with a boxed Pokémon in it. The reader takes the file's
block 1 to be laid out as its RAM copy, as block 0 is (`likely`).

## Proof by the game

`tools/harness/save_edit.py` writes fields of a block and fixes its CRC. `tools/harness/save_boot.py` boots with a
battery folder (no save state), presses A through the title and Continue, and reads RAM 3,330 frames after power-on.
Each run below copies the `grass-jit` save, edits the copy and boots it.

To start somewhere else, a save needs the zone and the location tile (0x1280-0x128C) and the player's tile (0x287E,
0x2882) to agree: the game loads the map around the location and stands the player on its own tile, and when they
disagree nothing is drawn (z4, z5, t6).

| Save | Edit | Result |
|---|---|---|
| Control | none | Tile (115, 854); 3,500 at 0x0227E22C and 0x023A7AF0 |
| p1e | money 123,456, 0x1288 = 118, CRC fixed | 123,456 at 0x0227E22C and 0x023A7AF0; tile still (115, 854) |
| p2e | the same, CRC left as it was | Before the menu, the game says the save was corrupt and erased; no Continue, and the field never loads |
| p3e | money, 0x1288 and 0x287E = 118, CRC fixed | Tile (118, 854) and 123,456 |
| p4e | 0x287E = 118 only, CRC fixed | Tile (118, 854) |
| z1 | zone 0x1280 = 343 only | Live zone word 343; tile (115, 854) |
| z4 | start tile 0x287E/0x2882 = (4, 6) only | Tile (4, 6), live zone word 0, nothing drawn around the player |
| z5 | zone 415, start tile (4, 6), 0x2878 = 4, 0x287C = 6 | Zone 415, tile (4, 6), nothing drawn |
| t5 | zone 415, location tile 0x1288/0x128C = (4, 6), start tile (4, 6) | The bedroom, the player at (4, 6) facing right |
| t6 | zone 415, location tile (4, 6), start tile left at (115, 854) | Tile (115, 854), live zone word 0 |
| f1 | 0x1290 = 2 | Player still faces right |
| fa | 0x2865 = 2 | Player faces left (RAM record 0x022A1A18 + 0x28) |
| fb | 0x2866 = 2 | Player still faces right |
| g1 | 0x80 = 1 | The girl on the field; the control shows the boy |
| n1 | name 0x68 = three codes, then 0xFFFF | The field menu's trainer-card entry shows three characters; seven in the control |
| r2 | rival name 0x27E8 = 0x12C, 0x12D, 0x12E, 0xFFFF | RAM 0x02280998 = 0x012D012C, 0x0228099C = 0xFFFF012E; 0x012B012B in the control |
| p5e | variable 0x411F (0xFEA) = 0xBEEF, flag 2911 (0x1157 bit 7) set, CRC fixed | RAM 0x0227F19A = 0xBEEF and 0x0227F307 = 0x80, both 0 in the control: the script block's last variable and last flag |

r1 is not a save: from `newgame-jit.dst`, three codes and 0xFFFF are written at RAM 0x02280998 (block 0 + 0x27E8 in
its RAM copy), then the rival battle is driven; its opening line names the rival with three characters, and with
seven in the same run without the write. With r2, the field is proven from the save to the name the game shows.

Not proven: the money shown on the trainer card (RAM only).

## Writing

`formats::writeSave` saves as the game does ([Where a save goes](#where-a-save-goes)):

1. It takes the copies the game would load (`chooseSaveCopies`).
2. It writes the fields of a `Save` in them (party entries encrypted again, with their checksum made from the
   sections).
3. It puts block 0, or both blocks, over the copies not loaded (`putSaveBlocks`). It writes both when the boxes
   changed, when the load fell back to an older save, and when the loaded blocks' A differ.
4. It chooses again and refuses a result that would not load what it wrote.

The loaded copies stay whole, so a write cut short still leaves them. The rest of the bytes stay as they were.

`pt_save_edit` changes fields of a save and writes it this way; `tools/harness/save_load.py` boots the result and reads
what the game loaded from RAM, and with `--battle` starts a wild battle and reads the player's battler.

Each run starts from the `grass-jit` save (p0: upper half, first word 1). `confirmed` by these runs:

| Save | Written by the engine | Game, after Continue |
|---|---|---|
| p0 | nothing (the control) | Tile (115, 854) facing 3, money 3,500, badges 0, variable 0x411F 0, flag byte 0, Items empty; battler level 6, moves 33 and 110, PP 35 and 40 |
| w1 | lower half, first word 2: money 654,321, badges 0x0F, variable 0x411F = 0xBEEF, flag 2911, 5 of item 17 in Items, the Pokémon's move slot 2 = 45 with PP 40 and its level 9 | All of them: money 654,321, badges 15, 0xBEEF, flag byte 0x80, 17×5; battler level 9, moves 33, 110, 45, PP 35, 40, 40 |
| w2 | lower half: zone 415, tile (4, 6), facing 1 | The bedroom, tile (4, 6), facing 1 |
| w1low | w1 with both lower footers' first word set to 0 (still valid) | The upper half: money 3,500 and nothing of w1 |
| w3 | w1 written again with money 777: the upper half, first word 3 | Money 777 and w1's other fields |

These runs were made when the engine still wrote both blocks at each save. So the game reads the party entry as
encrypted by the engine and both blocks' CRCs as made by it.

Saves by the rule of today are `confirmed` too:

1. `tools/harness/save_halves.py make` writes nine chips, one of each way the copies can stand (saved once, saved
   again with and without a box change, unmatched, damaged, in different halves, wrapped).
2. `pt_save_edit` saved over each and again over the result.
3. `save_halves.py load` found that the game loads each of the 18 saves as whole, with the money just written and the
   same box block.

The boxes changed by the engine: by its tests alone. Not proven: what the game does with the location tile apart from
the start tile when only the tile changes (writeSave sets both, as in t5).

## Saving from play

`apps::Game::saveBytes` saves play into the file it started from (`pt_play --save`). It takes the `Save` read at the
start, sets these from the game's state, and gives `writeSave` the file's bytes:

- the zone, the player's tile and facing;
- the saved variables and flags, money, badges, respawn;
- the bag, the current box and the play time.

Each party battler goes back into the saved entry with the same personality, trainer id and species: its level, HP,
maximum HP, stats, experience, effort values, moves and PP are written there, and the rest of the entry (names, ball,
met data) stays as it was.

A Pokémon caught in play, in the party or a box, gets the entry the game builds ([A caught Pokémon's
entry](#a-caught-pokémons-entry)):

| Part | From |
|---|---|
| Name | its species' name from message bank 412 |
| Trainer | the player's name and gender |
| Ball, place, terrain and level | kept at the catch (`sim::wild::Catch`) |
| Date | `PlayOptions::date` (the harness's clock by default) |
| Battle values after the stats | as c1 found them |

The catch sets the species' caught and seen bits, which are written. The field menu's Save entry calls it. Refused:

- a game with no file (pt_play always gives a new game one, below);
- a battle on;
- a catch in a zone whose background is past the table.

`confirmed` by p1: from the p0 save, `play_test` (with `PT_SAVE` and `PT_SAVE_OUT`) gives a Master Ball, steps into
the grass, catches a Starly and saves; `tools/harness/save_load.py --party` boots the file, continues, and finds two
party entries in RAM, each byte for byte the file's with its checksum holding, and one more species caught.

**Nicknames.** A nickname given in play by 187 is written into the member's entry (C + 0x00, the end mark then 0),
with bit 31 of the IV word set, or clear when it is the species' name
([script-commands/100-199.md](script-commands/100-199.md), Command 187); `play_test` saves one and reads it back. Not
run in the harness: the game loading a nickname play wrote.

**Records and the Fashion Case.** Play also writes the game records with the trainer score as record 1
(`formats::writeRecords`: the started file's section decrypted, the records set, the checksum made again and encrypted
with the section's own key), and the Fashion Case's counts and backdrops; the case's other bits stay as they were.
Play starts from the file's records, score (capped at 99,999,999) and case.

`confirmed` by o102: from the p0 save (score 23), `play_test` (with `PT_SAVE` and `PT_SAVE_OUT`) adds 3 to the score
and 1 to record 5, gives accessory 3 a count of 2 and backdrop 17, then catches and saves as p1;
`tools/harness/save_load.py --records` boots the file, continues, and finds the records section and the case in RAM
byte for byte the file's, the records' checksum holding, score 26, record 5 1, accessory 3 2 and backdrop 17 0. Not
verified: that the game shows the loaded values on a screen (the trainer card, the case).

**The Battle Frontier.** Play also writes save section 23's Battle Frontier records below 0x64 and its four bytes at
+ 0x1618, + 0x161C, + 0x1620 and + 0x1624 (block 0 + 0x7EF8 to 0x7F04), with what 709, 721, 725, 732 and the
Factory's save wrote made ([script-commands/700-799.md](script-commands/700-799.md), Commands 709 and 721,
Commands 725 and 732); the rest of the section stays as it was.

`confirmed` by the p0 save: `play_test` (with `PT_SAVE` and `PT_SAVE_OUT`) sets records 4, 0x0B, 0x23, 0x47 and 0x4B
to 100, 5, 9, 3 and 7 and the four bytes to 0xFF in the save, then saves with 709 0 0's, 721 0's and 725 0's writes;
`tools/harness/save_load.py --frontier` boots the file, continues to the saved tile, and finds section 23 in RAM byte
for byte the file's, with records 100, 0, 0, 0 and 1 and the bytes 0xFE, 0xFE, 0xFE and 0xFF; the party entries,
the records section and the case are the file's too, their checksums holding.

**Play time.** Play counts the play time with `Game::countFrame` once a simulated frame, whatever has the frame
(field, menus, battles), from the save's value; `play_test` adds 5,983 frames to 12:59:30 and saves 13:01:10.

Not verified: play's saved play time loaded in the game; the part of a second the save drops (the game keeps it in
RAM only); the met date is not the player's clock.

**A new game's file** (`sim::new_game`, pt_play's NEW GAME and `--new-game`) has no people in section 11: the game
saves them from the field. `writeSave` writes the player's record there when record 0 is not in use, as the game's
first save in the bedroom holds it ([The map's people](#the-maps-people)), so that CONTINUE has a player.

`confirmed` by n1: `pt_new_save` starts a new game for the girl named AB, runs the field 40 frames and saves;
`tools/harness/save_new_game_load.py` boots the file in the game and continues: the bedroom at tile (4, 6), the
file's name, trainer id and money, and every section of both blocks in RAM byte for byte the file's but section 0,
which the game rewrites from the console's firmware. The boy named AAAAAAA, saved before the field's first frame,
loads the same, with variable 0x40F9 then set by the game (its own first save holds 1). Without the player's record
neither reaches the field.

## Forms

A party member's form is section B + 0x18 bits 3-7, beside the gender bits 0-2; its ability is section A + 0x0D.
`sim::form` reads the form records. Giratina's second form is the personal record of member 501; the others:

| Species | Members |
|---|---|
| Giratina (second form) | 501 |
| Deoxys | 496-498 |
| Wormadam | 499-500 |
| Shaymin | 502 |
| Rotom | 503-507 |

Setting a form takes the stats, types and ability from that record. HP:

    new HP = old HP + new maximum - old maximum

A fainted member stays at 0, Shedinja at 1, and a sum of 0 is not written.

Play applies command 808 (Giratina's forms, by the rule asked) before 235's white-out, and after a white-out sets each
Giratina's form by the item it holds (the Griseous Orb gives the second). The save writes the ability and the form
bits back and keeps the gender bits.

| Claim | Confidence | Evidence |
|---|---|---|
| The stats and ability | `confirmed` | `tools/harness/save_form_stats.py` gives the house state a level-5 Giratina (personality 0xD9E2A6AC, IV word 0x0A818BD9) and runs 808: before, HP 31/31, attack to special defence 17, 15, 14, 15, 17, ability 46; after the second form, 19, 13, 14, 17, 15, ability 26, form bits 1. `form_test` reads the ROM's records and makes the same numbers; `play_test` runs 808 in play and saves a form that it reads back |
| The member map, the HP rule and its exceptions, and the white-out's setting by item | `likely` | the explainer |

Not verified: the Pokédex's form record, a held item given or taken setting the form (`guess`), forms in the boxes.

## Next

1. Play's own writes to the television ([O251](../open-items.md)).

## The reader

`src/formats/save.cpp` reads a chip image or a `.dsv`:

- both blocks of each half with their footers and CRCs;
- block 0's fields above (the player's and the rival's names, the gender, the saved variables and flags among them);
- the bag's pockets without their empty slots, the play time;
- the Pokédex's caught and seen bits, its given and national bytes and the profile's bit 0x02 of + 0x1D;
- the trainer card's sources: the two dates, the region byte, sections 19 and 20, the star values at 0x68E0 and
  0x3CE8, section 12's 200 bytes at 0x4470 for command 133 (read only and kept as they are when saving);
- party entries, decrypted and checked against their checksum;
- from block 1, the current box and every box slot, checked the same way; `writeSave` writes them back.

`PartyMember::section` undoes the order, and `species`, `move` and `pp` read A and B; `tests/save_test.cpp` lays all
32 index values out and reads them back.

It reads the copy of each block that the game loads ([Which copy loads](#which-copy-loads)), and says in
`Save::fallback` whether the save is not the newest (`tests/save_halves_test.cpp`, on synthetic chips).
`tests/save_test.cpp` runs it on synthetic chips; with `PT_SAVE` set to a `.dsv`, on that too. On the five harness
saves: the three first saves and p3e read with the zone and tile RAM shows, and p2e is refused for its block 0 CRC, as
the game refused it.
