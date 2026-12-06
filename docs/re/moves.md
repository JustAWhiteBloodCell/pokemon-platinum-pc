# Moves and the type table

ROM as in [rom.md](rom.md). The move records and the table of type matchups. Battle scripts a move runs are in
[battle-scripts.md](battle-scripts.md).

**Evidence.** `tools/re/check_battle_data.py ROM.nds` (static, 2026-12-06) passes every claim marked `confirmed`
here, on every record. As in species.md, `confirmed` covers which file, the layout and the ranges. What a field does
in a battle is a `guess` (public community descriptions and the ranges seen) unless marked, until the harness shows
it. No data is written here: ids, offsets and counts only. Moves are referred to by number, never by name.

## Which file

The game keeps a table of archive paths in the ARM9 code at 0x02100498, indexed by archive number. Entry 9 is
`poketool/waza/pl_waza_tbl.narc` (FAT id 445), and no entry names the older `poketool/waza/waza_tbl.narc` (446), which
differs from it in one record (`confirmed`, static). That the game reads only the first is `likely`; a harness watch of
the file system would confirm it.

## Move record

471 members of 16 bytes; member *n* is move *n* (`guess`). Member 0 is all zero (`confirmed`).

| Offset | Size | Field (guess unless said) | Ranges (`confirmed`) |
|---|---|---|---|
| 0x00 | 2 | Effect: the script number of archive 30 the move's effect runs ([battle-scripts.md](battle-scripts.md)) | below 277, the archive's size |
| 0x02 | 1 | Class: physical, special, status | 0-2; power is 0 exactly when it is 2 |
| 0x03 | 1 | Power | |
| 0x04 | 1 | Type | below 18 |
| 0x05 | 1 | Accuracy, in percent; 0 for moves that do not miss | at most 100 |
| 0x06 | 1 | PP | a multiple of 5 up to 40, or 1 |
| 0x07 | 1 | Chance of the added effect, in percent | at most 100 |
| 0x08 | 2 | Target kind | 0 or one bit, up to bit 10 |
| 0x0A | 1 | Priority, signed | -7 to 5 |
| 0x0B | 1 | Flags (contact, protectable, and so on) | |
| 0x0C | 1 | Contest effect | below 24 |
| 0x0D | 1 | Contest kind | 0-4 |
| 0x0E | 2 | Unused | zero |

Reader: `formats::move::readMove` (`src/formats/move.h`).

## Type table

In the battle overlay (overlay 16, loaded at 0x0223B140), at 0x0226ECD4; the overlay's code holds that address
(`confirmed`, static). Rows of three bytes: attacking type, defending type, factor in tenths. 110 rows: 108, then one
row FE FE 00, then 2 more, then the end row FF FF 00 (`confirmed`). Types are below 18 and factors are 0, 5 or 20; no
pair appears twice (`confirmed`). A pair that is not in the table is neutral (`guess`). The rows after the FE row are
the ones some effects skip (`guess`).

Reader: `formats::move::readTypeTable`.

## Harness questions

1. That member *n* is move *n*, and that pl_waza_tbl is the file the game reads.
2. Every field's effect: class, accuracy 0, the target bits, the flag bits, priority order.
3. The type table: a missing pair is neutral; which effects skip the rows after the FE row; how two defending types
   combine.
4. Contest fields are read only by contests (out of scope for battles).
