# Maps

ROM as in [rom.md](rom.md). The overworld's ground: the grids that lay map blocks side by side, each block's tile
permissions, the buildings placed on it and its height surface, and how a zone picks its blocks.

**Evidence.** `tools/re/check_maps.py ROM.nds` (static, 2026-12-06) passes every claim marked `confirmed` here, over
all 666 blocks, 289 grids, 75 areas and 71 building lists, with every byte of every block and grid accounted for
(one stated exception). Layouts are therefore `confirmed`. What the values *do* in a running game (which tiles block
the player, which way a height plane faces) has not been observed in the harness: those meanings are `likely` or
`guess`, as marked, until a run shows them.

No map data is in the repository. The block's 3D model is the business of B5 (`models` capability); here it is only
"section 3 of `land_data.narc` member *n*".

## Where

| File (FAT id) | What |
|---|---|
| `fielddata/land_data/land_data.narc` (332) | 666 map blocks ([Block](#block)) |
| `fielddata/mapmatrix/map_matrix.narc` (333) | 289 grids of blocks ([Grid](#grid)) |
| `fielddata/areadata/area_data.narc` (321) | 75 area records ([Areas](#areas)) |
| `fielddata/areadata/area_build_model/area_build.narc` (322) | 71 building lists |
| `fielddata/areadata/area_map_tex/map_tex_set.narc` (324) | 74 texture sets (B5) |
| `fielddata/build_model/build_model.narc` (326) | 590 building models (B5) |

## Block

A block is a square of **32 × 32 tiles**. Little-endian. `confirmed` for the layout.

| Offset | Size | Field |
|---|---|---|
| 0 | 4 × 4 | Sizes of the four sections below; with the header they fill the member exactly |
| 16 | 0x800 | 1. Permissions: one 2-byte word per tile, 32 rows of 32 (always 0x800) |
| | | 2. Placed buildings: 48-byte records |
| | | 3. The block's model: a `BMD0` file whose own size field equals the section size (B5) |
| | | 4. Heights: a `BDHC` section |

**Permission word.** Bits 8-14 are always zero (`confirmed`). That leaves bit 15 and the low byte. About half of all
tiles have bit 15 set. Guess: **bit 15 means the player cannot walk onto the tile** (collision), and the low byte is
the tile's **behaviour** (grass, water, ledge, door and so on: 120-odd distinct words are used, 0x00 and 0x15 the
most). Which way round row and column go is a `guess`: rows by z, 32 tiles each, matching the block's 512 units
(below). A harness run that clears bit 15 under a wall and walks through it would confirm the first.

**Placed buildings** (3,476 records). `confirmed` for the ranges.

| Offset | Size | Field |
|---|---|---|
| 0 | 4 | Model: a member of `build_model.narc` (below 590) |
| 4 | 3 × 4 | Position x, y, z: signed 20.12 fixed point, relative to the block's centre (`likely`: x and z fall within about ±300, a block being 512 wide) |
| 16 | 3 × 4 | Rotation: always zero in this ROM |
| 28 | 3 × 4 | Scale: always 1.0 (0x1000) |
| 40 | 4 | 0 or 1 (16 records have 1); meaning unknown |
| 44 | 4 | Zero |

The building section is a whole number of records in every block but **block 506**, whose section is two bytes
longer; the reader takes the whole records and ignores a remainder shorter than one record.

### Heights: `BDHC`

The ground's height as a set of flat rectangles ("plates") in the x-z plane, each on a plane in space, with an index
that finds the plates for a given z quickly. `confirmed` for layout, references and the index rule.

| Offset | Size | Field |
|---|---|---|
| 0 | 4 | `BDHC` |
| 4 | 6 × 2 | Counts: points, normals, constants, plates, strips, access entries |
| 16 | 8 each | Points: x, z (20.12) |
| | 12 each | Normals: x, y, z (20.12), unit length |
| | 4 each | Constants (20.12) |
| | 8 each | Plates: first point, second point, normal, constant (2-byte indices) |
| | 8 each | Strips: value v (20.12), entry count, first entry (2 bytes each) |
| | 2 each | Access list: plate indices |

The counts fill the section exactly. Every index is in range; a plate's first point is its low x-z corner and the
second its high one.

**Strips.** Strip values rise strictly, and the strips' runs follow one another to cover the access list. **Strip *k*
lists exactly the plates whose z range meets (v[k−1], v[k]]**, that is with z min ≤ v[k] and z max > v[k−1], in plate
order (`confirmed`, all 3,569 strips). The last value is at or past every plate's z max. So to find the plates under a
point, pick the first strip whose value is ≥ z and test only its plates' x-z rectangles.

**Height.** A plate with normal *n* and constant *d* lies on the plane *n* · (x, y, z) + *d* = 0, so the height is
y = −(*n*x·x + *n*z·z + *d*) / *n*y (`likely`). Static evidence: placed buildings stand at this height at their own
x-z in 68 % of cases, against 51 % for the opposite sign. Which plate wins where plates overlap (bridges, stairs) is
unknown. Both need a harness run that reads the player's y on a slope.

## Grid

A grid ("matrix") lays blocks side by side. `confirmed` for the layout.

| Offset | Size | Field |
|---|---|---|
| 0 | 1 | Width *w* in blocks |
| 1 | 1 | Height *h* in blocks |
| 2 | 1 | 1 if a zone plane follows, else 0 |
| 3 | 1 | 1 if a height plane follows, else 0 |
| 4 | 1 | Name length *n* |
| 5 | *n* | An internal name, printable ASCII, no terminator |
| | 2 × *w* × *h* | Zone plane (if flagged): a zone id per cell |
| | *w* × *h* | Height plane (if flagged): a byte per cell |
| | 2 × *w* × *h* | Block plane: a member of `land_data.narc` per cell, or 0xFFFF for none |

Cells go row by row. Only two grids have zone and height planes; the other 287 have neither; 222 of them are a single
block and 33 are 2 × 2 (likely interiors and caves). One grid of 30 × 30 cells, grid 0, is the outdoor world (`likely`: it holds 432 empty cells
and the most zones). The height plane lifts what a cell's block and
buildings are drawn at by 8 units a step (0-26, on filler cells only), and the ground's height does not follow it:
the explainer's reading (`likely`; our picture was not compared with the game's).

## Zones to blocks

The zone header table ([encounter-tables.md](encounter-tables.md)) gives each zone an area (byte 0) and a grid
(word 2). A zone's blocks are:

- on a grid **without a zone plane**: every block of the grid;
- on a grid **with a zone plane**: the cells whose zone plane names that zone.

`confirmed` as structure: every zone the zone plane of a grid names has that grid in its header, except **zone 0**,
which also labels 14 cells of grid 240, all holding the same block (guess: a filler around that grid's own zones).
All zones but zone 0 and 17 others reach at least one block. Those 17
all sit on the outdoor grid without a cell in its zone plane; guess: unused or reached some other way.

## Areas

An area record is 8 bytes: four 2-byte words. `confirmed` for ranges.

| Word | What |
|---|---|
| 0 | Building list: a member of `area_build.narc` |
| 1 | Texture set: a member of `map_tex_set.narc` (B5) |
| 2 | 0-9; unknown |
| 3 | 0-2: the light's set, a member of `arealight.narc` ([field-light.md](field-light.md)) |

A **building list** is a 2-byte count and as many 2-byte members of `build_model.narc`. Of the buildings placed on the
blocks a zone reaches, **all but five** are in the building list of the zone's area (`confirmed`, static). So the
list is `likely` the set of models the game loads for the area.

## In the engine

`src/formats/map.*` reads a block (permissions, placements, the model section as a byte range, and the height
section), a grid, an area record and a building list, refusing anything the checker refuses. `tests/map_test.cpp`
builds blocks and grids in the test, and with `PT_ROM` set reads every block and grid of the ROM.
