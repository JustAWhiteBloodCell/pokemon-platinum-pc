# Drawing a zone

How the engine draws the overworld of one zone, from the player's ROM: the first scene of the game it shows. What is
known comes from [maps.md](../re/maps.md), [models.md](../re/models.md) and [textures.md](../re/textures.md); the rest
is marked as a guess here and gathered in [open-items.md](../open-items.md) O22.

## From a zone to triangles

`assets::loadZone` (`src/assets/zone.*`) builds one still scene:

1. The zone header (encounter-tables.md) gives the zone's area and grid.
2. The grid gives the zone's cells: every cell of a grid without a zone plane, else the cells that name the zone
   (maps.md, "Zones to blocks").
3. Each cell's block is drawn with its own model at the cell's centre. Cells are 512 units apart, with columns along
   x and rows along z. The 4 blocks of zone 3 meet without a seam or overlap this way, and the buildings on them stand
   on their plots, so the layout is `likely` (seen in our own pictures; no harness comparison yet).
4. Each building the block places is drawn at the block's centre plus its position (maps.md, "Placed buildings").
   Rotation and scale are always zero and 1.0 in this ROM, so they are not applied.
5. Every model is posed at rest, moved to its place, and merged into one list of triangles. Batches are merged by
   texture and blending, opaque ones first, so a zone is a few dozen batches (77 for zone 3).

Textures are looked up by name in a list of texture sets: the model's own set first, if it has one. Then, for buildings,
the area's building texture set (member *n* of `areabm_texset.narc`, where *n* is the area's building list), then the
area's map texture set. For blocks the order is the map texture set, then the building texture set. The first set that
has both the texture and its palette is used. That *n* is the building list's index is a `guess`. So is the order.
With them, every texture of every block and building of zone 3 and zone 411 is found. Across the ROM 65 notes remain,
counted by `tests/zone_test.cpp`.

What is not drawn yet: the grid's height plane (blocks are all at height 0; only two grids have one), the blocks of
neighbouring zones, lighting (O21), and anything that moves (characters, animated tiles, water).

## The field camera

`assets::fieldView` (`src/assets/zone_camera.*`): a perspective camera looking down at a point from behind it. Every
value is a `guess`, chosen so that about 16 by 12 tiles fill the DS's screen, as they appear to in play: 50 degrees
below the horizon, 340 units from the point, a vertical field of view of 30 degrees. The game's own camera values are
to be read in the harness (O22); until then pictures from `pt_zone` are not the game's framing.

## The viewer

`pt_zone --zone N` shows a zone. The arrows walk the point looked at at running speed (a tile in 8 DS frames), `[` and
`]` turn the camera, `=` and `-` move it nearer and farther, O shows the whole zone from above, and N and P go to the
next and previous zone. `--picture OUT.ppm` draws one picture without a window.

## R1's benchmark

`tools/bench.py --zone N` measures steps a second with every step drawn (docs/design/pc.md R1). Each step runs the
stand-in simulation and draws zone N through the field camera, which walks a loop around the zone's middle at running
speed. `tools/check.py` runs it on zone 3 with `--require 10` when `PT_ROM` is set and a graphics card is there, and
fails below 10x. The game's simulation is not in the step yet (O14).

Measured 2026-12-06 on the machine `docs/harness.md` names (Intel Iris Pro Graphics 580), 10 steps a picture:

| Zone | Triangles | Scale | Vulkan | OpenGL |
|---|---|---|---|---|
| 3 | 10,625 | 1 | 4,954 steps/s (82.8x) | 2,032 steps/s (34.0x) |
| 3 | 10,625 | 4 | 2,572 steps/s (43.0x) | 1,422 steps/s (23.8x) |
| 0, the largest | 103,596 | 1 | 1,064 steps/s (17.8x) | 651 steps/s (10.9x) |

The whole zone is drawn each step, with no culling, so these are worst cases: the DS itself draws only what is near
the player.
