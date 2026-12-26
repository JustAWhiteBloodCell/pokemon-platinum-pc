# The map block's kinds in the field

What the game does is in [map-blocks](../re/map-blocks.md); this page is how our code does it. Kinds 1, 5 and 7 are
made in the field's rules ([field-movement](../re/field-movement.md)) and 9 is the Distortion World's
([distortion-world](distortion-world.md)). This page covers the gyms' kinds as they are made: so far kinds 2, 3 and 4.
Kinds 3 and 4 play in play.

## State

The block's kind and data are the scripts' state, as the commands set them (`ScriptState::hearthomeBlock` for kind 2,
from 369; `ScriptState::mapBlockBits` for kind 3, from 371; `ScriptState::veilstoneBlock` for kind 4, from 372). The
field adds what a ride or a slide under way needs, in `FieldState`, saved with it:

| Field | Meaning |
|---|---|
| `liftRide` | the Canalave Gym's lift being ridden, and the frames since it started |
| `bagSlide` | the Veilstone Gym's bag being pushed: the person, the way, the tiles, and the frames since the push |

A zone change ends a ride and a slide. On a warp to another zone `Game::enterZone` empties the whole block
(`script::emptyMapBlock`) before the zone's own set-up command runs, as the game does
([map-blocks](../re/map-blocks.md), Leaving). A walk over a border keeps it.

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

The field's rules take the walls as the walkways are taken: play gives `FieldWorld::useCanalaveWalls` the gym's
`blocks`, and the rules' input `canalave` is 1 in zone 35 (`kCanalaveGym`) while 371's bits are set. Then
`blocked` in `scripts/field/step.lua` asks the host function `canalave_blocks(x, z, y)` at the player's height in
place of the map's collision, and `ground` keeps the player's height. `play_test` (`canalaveLift`) walks from (11, 14) up onto lift 1, rides to 10 tiles, steps left
to (10, 13) and is refused (9, 13), as `map_block_canalave.py` saw.

`gymModels(gym, bits, field)` lists the floors and lifts to draw at the player's height, and
`PlayDrawing::drawGymModels` (`src/apps/play_drawing_canalave.cpp`) draws them with the zone's textures.

## Kind 4: the Veilstone Gym

`readVeilstone` reads the 9 bags that move, the 11 that do not (their z less 2, as the objects hold it) and the rail
grid from overlay 8 (`src/sim/map_block_bags.cpp`).

- `slideLength(gym, stacks, from, way)`: the tiles a bag slides: none when its rail tile keeps it; then on until a wall,
  the grid's edge or a stack is next, or it reaches a Stop tile. `stacks` are the fixed bags still among the people.
- `slideEnds(tiles)`, `swingEnds(slide)`, `pushEnds(slide)`: the frames from the push to the bag's new tile, to the end
  of its swing, and to the player being free.
- `placeBags(gym, field, block)`: while kind 4 is set, the 20 bags are people of id 0xFD and look 0x2000, facing up,
  the fixed ones first, at the tables' tiles and the player's height, as the game makes them (`confirmed` by a
  harness dump of zone 133's records); their event indices are ours, from 0x8000. They block the player as people do.
  Taken away when the kind is not set.
- `bagPush(gym, field, way)`: the push: the player stands still facing `way`, the pad held that way, and a bag that
  moves is ahead. With no tiles to slide the bag only swings.
- `slideFrame(field)` (`src/sim/map_block_push.cpp`): one frame of the push, and its sounds: the bag's person moves to
  its new tile at `slideEnds`, and a stack past it leaves the people when its breaking is over.
- `bagPose(slide)`, `brokenStack(field)`, `bagCamera(slide)`: the bag's place and swing frame, the breaking stack's
  frame, and how far the camera is from the player (`cameraPosition` adds it). All follow from the push's frame.

`PlayDrawing::drawBags` (`src/apps/play_drawing_bags.cpp`) draws the models of [map-blocks.md](../re/map-blocks.md),
What draws them, on the bags' people, loading each model and swing when first shown.

## Hooks in play's step

`Game::liftStep` runs in place of the field's step while `liftRide` runs (the pad is not read), and asks for sound
0x61A at its end. `Game::liftAfter`, after a walk or run ends on a new tile with no script running, starts the ride
of a lift there and asks for sound 0x611. Both act only while the scripts' state holds kind 3's bits.

`Game::bagStep` runs in place of the field's step while `bagSlide` runs, and starts it when `bagPush` finds a push
with no script running. `Game::liftAfter` places or takes away the bags after each step; they stand in zone 133 alone, so a state that an
older build kept with bags in another zone loses them (`play_test`, `bagsStay`). `play_test` (`bagPush`)
pushes the bag at (16, 10) right from (15, 10) in zone 133: it is on (18, 10) 93 frames after the push's first frame,
and the player is free 104 frames later, on its own tile, with the stack at (19, 10) gone, as `map_block_bags.py`
measured.

## In a save

`script::mapBlockBytes` and `takeMapBlock` (`src/script/map_block_bytes.*`) turn the state into the save's 0x24 bytes and
back; the bytes count only in a zone whose entry sets that kind, and with every value in range. A start from a save
(`Game::startPlace`, `src/apps/play_start.cpp`) runs no entry script, as the game:

| The save | Play |
|---|---|
| Its zone's block | takes it, and the saved height: in the Canalave Gym as it is, on a lift of 603 the lift's, else the ground nearest to it |
| No block, or one out of range, in the Pastoria, Canalave, Veilstone or Sunyshore Gym | enters the zone again at the way in, since the saved tile may be a wall there |
| The same in the other zones | enters the zone again on the saved tile |
| In the Canalave Gym, a height off its floors or a tile inside a wall | the way in |

Play wrote saves without the block and with height 0 until this was made. Not kept: where the Veilstone Gym's bags were
pushed to, and the Distortion World's words and heights. `play_test` (`savedPlaces`) and `map_block_test` (`blockBytes`)
check it.

## Not made

- Kind 4: the player's push action (steps on the spot).
- The 0x59 refusal, which the gym's walk never reaches (re, Kind 3).
