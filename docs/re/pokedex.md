# The Pokédex

What the Pokédex reads and keeps: its lists in the ROM, the regional order, what the screen lists, the save's seen and
caught records, the national dex and the area data. Drawing is the screen's ([field-menus.md](../design/field-menus.md) and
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
that sort or group by them place it accordingly. `zukan_data` holds 69 dm, 6,500 hg and shape 3 for it, `zukan_data_gira`
45 dm, 7,500 hg and shape 10 (read from the ROM; `likely`: the Origin and the Altered Forme, the explainer's reading of
which form picks which file).

In the engine: `formats::dex::readLists` reads either archive's 58 members and `formats::dex::readRegionalOrder`
shinzukan.narc's member, refusing a wrong member count or size, a species outside 1-493 or twice in one list, and a
shape past 13 (`tests/dex_test.cpp`, synthetic data and the ROM's).

## The text

Message banks of `msgdata/pl_msg.narc`, 494 messages each, message *n* species *n*. `likely`: read by decoding the
letters alone (digits, capitals and small letters at the codes [text.md](text.md) gives) for species 1 and 25; which
bank the screen shows is not run.

| Banks | Hold |
|---|---|
| 698, 699, 700, 706 | Entries in English; 706's differ from 700's for many species, Sinnoh's included (`guess`: 700 is this game's, 706 the older games' for the language page, 698 and 699 unused) |
| 701-704 | Entries in French, German, Italian and Spanish |
| 705 | Entries in Japanese (no letters decode) |
| 707, 708 | Weight, in pounds, as text; the two differ only for Giratina (707 its Origin Forme, 708 its Altered Forme) |
| 709, 710 | Height, in feet and inches, as text; the same split |
| 711, 718 | Category, English (the two are equal) |
| 719-722 | Category, French, German, Italian, Spanish |
| 723 | Category, Japanese |
| 712-716 | The number and the name, English, French, German, English, English |
| 717 | The number and the name, Japanese |

Message 0 of each bank is a placeholder. The units are not converted: the screen shows the stored text, and the metric
numbers of members 0 and 1 serve the sorts and the size picture only (`likely`, the explainer's reading of the
loaders). Which file and which weight and height banks are read follows Giratina's first-seen form: form 0 (Altered)
reads `zukan_data_gira` with 708 and 710, any other form `zukan_data` with 707 and 709 (`likely`, the same source; not
run).

## The list

What the screen lists and in what order. `confirmed` by `tools/harness/dex_list.py`: from a Route 201 state the
start menu opens the Pokédex while the builder runs; each case sets bits in the save's section (The save) or the
builder's arguments as it starts (overlay 21 0x021D3464, the explainer's), and the output matches this rule over the
ROM's lists in 22 cases. The explainer named the builder, its arguments and its output.

1. **The base.** The regional order, or the national order when the save's national flag is set (the flag gives the
   builder mode 1), kept to the seen species. A caught bit without its seen bit counts for nothing anywhere.
2. **The sort**: by number (the base as it is), or by walking member 13 (name), 14 or 15 (heaviest or lightest
   first), 16 or 17 (tallest or shortest first) and keeping the listed species in that order. The weight and height
   sorts keep caught species only, the name sort every seen one.
3. **The filters**, in order: the name group (members 18-26), the first type, the second type (members 27-43, 1 the
   first), the shape (members 44-57). Each keeps the listed species that its list holds, in the order they already
   have: a name group after the number sort stays in number order. The type filters keep caught species only, the
   name groups and the shape every seen one. 0 keeps all.
4. **The rows.** With every criterion 0 and the screen's search flag clear, one row for each number of the base from
   the first to the last seen species, a number not seen a gap (0x1EE). Otherwise one row for each listed species.
5. **The counts** the screen shows over the list: the species listed, and those of them caught. When nothing is
   left, the builder returns 0 and the list is empty.

What sets the search flag, and which choices the search page offers, are the screen's (not run).

In the engine: `sim::dex::list` (`src/sim/dex.h`), tested in `tests/dex_test.cpp` on synthetic lists and on the
ROM's with the harness's cases.

