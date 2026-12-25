# The Pokédex

What the Pokédex reads and keeps: its lists in the ROM, the regional order, what the screen lists, the save's seen and
caught records, the national dex and the area data. This page does not name the ROM revision or the CPU mode; each
run's start state is in its tool's docstring.

Drawing is the screen's ([field-menus.md](../design/field-menus.md) and later documents).

## The files

`confirmed` by `tools/re/check_dex.py` on the ROM (every claim below holds for every entry), unless marked.

### The regional order

| Fact | Value |
|---|---|
| File | `poketool/shinzukan.narc`, one member of 211 u16 |
| Entry *n* (1-210) | The species with regional number *n* |
| Entry 0 | Not a number's |
| Against `poketool/pl_pokezukan.narc` (species to regional number, [species.md](species.md)) | Matches both ways |
| `poketool/pokezukan.narc` | The same kind of map with 151 numbers; 59 species differ (`guess`: the older games' regional dex, unused here) |

### The lists

`application/zukanlist/zkn_data/zukan_data.narc`, 58 members. Members 0-10 are by species 0-493:

| Member | Size | Holds |
|---|---|---|
| 0 | u32 a species | Height, in decimetres (`likely`: 7 for Bulbasaur) |
| 1 | u32 a species | Weight, in hectograms (`likely`: 69 for Bulbasaur) |
| 2 | u8 a species | The shape, 0-13 |
| 3-10 | u16 a species | The size page's height check (pokedex-screen.md, The size page), below |

Members 3-10, the size page's height check. A scale is drawn at 256 / value; an offset is a y offset in pixels.

| Value | Member for a boy | Member for a girl |
|---|---|---|
| The Pokémon's scale | 6 | 4 |
| The trainer's scale | 5 | 3 |
| The Pokémon's y offset | 10 | 8 |
| The trainer's y offset | 9 | 7 |

- Boy: `confirmed`. The page's four arrays in RAM equal members 6, 10, 5 and 9 for every species but 487, and changing
  them moves and scales the pictures.
- Girl: the explainer's reading, `likely`.
- Turtwig's members 3-10: 272, 503, 256, 503, 8, 28, 9, 28.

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

### Giratina's file

`zukan_data_gira.narc` is the same as `zukan_data` but for species 487 (Giratina): its height, weight and shape
differ, and the lists that sort or group by them place it accordingly. Values read from the ROM:

| Species 487 | `zukan_data` | `zukan_data_gira` |
|---|---|---|
| Height | 69 dm | 45 dm |
| Weight | 6,500 hg | 7,500 hg |
| Shape | 3 | 10 |
| Form (`likely`, the explainer's reading of which form picks which file) | Origin Forme | Altered Forme |

### In the engine

`formats::dex::readLists` reads either archive's 58 members and `formats::dex::readRegionalOrder` shinzukan.narc's
member. They refuse a wrong member count or size, a species outside 1-493 or twice in one list, and a shape past 13
(`tests/dex_test.cpp`, synthetic data and the ROM's).

## The text

Message banks of `msgdata/pl_msg.narc`, 494 messages each, message *n* species *n*. `likely`: read by decoding the
letters alone (digits, capitals and small letters at the codes [text.md](text.md) gives) for species 1 and 25.

### What the entry page reads

`confirmed` by `tools/harness/dex_entry.py`, which logs the banks the page fills its lines from (the explainer named
the routines).

For Turtwig, message 387 of:

| Line | Bank |
|---|---|
| The category | 711 |
| The height | 710 |
| The weight | 708 |
| The entry | 706 |

With the language code that picks the entry changed:

| Language code | Entry bank |
|---|---|
| 1 | 705 |
| 3 | 701 |
| 5 | 702 |
| 4 | 703 |
| 7 | 704 |

| Giratina | Height bank | Weight bank |
|---|---|---|
| Seen, and its first form was 1 (its form byte's bit 0) | 709 | 707 |
| Otherwise, unseen included | 710 | 708 |

Banks 698-700 are not read.

### The banks

| Banks | Hold |
|---|---|
| 706 | Entries in English, the game's own (language code 2) |
| 698, 699, 700 | Entries in English, not read by the page; 698 equals 700; 700 and 699 differ from 706 for many species |
| 701-704 | Entries for language codes 3, 5, 4 and 7 (`likely`: French, German, Italian, Spanish) |
| 705 | Entries for language code 1 (`likely`: Japanese; no letters decode) |
| 707, 708 | Weight, in pounds, as text; the two differ only for Giratina (`likely`: 707 its Origin Forme, 708 its Altered) |
| 709, 710 | Height, in feet and inches, as text; the same split |
| 711, 718 | Category, English (the two are equal) |
| 719-722 | Category, French, German, Italian, Spanish |
| 723 | Category, Japanese |
| 712-716 | The number and the name, English, French, German, English, English |
| 717 | The number and the name, Japanese |

Message 0 of each bank is a placeholder.

| Claim | Confidence |
|---|---|
| The units are not converted: the screen shows the stored text, and the metric numbers of members 0 and 1 serve the sorts and the size picture only | `likely`, the explainer's reading of the loaders |
| The list file follows Giratina's form as the height and weight banks do (`zukan_data_gira` with 708 and 710) | `likely`, the explainer's reading, not run |

In the engine: `sim::dex::entryText` gives the four banks (`tests/dex_test.cpp`).

## The list

What the screen lists and in what order. `confirmed` by `tools/harness/dex_list.py`: the output matches this rule over
the ROM's lists in 22 cases.

- The run: from a Route 201 state, the start menu opens the Pokédex while the builder runs. Each case sets bits in the
  save's section (The save) or the builder's arguments as it starts (overlay 21 0x021D3464, the explainer's).
- The explainer named the builder, its arguments and its output.

Steps:

1. **The base.** The regional order, or the national order when the save's national flag is set (the flag gives the
   builder mode 1), kept to the seen species. A caught bit without its seen bit counts for nothing anywhere.
2. **The sort.** Each sort but number walks its member and keeps the listed species in that order:

   | Sort | Order | Keeps |
   |---|---|---|
   | Number | The base as it is | |
   | Name | Member 13 | Every seen species |
   | Weight | Member 14 (heaviest first) or 15 (lightest first) | Caught species only |
   | Height | Member 16 (tallest first) or 17 (shortest first) | Caught species only |

3. **The filters**, in this order. Each keeps the listed species that its list holds, in the order they already have:
   a name group after the number sort stays in number order. 0 keeps all.

   | Order | Filter | Members | Keeps |
   |---|---|---|---|
   | 1 | The name group | 18-26 | Every seen species |
   | 2 | The first type | 27-43, 1 the first | Caught species only |
   | 3 | The second type | 27-43, 1 the first | Caught species only |
   | 4 | The shape | 44-57 | Every seen species |

4. **The rows.**

   | Case | Rows |
   |---|---|
   | Every criterion 0 and the screen's search flag clear | One for each number of the base from the first to the last seen species; a number not seen is a gap (0x1EE) |
   | Otherwise | One for each listed species |

5. **The counts** the screen shows over the list: the species listed, and those of them caught. When nothing is left,
   the builder returns 0 and the list is empty.

What sets the search flag, and which choices the search page offers, are the screen's (not run).

In the engine: `sim::dex::list` (`src/sim/dex.h`), tested in `tests/dex_test.cpp` on synthetic lists and on the ROM's
with the harness's cases.

## The save

Save section 7, 0x324 bytes, at block 0 + 0x1328 (RAM 0x0227F4D8 in the usual states). Offsets in the section.

| Offset | Size | Holds | Evidence |
|---|---|---|---|
| 0 | 4 | 0xBEEFCAFE | `likely`, [saves.md](saves.md) |
| 4 | 0x40 | Caught bits, species *n* at bit (*n* - 1) mod 8 of byte (*n* - 1) / 8; caught means this bit and the seen bit | `confirmed` (saves.md; and The list: a caught bit alone lists nothing) |
| 0x44 | 0x40 | Seen bits, the same way | `confirmed`, The list |
| 0x84, 0xC4 | 0x40 each | Gender of the first seen, and of another, a bit per species: 0 male, 1 female; genderless 0 | `confirmed`, The writes |
| 0x104 | 4 | The first Spinda's personality | `confirmed`, The writes |
| 0x108, 0x109, 0x320, 0x321 | 1 each | Shellos, Gastrodon, Shaymin, Giratina: bit 0 the first form seen, bit 1 another; 0xFF in a new save | `confirmed` for Shellos's first form, The writes; the others `likely` |
| 0x10A, 0x10B | 1 each | Burmy, Wormadam: three forms of 2 bits in the order seen, 3 none | `confirmed` for Burmy's first form; `likely` |
| 0x10C | 28 | Unown's letters in the order seen, 0xFF none | `confirmed` for one letter kept once; `likely` |
| 0x128 + *n* | 1 | Species *n*'s languages caught: bits for the language codes 1 (Japanese), 2 (English), 3 (French), 5 (German), 4 (Italian), 7 (Spanish); other codes none | `confirmed` for English, The writes; the others `likely` |
| 0x318 | 1 | The gender page given: script command 556 sets it to 1; play loads and saves it | `confirmed`: script_dex_genders.py ([script-commands/500-599.md](script-commands/500-599.md), Command 556) |
| 0x319 | 1 | The other languages' entries given: script command 555 sets it to 1; play loads and saves it | `confirmed`: script_dex_genders.py ([script-commands/500-599.md](script-commands/500-599.md), Command 555) |
| 0x31A | 1 | The player has the Pokédex: 344 sets it, 343 reads it | `confirmed`: dex_records.py; and clear, the start menu's first row opens no Pokédex (dex_list.py) |
| 0x31B | 1 | The national Pokédex: 557 with mode 1 sets it, with mode 2 reads it | `confirmed`: dex_records.py, and The list |
| 0x31C | 4 | Rotom's forms seen: six of 3 bits, 7 none | `confirmed` for its first form; `likely` |
| 0x322 | 2 | Not known; 0 in the states | |
| Top byte of the words at 0x40 and 0x80 | 1 each | Deoxys's forms seen: four of 4 bits (0x43 low and high, then 0x83), 0xF none | `likely`; 0xFF in the states |

### The writes

A sighting:

1. On the species' first sighting, its gender goes into both gender bits, and Spinda's personality is kept. On a later
   one, a gender other than the first bit's goes into the second.
2. Its form (Unown's letter) is recorded, by kind:

   | Kind | Write |
   |---|---|
   | Shellos's | The first form into both bits; another into bit 1 |
   | Burmy's, Rotom's and Deoxys's | A form not yet held into the first empty slot |
   | Unown's | A letter not yet held is added |

3. The seen bit.

A catch does the same, then sets its language's bit, the caught bit and the seen bit.

The gender follows the species' ratio ([species.md](species.md)); Shinx, 127, both ways:

| Ratio | Gender |
|---|---|
| 255 | None |
| 254 | Female |
| 0 | Male |
| Else | Female when the personality's low byte is below the ratio |

`confirmed` by `tools/harness/dex_records.py`: Pokémon given by command 150 (which records a catch,
[saves.md](saves.md)) with the field generator pinned, so their personalities are known. In each case the section
afterwards equals what this rule predicts, and nothing else in it changes. All are English.

| Case | Shows |
|---|---|
| Shinx twice, male then female | First bit 0, second 1 |
| Shinx twice, female then male | 1 and 0 |
| Unown three times, with personalities that differ in every byte's low two bits | Letter 0 kept once: a given Pokémon's form is 0, so the letter is the form, not drawn from the personality |
| Spinda twice | The first's personality kept |
| Magnemite | Genderless: both bits 0 |
| Burmy, Shellos and Rotom | Form 0 each |

A second form, the other languages and Deoxys are the explainer's reading (`likely`).

The battle marks a sighting in its own copy, which goes back to the save at its end ([saves.md](saves.md)).

In the engine: `formats::dex::readRecord` and `writeRecord` read and write the section, refusing another size or a
missing mark; `sim::dex::see` and `recordCatch` make the writes (`tests/dex_test.cpp`). Play loads and saves the bits,
the given and national bytes and the profile's mark; the rest of the record not yet (O78).

## Unlocks and counts

`confirmed` by dex_records.py ([script-commands/300-399.md](script-commands/300-399.md), Commands 343 and 344;
[script-commands/500-599.md](script-commands/500-599.md), Command 557):

| Script command | Does |
|---|---|
| 344 | Gives the Pokédex |
| 557 with mode 1 | Gives the national one, and also sets bit 1 of section 1's byte 0x1D (block 0 + 0x85) |
| 343 | Reads the Pokédex |
| 557 with mode 2 | Reads the national one |

That Sandgem's script file 1064 uses them is the explainer's reading.

`likely`, the explainer's reading, not run:

| Fact | Rule |
|---|---|
| The count of seen and caught species shown outside the list | Over 1-493 with the national flag, else over the species with a regional number |
| Complete: the regional Pokédex | All 210 seen |
| Complete: the national Pokédex | 482 caught, not counting 151, 249-251, 385, 386 and 489-493 |

## The area data

`application/zukanlist/zkn_data/zukan_enc_platinum.narc`, and its Diamond and Pearl twins. `confirmed` by
`tools/re/check_dex.py` for all three:

| Part | Shape |
|---|---|
| Members | 4 members, then 10 groups of 495 (species 0-494) |
| Each of those lists | Area numbers as u32, rising, each 1-50, ending in 0 |
| Member 2 | 51 records of 0x24 bytes, one for each area number with 0 |

### What the area page loads

`confirmed` by `tools/harness/dex_area.py`, from Turtwig's entry page (the explainer named the loader). The page loads
four lists of the Platinum file, each the member

    member = 4 + 495 × group + species

| National flag | Groups |
|---|---|
| Clear | 1, 6, 3 and 8 |
| Set | 1, 6, 4 and 9 |

With the species changed to Starly as each load starts, each record holds that member's words.

| Claim | Confidence |
|---|---|
| The first two groups are *time* and 5 + *time*, the time 0 morning, 1 day, 2 night (the run's page used 1) | `likely`, the explainer's reading |
| Groups 0-4 and 5-9 are two kinds of places | `likely`, the explainer's reading |
| The two kinds are caves and routes | `guess` |
| The Diamond and Pearl files are never read | `likely`, the explainer's reading |
| Member 2's records are each area's place on the map | `guess` |
| Members 0, 1, 3 and 4 are not read | `guess` |

In the engine: `formats::dex::readAreas` reads the 4,954 members, refusing a list that breaks the shape above, and
`sim::dex::areaGroups` gives the four groups (`tests/dex_test.cpp`).

## Not yet read

- What sets the area page's time, and members 0-4 of `zukan_enc_platinum.narc`.
- A second form, the other languages and Deoxys's records, and the counts, by a harness run.
- What the search page offers.
