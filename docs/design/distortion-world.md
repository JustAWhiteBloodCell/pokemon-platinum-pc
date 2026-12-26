# The Distortion World

How the engine plays the Distortion World's field (zones 573-583), which the game runs in its own map code, overlay 9.
What the game does, with evidence, is in [docs/re/distortion-world.md](../re/distortion-world.md); this page is how
our code does it. Status: the data is read (`src/formats/tornworld.*`); the walk on the planes, the transitions, the
step triggers with every op, the fixed spots, the lifts between zones with their bits and the wall walks are built and
tested on synthetic zones, and play calls them. Not built: the view. Op 2 names a zone, this one or the next, whose
records the field holds (574's only op 2 puts up 575's 0x80); another zone fails. The listed people's records and the
boulder holes hold shared-space tiles: `FieldWorld::listedPerson` takes the zone's origin (`FieldSource::origin`, from
tw_arc's index) off a person's tile and height, and `holeAt` adds it to the tile asked, so the zone below's people
stand off this zone's grid (`distortion_test` checks 579's 0x80 at (18, 34) and the pit beside it). The
harness checks the way in and the first lift (`tools/harness/distortion_lift.py`). 190's tile into these zones and 516's
return point are the shared space's: the script runner takes off the zone's origin (`script::Input::originOf`, which
play fills from the zones' data), as the field keeps the zone grid's tile.

## What play lacks today

The scripts of these zones play: every command they use has a meaning (script-commands/700-799.md and 800-899.md).
The field side the overlay adds (planes, transitions, step triggers and sequences, lifts, wall walks, fixed spots and
the hop) is built; how far play gets with it is in The walk. Of the view the floating floors, the lifts,
the moving platforms, the backdrop and the zone below are.

## Parts

| Part | Where | Holds |
|---|---|---|
| Data | `src/formats/tornworld.*` | tw_arc's zone index, regions, transitions and camera areas; tw_arc_attr's grids |
| Overlay tables | `src/sim/distortion_rom.cpp` | the trigger lists and their sequences, read from overlay 9, with tw_arc's zones |
| Simulation | `src/sim/distortion.cpp`, `distortion_sequence.cpp`; state in `distortion_state.h` | `distortion::State` and the rules below; no rendering, input or platform |
| Floating floors | `src/sim/distortion_floors.cpp`; drawn by `src/apps/play_drawing_floating.cpp` | `floating`: the floors and lifts to draw; `floorDraws`: the generator's draws as they are put up |
| Backdrop | `src/apps/distortion_backdrop.*`, drawn by `PlayDrawing::drawBehind` | the picture and the nine sprites; its angles are the drawing's own, no state. The fog thins far floors, so it shows through them (`render::Fog::alpha`, `render::Screen::under`) |
| Zone below | `distortion::zoneBelow`, `unitsTo` and `floatingBelow`; `assets::join` (`src/assets/zone_join.*`), called by `PlayDrawing::prepare` with `Game::zonesBelow` | one scene of the zone's map and the one below it, moved to its place, and the lower floors |
| Field hooks | `src/apps/play_distortion.cpp`, called from `play_step.cpp` | the simulation at the points listed below |
| The hop in plane 1 | `scripts/field/step.lua` | `Motion::Leap` on 0x5A-0x5D in zones 573-583 (input `distortion`) |
| The walk | `src/apps/pt_walk_distortion.cpp` | play walked from the way in towards Giratina (The walk) |
| View | later | the planes' camera turns, the player drawn on a wall, 801's effect (O274) |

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
| `turn` | a plane transition being played: its record and the frame |
| `sequence` | a sequence being played: where it came from (zone and row), the op, the step routine within the op and that routine's counter |
| `ride` | a lift's ride: the zone it started in, the lift's index in that zone's list, and the frames since the step onto it ended |
| `liftBits` | the lifts' 11 bits; they start at 0x88 (bits 3 and 7), as overlay 9's first setup writes them on 221's way in (`kFirstLiftBits`) |
| `changedFloors` | the groups of floating floors shown or hidden otherwise than the zone's list has them at first |

`plane` and `region` are what the game saves in its kind-9 data (region in bits 25-28). A zone change clears them all,
but for a ride, which goes on into the zone its lift leads to. Op 8 and condition kind 7 use event flags 0x9AE and up,
which the scripts' state keeps.

## Rules

Each is a function of the state, the input and the ROM's tables, in `distortion::`:

- `next(plane, tile, direction)`: the tile a step goes to, by plane (re, Planes).
- `blocks(zone data, state, tile)`: in planes 2-5, no cell, or bit 15 of the cell, blocks; with the look into another
  region of the same face. `behaviour(...)` gives the cell's low byte.
- `walk(state, input)`: in planes 2-5 the step itself, with the normal walk's timings (a turn, a walk, a run with the
  running shoes, a bump) and the hop on 0x5A-0x5D (`Motion::Leap`, 3 tiles); play calls it in place of `Field::step`.
  In plane 1 the normal step runs, with its own hop.
