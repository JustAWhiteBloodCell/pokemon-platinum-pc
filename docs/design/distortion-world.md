# The Distortion World

How the engine plays the Distortion World's field (zones 573-583), which the game runs in its own map code, overlay 9.
What the game does, with evidence, is in [docs/re/distortion-world.md](../re/distortion-world.md); this page is how
our code does it. Status: the data is read (`src/formats/tornworld.*`); the simulation below is planned, not built.

## What play lacks today

The scripts of these zones play: every command they use has a meaning (script-commands/700-799.md and 800-899.md).
What stops the story is the field side the overlay adds to the walk:

- **Step triggers and sequences.** Most of the story's counter, variable 0x4055, is set by sequences that a step on a
  trigger tile starts, not by the zones' scripts. `FieldWorld::trigger` reads only event files, and only zone 573 has
  one, so play stops at 0x4055 = 1.
- **Planes.** In zones 574-577 and 583 the player walks on walls and a ceiling. Where the player may step there comes
  from the regions' grids, not the map.
- **Plane transitions, the hop on 0x5A-0x5D, the lifts between zones, and the fixed spots** in 581 and 582 that are
  the only ways between those zones.

## Parts

| Part | Where | Holds |
|---|---|---|
| Data | `src/formats/tornworld.*` | tw_arc's zone index, regions, transitions and camera areas; tw_arc_attr's grids |
| Overlay tables | `src/sim/distortion_rom.cpp` | the trigger lists and their sequences, the press sequences, the lift table, the fixed spots, read from overlay 9 |
| Simulation | `src/sim/distortion.*` | `distortion::State` and the rules below; no rendering, input or platform |
| Field hooks | play's step (engine-core's `src/apps/play_step.cpp`) | calls into the simulation at the points listed below |
| View | later | the planes' camera turns, the player drawn on a wall, 801's effect, the floating scenery |

## State

Everything the simulation reads is in the one saved state. `FieldState` keeps the player's tile (x and z) and height
(y, 20.12 fixed point, 16 units a tile). In the Distortion World these are the shared space's tile and height: the
trigger rows and the regions use the same numbers. The progress word is `FieldState::distortion` already. The new
state is `distortion::State`, held in `FieldState` and saved with it:

| Field | Meaning |
|---|---|
| `plane` | 1 the normal map; 2 floor, 3 and 4 the walls, 5 the ceiling of a region |
| `region` | the current region's index in the zone's list, or none |
| `flags` | the overlay's own flags, which condition kind 7 tests and op 8 sets |
| `turn` | a plane transition being played: its record and the frame |
| `sequence` | a sequence being played: where it came from (zone and row), the op, the step routine within the op and that routine's counter |
| `ride` | a lift being ridden: its object and the frame |

`plane` and `region` are what the game saves in its kind-9 data (region in bits 25-28). A zone change clears `turn`,
`sequence` and `ride`; a zone outside the Distortion World sets `plane` 1 and `region` none.

## Rules

Each is a function of the state, the input and the ROM's tables, in `distortion::`:

- `next(plane, tile, direction)`: the tile a step goes to, by plane (re, Planes).
- `blocks(zone data, state, tile)`: in planes 2-5, no cell, or bit 15 of the cell, blocks; with the look into another
  region of the same face. `behaviour(...)` gives the cell's low byte.
- `walk(state, input)`: in planes 2-5 the step itself, with the normal walk's timings; play calls it in place of
  `Field::step`. In plane 1 the normal step runs.
- `press(state, direction)`: before the step, on each direction press: a transition on the player's tile whose key
  is the direction starts `turn`; zones 577's and 579's press sequences start `sequence`. Either uses up the press.
- `frame(state, scripts)`: one frame of whatever runs: `turn` adds its move / frames to the position each frame and,
  at the end, sets the region, the plane and the facing; `sequence` runs its op's step routines; `ride` moves the
  player to the zone above or below. While one runs, the pad is not read.
- `afterStep(state, scripts)`: after a walk ends on a tile, in the game's order: a lift on the tile, the zone's step
  triggers (the first row on the tile whose condition holds starts its sequence), then the fixed spots, which start a
  zone script.

### Sequences

A sequence is a list of ops, each a list of step routines that return stay, next or done (re, Sequences). One handler
per op, in a table by op number, each with its own small state in `sequence`. The ops the story needs first:

| Op | Does | Built |
|---|---|---|
| 5 | starts zone script n and waits for it to end | first |
| 6 | sets variable 0x4055 to n | first |
| 9, 3 | sets progress bit n; 17 clears it | first |
| 8 | sets overlay flag n | first |
| 7 | an 801-style effect: drawing, and a wait of its length | as a wait |
| 2 | (arg: zone 575 and a value) | when read |
| 0, 1 | 575's moves between floors | when read |
| 11, 12-16 | moves of objects and the camera; 12-14 also set progress bits | when read |

An op not built fails with its number, as a script command does, so play stops plainly rather than going on wrong.

## Hooks in play's step

In a Distortion World zone, play's step (engine-core's) calls:

1. `frame` first, if `turn`, `sequence` or `ride` runs, and then skips the pad;
2. `press` on a new direction press, before the walk;
3. `walk` in planes 2-5 in place of `Field::step`;
4. `afterStep` where `endStep` asks `FieldWorld::trigger`.

The hop on 0x5A-0x5D in plane 1 belongs to the walk's rules (`scripts/field/step.lua`, field-sim): in map kind 9 the
bike's ramp flag becomes a 3-tile hop.

## Checks

Tests build synthetic zones (a region, a transition, a trigger list) and run the rules on them; with PT_ROM, the
ROM's tables are read whole. Harness checks (re, Harness checks) are run from the story's path into zone 573, never by
command 190.
