# Items

ROM as in [rom.md](rom.md). The item records.

**Evidence.** `tools/re/check_battle_data.py ROM.nds` (static, 2026-12-06) passes every claim marked `confirmed`
here, on every record. `confirmed` covers which file, the layout and the ranges; what a field does is a `guess` unless
marked, until the harness shows it. No data is written here: ids, offsets and counts only.

## Which file

Entry 15 of the game's table of archive paths (ARM9 0x02100498, see [moves.md](moves.md)) is
`itemtool/itemdata/pl_item_data.narc` (FAT id 402). No entry names the older `itemtool/itemdata/item_data.narc` (399)
(`confirmed`, static; that the game reads only the first is `likely`).

**Item numbers and records.** The archive has 446 records. Item *n*, 0-467, reads the record named by the first u16
of entry *n* of an ARM9 table at 0x020F0CC4 (8 bytes an entry; the other three u16 are not known). The layout and
ranges are `confirmed` (static): every entry names a record, item 0 names record 0, and every record is named. That the
game reads the record this way is `likely`: the explainer's reading, and the pockets below agree with the bag. Entry 468
names record 1027, which does not exist, so the table ends at 467 (`likely`). Reader: `formats::item::readTable`.

## Item record

446 members of 34 bytes. Member 0 is all zero (`confirmed`).

| Offset | Size | Field (guess unless said) | Ranges (`confirmed`) |
|---|---|---|---|
| 0x00 | 2 | Price | |
| 0x02 | 1 | Hold effect | |
| 0x03 | 1 | Hold effect's parameter | |
| 0x04 | 1 | An effect number, small, mostly 0 | |
| 0x05 | 1 | An effect number, small, mostly 0 | |
| 0x06 | 1 | Power when thrown | |
| 0x07 | 1 | Natural power (berries) | 0 exactly when bits 0-4 of 0x08 are 31 |
| 0x08 | 2 | Bits 0-4: a type for the natural power, 31 for none. Bits 5-15: flags and the bag pocket | bits 0-4 a type or 31 |
| 0x0A | 1 | Use in the field | |
| 0x0B | 1 | Use in battle | 0-3 |
| 0x0C | 1 | Usable on a party Pokémon | 0 or 1 |
| 0x0D | 1 | Unused | zero |
| 0x0E | 18 | Party-use parameters: flag bytes, then amounts (signed for some) | |
| 0x20 | 2 | Unused | zero |

Reader: `formats::item::readItem` (`src/formats/item.h`). It keeps the bytes as numbers.

## Bag pocket

Bits 7-10 of the word at 0x08 are the item's bag pocket, numbered as the bag's tabs ([saves.md](saves.md#the-bag)):
0 Items, 1 Medicine, 2 Poké Balls, 3 TMs & HMs, 4 Berries, 5 Mail, 6 Battle Items, 7 Key Items. Every item's is 0-7
(`confirmed`, static). That the game files an item by it is `likely`:
- the explainer's reading;
- the items per pocket fit the pockets' sizes: 100 in pocket 3 (100 slots), 64 in pocket 4 (64), 12 in pocket 5 (12);
- the Potion (17) reads 1 and the Poké Ball (4) reads 2. `tests/wild_test.cpp` checks these two on the ROM.

Not run: giving an item in the game (command 123) and seeing which tab it lands in.

## The bag's rules

`sim::bag` plays these rules. Each is `likely` (the explainer's reading); none has been run in the harness yet:
- An item goes to the first slot of its pocket that holds it, while the count stays at or below the limit: 99 in
  pocket 3, 999 in the others.
- Otherwise it goes to the first empty slot. With no such slot, there is no room. A second slot of the same item is
  not tried.
- The bag "holds at least N" when the first slot with the item has N or more.

Ours keeps a pocket's full slots in order, without the empty ones. It drops a slot that is emptied. It adds a new item
at the pocket's end. Whether the game closes the gap that an emptied slot leaves, and where it puts a new item when a
gap is before the end, are not known.

## Harness questions

1. Give an item with command 123 and see which tab it lands in, and run the limits above.
2. What each field does in battle: hold effects and parameters, the bytes at 0x04 and 0x05, the flags at 0x08, the
   uses at 0x0A-0x0C, and the party-use parameters.
