# Moves and the type table

The move records and the table of type matchups. ROM as in [rom.md](rom.md). Battle scripts a move runs are in
[battle-scripts.md](battle-scripts.md). No data is written here: ids, offsets and counts only. Moves are referred to
by number, never by name.

**Evidence.** "The checker" is `tools/re/check_battle_data.py ROM.nds` (static, 2026-12-06). It tests the rows that
name it, on every record: the paths in the path table, the record size, member 0, the Ranges column and the type
table's rows and end marks. It finds files by path, so it does not test FAT ids, and it prints the counts without
testing them. As in species.md, `confirmed` covers which file, the layout and the ranges. What a field does in a
battle is a `guess` (public community descriptions and the ranges seen) unless marked, until the harness shows it.

## Which file

The game keeps a table of archive paths in the ARM9 code at 0x02100498, indexed by archive number.

| Fact | Confidence | Evidence |
|---|---|---|
| Entry 9 is `poketool/waza/pl_waza_tbl.narc` | `confirmed` | static, the checker |
| No entry names the older `poketool/waza/waza_tbl.narc` | `confirmed` | static, the checker |
| FAT ids: pl_waza_tbl.narc 445, waza_tbl.narc 446 | `confirmed`; `check_battle_data.py` | static |
| waza_tbl.narc differs from pl_waza_tbl.narc in one record | `confirmed`; `check_battle_data.py` | static |
| The game reads only pl_waza_tbl.narc | `likely` | a harness watch of the file system would confirm it |

## Move record

471 members of 16 bytes. Member *n* is move *n* (`guess`). Member 0 is all zero (`confirmed`, the checker).

| Offset | Size | Field (guess unless said) | Ranges (`confirmed`, the checker) |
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
| 0x0B | 1 | Flags (contact, protectable, and so on). Bit 0x40: the HP boxes stay while the move's animation plays. Bit 0x80: no Pokémon has its shadow then | 119 of moves 1-467 have bit 0x40, 53 have 0x80 |
| 0x0C | 1 | Contest effect | below 24 |
| 0x0D | 1 | Contest kind | 0-4 |
| 0x0E | 2 | Unused | zero |

The checker tests the effect against the size of `battle/skill/be_seq.narc`. That the size is 277 is `confirmed`, and
the checker tests it.

**Bit 0x40.** `confirmed`: with the bit turned in a copy of the ROM's file, Leer, which has it clear, keeps the boxes
and Tackle, which has it set, loses them. As the ROM has it, Leer, 84, 97 and 123 lose them and 10, 33,
39, 45, 52, 77 and 106 keep them. They go 2 frames after the script's first command and are back 8 after its end
(Tackle turned, 84 and 123). Turned in memory the bit changes nothing: the game reads the file again (`likely`).

**Bit 0x80.** `confirmed`: of 28 moves used by the player, the target's shadow is gone in the four that have it (63, 69, 224 and
464) and stays in the others. It goes and comes back with the HP boxes (224, 464). A back sprite has none to see.

Reader: `formats::move::readMove` (`src/formats/move.h`).

## Type table

Rows of three bytes: attacking type, defending type, factor in tenths.

| Fact | Confidence | Evidence |
|---|---|---|
| In the battle overlay (overlay 16), at 0x0226ECD4; the overlay's code holds that address | `confirmed` | static, the checker |
| Overlay 16 is loaded at 0x0223B140 | `confirmed`; `check_battle_data.py` | static |
| One row FE FE splits the table, and it ends with FF FF | `confirmed` | static, the checker |
| 110 rows: 108, then the row FE FE 00, then 2 more, then the end row FF FF 00 | `confirmed`; `check_battle_data.py` tests the 110, the 108 and the 00 bytes | static |
| Types are below 18 and factors are 0, 5 or 20 | `confirmed` | static, the checker |
| No pair appears twice | `confirmed` | static, the checker |
| A pair that is not in the table is neutral | `guess` | |
| The rows after the FE row are the ones some effects skip | `guess` | |

Reader: `formats::move::readTypeTable`.

## Harness questions

1. That member *n* is move *n*, and that pl_waza_tbl is the file the game reads.
2. Every field's effect: class, accuracy 0, the target bits, the flag bits, priority order.
3. The type table: a missing pair is neutral; which effects skip the rows after the FE row; how two defending types
   combine.
4. Contest fields are read only by contests (out of scope for battles).
