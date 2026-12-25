# The Pokétch's pictures

What the Pokétch's apps draw from `graphic/poketch.narc`, as far as the engine reads it: the color changer's colours
and the marking map's background and sprites, and the tables in overlay 25 that place things on the marking map. The
apps' behaviour and the engine's panel: [poketch.md](../design/poketch.md). This page does not name the ROM revision
or the CPU mode.

## The archive

`confirmed` by `tools/re/check_poketch.py` on the ROM (static, 2026-12-19), unless a row says otherwise. The explainer
named the members and what each app does with them (`~/pt-explainer/out/poketch-apps-2.txt` and `-3.txt`); only what
the checker shows is written here as confirmed. Every member is a 2D file of [graphics-2d.md](graphics-2d.md).

| Member | Holds |
|---|---|
| all | the archive has 126 members |
| 0 | [The colours](#the-colours) |
| 115 | [The marking map's background](#the-marking-maps-background) screen |
| 117 | the background's tiles |
| 118 | [the marking map's sprites](#the-marking-maps-sprites): cells |
| 119 | the animations of member 118's cells |
| 120 | the marking map's sprite tiles |

### The colours

Member 0, a 4-bit palette file. The save byte is the Pokétch's first: save section 5, RAM 0x0227F310.

| Fact | Confidence | Evidence |
|---|---|---|
| The file holds at least 0x200 bytes of 15-bit colours, the top bit clear | `confirmed` | checker |
| The colours are eight colour sets of 0x40 bytes, each two rows of 16 colours | `confirmed` | checker |
| The color changer's colour c (0-7) is set c, the number in bits 3-5 of the save byte | `confirmed` | colour run |
| When an app opens, the set's first row becomes palette row 0 of the lower screen's BG and OBJ palettes (0x05000400, 0x05000600) | `confirmed` | colour run |
| No other row of those palettes is any set's | `confirmed` | colour run |
| The clock paints its face in entry 4 and its digits in entry 1 | `confirmed` (the section's rule) | the colour run's picture of the lower screen |
| The second row is the watches' lit look | `likely` | explainer |
| The case and its buttons take another palette (member 13, by the player's gender), never the set | `likely` | explainer |

Colour run: `tools/harness/poketch_colours.py`, c 0 and 5, with the clock and with the marking map shown.

### The marking map's background

| Fact | Confidence | Evidence |
|---|---|---|
| Member 115 is a 256 x 192 screen, the whole lower screen | `confirmed` | checker |
| Member 115 has two bytes an entry | `confirmed` | checker |
| Every entry's tile is in member 117 | `confirmed` | checker |
| Member 117 is 4-bit tiles, 108 of them | `confirmed` | checker |
| Every entry takes palette row 0 | `confirmed` | checker |
| The engine draws it in the colour set's first row | `guess` | the row-0 slot is the one the colour set fills |

### The marking map's sprites

| Fact | Confidence | Evidence |
|---|---|---|
| Member 120 is 4-bit tiles | `confirmed` | checker |
| Member 118 is cells, 13 of them | `confirmed` | checker |
| Member 119 is member 118's animations | `confirmed` | checker |
| They are the six marks and the roamers' dots | `guess` | |

## How the engine reads it

`apps::readPoketchArt` (`src/apps/poketch_art.h`) reads members 0, 115, 117, 118 and 120 with the 2D readers. It
refuses an archive in these cases, and names the member in its error:

- the colours are not eight 4-bit sets;
- the map screen is not 256 x 192;
- the screen names a tile past member 117's.

`tests/poketch_art_test.cpp` builds a synthetic archive with good, cut and wrong members; with `PT_ROM` set, it also
reads the player's archive.

## The marking map's places

Overlay 25 is the Pokétch's core, uncompressed, at RAM 0x02253CE0. It holds the tables the marking map places things
by. Run: `tools/harness/poketch_places.py`, from the house state.

The bytes at these offsets of the overlay's file are the running map's in RAM: `confirmed` by the run. What each
table means: `likely`, the explainer's reading.

| Offset | Holds |
|---|---|
| 0x23B0 | four fixed markers: (u32 x, u32 y) on the lower screen; marker n shows while variable 0x4036 + n is not 0 |
| 0x23D0 | 30 u16: a map block's x, by its column of the overworld's grid (a block is 32 x 32 tiles) |
| 0x240C | 33 u16: a block's y, by its row |
| 0x244E | 29 rows of 4 bytes: a u16 zone, then the x and y bytes of a roaming Pokémon's dot in that zone |

### The player's square

| Fact | Confidence | Evidence |
|---|---|---|
| A 16 x 16 sprite centred on its block's (x, y) | `confirmed` | the run: the house state's lower screen has one at (44, 156), column 3 and row 27 |
| It blinks | `confirmed` | the run |
| The block: outdoors the player's tile / 32; elsewhere the escape point's | `likely` | explainer |

### A roaming Pokémon's dot

Roamer record 0 is at save section 0x19 + 0xD0: + 0 is its zone (a u32), and + 0x12 not 0 makes it active.

| Fact | Confidence | Evidence |
|---|---|---|
| A 32 x 32 sprite centred on its zone's place | `confirmed` | the run: record 0 given zone 342 and made active; after eight steps one is centred on zone 342's place |
| An inactive record shows none | `confirmed` | the run: with record 0 inactive, none is |
| The map reads an active record's zone only on a frame a step ends, from the fifth step after it opens; standing still, it shows none | not stated | the harness saw that, and the explainer's reading says why |

### How the engine reads them

`apps::readMapPlaces` (`src/apps/poketch_places.h`) reads the tables and refuses a short overlay and a place off the
screen (`tests/poketch_art_test.cpp`).
