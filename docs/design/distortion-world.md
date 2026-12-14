# The Distortion World

How the engine plays the Distortion World's field (zones 573-583), which the game runs in its own map code, overlay 9.
What the game does, with evidence, is in [docs/re/distortion-world.md](../re/distortion-world.md); this page is how
our code does it. Status: the data is read (`src/formats/tornworld.*`); the walk on the planes, the transitions, the
step triggers with ops 5, 6, 8, 9 and 17, and the fixed spots are built and tested on synthetic zones, and play calls
them. Not built: the lifts, the press sequences of zones 577 and 579, the other ops, and the view. Nothing is checked
in the harness yet.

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
| Overlay tables | `src/sim/distortion_rom.cpp` | the trigger lists and their sequences, read from overlay 9, with tw_arc's zones |
| Simulation | `src/sim/distortion.cpp`, `distortion_sequence.cpp`; state in `distortion_state.h` | `distortion::State` and the rules below; no rendering, input or platform |
| Field hooks | `src/apps/play_distortion.cpp`, called from `play_step.cpp` | the simulation at the points listed below |
| The hop in plane 1 | `scripts/field/step.lua` | not yet: `Motion::Leap` on 0x5A-0x5D in zones 573-583 |
| View | later | the planes' camera turns, the player drawn on a wall, 801's effect, the floating scenery |

## State

Everything the simulation reads is in the one saved state. `FieldState` keeps the player's tile on the zone's grid (x
and z) and height (y, 20.12 fixed point, 16 units a tile). The shared space's tile, which the trigger rows and the
regions use, is that tile and the height in tiles moved by the zone's origin (`distortion::tileOf`). The progress word
is `FieldState::distortion` already. The new state is `FieldState::distortionField`, a `distortion::State`, saved with
it:

| Field | Meaning |
|---|---|
| `plane` | 1 the normal map; 2 floor, 3 and 4 the walls, 5 the ceiling of a region |
| `region` | the current region's index in the zone's list, or none |
| `flags` | the overlay's own flags, which condition kind 7 tests and op 8 sets |
| `turn` | a plane transition being played: its record and the frame |
| `sequence` | a sequence being played: where it came from (zone and row), the op, the step routine within the op and that routine's counter |

`plane` and `region` are what the game saves in its kind-9 data (region in bits 25-28). A zone change clears all but
`flags`. A lift's ride will add its own field.

## Rules

Each is a function of the state, the input and the ROM's tables, in `distortion::`:

- `next(plane, tile, direction)`: the tile a step goes to, by plane (re, Planes).
- `blocks(zone data, state, tile)`: in planes 2-5, no cell, or bit 15 of the cell, blocks; with the look into another
  region of the same face. `behaviour(...)` gives the cell's low byte.
- `walk(state, input)`: in planes 2-5 the step itself, with the normal walk's timings (a turn, a walk, a run with the
  running shoes, a bump) and the hop on 0x5A-0x5D (`Motion::Leap`, 3 tiles); play calls it in place of `Field::step`.
  In plane 1 the normal step runs; the hop there is not made yet.
- `press(state, direction)`: before the step, on a decision frame with a direction held: a transition on the
  player's tile whose key is the direction starts `turn` and uses up the press. (The press sequences of zones 577 and
  579 are not built.)
- `frame(state, scripts, start)`: one frame of what runs: `turn` counts its frames and at the last moves the player by
  its move and sets the region, the plane and the facing, and asks for sound 0x647; `sequence` runs its op's step
  routines. While one runs, the pad is not read.
- `afterStep(state, scripts)`, then `spotScript`: after a walk ends on a new tile, the zone's step triggers (the first
  row on the tile whose condition holds starts its sequence), then the fixed spots, which start a zone script.

### Sequences

A sequence is a list of ops, each a list of step routines that return stay, next or done (re, Sequences). One handler
per op, in a table by op number, each with its own small state in `sequence`. The ops the story needs first:

| Op | Does | Built |
|---|---|---|
| 5 | starts zone script n (in the frame), then waits until no script runs | yes |
| 6 | sets variable 0x4055 to n | yes |
| 9 | sets progress bit n; 17 clears it (its second routine is not read) | yes |
| 8 | sets overlay flag n | yes |
| 3 | sets progress bit n at its end | when read |
| 7 | an 801-style effect: drawing, and a wait of its length | when read |
| 2 | (arg: zone 575 and a value) | when read |
| 0, 1 | 575's moves between floors | when read |
| 4, 10, 11, 12-16 | moves of objects and the camera; 12-14 also set progress bits | when read |

Each op's step routines return stay (again next frame), next (the next routine, this frame) or done. An op not built
fails with its number, so play stops plainly rather than going on wrong. Each routine's frame count is the explainer's
reading, not measured.

## Hooks in play's step

In a zone of tw_arc's index, `Game::distortionStep` runs in place of the field's step when:

1. a transition or a sequence runs: `frame`, and the pad is not read;
2. no script runs, the player stands on a decision frame and a direction is held: `press`, which may use the frame;
3. the plane is 2-5: `walk`.

Otherwise the field's step runs as anywhere else. After `endStep`, `Game::distortionAfter` clears the Distortion
World's state on a zone change, and after a step to a new tile runs `afterStep` and the fixed spots.

The hop on 0x5A-0x5D in plane 1 belongs in the walk's rules (`scripts/field/step.lua`): in zones 573-583 a walker
facing such a tile the way it names leaps 3 tiles over it, blocked or not. It is not made yet (the rules' state does
not take `Motion::Leap` yet), and the story needs it at once: zone 573's first trigger, grid (19, 42), is reached by the
hop over (19, 40) and (19, 41). Zone 573's map has ground heights on only 111 of its tiles, so the player's height
there, which the triggers compare, is also open (asked of the explainer).

`play_test` checks zone 581's trigger in play: with 0x4055 at 8, a step onto grid (10, 44) starts script 4 and, when
it ends, sets 0x4055 to 9.

## Checks

Tests build synthetic zones (a region, a transition, a trigger list) and run the rules on them; with PT_ROM, the
ROM's tables are read whole. Harness checks (re, Harness checks) are run from the story's path into zone 573, never by
command 190.