- `press(state, direction)`: before the step, on a decision frame with a direction held: a transition on the
  player's tile whose key is the direction starts `turn` and uses up the press. (The press sequences of zones 577 and
  579 are not built.)
- `frame(state, scripts, start)`: one frame of what runs: `turn` counts its frames and at the last moves the player by
  its move and sets the region, the plane and the facing, and asks for sound 0x647; `sequence` runs its op's step
  routines. While one runs, the pad is not read.
- `afterStep(state, scripts)`, then `spotScript`: after a walk ends on a new tile, the zone's step triggers (the first
  row on the tile whose condition holds starts its sequence), then the fixed spots, which start a zone script.

### Sequences

A sequence is a list of ops, each a list of step routines (re, Sequences). One handler per op, in a table by op
number; `sequence` keeps the op, the routine and a frame counter. A routine returns stay (again next frame), next (the
next routine in this frame), later (the next routine next frame) or done (the next op in this frame).

| Op | Made as | Built |
|---|---|---|
| 0 | the player's 3-tile hop (`Motion::Leap`, walked by `move`); other people's actions fail | the player's hop |
| 1 | a frame, the 12-frame judder, the travel; carrying, the tile moves and `regionAt` picks the region and plane | yes |
| 2, 3 | asks `ScriptState::listedPeople` to put up or take away the person, as 785 and 786 do | yes |
| 5 | starts zone script n (in the frame), then waits until no script runs | yes |
| 6 | sets variable 0x4055 to n | yes |
| 7 | a wait of 1 + the record's life; the effect is not drawn | as a wait |
| 8 | sets event flag 0x9AE + n | yes |
| 9, 17 | sets, clears progress bit n | yes |
| 11 | puts up 582's 0x80, then waits 297 frames | as a wait |
| 12-14 | puts up the person, waits 118 frames, takes it away, sets the two bits, puts up 580's person; 14 faces left | as a wait |
| 15, 16 | show and hide 582's groups of floors on their frames: 269 and 341 in all | as in the harness |
| 4, 10 | the wall walks, started by `wallPress`: the frames, the zone on the frame after the mid target, the tile move and plane at the end; then op 10's walks as a movement list for the field, and op 4's three slides played in the op (`wallSlides`: a tile toward -x at frames 0, 2 and 6, facing right; the field's lists have no slide) | both |

An op not built fails with its number, so play stops plainly rather than going on wrong. The frame counts are the
explainer's reading, but for those the harness has measured (`distortion_scenes.py`, `distortion_planes.py`): ops 0, 1,
11, 12, 13 and 14 and the hop.

## Lifts

`parseLifts` reads overlay 9's lift lists and ride rows (`src/sim/distortion_rom.cpp`); `src/sim/distortion_lift.cpp`
plays them. After a step, `rideLift` starts the ride of a lift on the player's x and z that rides (kind 0 or 1) and
that is placed (`placed`: condition 0xB always, k of 0-10 while bit k of `liftBits` is set), and puts the
player at the lift's height, as the map has no ground under it. `rideFrame` then moves the height a step of the row's
speed every 2 frames from frame 53, for the move over the speed (128 steps for 32 tiles); on the frame after the step
past half the move the zone becomes the one the other end (the lift with the same link) is in, the field's tile taken
to its grid, and the row sets and clears its bits; after the last step the ride ends. A row whose word is not 22 goes
on with the row its word names (`Ride::row`), changing no zone: 576's key 8 rides rows 8 and 9, 64 tiles through 577
to 579. The bits a chain sets and clears are its first row's, the lift's own (row 8 sets 5, which puts up 579's lift
back; row 9 names none, as row 16 does after 579's row 15). That the next row's move starts on the next frame is a `guess`. The game's two late steps as the zone loads
are not kept. The riders
(Giratina's shadow in 573) and the ride's sound are not made.

## Floating floors

A press (`pressFloors`, before `press`) and ops 15 and 16 change the groups; `Game::floating` gives the drawing each
floor and lift, whether it is shown and its place. Opacity and the place in the bobbing are the drawing's own, as
nothing in the simulation reads them, but the generator's draws are the simulation's (`Game::putUpFloors`): at each
start of the field, and as a ride or a wall walk changes the zone. The drawing starts each floor's bobbing by its place
in the list, not by the draw. While a ride goes on its lift is drawn under the player.
580's lift down comes at half the floors' pace once flag 0x977 is on; `lateLiftComes` asks for its sound. A platform of
op 1 is drawn as far on as the op has come (`platformMoved`), and the player it carries with it
(`FieldState::drawShift`).

## Hooks in play's step

In a zone of tw_arc's index, `Game::distortionStep` runs in place of the field's step when:

1. a transition, a sequence or a ride runs: `frame`, and the pad is not read;
2. no script runs, the player stands on a decision frame and a direction is held: `press`, then `wallPress`, which may
   use the frame;
3. the plane is 2-5: `walk`.

Otherwise the field's step runs as anywhere else. After `endStep`, `Game::distortionAfter` clears the Distortion World's
state on a zone change but for a ride or a wall walk, and after a step to a new tile starts a lift's ride, or else runs
`afterStep` and the fixed spots. `enterFrom` takes a ride's or a wall walk's zone change as a walk across the border,
not a warp.

The hop on 0x5A-0x5D in plane 1 is in the walk's rules (`scripts/field/step.lua`): with the rules' input
`distortion` (1 in zones 573-583, `kFirstZone` to `kLastZone`), a walker facing such a tile the way it names leaps
3 tiles over it, blocked or not, as `Motion::Leap` in 47 frames (planes 2-5's `kHopFrames`). `play_test`
(`distortionHop`) hops from grid (19, 39) of zone 573 over (19, 40) and (19, 41) to (19, 42), the zone's first
trigger, landing 47 frames after the hop starts, and the trigger's script starts the next frame. The game's takes 48
frames there too (`tools/harness/distortion_planes.py`). In every plane the player is drawn raised by `leapHeight`, and `AudioCues` plays the landing's
sound. Zone 573's map has ground heights on only 111 of its tiles, so the player's height
there, which the triggers compare, is also open (asked of the explainer).

`play_test` checks zone 581's trigger in play: with 0x4055 at 8, a step onto grid (10, 44) starts script 4 and, when
it ends, sets 0x4055 to 9. It checks 573's lift too: a step down from grid (19, 43) rides into 574, the zone changing
182 frames after the step ends and the ride ending 307 frames after, on (40, 257, 54) of the shared space, as the
harness measured.

## The walk

`pt_walk_distortion ROM` walks the zones in play from 221's way in (573's grid (19, 43), 0x4055 at 1), without a window
and without a route: from each place play stands still in it tries the four directions, a direction held until the
place changes and then A held and tapped until play stands still again (scenes, sequences, rides). A place where the
story moves on (0x4055, then the progress bits, then a zone further down the chain) is a milestone the search starts
again from; a milestone it cannot leave is banned and the search goes back to the one before. `--from ZONE,X,Z,V`
starts elsewhere with 0x4055 at V. It takes tens of minutes, so it is not a ctest.

The party is one member that knows Strength, so A on a boulder turns it on, with stats of 999 so that Strength wins
581's battle with Cyrus, which the walk fights; a place includes where the zone's boulders stand, and the progress
bits count by how far on they are (a boulder sunk in 579 or a hole filled in 580 adds one).

On the US ROM (2026-12-19), from the start in one run of 31,349 places and 28 milestones, it reaches Giratina (0x4055 13 in 582) in play: 573's scene (2), the lift into 574 and its
scenes (3, 4), 575's platforms and lift, 576's scene after the hop (6), 579 through 576's lift at (49, 22); there the
three boulders, the loop the first lift bits open (579's lift up to 577, 577's up to 576's lower-right part, its lift
down to 577's right side, across 577's void floor, the wall walk down into 579's right side) for the third scene and
boulder; 580's three holes, 134 talked to (7), the lift into 581 (8, 9), Cyrus, and 582's triggers (10-13). Five
faults of the simulation stood in the way, each found by the walk and checked by the harness or the explainer: a
chained ride (576's key 8 to 579), the bits a chained ride sets, the lift bits' first value (0x88), the void (0x15)
of the normal map, which play took for water (the game's test of its ground plates is not made), and the listed
people's height word, which play read in 16ths of a tile, so 581's Cyrus stood far below the player and could not be
talked to (`tools/harness/distortion_581.py`). The run also had the wild check of a step moved after the zone's "no
encounters" test (src/sim/wild_begin.cpp, not yet landed). Without it play refuses the first step onto 577's void:
`--from 577,35,22,6` and a step in any direction fail with "wild: behaviour 0x15 meets Pokémon on water" (2026-12-19).
So the README's overall count keeps the Distortion World out though `pt_story` reports it as "nothing refused"
(one place more than the README): `pt_story` reads trainers, wild tables and script commands, not which tiles the field lets the player
walk on, so it cannot see this refusal. The README's count goes up by one when the reorder lands. The route was not played in the harness end to end; the 580 talk, the first bits and Cyrus's battle were.

The walk found and fixed two faults of the simulation, which `distortion_test` (`platformRegions`) now checks:
a hop in plane 1 (575's op 0) gave the player region 0, which the saved state then refused to load; and a platform's
carry (op 1) kept the old region and plane when the new tile is in no region's box (575's platforms down to height
1, now the normal map) or on a blocked cell of one (now that region).

## Checks

Tests build synthetic zones (a region, a transition, a trigger list) and run the rules on them; with PT_ROM, the
ROM's tables are read whole. Harness checks (re, Harness checks) are run from the story's path into zone 573: 221's own
tail, as `tools/harness/distortion_lift.py` runs it.
