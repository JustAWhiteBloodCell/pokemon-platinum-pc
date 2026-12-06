# Items

ROM as in [rom.md](rom.md). The item records.

**Evidence.** `tools/re/check_battle_data.py ROM.nds` (static, 2026-12-06) passes every claim marked `confirmed`
here, on every record. `confirmed` covers which file, the layout and the ranges; what a field does is a `guess` unless
marked, until the harness shows it. No data is written here: ids, offsets and counts only.

## Which file

Entry 15 of the game's table of archive paths (ARM9 0x02100498, see [moves.md](moves.md)) is
`itemtool/itemdata/pl_item_data.narc` (FAT id 402). No entry names the older `itemtool/itemdata/item_data.narc` (399)
(`confirmed`, static; that the game reads only the first is `likely`).

**Item numbers and records.** The archive has 446 records. Whether item number *n* reads record *n*, or goes through
a mapping, is not known yet (harness question 1). Records are referred to by their member number until then.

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

## Harness questions

1. The mapping from an item number to its record (the code that loads archive 15).
2. What each field does in battle: hold effects and parameters, the bytes at 0x04 and 0x05, the flags at 0x08, the
   uses at 0x0A-0x0C, and the party-use parameters.
