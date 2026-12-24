# Encounter tables

ROM as in [rom.md](rom.md). The wild encounter tables, one record per area, and how a zone (one map of the game) names
its record. Species ids point at [species.md](species.md).

**Evidence.** `tools/re/check_encounters.py ROM.nds` (static, 2026-12-06) passes every claim marked `confirmed` here
on every record of the three encounter archives and every zone. `Confirmed` means the layout: where each field is,
its range, which fields are zero together. **What a field does in the game** (which slot a day species replaces, what
the rates mean) has not been observed in a running game. It is a `guess` unless marked, often from public community
descriptions, until a harness run shows it. The harness runs that would confirm each guess are listed at the end.

No table contents are written here: ids, offsets and counts only.

## Where

`fielddata/encountdata/pl_enc_data.narc` (FAT id 330): an archive ([archives.md](archives.md)) of 183 records, member
*n* being encounter record *n*. `d_enc_data.narc` and `p_enc_data.narc` beside it have the same count and pass the
same checks; that they belong to the two earlier games and go unread here is a `guess`. None is compressed.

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
| 0xCC | 4 + 5 × 8 | Surf: rate, then five slots | below |
| 0xF8 | 4 + 5 × 8 | Unused here (in other games of the family, rock smash): zero in every record | |
| 0x124 | 4 + 5 × 8 | Old rod | |
| 0x150 | 4 + 5 × 8 | Good rod | |
| 0x17C | 4 + 5 × 8 | Super rod | ends at 0x1A8 = 424 |

**Water slot**, 8 bytes: highest level (1 byte), lowest level (1 byte), two zero bytes, species id (4 bytes). Lowest ≤
highest, both 1-100. A water block with rate 0 is all zero; a non-zero rate fills all five slots. `confirmed`.

**Together**: when the grass rate is zero, the grass slots and every replacement list (0x04-0x8B and 0xA4-0xCB) are
zero; when it is not, every slot and every replacement holds a species id with a species record and every grass level
is 1-100 in a whole word (upper three bytes zero). `confirmed`. Grass slots have one level each; water slots a range.

**Not in the record**: the weight of each slot (how often slot *k* is picked) and how the rate turns into a chance per
step are in the code (G4 in [rng.md](rng.md)). Public descriptions give the grass weights as 20, 20, 10, 10, 10, 10, 5,
5, 4, 4, 1, 1 percent for slots 0-11 and say the swarm pair replaces slots 0-1, day and night slots 2-3, radar slots 4,
5, 10, 11 and the dual-slot pairs slots 8-9 (`guess`, all of it).

## The garden's species

`arc/encdata_ex.narc` member 8: 16 u32 species, the Pokémon Mansion garden's, that commands 492 and 493 pick from
(script-commands/400-499.md, Commands 492 and 493). `confirmed`: `encounters_test` reads them from the player's ROM,
each a species, and three match what the game's 493 gave. That its wild slots 6 and 7 use the day's picks is the
explainer's reading, a `guess` until a harness run shows it (O222).

## Zones to records

The zone header table is in the ARM9 code, at RAM address **0x020E601C** (ARM9 file offset 0xE601C, `formats::kZoneTable`; the code loads at
0x02000000 and is stored uncompressed, [rom.md](rom.md)): **593 zones of 24 bytes**, zone *z* at 0x020E601C + 24 *z*.
`confirmed`, static: every field the checker knows indexes its archive in all 593, and the 24 bytes after the last do
not. That the game reads this table for these purposes is `likely` (structure only; no harness run yet).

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

All fields `confirmed` as ranges; the meanings in the middle column are `likely` from which archive the values fit
and `guess` past that. 154 zones name a record; 439 have 0xFFFF. **No record serves two zones** (`confirmed`).
Records 60-62 and 80-105 are named by no zone: all have grass (rate 15), no water, and levels in narrow bands; that
the code picks them for zones whose record changes at run time (a many-floored area) is a `guess`.

### Swarms

Overlay 6 holds the 22 zones a daily swarm can be in, a u32 each, at offset 0xAF50 (RAM 0x02249090;
`formats::kSwarmTable`). Today's is entry W mod 22, where W is the word at save section 0x19 + 4 (saves.md), and its
species is the zone record's first swarm species (+ 0x64). `confirmed` for the zones by
`tools/harness/script_sandgem_swarm.py` (227 gave entries 0, 1 and 21 as the table holds them) and by
`tests/encounters_test.cpp` on the player's ROM, and for the species by the same run (each was the record's + 0x64).

## For G4: the first grass route

Zone **342** names encounter record **140** (`confirmed`, static). Record 140 has grass rate 30, no water, and the
lowest grass levels of any record (2 and 3), and zone 342 is on map matrix 0, which 84 zones share (49 of them with an
encounter record): likely the outdoor world. That zone 342 is the first route with grass the player walks into is a `guess` (low levels, the outdoor matrix,
and public descriptions that number it so); a harness run standing in that grass confirms it by reading the current
zone id. Zone 343, beside it, names record 141, also of levels 2-4.

To read the table a run needs, from the ROM: FAT id 330 (or by path), archive member 140, then:

- grass rate: word at 0x00;
- slot *k* (0-11): level = word at 0x04 + 8*k*, species = word at 0x08 + 8*k*;
- day, night, swarm and radar replacements as above, if the run's clock or state can bring them in.

To confirm the guesses on the harness (`rng` capability, with the generator pinned):

1. Zone: in a state standing in that grass, find the current zone id in RAM; it should be 342. Writing 0x008C to the
   zone header's word at 0x020E601C + 24 × 342 + 0x0E (already its value) is the control; writing another record's id
   there (before the area loads, or by re-entering the zone) should change which species appear.
2. Slots: write a distinct marker species into each grass slot of record 140 in RAM after it loads (find the record's
   copy by searching for its 424 bytes), step until an encounter, and read which slot's species came up. Counting slots
   over many seeds gives the weights.
3. Day and night, swarm, radar: the same, with the clock or flag set.

`src/formats/encounters.*` reads a record and the zone table, refusing anything the checker refuses; the zone
reader also refuses a zone that names a member past its archive. `tests/encounters_test.cpp` builds records and a
table in the test, and with `PT_ROM` set reads all of them from the ROM.
