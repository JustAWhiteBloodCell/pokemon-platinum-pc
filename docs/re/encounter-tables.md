# Encounter tables

The wild encounter tables, one record per area, and how a zone (one map of the game) names its record. ROM as in
[rom.md](rom.md). Species ids point at [species.md](species.md). No table contents are written here: ids, offsets and
counts only.

**Evidence.** `tools/re/check_encounters.py ROM.nds` (static, 2026-12-06) checks the records of the three encounter
archives and the zone header table, on every record and every zone: the `confirmed` claims on their layout, ranges and
fields zero together, and that no record serves two zones. Every other `confirmed` row names its own run or test.

| Kind of claim | Confidence |
|---|---|
| Layout: where each field is, its range, which fields are zero together | `confirmed` |
| What a field does in the game (which slot a day species replaces, what the rates mean); not observed in a running game, often from public community descriptions | `guess` unless marked, until a harness run shows it |

The harness runs that would confirm each guess: [To confirm the guesses](#to-confirm-the-guesses).

## Where

`fielddata/encountdata/pl_enc_data.narc` (FAT id 330): an archive ([archives.md](archives.md)) of 183 records, member
*n* being encounter record *n*.

| Archive | Fact | Confidence |
|---|---|---|
| `pl_enc_data.narc` | 183 records, not compressed | |
| `d_enc_data.narc`, `p_enc_data.narc` (beside it) | Same count, pass the same checks, not compressed | |
| `d_enc_data.narc`, `p_enc_data.narc` | Belong to the two earlier games; go unread here | `guess` |

## Record

424 bytes, little-endian. `confirmed` for layout and ranges; meanings `guess` unless said.

| Offset | Size | Field | Ranges seen |
|---|---|---|---|
| 0x00 | 4 | Grass encounter rate | 0, 5, 10, 15, 30 or 35; 0 in 12 records, which have no grass |
| 0x04 | 12 × 8 | Grass slots 0-11: level (4 bytes), species id (4 bytes) | level 1-100, species 1-493 |
| 0x64 | 2 × 4 | Swarm: species ids replacing two grass slots | species |
| 0x6C | 2 × 4 | Day: species ids replacing two grass slots in daytime | species |
| 0x74 | 2 × 4 | Night: species ids replacing two grass slots at night | species |
| 0x7C | 4 × 4 | Radar: species ids replacing four grass slots when the radar is in use | species |
| 0x8C | 2 × 4 | Unknown | each 0 or 100; set apart from the grass fields (6 records have them and no grass) |
| 0x94 | 12 | Zero | |
| 0xA0 | 4 | Unknown; likely an index into a fixed list of one creature's forms for this area | 0-8, non-zero in 18 records |
| 0xA4 | 10 × 4 | Dual slot: two species ids for each of five other cartridges in the second slot | species |
| 0xCC | 4 + 5 × 8 | Surf: rate, then five water slots | |
| 0xF8 | 4 + 5 × 8 | Unused here (in other games of the family, rock smash) | zero in every record |
| 0x124 | 4 + 5 × 8 | Old rod | |
| 0x150 | 4 + 5 × 8 | Good rod | |
| 0x17C | 4 + 5 × 8 | Super rod | ends at 0x1A8 = 424 |

### Water slot

8 bytes. `confirmed`.

| Offset | Size | Field | Range |
|---|---|---|---|
| 0x00 | 1 | Highest level | 1-100 |
| 0x01 | 1 | Lowest level | 1-100, ≤ highest |
| 0x02 | 2 | Zero | |
| 0x04 | 4 | Species id | species |

| Water block rate | Slots |
|---|---|
| 0 | the whole block is zero |
| not 0 | all five slots filled |

### Together

`confirmed`:

| Grass rate | Fields |
|---|---|
| 0 | grass slots and every replacement list (0x04-0x8B and 0xA4-0xCB) are zero |
| not 0 | every slot and every replacement holds a species id with a species record; every grass level is 1-100 in a whole word (upper three bytes zero) |

Grass slots have one level each; water slots a range.

### Not in the record

The weight of each slot (how often slot *k* is picked) and how the rate turns into a chance per step are in the code
(G4 in [rng.md](rng.md)). Public descriptions give the following; `guess`, all of it:

| Grass slot | Weight (percent) | Replaced by |
|---|---|---|
| 0 | 20 | swarm pair |
| 1 | 20 | swarm pair |
| 2 | 10 | day and night |
| 3 | 10 | day and night |
| 4 | 10 | radar |
| 5 | 10 | radar |
| 6 | 5 | |
| 7 | 5 | |
| 8 | 4 | dual-slot pairs |
| 9 | 4 | dual-slot pairs |
| 10 | 1 | radar |
| 11 | 1 | radar |

## The garden's species

`arc/encdata_ex.narc` member 8: 16 u32 species, the Pokémon Mansion garden's, that commands 492 and 493 pick from
(script-commands/400-499.md, Commands 492 and 493).

| Claim | Confidence | Evidence |
|---|---|---|
| Member 8 holds 16 species | `confirmed` | `encounters_test` reads them from the player's ROM, each a species, and three match what the game's 493 gave |
| The garden's wild slots 6 and 7 use the day's picks | `guess` | the explainer's reading, until a harness run shows it (O222) |

## Zones to records

The zone header table is in the ARM9 code (the code loads at 0x02000000 and is stored uncompressed, [rom.md](rom.md)):

| Fact | Value |
|---|---|
| RAM address | **0x020E601C** |
| ARM9 file offset | 0xE601C |
| Constant | `formats::kZoneTable` |
| Count | **593 zones of 24 bytes** |
| Zone *z* | at 0x020E601C + 24 *z* |

| Claim | Confidence | Evidence |
|---|---|---|
| Place, count and size | `confirmed`, static | every field the checker knows indexes its archive in all 593, and the 24 bytes after the last do not |
| The game reads this table for these purposes | `likely` | structure only; no harness run yet |

All fields `confirmed` as ranges (Check column). The meanings in the Field column are `likely` from which archive the
values fit and `guess` past that, unless a row says otherwise.

| Offset | Size | Field | Check |
|---|---|---|---|
| 0x00 | 1 | Area: a member of `fielddata/areadata/area_data.narc` (texture and building sets) | below 75 |
| 0x01 | 1 | Unknown | |
| 0x02 | 2 | Map matrix: member of `fielddata/mapmatrix/map_matrix.narc` | below 289 |
| 0x04 | 2 | Script: member of `fielddata/script/scr_seq.narc` | below 1,124 |
| 0x06 | 2 | Second script ("level script"), same archive | below 1,124 |
| 0x08 | 2 | Message bank: member of `msgdata/pl_msg.narc` | below 724 |
| 0x0A | 2 × 2 | Unknown; likely music for day and night | |
| **0x0E** | **2** | **Encounter record: member of `pl_enc_data.narc`, or 0xFFFF for none** | below 183 or 0xFFFF |
| 0x10 | 2 | Events: member of `fielddata/eventdata/zone_event.narc` | below 534; all 534 used |
| 0x12 | 2 | Unknown: likely name | |
| 0x14 | 1 | Weather: the zone's weather word takes it on entering (script-commands/100-199.md, Commands 195 and 196: `confirmed` for 12 values by `tools/harness/script_weather.py`) | 0-36 |
| 0x15 | 1 | The field camera's setting ([overworld-view.md](../design/overworld-view.md#the-field-camera)), `confirmed` by `tools/harness/field_cameras.py` | 0-15 |
| 0x16 | 2 | Unknown: likely flags | |

| Zones and records | Count | Confidence |
|---|---|---|
| Zones that name a record | 154 | |
| Zones with 0xFFFF | 439 | |
| **No record serves two zones** | | `confirmed` |

Records 60-62 and 80-105 are named by no zone. All have grass (rate 15), no water, and levels in narrow bands. That
the code picks them for zones whose record changes at run time (a many-floored area) is a `guess`.

### Swarms

Overlay 6 holds the 22 zones a daily swarm can be in, a u32 each.

| Fact | Value |
|---|---|
| Overlay 6 offset | 0xAF50 |
| RAM | 0x02249090 |
| Constant | `formats::kSwarmTable` |
| Count | 22 entries, u32 each |

Today's zone, and its species:

    zone = entry (W mod 22), W = the word at save section 0x19 + 4 (saves.md)
    species = the zone record's first swarm species (+ 0x64)

| Claim | Confidence | Evidence |
|---|---|---|
| The zones | `confirmed` | `tools/harness/script_sandgem_swarm.py` (227 gave entries 0, 1 and 21 as the table holds them); `tests/encounters_test.cpp` on the player's ROM |
| The species | `confirmed` | the same run: each was the record's + 0x64 |

## For G4: the first grass route

| Fact | Confidence |
|---|---|
| Zone **342** names encounter record **140** | `confirmed`, static; `check_encounters.py` |
| Record 140: grass rate 30, no water, the lowest grass levels of any record (2 and 3) | levels: `check_encounters.py` |
| Zone 342 is on map matrix 0, which 84 zones share (49 of them with an encounter record): likely the outdoor world | |
| Zone 343, beside it, names record 141, of levels 2-4 (2, 3 and 4 all used) | levels: `check_encounters.py` |
| Zone 342 is the first route with grass the player walks into | `guess` |

Evidence for the `guess`: the low levels, the outdoor matrix, and public descriptions that number it so. A harness run
standing in that grass confirms it by reading the current zone id.

To read the table a run needs, from the ROM: FAT id 330 (or by path), archive member 140, then:

| Value | Where |
|---|---|
| Grass rate | word at 0x00 |
| Slot *k* (0-11) level | word at 0x04 + 8*k* |
| Slot *k* (0-11) species | word at 0x08 + 8*k* |
| Day, night, swarm and radar replacements | as in [Record](#record), if the run's clock or state can bring them in |

### To confirm the guesses

On the harness, `rng` capability, with the generator pinned:

1. Zone: in a state standing in that grass, find the current zone id in RAM; it should be 342. Writing 0x008C to the
   zone header's word at 0x020E601C + 24 × 342 + 0x0E (already its value) is the control; writing another record's id
   there (before the area loads, or by re-entering the zone) should change which species appear.
2. Slots: write a distinct marker species into each grass slot of record 140 in RAM after it loads (find the record's
   copy by searching for its 424 bytes), step until an encounter, and read which slot's species came up. Counting slots
   over many seeds gives the weights.
3. Day and night, swarm, radar: the same, with the clock or flag set.

## Code

| File | Does |
|---|---|
| `src/formats/encounters.*` | reads a record and the zone table, refusing anything the checker refuses; the zone reader also refuses a zone that names a member past its archive |
| `tests/encounters_test.cpp` | builds records and a table in the test, and with `PT_ROM` set reads all of them from the ROM |
