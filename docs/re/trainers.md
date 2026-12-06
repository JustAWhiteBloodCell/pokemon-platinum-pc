# Trainers and parties

ROM as in [rom.md](rom.md). The trainer records and their parties.

**Evidence.** `tools/re/check_battle_data.py ROM.nds` (static, 2026-12-06) passes every claim marked `confirmed`
here, on every record. `confirmed` covers the files, the layout and the ranges; what a field does is a `guess` unless
marked. No data is written here: ids, offsets and counts only. Trainers are referred to by number.

## Files

Entries 57 and 58 of the game's table of archive paths (ARM9 0x02100498) are `poketool/trainer/trdata.narc` (FAT
id 439) and `poketool/trainer/trpoke.narc` (440) (`confirmed`, static). Both have 928 members, and trainer *n*'s party
is member *n* of the second: every party's size matches its trainer's format and count (`confirmed`).

## Trainer record

20 bytes.

| Offset | Size | Field (guess unless said) | Ranges (`confirmed`) |
|---|---|---|---|
| 0x00 | 1 | Party format: bit 0 the party has moves, bit 1 it has items | 0-3 |
| 0x01 | 1 | Trainer class | |
| 0x02 | 1 | Unused | zero |
| 0x03 | 1 | Number of Pokémon | 0-6 |
| 0x04 | 4 × 2 | Items the trainer may use | |
| 0x0C | 4 | AI flags | |
| 0x10 | 1 | Battle kind: 0 single, 2 double | 0 or 2 |
| 0x11 | 3 | Unused | zero |

Formats: 672 trainers use 0, 198 use 1, 4 use 2 and 54 use 3. Trainer 0 has no Pokémon.

## Party

One entry per Pokémon, then zero bytes to a multiple of 4; a trainer with no Pokémon has one zero entry (`confirmed`).
An entry is 8 bytes, 10 with items, 16 with moves, 18 with both:

| Offset | Size | Field (guess unless said) | Ranges (`confirmed`) |
|---|---|---|---|
| 0x00 | 1 | Difficulty (sets the individual values) | |
| 0x01 | 1 | Gender and ability choice | |
| 0x02 | 2 | Level | 1-100 |
| 0x04 | 2 | Species in bits 0-9, form in bits 10-15 | species 1-493, form below 8 |
| 0x06 | 2 | Held item (with items only) | |
| then | 4 × 2 | Moves (with moves only) | move numbers, below 471 |
| last | 2 | Ball capsule | |

Readers: `formats::trainer::readTrainer`, `readParty` (`src/formats/trainer.h`).

## Harness questions

1. How difficulty and byte 1 set a Pokémon's individual values, nature, gender and ability.
2. The moves of a Pokémon without a move list (from its learnset by level: `guess`).
3. The trainer items: when the AI uses them. The AI flags: which AI scripts run (`battle/tr_ai/tr_ai_seq.narc`, not
   covered yet).
4. Battle kind 2 and how a double battle picks its two trainers.
