# The map block's kinds in the field

What the game does is in [map-blocks](../re/map-blocks.md); this page is how our code does it. Kinds 1, 5 and 7 are
made in the field's rules ([field-movement](../re/field-movement.md)) and 9 is the Distortion World's
([distortion-world](distortion-world.md)). This page covers the gyms' kinds as they are made: so far kinds 2, 3 and 4.

## State

The block's kind and data are the scripts' state, as the commands set them (`ScriptState::hearthomeBlock` for kind 2,
from 369; `ScriptState::mapBlockBits` for kind 3, from 371). The field adds what a ride under way needs, in
`FieldState`, saved with it:

| Field | Meaning |
|---|---|
| `liftRide` | the Canalave Gym's lift being ridden, and the frames since it started |

A zone change ends a ride.

## Kind 2: the Hearthome Gym

`darkSight(world, field, scripts)` (`src/sim/map_block_dark.cpp`): the first person in order with sight kind 1 or 2,
1 or 2 tiles ahead of the player the way the player faces, with the line back to the player open (`FieldWorld::stops`,
as the ordinary sight tests it), and its trainer not beaten. It looks back the player's way. `Game::trainerSight`
asks it only when the ordinary sight finds no one and the block has kind 2; a sighting is taken as one trainer's.
`play_test` checks zone 89: the trainer at (12, 7) sees the player below it facing up, and does not see them facing
down. The lift (370's ride) is not made (O110).

## Kind 3: the Canalave Gym

`sim::map_block` (`src/sim/map_block.*`) holds the gym's tables, read from overlay 8 once (`readCanalave`): the 24
lifts (their way, both ends and floors) and the four floors' wall grids.

- `liftAt(gym, bits, field)`: the lift whose end for its bit is the player's tile and height in tiles.
- `startRide(field, bits, lift)`: flips the lift's bit and starts `liftRide`.
- `rideFrame(gym, bits, field)`: one frame. A rise moves the height 0.5 tile on every second frame, a slide the x or
  z one tile on every fourth, toward the end the bit now names; at the end the ride is cleared.
- `blocks(gym, y, x, z)`: the wall grid of the floor `y` is on (tiles / 10), in place of the map's collision; off the
  grid or past floor 3 blocks.

## Kind 4: the Veilstone Gym

`readVeilstone` reads the 9 bags that move, the 11 that do not (their z less 2, as the objects hold it) and the rail
grid from overlay 8 (`src/sim/map_block_bags.cpp`).

- `slideLength(gym, from, way)`: the tiles a bag slides: none when its rail tile keeps it; then on until a wall, the
  grid's edge or a fixed bag is next, or it reaches a Stop tile.
- `slideEnds(tiles)`: the frames from the push to the bag's new tile; the player is held `kSlideAfter` more.

## Hooks in play's step

`Game::liftStep` runs in place of the field's step while `liftRide` runs (the pad is not read), and asks for sound
0x61A at its end. `Game::liftAfter`, after a walk or run ends on a new tile with no script running, starts the ride
of a lift there and asks for sound 0x611. Both act only while the scripts' state holds kind 3's bits.

## Not made

- The walls in the field's rules: the step still asks the map's collision, which refuses the step onto lift 1 at
  (11, 13) that the gym's grid allows, so play cannot reach a lift yet. They wait for the field's rules to take the
  grid (a host function and an input, as the walkways have).
- The height: the field's step puts the player back on the map's ground after a step; in the gym the floors are not
  the map's, and the player keeps the height a lift gives.
- The floors' and lifts' drawing (the floors above the player hidden).
- Kind 4 in play: the push (a step toward a bag that moves), the bag's object moved, and the player held. They need
  the field's rules, as the boulders' push has them.
- The 0x59 refusal, which the gym's walk never reaches (re, Kind 3).
