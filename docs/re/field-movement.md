# Field movement

ROM as in [rom.md](rom.md). How the player stands and moves on the field: the tile grid, turning, walking and running,
what blocks a step, the ground's height, crossing zones and warps. Built on [maps.md](maps.md) (permissions, heights,
grids) and [events.md](events.md) (warps).

**Evidence.** Timings and input are from the harness: `tools/harness/field_timing.py` replays each claim of
[Timings](#timings) from `grass-jit.dst` and checks the frames (`confirmed`). The static claims are checked by
`tests/field_test.cpp` with `PT_ROM` set. Blocking, heights, warps and zones are still `guess`es until the harness
answers their questions ([Questions](#questions)); open-items.md O25 lists what is left.

## What is known

- **Warps are in tiles of their zone's grid.** All 1,213 warps of the ROM lie on a block of the grid their zone's
  header names, counting tiles from the grid's top-left corner, 32 a block (`confirmed`, static: `field_test`).
- **Warps on blocked tiles.** 198 of them sit on tiles whose permission bit 15 is set; if bit 15 blocks a step
  (maps.md, a guess), the player must be able to enter those tiles some other way (doors). The rules let a warp's tile
  be entered whatever its bit 15 (`guess`).

## Timings

All `confirmed` by `field_timing.py` on Route 201, open ground, at 1x. A frame number counts from the first frame whose
input the game sees. In the harness that is the second frame after loading a state: the first frame after a load reads
no input.

The player moves in **motions**, each decided on one frame from the keys held on that frame. While one runs, the keys
are not read: a direction pressed and let go during a walk does nothing. When it ends, the next is decided on the
following frame. From one decision to the next:

| Motion | Frames | When |
|---|---|---|
| Walk | 16 | The key held is the facing direction. The tile changes 15 frames after the decision; the drawn position moves 1/8 tile every 2 frames |
| Run | 8 | As a walk, with B held, once running shoes are had (the state has them). 1/4 tile every 2 frames. B pressed during a walk runs from the next tile |
| Turn | 6 | The key held is another direction. The facing changes on the frame after the decision; no step. Still held on the frame after (7 frames in all), the walk is decided next |
| Bump | 34 | The facing direction, into a blocked tile. The player stays; held, the bump repeats every 34 frames |

So a held walk takes 16 frames a tile with no standing frame between tiles, and a 1-frame press in the facing direction
walks a whole tile, while a press of 6 frames or less in another direction only turns.

**Several keys held**: up wins over down, down over left, left over right.

The player's record in the state (a heap address, only for states from `make_states.py`'s run): facing at 0x022A1A40
(0 up, 1 down, 2 left, 3 right), the tile x and z at 0x022A1A70 and 0x022A1A78, the position in 20.12 at 0x022A1A88
and 0x022A1A90, and a motion's counter at 0x022A1B12 (first seen as 7 for a walk, 2 for a turn and 16 for a bump, down one
every 2 frames). `make_states.py`'s tile words (0x021C5CE6, 0x021C5CEE) follow the drawn position instead: they change halfway
through a step.

## In the engine

- `src/sim/field.*`: the state (`sim::FieldState`: zone, tile x and z on the zone's grid, height y in 20.12, facing,
  motion, the motion's frame and length, frames so far), saved and loaded whole (versioned, checksummed). The world
  (`sim::FieldWorld`) answers from the ROM, once read and then kept: a tile's permission word, the ground's height at
  a tile's middle, the zone of a tile's cell, the warp on a tile and a warp's fields. `sim::position` gives where to
  draw the player (20.12 from the grid's corner), for the zone viewer later.
- `scripts/field/step.lua`: the movement rules in Lua over that state ([scripting.md](../design/scripting.md)), with
  the world's answers as host functions. `scripts/field/timing.lua`: the frames each motion takes, from [Timings](#timings).
- The rules as they stand: a press in a new direction turns in place; a press in the facing direction
  walks (runs with B) one tile, unless the tile is blocked (off the grid, or bit 15 set and no warp), when the player
  bumps; on arriving, the zone becomes the cell's zone, the height that of the plate under the tile's middle nearest
  the old height, and a warp on the tile moves the player to its target zone's arrival warp. A warp to 0xFFF
  ("elsewhere") is not followed. Each motion decides on one frame and ends `timing.lua`'s length later; the next is
  decided on the frame after, so the engine's frames match [Timings](#timings) (`tests/field_test.cpp` replays
  `field_timing.py`'s cases). Turning, walking, running, bumping and input are as the harness shows; blocking, heights,
  arrival and warps are guesses.
- Heights: block-local, the tile's middle at ((tile × 16 + 8) − 256) units from the block's centre, rows by z
  (maps.md, both guesses). The grid's height plane is not applied (its units are unknown).

## Questions

For the harness, from `grass-jit.dst` (harness-rng's state, standing in the overworld). The player's record is in
[Timings](#timings).

1. ~~Walking~~, 2. ~~Running~~, 3. ~~Turning~~, 4. ~~Bumping~~, 5. ~~Between steps~~: answered in
   [Timings](#timings). Still open from them: whether a run can start on a tile entered by a turn, and the bump's
   sound and drawing.
6. **Blocking**: clear bit 15 under a wall and walk through it (maps.md's question); which behaviour bytes block
   too (water, ledges, one-way tiles) and which change movement (ice, sand, tall grass).
7. **Heights**: the player's y on a slope and on a bridge; which plate wins where they overlap; the grid's height
   plane and its unit.
8. **Warps**: whether stepping onto a warp's tile or pressing into it moves the player; where they stand and face on
   arrival; what 0xFFF leads to; the frames a warp takes (fade).
9. **Zones by cell**: when walking across the outdoor grid, the frame the zone changes.
10. ~~Input~~: answered in [Timings](#timings).
