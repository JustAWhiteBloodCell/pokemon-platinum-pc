# Battery saves

ROM `CPUE` rev 0, DeSmuME `b549f71b`. The game's own save in the cartridge's backup memory: its layout, blocks and
checksums, and where some of the game's state sits in it. Offsets are in hexadecimal, little-endian.

**Evidence so far.** Three saves made in the harness (`.harness/battery/`, never in the repository), each the first
save of its game, by the in-game menu: from `grass-jit.dst` (the first route, tile (115, 854)), from the same state
after one step left, and from `newgame-jit.dst` (the bedroom, tile (4, 6)). Findings come from comparing the three
files with each other and with RAM values already confirmed ([battle.md](battle.md), [encounters.md](encounters.md)).
**No edited save has been loaded by the game yet**, so nothing here is `confirmed`: a claim is `likely` when the
three files and RAM agree on it, `guess` otherwise. The proof, an edited `.dsv` loaded in game, waits on the
harness ([Next](#next)).

## The file

The `.dsv` file holds the chip's 524,288 bytes (4 Mbit, DeSmuME's log says so), then a 122-byte footer of DeSmuME's
own. DeSmuME on Linux writes it to `$XDG_CONFIG_HOME/desmume/<rom name>.dsv`, not to the battery folder the harness
names, so until the harness sets that variable (a fix to `tools/harness/nds.py` waiting on the gate) a game's save
is lost with the Flatpak sandbox. These three were made with the fix in place.

## Halves and blocks

The chip is two halves of 0x40000 bytes. Each of the three first saves filled the upper half (0x40000) and left the
lower half all 0xFF; that saves alternate between halves is a `guess`.

A half holds two blocks, one after the other:

| Block | Offset in the half | Size | Holds |
|---|---|---|---|
| 0 | 0x00000 | 0xCF2C | The game's state: player, party, position, flags (below) |
| 1 | 0x0CF2C | 0x121E4 | Probably the PC boxes (`guess`: empty in all three saves) |

**Footer.** The last 0x14 bytes of each block:

| Offset | Size | Field | Confidence |
|---|---|---|---|
| 0x00 | 4 | 1 in every save seen; a save counter is a `guess` | |
| 0x04 | 4 | 1 in every save seen | `guess` |
| 0x08 | 4 | The block's size, footer included | `likely` |
| 0x0C | 4 | 0x20060623 | `likely` (in all six footers) |
| 0x10 | 2 | Block number (0 or 1) | `likely` |
| 0x12 | 2 | CRC-16/CCITT (polynomial 0x1021, start 0xFFFF, no final XOR) of the block without its footer | `likely`: matches all six blocks |

## Block 0

| Offset | Size | Field | Confidence and evidence |
|---|---|---|---|
| 0x0068 | 16 | Player name, the game's character codes, 0xFFFF after the last | `likely`: the same codes as the battler's name in RAM |
| 0x0078 | 4 | Trainer id (two u16) | `likely`: equals the trainer id in the party entry and the battler (+0x74) |
| 0x007C | 4 | Money | `likely`: 3,000 in the new game, 3,500 after the first battles |
| 0x009C | 4 | Party count | `likely`: 1 with one Pokémon, 0 before the first |
| 0x00A0 | 6 × 0xEC | Party, entry below | `likely` |
| 0x0DEC-0x0F78 | | Changes between the story points; holds 387, the first Pokémon's species id, at 0x0E0C: likely variables | `guess` |
| 0x0FFC-0x102A | | Bits only set between the new game and the first route, never cleared: likely the event flags | `guess` |
| 0x1280 | 4 | Zone id | `likely`: 342 on the first route, 415 in the bedroom (zone 342 for that route: [encounter-tables.md](encounter-tables.md)) |
| 0x1288 | 4 | Tile x | `likely`: 115, 114 after one step left, 4 in the bedroom, as in RAM |
| 0x128C | 4 | Tile y | `likely`: 854; 6 in the bedroom |
| 0x1290 | 4 | Facing: 3 right, 2 left, 0 in the bedroom | `likely` |
| 0x2874-0x287A | | A second zone and position (x 115 at 0x2876, y 854 at 0x287A) | `guess` |
| 0x0E20, 0x0E40, 0x1830, 0x61B0 | | Each went up by one with the one step | `guess`: step counters |

**The bag** was not found: no item changed between the three saves.

### Party entry

236 bytes (0xEC), the same as the game keeps in RAM:

| Offset | Size | Field |
|---|---|---|
| 0x00 | 4 | Personality value |
| 0x04 | 2 | Flags, 0 seen |
| 0x06 | 2 | Checksum: the sum of the 64 u16 of the decrypted 0x08-0x87 |
| 0x08 | 0x80 | Four 32-byte sections, encrypted, in an order chosen by the personality value |
| 0x88 | 0x64 | Battle values, encrypted |

**Encryption.** Each u16 is XORed with the high half of the next value of the LCG of [rng.md](rng.md)
(x' = x × 0x41C64E6D + 0x6073), started from the checksum for 0x08-0x87 and from the personality value for 0x88-0xEB.

**Evidence** (`likely`, one entry): decrypted with the checksum as the seed, the 64 u16 sum to the stored checksum
(0xDA2A); the sections hold species 387, moves 33 and 110 and the trainer id, and the battle values hold level 6,
HP 23 of 23 and stats 14, 13, 9, 11, 13, all equal to the same Pokémon's battler in RAM ([battle.md](battle.md)).
For this personality value ((value >> 13) & 31) mod 24 is 20, and the sections were, in order: the name, the
moves, the species and trainer id, then one more; the order for the other 23 values is not seen.

## Next

1. **Prove by the game.** Edit one field of a `.dsv` (money, then the position), fix the CRC, boot with it and
   continue: the trainer card shows the money, and RAM shows the tile. An edit without the fixed CRC should be
   refused, which confirms the checksum.
2. A second save of the same game, to see the halves alternate and the footer's first words change.
3. The bag: a save before and after picking up an item.
4. Flags and variables: one event between two saves, against the script runner's flag and variable numbers
   ([game-scripts.md](game-scripts.md)).
5. `src/formats/save*`: a reader for blocks, footers and party entries, with synthetic tests.
