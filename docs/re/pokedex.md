# The Pokédex

What the Pokédex reads and keeps: its lists in the ROM, the regional order, and (to come) the save's seen and caught
records, the national dex and the area data. Drawing is the screen's ([field-menus.md](../design/field-menus.md) and
later documents).

## The files

`confirmed` by `tools/re/check_dex.py` on the ROM (every claim below holds for every entry), unless marked.

**The regional order** (`poketool/shinzukan.narc`, one member of 211 u16): entry *n* (1-210) is the species with
regional number *n*; entry 0 is not a number's. It matches `poketool/pl_pokezukan.narc` (species to regional number,
[species.md](species.md)) both ways. `poketool/pokezukan.narc` is the same kind of map with 151 numbers, 59 species
differing (`guess`: the older games' regional dex, unused here).

**The lists** (`application/zukanlist/zkn_data/zukan_data.narc`, 58 members). By species 0-493:

| Member | Size | Holds |
|---|---|---|
| 0 | u32 a species | Height, in decimetres (`likely`: 7 for Bulbasaur) |
| 1 | u32 a species | Weight, in hectograms (`likely`: 69 for Bulbasaur) |
| 2 | u8 a species | The shape, 0-13 |
| 3-10 | u16 a species | `guess`: the comparison picture's scales and offsets (the drawing's) |

Then lists of species, u16 each, every species 1-493 at most once in a list:

| Member | List |
|---|---|
| 11 | The national order, 1-493 |
| 12 | The regional order: the 210 species of shinzukan.narc, in its order |
| 13 | All 493 in name order (`likely`: alphabetical in English) |
| 14, 15 | All 493 by weight, heaviest first, then lightest first; equal weights in species order |
| 16, 17 | All 493 by height, tallest first, then shortest first; equal heights in species order |
| 18-26 | Member 13 cut in nine runs, in its order (`likely`: the name groups by first letter) |
| 27-43 | For each type 0-17 but 9 (no species has type 9), the species with that type in either slot, in species order |
| 44-57 | For each shape 0-13, the species with that shape, in species order |

`zukan_data_gira.narc` is the same but for species 487 (Giratina): its height, weight and shape differ, and the lists
that sort or group by them place it accordingly (`likely`: its Origin Forme's).

In the engine: `formats::dex::readLists` reads either archive's 58 members and `formats::dex::readRegionalOrder`
shinzukan.narc's member, refusing a wrong member count or size, a species outside 1-493 or twice in one list, and a
shape past 13 (`tests/dex_test.cpp`, synthetic data and the ROM's).

## Not yet read

- `zukan_enc_platinum.narc` (4,954 members; also a Diamond and a Pearl one): the area data.
- The entry text, category, and height and weight text: message banks 698-723 hold 494 messages each, in several
  languages (`guess`, by count).
- The save's seen and caught records beyond the bits ([saves.md](saves.md)), the national dex unlock, and what the
  screen lists.
