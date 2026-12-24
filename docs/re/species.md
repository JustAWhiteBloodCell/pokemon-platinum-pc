# Species data

ROM as in [rom.md](rom.md). The per-species records that encounter tables ([encounter-tables.md](encounter-tables.md))
point at, the experience tables they pick, and the evolution and learnset records beside them.

**Evidence.** `tools/re/check_species.py ROM.nds` (static, 2026-12-06) passes every claim marked `confirmed` here on
every record. As in encounter-tables.md, `confirmed` covers layout and ranges; what a field means in the game is a
`guess` (public community descriptions and the ranges seen) unless marked, until the harness shows it. No data is
written here: ids, offsets and counts only.

## Ids

A species id is 1-493. All four archives below are indexed by it. Members 494-507 come after the last species: 494
and 495 are the only species records with byte 0x16 zero, and 496-507 are full records (`confirmed`); that they are
an egg's placeholders and alternate forms of some species is a `guess`. Member 0 of the species archive is all zero
(`confirmed`). Encounter records name ids 1-493 only (`confirmed` in check_encounters.py).

## Species record

`poketool/personal/pl_personal.narc` (FAT id 421): 508 members of 44 bytes. Little-endian.

| Offset | Size | Field (guess unless said) | Ranges (`confirmed`) |
|---|---|---|---|
| 0x00 | 6 × 1 | Base stats: HP, attack, defence, speed, special attack, special defence | 0-255 |
| 0x06 | 2 × 1 | Two type ids (the same twice for one type) | below 18 |
| 0x08 | 1 | Catch rate: `confirmed` ([battle.md](battle.md), Catching: the shake threshold follows it for four species) | |
| 0x09 | 1 | Experience yield | |
| 0x0A | 2 | Effort yield: six 2-bit fields in the low 12 bits, in stat order | below 0x1000 |
| 0x0C | 2 × 2 | Items it may hold when met wild | item ids (below the 446 item records) |
| 0x10 | 1 | Gender ratio: 0 always male, 254 always female, 255 genderless, else a threshold | one of 0, 31, 63, 127, 191, 254, 255 |
| 0x11 | 1 | Egg cycles | |
| 0x12 | 1 | Base friendship | |
| 0x13 | 1 | Growth rate: which experience table | 0-5 (`confirmed` as an index into the 8 tables) |
| 0x14 | 2 × 1 | Egg groups | 0-15 |
| 0x16 | 2 × 1 | Abilities (second 0 if one) | first is non-zero except in 494-495 |
| 0x18 | 1 | Flee rate in the safari area | |
| 0x19 | 1 | Colour (low bits) and a flag (bit 7) | |
| 0x1A | 2 | Zero | `confirmed` |
| 0x1C | 13 | Bit set of 100 machine moves (92 + 8); byte 0x28 uses its low 4 bits | `confirmed` as layout |
| 0x29 | 3 | Zero | `confirmed` |

## Regional Pokédex

`poketool/pl_pokezukan.narc`: one member of 494 words, species 0-493 in order, each the species' number in the
regional Pokédex or 0 for none. Species 0 has none, and the numbers run 1 to 210, each once (`confirmed` by
`tools/re/check_species.py`). That they are the regional numbers is `confirmed` by
`tools/harness/script_party_dex.py`: command 286 counts a seen species only where its word is not 0, 210 with every
seen bit set (script-commands/400-499.md, Commands 408 and 286).

## Experience tables

`poketool/personal/pl_growtbl.narc` (FAT id 420): 8 members of 101 words: the total experience to reach levels 0-100.
Levels 0 and 1 are zero; the rest rise strictly (`confirmed`). Records use tables 0-5; 6 and 7 equal table 0
(seen, not a checker claim). `growtbl.narc` (418) is byte-identical.

## Evolutions

`poketool/personal/evo.narc` (FAT id 417): 508 members of 44 bytes: seven entries of 6 bytes (method, parameter,
target species), then two zero bytes. Method 0 if and only if target 0; used entries come first; methods 0-26;
targets are species ids (`confirmed`). What each method and its parameter mean, and when a species
evolves: [evolution.md](evolution.md).

## Learnsets

`poketool/personal/wotbl.narc` (FAT id 423): 508 members: 2-byte entries, level in the high 7 bits (1-100) and move id
in the low 9 bits (below the 471 move records), ended by 0xFFFF, then zero bytes up to a multiple of 4 (`confirmed`).
Levels rise within a learnset in every record but 354, which has one pair out of order (`confirmed`, as stored); the
game's order of learning in that record is not known.

## In the engine

`src/formats/species.*` reads species records, experience tables, evolutions, learnsets (in stored order) and the
regional numbers, refusing anything the checker refuses. `tests/species_test.cpp` builds records in the test, and with `PT_ROM`
set reads every member from the ROM.
