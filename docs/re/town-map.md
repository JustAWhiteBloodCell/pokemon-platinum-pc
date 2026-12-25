# The town map

The map Fly opens from the party menu: what it reads, how its cursor moves, which towns it offers, and how it is
drawn. Harness runs start from `grass-jit.dst`; the page does not record the ROM revision or the CPU mode. Fly's warp
after the choice is in [field-movement.md](field-movement.md), Fly. The engine's screen:
[town-map.md](../design/town-map.md).

## The files

`confirmed` by `tools/re/check_town_map.py` on the ROM (every claim holds for every entry), unless a row is marked.
The explainer named the files, tables and routines; only what the checker or the harness showed is written here.

### The blocks

`data/tmap_block.dat`: a u32 count (182), then 0x18-byte records, one a named block.

| Offset | Type | Field | Values |
|---|---|---|---|
| +0 | u16 | x: a block of the overworld grid | 1-28 |
| +2 | u16 | z | 6-28; no two records have the same x and z |
| +4 | u16 | kind | 0, 1 or 2 (`likely` town, route, landmark) |
| +6-+0x13 | | not known | |
| +0x14 | u16 | mask | 0 or one of bits 0-3 |

- A record with a mask counts only while the map's unlock bits share it (`likely`).
- The unlock bits come from the save (`guess`).

### The block flags

`data/tmap_flags.dat`: the same count, then 4 bytes a block, in the blocks' order. Not read by the engine. `guess`:
which roads and places show as visited.

### The icons

Overlay 80, unpacked, at 0x021D31D8: 20 records of 0x14 bytes, one a slot.

