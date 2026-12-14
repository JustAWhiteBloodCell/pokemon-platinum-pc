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

## Building a trainer's Pokémon

`confirmed` by `tools/harness/battle_trainer.py`: it starts a battle with command 229 against the first single-battle
trainer of each of the 95 classes that have one, and the first of each difficulty and party format (102 trainers), and
reads the enemy's battler; `tests/battle_party_test.cpp` (`PT_BATTLE_TRAINER`) builds each trainer's first Pokémon again from
the ROM and compares species, level, stats, HP, moves, PP, IVs and personality, and in newer records the types and
ability: **102 of 102 the same**. For each Pokémon of the party:

- A generator of the game's formula is seeded with difficulty + level + species + the trainer's number, and drawn as
  many times as the trainer's class number; the last draw is bits 8-23 of the personality value.
- Bits 0-7 are 0x78 when the class's byte in the table at 0x020F0714 (ARM9 offset 0xF0714, `kClassGendersOffset`; one byte a class) is 1, else 0x88. The
  table matches all 95 classes seen (0 for 0x88, 1 for 0x78); setting the byte to 1 for class 4 turned trainer 5's
  0x88 into 0x78, setting it to 0 for class 3 turned trainer 3's 0x78 into 0x88, and 2 (the value of some classes seen
  only in double battles) gave 0x88 (`confirmed`, one run each). Where to look came from community knowledge.
- The OT id: two more draws, the first its low half, repeated while its halves XOR the personality's halves is
  below 8 (not shiny). Only the draws matter to play.
- The IV is difficulty × 31 / 255, kept to a byte. Below 32, all six IVs take it. Else they are drawn after the OT
  id, 15 bits a draw, as a wild Pokémon's.
- Stats as a wild Pokémon's ([battle.md](battle.md), The wild Pokémon), the nature being the personality mod 25; full HP.
- Moves: the party's own list, or else the last four distinct moves learnt by the level, as a wild Pokémon's.

A held item does not change the build. Double battles are not tried.

### Difficulty

The entry's first word is one u16, the difficulty; it seeds the generator in full. Only one entry in the ROM is past
255: Volkner's (trainer 320) Electivire at level 50, 2500, whose IV is 47 and so drawn
(`~/pt-explainer/out/trainer-byte1-volkner.txt`). `confirmed` by `battle_trainer.py record --party`, which reads
every member's party entry from RAM: trainers 320 and 5, 5 of 5 members the same in species, level, IVs and
personality, Electivire's IVs among them; without the OT draws, 4 of 5.

### Forms

A party entry's species word holds the form in bits 10-15 and the species in bits 0-9; ten entries in six parties
set one (Burmy, Wormadam, Shellos, Gastrodon). The species without the form seeds the personality, and the
Pokémon is built as form 0: stats, ability and types are form 0's, and the form is kept only for its picture. So
trainer 491's Wormadam in form 1 battles as Bug/Grass, with Plant Wormadam's stats. `confirmed`:
`battle_trainer.py record --trainers 203 491 107 771 772`, the five trainers whose first Pokémon has a form,
reading types and ability as well: 5 of 5 the same in `battle_party_test`. The explainer read the battle's load
taking types through the form's own record; the run shows form 0's types (Bug/Grass, not Bug/Ground), so that
reading is wrong for trainers. Wormadam in form 2 (trainer 491's second) is not read, `likely` the same.

## Harness questions

1. How the trainer's items are used in a double or multi battle (single battles: [battle.md](battle.md), The
   trainer's items).
2. The AI flags: which AI scripts run (`battle/tr_ai/tr_ai_seq.narc`, not covered yet).
3. Battle kind 2 and how a double battle picks its two trainers.