## The save

Save section 7, 0x324 bytes, at block 0 + 0x1328 (RAM 0x0227F4D8 in the usual states). Offsets in the section.

| Offset | Size | Holds | Evidence |
|---|---|---|---|
| 0 | 4 | 0xBEEFCAFE | `likely`, [saves.md](saves.md) |
| 4 | 0x40 | Caught bits, species *n* at bit (*n* - 1) mod 8 of byte (*n* - 1) / 8; caught means this bit and the seen bit | `confirmed` (saves.md; and The list: a caught bit alone lists nothing) |
| 0x44 | 0x40 | Seen bits, the same way | `confirmed`, The list |
| 0x84, 0xC4 | 0x40 each | Gender of the first and of another seen, a bit per species: 0 male, 1 female; genderless 0 | `likely` |
| 0x104 | 4 | The first Spinda's personality | `likely` |
| 0x108, 0x109, 0x320, 0x321 | 1 each | Shellos, Gastrodon, Shaymin, Giratina: bit 0 the first form seen, bit 1 another; 0xFF none | `likely`; 0xFF in the states before any is seen |
| 0x10A, 0x10B | 1 each | Burmy, Wormadam: three forms of 2 bits in the order seen, 3 none | `likely`; 0xFF before |
| 0x10C | 28 | Unown's letters in the order seen, 0xFF none | `likely`; 0xFF before |
| 0x128 + *n* | 1 | Species *n*'s languages caught: bits for Japanese, English, French, German, Italian, Spanish | `likely`; the starter's byte is 2 (English) in the states |
| 0x318 | 1 | The gender page given (script command 556) | `likely` |
| 0x319 | 1 | The other languages' entries given (command 555) | `likely` |
| 0x31A | 1 | The player has the Pokédex (command 344 sets it) | `confirmed`: clear, the start menu's first row opens no Pokédex (dex_list.py) |
| 0x31B | 1 | The national Pokédex (command 557, mode 1) | `confirmed` as The list's national flag |
| 0x31C | 4 | Rotom's forms seen: six of 3 bits, 7 none | `likely`; 0xFF before |
| 0x40, 0x80 | top 8 bits of each word | Deoxys's forms seen: four of 4 bits, 0xF none | `likely` |

The explainer read the layout and the routines that write it (`likely`): on a species' first sight its gender goes
into both gender bits, Spinda's personality is kept, and its form is recorded; a later sight of the other gender sets
the second bit; a catch also sets the language bit. A battle writes its own copy, which goes back to the save at its
end ([saves.md](saves.md)).

## Unlocks and counts

`likely`, the explainer's reading, not run:
- Script command 344 gives the Pokédex (Sandgem's script file 1064); command 557 with mode 1 gives the national one,
  setting +0x31B and bit 1 of save section 1's byte 0x1D; mode 2 reads +0x31B.
- The count of seen and caught species shown outside the list: over 1-493 with the national flag, else over the
  species with a regional number.
- Complete: the regional Pokédex with all 210 seen; the national one with 482 caught, not counting 151, 249-251, 385,
  386 and 489-493.

## The area data

`application/zukanlist/zkn_data/zukan_enc_platinum.narc`, and its Diamond and Pearl twins. `confirmed` by
`tools/re/check_dex.py` for all three: 4 members, then 10 groups of 495 (species 0-494); each of those lists area
numbers as u32, rising, each 1-50, ending in 0; member 2 is 51 records of 0x24 bytes, one for each area number with 0.

`likely`, the explainer's reading, not run: the screen reads only the Platinum file, member 4 + 495 × *group* +
*species*. Groups 0-2 and 5-7 are by the time of day (morning, day, night); groups 3 and 8 are added before the
national flag, 4 and 9 after. `guess`: member 2's records are each area's place on the map; members 0, 1, 3 and 4 are
not read.

## Not yet read

- The area data's groups by a harness run, and members 0-4 of `zukan_enc_platinum.narc`.
- The save's gender, form and language records, and the unlocks and counts, by a harness run.
- Which text bank the screen shows, and what the search page offers.