| Offset | Type | Field |
|---|---|---|
| +0 | u32 | zone: the outside zone of a heal point row ([field-movement.md](field-movement.md), Fly) |
| +4 | u32 | Fly flag number: the town is open while event flag 0x9B0 + number is set |
| +8 | u8 | the icon's cell (0-6) |
| +9 | u8 | 0 town, 1 city |
| +0xA | u16 | how the cursor picks it (0-3, [Which icon a block picks](#which-icon-a-block-picks)) |
| +0xC | u32 | x on the screen before the map's offsets |
| +0x10 | u32 | y on the screen before the map's offsets |

- Each slot's flag number is the byte for the slot in ARM9's list at 0x020EFA84.
- Slot 17's flag number (67) is not its heal point row's +0xE (66): a landing is matched by zone and block, not by
  number.

### The extra zones

Overlay 80, at 0x021D3080: 13 records {u16 x, u16 z, u32 zone}, each on a block of the table. A block whose zone in
the overworld grid (`fielddata/mapmatrix/map_matrix.narc` member 0) is 0 is named by this table (`likely`, the
explainer's reading).

### The picture archive

`graphic/tmap_gra.narc`, 30 members: palettes 0-3, tiles, cells and animations in sets, and eight screens (22-29).
Which member draws what: [The pictures](#the-pictures).

## The screen

`confirmed` by `tools/harness/town_map_fly.py` unless a row is marked. Run: from `grass-jit.dst`, Route 201, every
badge, Fly picked from the party menu; the map's work is the first argument of the cursor's step routine.

| Fact | Confidence |
|---|---|
| The cursor starts on the player's block (tile / 32): (3, 26) on Route 201 | |
| Each slot's open byte is its Fly flag, read when the map opens: writing the byte afterwards changes nothing, setting the flag before Fly does | |
| With both block numbers 0 the cursor starts on (3, 27) | `guess`, the explainer's reading |
| A held direction steps the cursor one block on the second frame it is held, then every 6 or 7 frames (one run: gaps 7, 7, 6, 6, 6, ... and 6, 6, 6, 7, ...) | |
| Two held directions step both ways at once | |
| The cursor stops at x 1 and 28 and z 6 and 28 | |
| Nothing snaps the cursor to a town | |
| The block's zone: at (3, 27) the page names Twinleaf's zone 411, at (5, 24) Jubilife's zone 3 | |
| A on a block of the table with an open icon picked there writes the choice (+0x10 = 1, the block, the zone) and the map closes | |
| A on a closed town (Jubilife, slot 7, its flag clear) does nothing for 60 frames | |
| B closes the map with nothing chosen; the party menu comes back | `likely`, the explainer's reading |

### Which icon a block picks

`likely`. The pick kind is the icon's u16 at +0xA.

| Pick kind | Blocks that pick the icon |
|---|---|
| 0 | any block of the icon's zone |
| 1 | only (9, 28) |
| 2 | only (26, 18) |
| 3 | only (26, 17) |

### Sounds

`likely`, not run.

| Sound | When |
|---|---|
| 0x5DD | A and B |
| 0x68F | the map fades in |
| 0x690 | the map fades out |

## The pictures

`likely`, from one run of `town_map_fly.py`'s state with Jubilife opened: the game's top screen captured, compared
with the engine's picture pixel by pixel in 5-bit colour; 12 pixels differ, where the cursor's frame crosses
Twinleaf's icon.

### Layers

Screen 22 (the map and the bar) is under screen 24 (the roads); both use tiles 19 and palette 0. The roads blend with
the map: BLDCNT 0x844 and BLDALPHA 0x041C as the registers read. For each 5-bit channel of a road pixel:

    pixel = min(31, road + a quarter of the map under it)

### Sprites

All in palette 2.

| Sprite | Cells | Tiles | Colour row |
|---|---|---|---|
| the icons | member 17 | 16 | 5 when closed; 6 + town or city when open (6 blue, 7 red) |
| the player | member 11; cell 0 or 1 by gender (`likely`) | 10 | |
| the cursor | member 8; its cell 1 matched; its animation: [Fades](#fades) | 7 | |

Centres on the screen:

    block centre = (7 x + 25, 7 z - 34)
    icon centre  = (icon x + 25, icon y - 34)

- Icons with pick kinds 1 or 2 are not drawn while closed (`likely`).
- **The flash.** The open icon under the cursor changes to colour row 8 + town or city for 32 frames, then back for
  32, and so on, from about 10 frames after the cursor's block changes (one run, Sandgem opened).

### The bar

| Part | Value |
|---|---|
| left text | bank 615 entry 0, from x 24 |
| right text | the block's place name (bank 433, the zone's place byte), from x 146 |
| the font's top row | y 174 |
| ink | 0x296B |
| shadow | 0x5EF5 |
| a block that is not in the table | names nothing (`likely`) |

## Fades

`confirmed` by `tools/harness/town_map_ways.py` (29 checks, from the same state with Sandgem open; B, then Down and A
on Twinleaf), unless a row is marked. It reads the main engine's master brightness (0x0400006C), each row's lit span
on the top screen, the cursor's OAM entry (4) and the step routine's calls.

- Frame 1 is the first frame of the A on Fly, and after it the first frame of the map's A or B.
- The game reads keys every other frame, so a press's frame parity can move what follows by one frame: a run with
  the A 4 frames sooner saw the landing on 345.

### The way in

1. The party screen darkens by the screen fades' rule ([field-menus.md](field-menus.md), Screen fades): 6 steps of 2
   frames.

   | Frame | 6 | 8 | 10 | 12 | 14 | 16 |
   |---|---|---|---|---|---|---|
   | Sixteenths dark | 2 | 5 | 7 | 10 | 13 | 16 |

2. On frame 44 the brightness is back to 0 with nothing drawn.
3. The map shows in a circle about (128, 96). A row's lit span:

       from 128 - h to 128 + h - 1,  h = whole part of √(r² - (y - 96)²)

   | Frames | r |
   |---|---|
   | 45-46 | 42 |
   | 47-48 | 85 |
   | 49-50 | 127 |
   | from 51 | all of the map shows |

   Row 0 keeps the frame before's span.
4. The step routine first runs on frame 72, so the keys do nothing before it.

### The way out

The same after A and B, in frames from the map's A or B:

| Frame | Top screen |
|---|---|
| to 22 | the map whole |
| 23 | circle, r 128 |
| 25 | circle, r 85 |
| 27 | circle, r 42 |
| from 29 | black |

- After B, the party screen fades back in by the same rule: its first step on 56, whole on 66.
- After A, the field fades in from 105. The location changes on 346 ([field-movement.md](field-movement.md), Fly).

### The cursor

Its OAM tile is 0 or 4: cells 0 and 1 of member 8.

| Frames | OAM tile |
|---|---|
| 79 | 0 |
| 80-113 | 4 |
| 114 | 0 |

| Fact | Confidence |
|---|---|
| Member 9's animation holds each cell 34 frames | |
| Over one run of 470 frames the cell changes came every 32 to 34 frames, moving by a frame or two while a key was held | |
| Cell 1 from frame 12, 46, 80, ...: our extrapolation back from 80 | `likely` |
| The sprite moves the whole 7 pixels 2 or 3 frames after the block changes, with nothing drawn between blocks | `likely`, one run |

### Another sprite

OAM 6, tiles 16, palette row 2, moves 7 pixels each way, between (42, 151) and (35, 144), every 52 frames or so.
What it is is not known.

## In play

Fly opens the map to pick a town (this page). Command 170 opens it to look at:
[script-commands/100-199.md](script-commands/100-199.md), Commands 169, 170, 800 and 738.

## Not known

- Footprints (`guess`: the last places walked, at buffer +0x20)
- The bottom screen's picture
- The sounds
- OAM 6's sprite
- Which unlock bit names which far block
- What sets the unlock bits
