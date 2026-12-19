# The Pokétch's pictures

What the Pokétch's apps draw from `graphic/poketch.narc`, as far as the engine reads it: the color changer's colours
and the marking map's background and sprites. The apps' behaviour and the engine's panel:
[poketch.md](../design/poketch.md).

## The archive

`confirmed` by `tools/re/check_poketch.py` on the ROM (static, 2026-12-19), unless marked. The explainer named the
members and what each app does with them (`~/pt-explainer/out/poketch-apps-2.txt` and `-3.txt`); only what the
checker shows is written here as confirmed. Every member is a 2D file of [graphics-2d.md](graphics-2d.md).

- The archive has 126 members.
- **The colours** (member 0): a 4-bit palette file holding at least 0x200 bytes of 15-bit colours (the top bit clear).
  These are eight colour sets of 0x40 bytes, each two rows of 16 colours. The color changer's colour c (0-7) is set c,
  the number in bits 3-5 of the Pokétch's first save byte (save section 5, RAM 0x0227F310): when an app opens, the
  set's first row becomes palette row 0 of the lower screen's BG and OBJ palettes (0x05000400, 0x05000600), and no
  other row is any set's (`confirmed` by `tools/harness/poketch_colours.py`, c 0 and 5, with the clock and the map).
  The clock paints its face in entry 4 and its digits in entry 1 (the same run's picture of the lower screen). The
  second row is the watches' lit look, by the explainer's reading (`likely`). The case and its buttons take another
  palette (member 13, by the player's gender, `likely`), never the set.
- **The marking map's background**: member 115 is a 256 x 192 screen, the whole lower screen, with two bytes an
  entry. Every entry's tile is in member 117 (4-bit tiles, 108 of them), and every entry takes palette row 0. The
  engine draws it in the colour set's first row (`guess`: the row-0 slot is the one the colour set fills).
- **The marking map's sprites**: member 120 is 4-bit tiles, and member 118 is cells (13 of them) with 119 as their
  animations. That they are the six marks and the roamers' dots is a `guess`.

## How the engine reads it

`apps::readPoketchArt` (`src/apps/poketch_art.h`) reads members 0, 115, 117, 118 and 120 with the 2D readers. It
refuses an archive whose colours are not eight 4-bit sets, whose map screen is not 256 x 192, or whose screen names a
tile past member 117's, and names the member in its error. `tests/poketch_art_test.cpp` builds a synthetic archive
with good, cut and wrong members; with `PT_ROM` set, it also reads the player's archive.

## The marking map's places

Overlay 25 (the Pokétch's core, uncompressed, at RAM 0x02253CE0) holds the tables the marking map places things
by. Their bytes at these offsets of the overlay's file are the running map's in RAM (`confirmed` by
`tools/harness/poketch_places.py`); what each means is the explainer's reading (`likely`) unless said:

| Offset | Holds |
|---|---|
| 0x23B0 | four fixed markers: (u32 x, u32 y) on the lower screen; marker n shows while variable 0x4036 + n is not 0 |
| 0x23D0 | 30 u16: a map block's x, by its column of the overworld's grid (a block is 32 x 32 tiles) |
| 0x240C | 33 u16: a block's y, by its row |
| 0x244E | 29 rows of 4 bytes: a u16 zone, then the x and y bytes of a roaming Pokémon's dot in that zone |

The player's square is a 16 x 16 sprite centred on its block's (x, y): with the house state the lower screen has
one at (44, 156), column 3 and row 27, and it blinks (`confirmed`, the same run). Outdoors the block is the
player's tile / 32; elsewhere the escape point's (the explainer's reading, `likely`). A roaming Pokémon's dot is a
32 x 32 sprite centred on its zone's place: with roamer record 0 (save section 0x19 + 0xD0) given zone 342 (+ 0, a
u32) and made active (+ 0x12 not 0), after eight steps one is centred on zone 342's place, and with the record
inactive none is (`confirmed`, the same run). The map reads an active record's zone only on a frame a step ends,
from the fifth step after it opens; standing still, it shows none (the harness saw that, and the explainer's
reading says why). `apps::readMapPlaces` (`src/apps/poketch_places.h`) reads the tables and refuses a short
overlay and a place off the screen (`tests/poketch_art_test.cpp`).
