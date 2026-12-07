# The town map

The map Fly opens from the party menu: what it reads, how its cursor moves, which towns it offers, and how it is
drawn. Fly's warp after the choice is in [field-movement.md](field-movement.md), Fly. The engine's screen:
[town-map.md](../design/town-map.md).

## The files

`confirmed` by `tools/re/check_town_map.py` on the ROM (every claim below holds for every entry), unless marked. The
explainer named the files, tables and routines; nothing here is taken from its words but what the checker or the
harness showed.

- **The blocks** (`data/tmap_block.dat`): a u32 count (182), then 0x18-byte records, one a named block: u16 x and z
  (a block of the overworld grid, x 1-28 and z 6-28, no two alike), u16 kind (0, 1 or 2; `likely` town, route,
  landmark), and at +0x14 a u16 mask, 0 or one of bits 0-3. A record with a mask counts only while the map's unlock
  bits share it (`likely`; the bits come from the save, `guess`). The bytes at +6-+0x13 are not known.
- **The block flags** (`data/tmap_flags.dat`): the same count, then 4 bytes a block, in the blocks' order. Not read by
  the engine; `guess`: which roads and places show as visited.
- **The icons** (overlay 80, unpacked, at 0x021D31D8): 20 records of 0x14 bytes, a slot each: u32 zone, u32 Fly flag
  number (the town is open while event flag 0x9B0 + number is set), u8 the icon's cell (0-6), u8 town (0) or city (1),
  u16 how the cursor picks it (0-3, below), u32 x and y on the screen before the map's offsets. Each slot's flag number
  is the byte for the slot in ARM9's list at 0x020EFA84, and each zone is the outside zone of a heal point row
  (field-movement.md, Fly). Slot 17's flag number (67) is not its heal point row's +0xE (66): a landing is matched by
  zone and block, not by number.
- **The extra zones** (overlay 80, at 0x021D3080): 13 records {u16 x, u16 z, u32 zone}, each on a block of the table.
  A block whose zone in the overworld grid (`fielddata/mapmatrix/map_matrix.narc` member 0) is 0 is named by this
  table (`likely`, the explainer's reading).
- **The pictures** (`graphic/tmap_gra.narc`, 30 members): palettes 0-3, tiles, cells and animations in sets, and eight
  screens (22-29).

## The screen

`confirmed` by `tools/harness/town_map_fly.py` unless marked (from `grass-jit.dst`, Route 201, every badge, Fly picked
from the party menu; the map's work found as the first argument of the cursor's step routine).

- **Opening.** The cursor starts on the player's block (tile / 32): (3, 26) on Route 201. Each slot's open byte is its
  Fly flag, read when the map opens: writing the byte afterwards changes nothing, setting the flag before Fly does.
  With both block numbers 0 the cursor starts on (3, 27) (`guess`, the explainer's reading).
- **The cursor.** A held direction steps it one block on the second frame it is held, then every 6 or 7 frames
  (one run: gaps 7, 7, 6, 6, 6, ... and 6, 6, 6, 7, ...). Two held directions step both ways at once. It stops at x 1
  and 28 and z 6 and 28. Nothing snaps it to a town.
- **The block's zone.** At (3, 27) the page names Twinleaf's zone 411, at (5, 24) Jubilife's zone 3.
- **A** on a block of the table with an open icon picked there writes the choice (+0x10 = 1, the block, the zone) and
  the map closes. On a closed town (Jubilife, slot 7, its flag clear) A does nothing for 60 frames.
- **B** closes the map with nothing chosen; the party menu comes back (`likely`, the explainer's reading).
- **Which icon a block picks** (`likely`): kind 0 any block of the icon's zone; kind 1 only block (9, 28); kind 2 only
  (26, 18); kind 3 only (26, 17).
- **Sounds** (`likely`, not run): 0x5DD on A and B, 0x68F as the map fades in, 0x690 as it fades out.

## The pictures

`likely`, from one run of `town_map_fly.py`'s state with Jubilife opened (the game's top screen captured, compared with the
engine's picture pixel by pixel in 5-bit colour; 12 pixels differ, where the cursor's frame crosses Twinleaf's icon):

- **Layers.** Screen 22 (the map and the bar) under screen 24 (the roads), both in tiles 19 and palette 0. The
  roads blend with the map: BLDCNT 0x844 and BLDALPHA 0x041C as the registers read, so a road pixel is all of its
  colour and a quarter of the map's under it, each 5-bit channel at most 31.
- **Sprites,** in palette 2: the icons (cells of member 17, tiles 16) in colour row 5 when closed, 6 + town or city
  (6 blue, 7 red) when open; the player (member 11, tiles 10; cell 0 or 1 by gender, `likely`); the cursor (member
  8, tiles 7; its cell 1 matched, and its animation alternates cells 0 and 1, `guess` at what rate). A block's
  centre is at (7 x + 25, 7 z - 34); an icon's at its own x + 25, y - 34. Icons with pick kinds 1 or 2 are not drawn
  while closed (`likely`).
- **The flash.** The open icon under the cursor changes to colour row 8 + town or city for 32 frames, then back for
  32, and so on, from about 10 frames after the cursor's block changes (one run, Sandgem opened).
- **The bar.** Bank 615 entry 0 from x 24 and the block's place name (bank 433, the zone's place byte) from x 146, the
  font's top row at y 174, ink 0x296B and shadow 0x5EF5. A block that is not in the table names nothing (`likely`).

## Not known

Footprints (`guess`: the last places walked, at buffer +0x20), the bottom screen's picture, the fades, the cursor's
step drawn between blocks, which unlock bit names which far block, and what sets the unlock bits.
