# Field movement

ROM as in [rom.md](rom.md). How the player stands and moves on the field: the tile grid, turning, walking and running,
what blocks a step, the ground's height, crossing zones and warps. Built on [maps.md](maps.md) (permissions, heights,
grids) and [events.md](events.md) (warps).

**Evidence.** Nothing here is from the harness yet: it was held by another session while this was written. The
static claims are checked by `tests/field_test.cpp` with `PT_ROM` set. Every timing and every rule of movement below
is a `guess` until a harness run answers its question ([Questions](#questions)); the engine's placeholders are listed
in [open-items.md](../open-items.md) O25. Timings must come from the harness, never from memory or public lore.

## What is known

- **Warps are in tiles of their zone's grid.** All 1,213 warps of the ROM lie on a block of the grid their zone's
  header names, counting tiles from the grid's top-left corner, 32 a block (`confirmed`, static: `field_test`).
- **Warps on blocked tiles.** 198 of them sit on tiles whose permission bit 15 is set; if bit 15 blocks a step
  (maps.md, a guess), the player must be able to enter those tiles some other way (doors). The rules let a warp's tile
  be entered whatever its bit 15 (`guess`).

## In the engine

- `src/sim/field.*`: the state (`sim::FieldState`: zone, tile x and z on the zone's grid, height y in 20.12, facing,
  motion, the motion's frame and length, frames so far), saved and loaded whole (versioned, checksummed). The world
  (`sim::FieldWorld`) answers from the ROM, once read and then kept: a tile's permission word, the ground's height at
  a tile's middle, the zone of a tile's cell, the warp on a tile and a warp's fields. `sim::position` gives where to
  draw the player (20.12 from the grid's corner), for the zone viewer later.
- `scripts/field/step.lua`: the movement rules in Lua over that state ([scripting.md](../design/scripting.md)), with
  the world's answers as host functions. `scripts/field/timing.lua`: the frames each motion takes, placeholders.
- The rules as they stand (each a guess): a press in a new direction turns in place; a press in the facing direction
  walks (runs with B) one tile, unless the tile is blocked (off the grid, or bit 15 set and no warp), when the player
  bumps; on arriving, the zone becomes the cell's zone, the height that of the plate under the tile's middle nearest
  the old height, and a warp on the tile moves the player to its target zone's arrival warp. A warp to 0xFFF
  ("elsewhere") is not followed. One frame passes standing between two steps.
- Heights: block-local, the tile's middle at ((tile × 16 + 8) − 256) units from the block's centre, rows by z
  (maps.md, both guesses). The grid's height plane is not applied (its units are unknown).

## Questions

For the harness, from `grass-jit.dst` (harness-rng's state, standing in the overworld). First find the player's
record in RAM: walk one tile at a time and search for values that step by one with the tile x and z, then read the
facing, the motion and its counter beside them.

1. **Walking**: frames from a press to the next tile, at 1x; whether the player is ever between frames of a tile
   (the drawn position's steps).
2. **Running** (B held, once running shoes are had): frames per tile; whether a run can start mid-walk.
3. **Turning**: does a tap turn in place, and a hold walk? Frames before a hold in a new direction becomes a walk;
   whether the turn costs frames when held.
4. **Bumping**: what a step into a blocked tile does: frames, facing, and whether the player repeats it while held.
5. **Between steps**: with a direction held, does the next step start on the frame the last ended, or later?
6. **Blocking**: clear bit 15 under a wall and walk through it (maps.md's question); which behaviour bytes block
   too (water, ledges, one-way tiles) and which change movement (ice, sand, tall grass).
7. **Heights**: the player's y on a slope and on a bridge; which plate wins where they overlap; the grid's height
   plane and its unit.
8. **Warps**: whether stepping onto a warp's tile or pressing into it moves the player; where they stand and face on
   arrival; what 0xFFF leads to; the frames a warp takes (fade).
9. **Zones by cell**: when walking across the outdoor grid, the frame the zone changes.
10. **Input**: which axis wins when two directions are held.
