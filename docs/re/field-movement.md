# Field movement

How the player stands and moves on the field: the tile grid, turning, walking and running, what blocks a step, the
ground's height, crossing zones and warps. ROM as in [rom.md](rom.md); each section names its runs.
Built on [maps.md](maps.md) (permissions, heights, grids) and [events.md](events.md) (warps).

**Evidence.**

| Claims | Confidence | Evidence |
|---|---|---|
| Timings: the frames of a walk, a run, a turn and a bump, the pad's parity in `grass-jit.dst`, keys during a walk, several keys held | `confirmed` | `tools/harness/field_timing.py` replays them from `grass-jit.dst` and checks the frames |
| Static claims | | `tests/field_test.cpp` with `PT_ROM` set |
| Blocking, heights, warps and zones, where no section names a run | `guess` | until the harness answers their questions ([Questions](#questions)); open-items.md O25 lists what is left |

## What is known

| Fact | Confidence | Evidence |
|---|---|---|
| **Warps are in tiles of their zone's grid.** All 1,213 warps of the ROM lie on a block of the grid their zone's header names, counting tiles from the grid's top-left corner, 32 a block | `confirmed`, static | `field_test` |
| **Warps on blocked tiles.** 198 of them sit on tiles whose permission bit 15 is set. If bit 15 blocks a step (maps.md, a guess), the player must be able to enter those tiles some other way (doors) | | |
| The rules let a warp's tile be entered whatever its bit 15 | `guess` | |

## Timings

All `confirmed` on Route 201, open ground, at 1x, by `field_timing.py` unless a row says otherwise. A frame number
counts from the first frame whose input the game sees.

### The pad

| Fact | Evidence |
|---|---|
| **The pad is read every other frame.** A press held for one frame is seen on one parity and lost on the other | `field_timing.py` |
| In `grass-jit.dst` the odd frames after the load are read | `field_timing.py` |
| In the rival's house state the even ones are read | `field_timing.py`: a press on frame 4 walks, on frame 5 nothing |
| **Several keys held**: up wins over down, down over left, left over right | `field_timing.py` |

Every motion below lasts an even number of frames, so decisions stay on the read frames.

### Motions

The player moves in **motions**, each decided on one frame from the keys held on that frame. While one runs, the keys
are not read: a direction pressed and let go during a walk does nothing. When it ends, the next is decided on the
following frame.

| Motion | Frames from one decision to the next | When | Details |
|---|---|---|---|
| Walk | 16 | The key held is the facing direction | The tile changes 15 frames after the decision |
| Run | 8 | As a walk, with B held, once running shoes are had (the state has them) | B pressed during a walk runs from the next tile |
| Turn | 6 | The key held is another direction | The facing changes on the frame after the decision; no step. Still held on the frame after (7 frames in all), the walk is decided next |
| Bump | 34 | The facing direction, into a blocked tile | The player stays; held, the bump repeats every 34 frames |

So:
- a held walk takes 16 frames a tile, with no standing frame between tiles;
- a 1-frame press in the facing direction walks a whole tile;
- a press of 6 frames or less in another direction only turns.

The drawn position, `confirmed` by `field_timing.py` on Route 201 (a tile is 0x10000 in the position words):

| Motion | Drawn position |
|---|---|
| Walk | moves 1/8 tile every 2 frames |
| Run | moves 1/4 tile every 2 frames |

### The player's record

A heap address, only for states from `make_states.py`'s run.

| Field | Address | Values | Evidence |
|---|---|---|---|
| Facing | 0x022A1A40 | 0 up, 1 down, 2 left, 3 right | `field_timing.py` |
| Tile x | 0x022A1A70 | | `field_timing.py` |
| Tile z | 0x022A1A78 | | `field_timing.py` |
| Position, 20.12 | 0x022A1A88 and 0x022A1A90 | x and z; at rest tile × 0x10000 + 0x8000, the tile's middle | `field_timing.py` |
| A motion's counter | 0x022A1B12 | first seen as 16 for a bump, down one every 2 frames | `field_timing.py` (the bump's 16 and its 34-frame repeat) |
| A motion's counter, first value | 0x022A1B12 | 7 for a walk, 2 for a turn | `field_timing.py` |
| `make_states.py`'s tile words | 0x021C5CE6, 0x021C5CEE | follow the drawn position instead: they change halfway through a step (walk frame 9 of 2-16, run 5 of 2-8, going right on Route 201) | `field_timing.py`; walking up in the rival's house the word changed on frame 14 of 4-18, not halfway (one run) |

## Surfing

`confirmed` by `tools/harness/script_surf.py`, from the test-bed script, the player put on the water of Twinleaf's pond
by command 192 ([script-commands/100-199.md](script-commands/100-199.md), Command 192):

| Fact | Value |
|---|---|
| A step on the water while surfing | 8 frames, against a walk's 16 |
| A step back onto the bank (behaviour 0x10 to a tile of behaviour 0) | 16 frames |
| The player's state | 2 while surfing; 0 the frame after the player is on the bank |

`likely`, the explainer's reading:

| Fact |
|---|
| Water is behaviours 0x10-0x15, 0x19, 0x22, 0x2A, 0x50-0x53, 0x73, 0x78 and 0x7C; the last three only away from a bridge |
| A walker bumps into water |
| A surfer steps onto water, or hops onto any other tile it could walk onto |
| While surfing, a step's speed does not depend on the running shoes |

In the engine (`scripts/field/step.lua`, `FieldState::ride`):
- a walker bumps into the water behaviours;
- a surfer's step onto water takes `FRAMES.surf` (8 frames a tile, as a run);
- a surfer's step onto a tile a walker could enter is the hop (`Motion::Hop`, 16 frames), after which the player walks
  again the frame after;
- 192's ask (`surfAsked`) makes the player surf at once and hop onto the faced tile, on it 16 frames later, as the
  harness shows;
- bridges (0x73, 0x78 and 0x7C) count as water only for a player not on the bridge ([Bridges](#bridges)).

## Bridges

The deck of a bridge has the behaviours 0x71-0x7D, and each of its ends 0x70. The game tells a player on a bridge from
one under it by a bit of the player's object: 0x10000000 of its status word. Evidence: `tools/harness/field_bridges.py`,
Routes 208 and 210, zones 354 and 363, unless a row names another.

| Fact | Confidence | Evidence |
|---|---|---|
| The bit tells a player on a bridge from one under it | `confirmed` | `field_bridges.py` |
| A step onto an end sets the bit, as the step begins | `confirmed` | `field_bridges.py` |
| The bit stays along the deck | `confirmed` | `field_bridges.py` |
| A step onto any other tile clears it | `confirmed` | `field_bridges.py` |
| Warping onto 0x71 does not set it | `confirmed` | `field_slope_pull.py` ([The bicycle](#the-bicycle)) |
| With the bit, the player walks over the deck's tiles of 0x73. With the bit cleared in memory half way, the player bumps at the first of them, as at water | `confirmed` | `field_bridges.py` |
| 0x78 and 0x7C are the same as 0x73 | `likely` | the explainer's reading |
| Without the bit, the narrow planks (0x76-0x7D) stop nobody: on Route 210 the player walks and rides west under the plank at x 501, the only way to Celestic Town | `confirmed` | `field_bridges.py` |
| With the bit, on foot the player bumps at the first plank, and on the bike rides along it | `confirmed` | `field_bridges.py` |

What lies over what is the ground's height alone (Heights).

The explainer reads (`likely`, not run):
- the move test does not read the bit;
- Surf is refused on a bridge (the rods are: [Fishing](#fishing));
- every person's object has the bit;
- the bit is in the saved status word.

In the engine:
- `FieldState::onBridge` is the player's bit. `arrive` in `scripts/field/step.lua` sets and clears it, at the step's
  end.
- `water`, `barred`, `across` and the Cycling Road's pull read it, and so does the offer of Surf.
- The save keeps it in the player's record ([saves.md](saves.md)).
- With the ROM, `field_test` crosses every straight run of deck between two ends in the ROM by the rules (the planks
  on the bike), walks Route 208 from Mt. Coronet's exit to Hearthome City's gate, and passes under Route 210's plank.

The bridges, by zone:

| Kind | Zones |
|---|---|
| With an end (0x70), so with the mark | Routes 205 (347), 206 (350), 207 (353), **208 (354)**, **210 (363)**, 211 (365), 212 (371), 215 (382), 216 (383), 225 (400), 227 (403) and 228 (406), Sunyshore City (150), Victory Road (244), Sendoff Spring (267) and Wayward Cave (285) |
| With plain deck (0x71) and no end, which needs no mark | Routes 205 (349), 209 (356) and 218 (388), Canalave City (33), the Fight Area (188), Iron Island (288), Celestic Town (442) and the Resort Area (457) |

- `field_test` gets to every tile of each on foot, but for the planks.
- The two in bold are on the story's way: 208's must be walked over to Hearthome City, 210's passed under to Celestic
  Town. Whether the story needs any of the others was not checked.

## The bicycle

`confirmed` by `tools/harness/field_bike.py` unless a row says otherwise: from the test-bed script, a 190 warp to
Twinleaf below the house's door, then `200 1` (script-commands/200-299.md, Command 200), and the player's map object
traced each frame.

### Records

| Record | Offset | Meaning |
|---|---|---|
| The player record (the field system + 0x3C) | +0x1C | the state word: 1 on the bike |
| The player record | +0x24 | the speed level |
| The player record | +0x38 | a pointer to the gear, a u16 of the save (block 0 + 0x130C, section 6 + 0x8C) |
| The map object (the record + 0x30) | +0x10 | the look: 0x15 on the bike for the boy |
| The map object | +0x58 and +0x60 | the tile |
| The map object | +0x70 and +0x78 | the position in 16.16, which moves every other frame |

### Gears and pace

| Case | What happens | Confidence |
|---|---|---|
| A new B press on the bike | switches the gear, 0 to 1 and back; B does not run | `confirmed` |
| B on behaviours 0xD7 and 0xD8 | keeps the gear; sounds 0x61C and 0x619 for the two gears | `likely`, the explainer's reading; not run |
| Gear 0, the one a new save starts in | a tile every 6 frames, the level 2 while moving. Let go, the bike stops at the tile's end and the level is 0 | `confirmed` |
| Moving in either gear, another direction held | takes the next tile that way at the same pace, with no turn | `confirmed` |
| From standing, another direction | turns first, as on foot | `confirmed` |

Gear 1 (`confirmed`):
1. From standing the level turns 1, and the tile comes 12 frames later.
2. Held, each tile raises the level by one up to 3, the tiles 8, 6, then 4 frames apart.
3. Let go at the top, the bike rolls a tile in 6 frames (level 2) and one in 8 (level 1), then stands at level 0.
4. Held again while rolling, it goes on from the level it has: from level 1, tiles 8, 6, then 4 apart.

A few tiles came a frame early or late (5 and 3 for 4), as the game's frames slip; the sums keep the pace.

**The first tile from standing** comes by the parity of the press, as the pad is read every other frame
([Timings](#timings)). `confirmed` by `field_bike.py`, right held after a wait of 1-4 frames:

| Mode | Frames to the first tile |
|---|---|
| On foot | 16 or 17 |
| Gear 0 | 6 or 7 |
| Gear 1 | 12 or 13 |

All three come a frame later on the same parity. The engine's starts agree on its own parity (`play_test`,
`triggerRunAndBike`).

### The Bicycle on Y

`confirmed` by `tools/harness/field_bicycle.py`:

| Case | What happens |
|---|---|
| The registered item | save section 3's word at +0x770, 0 in a new game's house |
| The Bicycle (item 450) registered, Y in Twinleaf | runs the Bicycle's check (0x02068948) and gets on; Y again gets off |
| Nothing registered | Y runs item 0's routine (0x02068EFC) instead: bank 7 entry 99, the message that a key item can be registered (the explainer's name) |
| Flag 0x979 set | Y does nothing |
| In the house, or in Twinleaf with bit 12 of its zone header's u16 +0x16 cleared | the check refuses: the refusal (0x020692E4) runs and the player stays on foot. The player is held through three presses of B 60 frames apart and walks after the fourth (the message takes several boxes) |

### Warps on the bike

`confirmed` by `tools/harness/field_bike_zone.py`, on the bike in Twinleaf in gear 1, then into another zone:

| The new zone | After the warp |
|---|---|
| Without bit 12 of its header's u16 +0x16 (a house, by 190 and by its door; a Pokémon Center, by 190) | on foot, level 0, no music override; the gear stays; out again by the door still on foot |
| With the bit (Mt. Coronet 207 and the gate house 80, by 190) | still on the bike, but the override is 0 and the zone's own music plays |

In the engine: `FieldWorld::enter` takes the rider off, `FieldWorld::entered` ends the music. Not measured: a walk over
a border into a zone without the bit, and when the bike's music comes back for who rides on.

### Tiles the bike does not enter

`confirmed` by `tools/harness/field_bike_tiles.py`, from two open tiles before the tile, right held:

| Tile | Zone | Walking | On the bike |
|---|---|---|---|
| Deep grass (behaviour 3) | 407 | goes through, sound 0x653 on each step | bumps, sound 0x601 every 33 or 34 frames, as a walker's bump |
| Behaviour 0xA4 | 371 | goes through, sound 0x655 on each step | bumps, sound 0x601 every 33 or 34 frames, as a walker's bump |

The explainer reads the same for 0xA5-0xA7, for some tiles of 0x73-0x7C and for another group (`likely`, not run).

### Narrow bridges

`confirmed` by `field_bike_tiles.py`, zone 371:

| Fact |
|---|
| A plank bridge's tiles are 0x7A-0x7D along x and 0x76-0x79 along z, with 0x70 at each end, and no bit 15 |
| Walking, the player reaches the end and bumps at the first plank (0x601) |
| On the bike the player rides onto it and along it, 6 frames a tile in gear 0 |
| On it on the bike, a direction across it, held 40 frames, does nothing at all: no step, no turn, no sound. Plain water beside land gives a bump with 0x601 |

The explainer reads (`likely`, not run) that the game tests a state of the player's object for the bridge, and that
onto a bridge's tile across it is the same. It reads that the Bicycle's check refuses getting off on a bridge's tile
(bank 7 entry 56, `likely`).

### The check, by the explainer

`likely`, the explainer's reading, not run:
- the girl's look on the bike is 0x62 (hers on foot 0x61);
- Y also does nothing in zone 0x1ED;
- getting on stops the player, sets the override 0x480 and its music, the look and the state, the level 0, and plays
  sound 0x618.

The check refuses, in order:
1. a partner (bank 7 entry 111);
2. flag 0x996;
3. the player's bit 8 or a narrow bridge's tile (getting off refused, bank 7 entry 56);
4. then the own tile 3 or 0xA4-0xA7, a zone without the bike's bit, or surfing (bank 213 entry 36, the professor's
   line).

### The Cycling Road's slope

`confirmed` by `tools/harness/field_slope_pull.py`, Route 206, zone 350; the player warped by command 190, 200 for the
bike, 201 for its bit:

| Fact |
|---|
| The road is a bridge: 0x70 at each end and 0x71 between |
| Ridden on over the end, the player's object gets the status bit 0x10000000; warped straight onto 0x71 it does not |
| With that status and 201's bit, on the bike with no direction held, the player goes down a tile every 4 frames, facing down, until a trainer's sight stops it |
| Warped onto the road, nothing pulls |
| Y with the Bicycle, on the bike with 201's bit, runs the check and its refusal, and the player stays on the bike |

By the explainer's reading (`likely`, not run): the pull takes tiles 0x71-0x7D; when the tile below is barred the
player only faces down; the Explorer Kit is refused with the bit too.

### In the engine

`scripts/field/step.lua`, `FieldState::ride`, `fastGear` and `speed`:
- `Ride::Bike`, the gear and the level as above; the lengths in `timing.lua`.
- A bump stops the bike (level 0), a guess.
- The bike bumps into 3 and 0xA4-0xA7 (`NO_BIKE`), rolling or not.
- A narrow bridge's tile (`BRIDGES`) is a wall to a walker. On the bike a direction across it, on it or onto it,
  counts as none (so a rolling bike rolls on along it), and the check gives `CantGetOff` there.
- `FieldWorld::bikeCheck` gives the check's result (`BikeCheck`) from the companion flag, flag 0x996, 201's bit
  (`ScriptState::slopeRide`), the own tile, the zone's bike bit and surfing.
- With 201's bit, on the bike with no direction held on 0x71-0x7D (`PULLED`), the rules pull a player on the bridge
  ([Bridges](#bridges)) down a tile in `FRAMES.pull`, or only turn them down when the tile below is barred.
- `FieldWorld::useBike` gets on with the bike's music or off without it.

Play:
- draws the bike's look (`kBikeLooks`), gives the rules a new B press as `FieldInput::shift`, reads and saves the gear
  with the save, and plays 200's music;
- keeps the registered item in `FieldState::registered`, read from and written to the save (block 0 + 0xDA0);
- Y (`Game::pressItem`) does nothing with flag 0x979 or in zone 0x1ED; with nothing registered it shows bank 7 entry
  99; with the Bicycle it runs the check, then gets on or off, or shows the refusal's message (`Game::bikeRefusal`:
  bank 7 entry 56, bank 7 entry 111, or bank 213 entry 36 with the player's name);
- that message is the field's (`ScriptState::fieldNote`): it holds the player, B turns its pages as A does, and A, B
  or a new direction closes it once it is out (the explainer's mask 0xF3; the harness's four presses of B agree);
- the bag's USE and REGISTER call `Game::checkBike`, `useBike` and `setRegistered`.

Not made (O112): other registered items; the walking step's sounds on 3 and 0xA4; the explainer's other bike-blocked
tiles; the bridge state the game keeps (the engine goes by the tile); the Explorer Kit; the sounds; the forced moves
of 0xD7, 0xD8 and 0x20 and the ramps.

A save made on the bike or on the water continues so ([saves.md](saves.md#the-location)). Flag 0x996 is set only in the
Cycling Road's two gate houses (zones 80 and 351, files 88 and 436), on the road's side of the guard. The guard
turns back who comes to it without the Bicycle, from the road too, so on foot there is no way out: a save that play made
without the ride gets the Bicycle again as it loads (`Game::mountOnRoad`).

## Ledges

`confirmed` by `tools/harness/field_ledge.py`: from the test-bed script, the player warped by command 190 to Route 201,
zone 342, two tiles above its row of ledges at z 851, with `200 1` for the bike.

| Fact |
|---|
| A ledge tile's permission word has bit 15 set and behaviour 0x3B there |
| Walking down into it, the player jumps over it to the tile past it: two tiles in 32 frames, from the frame the player stands in the middle of the tile before the ledge |
| On the bike the jump takes the same 32 frames in either gear. In gear 0 the level stays 2; in gear 1 it rises a step (2 to 3, the most), and the next tiles are taken at the new level's pace |
| The player is drawn raised by 0, 6, 8, 10, 11, 12, 12, 12, 11, 10, 9, 8, 6, 4, 0 and 0 pixels, each for two frames from the jump's first |
| The sound routine starts sound 0x60B on the jump's frame 2 and 0x647 on the frame it lands |
| Up from below the ledge the player does not move |

`likely` from the explainer (reading the game's code; not run), with the tiles of each in the survey of the ROM's
blocks:

| Behaviour | Jumped | Tiles in the ROM |
|---|---|---|
| 0x3A | up | none |
| 0x3B | down | 618 |
| 0x39 | left | 65 |
| 0x38 | right | 37 |

Also `likely` from the explainer, not run:
- A ledge is jumped only in its direction; from any other direction the tile's bit 15 blocks as a wall.
- Nothing checks the landing tile, for people or walls.
- Running gives the same jump, after which the player runs on.
- Only the player jumps: people never enter a ledge tile.
- On landing the game starts a dust effect unless the tile is grass, water or similar, and a grass rustle on grass.
- The bike's hop over behaviours 0x5A-0x5D moves three tiles in 48 frames, with only the landing's sound; the explainer
  reads that a walker hops them too. On foot `confirmed` ([distortion-world.md](distortion-world.md), The hop on
  0x5A-0x5D).

Those hop tiles, with bit 15 set, are only in grids 269-275 of zones 573-579, whose headers lack the bike bit.

In the engine (`scripts/field/step.lua`, `Motion::Jump`):
- a ledge for the faced direction gives the jump, two tiles (`kLedgeTiles`) in `FRAMES.jump`, before the test for a
  blocked tile, with no test of the landing tile;
- on the bike the level changes as on open ground;
- the walk's stride animates the jump, a guess;
- play draws the player raised by `jumpHeight` and plays the two sounds (`kJumpSound`, `kLandingSound`).

Not made (O113): running into a ledge is not measured, as the harness's states have no running shoes; a coasting bike
stops at a ledge where the game may jump; the dust on landing; the bike's hop.

## Slopes

`confirmed` by `tools/harness/field_slopes.py`: from the test-bed script, the player warped by command 190 near the
one-tile-wide slopes of zones 356 and 353, 0xD9 above 0xDA. Before the pad is read, a player on a slope's tile is moved
by it.

| Facing | Who | What happens |
|---|---|---|
| Down | anyone, walking or on the bike, the pad held or not | carried down a tile in 4 frames; in gear 1 at level 3 |
| Up | only the bike in gear 1 at level 3 with up held | climbs, at the top level's pace (4 frames a tile, the game's frames slipping to 5 or 6), and rides on |
| Up | anyone else: walking, in gear 0, or in gear 1 below level 3 or with up let go | slides back down a tile in 32 frames (33 once), still facing up, the level 0; on the tile below the slope the pad is read again |

Each of these steps begins with sound 0x654.

`likely` from the explainer (bike-tiles.txt; not run):
- facing left or right nothing moves the player;
- the slide needs the tile below free, else nothing happens;
- a player flag the explainer could not name makes the carry down slow;
- behaviours 0xD7 and 0xD8 carry the player sideways every step, and 0x20 and another test start other forced moves;
  none of them is made.

In the engine (`scripts/field/step.lua`, `on_slope`): `Motion::Slope` for the carry and the climb (`FRAMES.slope`, or
the top level's), `Motion::Slide` back a tile (`FRAMES.slide`). Play plays 0x654 as either begins (`kSlopeSound`).
The walk's stride animates both, a guess.

## Ice and deep snow

The ice's slide and the snow's slow steps: [ice-and-snow.md](ice-and-snow.md).

## Push tiles

Fuego Ironworks (zone 205) has 58 tiles that send the player off:

| Behaviour | Way |
|---|---|
| 0x40 | right |
| 0x41 | left |
| 0x42 | up |
| 0x43 | down |

`confirmed` by `tools/harness/field_push_tiles.py`: three ways, one of 36 tiles over eight push tiles, each tile,
facing and sound by the frame.

| Fact |
|---|
| A step that ends on one is held there 2 frames; then the player goes its way, 16 frames a tile, with the pad not read |
| Another push tile on the way gives its own way from there. Any other tile keeps the way they have |
| They stop on the last tile before one that bars a walk, and the pad is read again on the frame after they reach it |
| They turn round as they go, up, left, down, right, from the way they move: on frames 4, 8 and 12 of a tile, and back to the way of the next tile on frame 16. On the last tile they face that way from frame 14 |
| Sound 0x658 starts as the step onto the first tile ends, and stops on frame 14 of the last tile |

`likely`, the explainer's reading, not run:
- none of a step's other effects (triggers, encounters, steps counted) come on the way or on the step onto the first
  tile;
- someone in the way bars it as a wall does.

In the engine: the rules' motions `Caught` and `Spin` (`scripts/field/step.lua`). Someone in the way is seen on the
first frame of the tile after the last free one, so there the sound and the turning stop 3 frames late.

## Side walls

Some behaviours put walls on a tile's sides. A wall stops the player both leaving the tile through it and entering
through it, with the bump and its sound (0x601); the other sides are open (`confirmed` for the four rows run).

| Behaviour | Walls | Confidence | Evidence |
|---|---|---|---|
| 0x30 | right side | `confirmed` | `tools/harness/field_side_walls.py`, zone 47 |
| 0x31 | left side | `confirmed` | `field_side_walls.py`, zone 47 |
| 0x49 | above and below | `confirmed` | `field_side_walls.py`, zone 167 |
| 0x4A | left and right | `confirmed` | `field_side_walls.py`, zone 167 |
| 0x32 | above | `likely` for the player | the same table in the trainers' sight test ([trainer-sight.md](trainer-sight.md)) |
| 0x33 | below | `likely` for the player | the same |
| 0x34 | above and right | `likely` for the player | the same |
| 0x35 | above and left | `likely` for the player | the same |
| 0x36 | below and right | `likely` for the player | the same |
| 0x37 | below and left | `likely` for the player | the same |

A search of each zone's first 96 by 96 tiles and of the overworld found 0x30 and 0x31 on open tiles in zone 47 only,
0x49 and 0x4A in zone 167 only, and none of 0x32-0x37. In the engine: `WALLS` in `scripts/field/step.lua`.

## Facing a field move's tile

`confirmed` by `tools/harness/field_facing.py`: from the test-bed script, the player warped by command 190, with a
party of one written to the save, the badge byte set, and A pressed with no one on the faced tile; which script starts
is told by its first message. With no person in the way, A starts a field move's script from the faced tile's
behaviour, all three from file 409 ([script-commands/100-199.md](script-commands/100-199.md), Commands 154, 214 and
197):

| Tile | Script | When | Run |
|---|---|---|---|
| A waterfall (0x13) | 10006, Waterfall's | even for a walker with no badge | zone 172, standing on water |
| A climb wall, 0x4B | 10003, Rock Climb's | facing up (run with no badge and no member who knows Rock Climb) | zone 132 |
| A climb wall, 0x4C | 10003, Rock Climb's | facing left (run with no badge and no member who knows Rock Climb) | zone 336 |
| Water (0x10) | 10004, Surf's | only with badge 3 (bit 3 of the badge byte) and a member who knows Surf (move 57), and not while already surfing. Without either, nothing starts | Twinleaf's pond |
| Land | none | A facing land starts nothing | |

- The explainer's reading (`likely`) is that 0x4B counts only facing up or down and 0x4C only facing left or right.
  The ROM places no open tile beside a wall on its other sides, so this was not run.
- Each script then makes its own checks (154, 347) before asking.
- Which number the game keeps for command 228 in these scripts was not read; the engine gives the script's number
  (`guess`).
- By the explainer's reading (`likely`), Surf is not offered from a bridge over water, which the engine follows
  ([Bridges](#bridges)).

In the engine, `FieldWorld::talk` makes this check after looking for a person, with the badges and whether a member
knows Surf given as `sim::Party`; `sim::isWater` holds the water behaviours, for the rules too.

## Facing furniture

`confirmed` by `tools/harness/field_faced.py` (A pressed with no one on the faced tile, after a warp by command 190; the
script told by the commands it runs): before the field moves' tiles, the faced tile's behaviour starts a script for
furniture. The explainer named the table and its order (`likely`); each row below that the harness ran is marked.

| Behaviour | Facing | Script | What it is |
|---|---|---|---|
| 0x83 | up only | 2018 | the PC: runs 96, 587, then 44 0x20 (run; facing right, nothing) |
| 0xE0, 0xEA, 0xE1, 0xE2, 0xE4, 0xE5, 0xEB, 0xEC | any | 2500-2507 | a message of bank 17, entries 0-7 (0xE0 and 0xE1 run: 44 with 0 and 2) |
| 0x85 | any | 2508 | the town map on the wall: runs 170 (run) |
| 0xDB | any | 2030 | the bike tile: runs 126 for the Bicycle, and ends without it (run) |
| 0x86 | up only | 10100 | the TV: runs 96, then 565 (run in zone 11; facing right, nothing) |

- Zone 5's 0x86 tiles start nothing from below in the harness; why was not looked into.
- In play, the PC's script runs its screen (script-commands/500-599.md, Commands 587-589) and its menu, and stops at
  171 (box storage); the TV's stops at 565, which the runner does not have yet.

In the engine, `facingScript` in `src/sim/field_place.cpp` holds the table, checked before the field moves.

## Talking

A press that talks to a person, across a counter too: [talking.md](talking.md).

## Strength

`confirmed` by `tools/harness/field_strength.py` unless a row says otherwise: zone 245, a boulder on (41, 34) with the
player above it facing down; Strength turned on by the boulder's own script 10002, whose 463 sets flag 0x962; the
explainer named the routines.

| Case | What happens | Evidence |
|---|---|---|
| Without flag 0x962, walking into the boulder | moves neither the boulder nor the player: a boulder is a person, and a person blocks | `field_strength.py` |
| Held against a person | the player bumps every 34 frames, as against a wall | `tools/harness/field_bump_person.py`, the test-bed person in the rival's house |
| With the flag, held down | the boulder's tile changes every 50 frames, the player's 18 frames after each | `field_strength.py` |
| The same | the player's feet move as in a walk of 16 frames (the animation's frame rises 8), from the frame after the push begins, and are then still | `tools/harness/boulder_looks.py` |
| The same | the boulder's drawn position slides 1/16 tile every 2 frames over the 32 frames before its tile changes; the player stands still meanwhile, then walks into the tile it left (a walk's 16 frames) | `field_strength.py` |

So the push is a motion of 34 frames, as a bump, with the boulder on its new tile 31 frames in.

By the explainer's reading (`likely`, not run):
- a push needs only that the person ahead has look 84 (not its script or movement code), and that the tile past it
  has no collision, no blocking behaviour, no height step and no person;
- pushes add 1 to game record 0x37;
- nothing is written about the boulder, so it is back on its template tile when the zone is entered again, while a
  save in the zone keeps it where it was pushed;
- any zone change, by warp or by walking over a border, clears flag 0x962, and battles do not.

In the Distortion World (zones 579 and 580) boulders fall into holes: [boulder-holes.md](boulder-holes.md).

In the engine:
- The rules (`scripts/field/step.lua`) get, for each tile beside the player, whether a person stands there
  (`beside0`-`beside3`: 1 a person, 2 a boulder of look 84 that the tile past it does not stop) and flag 0x962
  (`strength`).
- The tile past is tested by `FieldWorld::stops`, the step test of trainer sight's line
  ([trainer-sight.md](trainer-sight.md), The sight test), at the boulder's height.
- A person blocks as a bump. A boulder with Strength starts `Motion::Push` (`FRAMES.push`, 34 frames), and the field
  slides the boulder (`FieldState::push`) onto the next tile `boulderFrames` (31) frames in. While it slides, the
  boulder's `Motion::Push` makes `sim::position` draw it 1/16 tile further every 2 frames.
- In play, talking to the boulder runs its script 10002, which sets the flag (`play_test`, zone 245).
- A step into another zone sets `FieldState::arrived`, on which `FieldWorld::place` clears flag 0x962; 190's warp
  clears it too.
- A pushed boulder is kept in the field state, saved with it, and placed anew from the events on entering its zone.

## From the party menu

`confirmed` by `tools/harness/field_party_use.py` unless marked: from `grass-jit.dst`, Route 201, with party member
0's moves rewritten; the explainer named the routines and addresses. A frame number counts the first frame of the A
that picks the move as 1.

### The check

Picking a field move runs the party menu's check for it. 0 closes the menu and uses the move; 1, 2 and 3 keep it open
with a message (`likely`: 1 not usable here, 2 a badge is needed, 3 not with a companion).

The zone header's u16 at +0x16 (the zone table in ARM9, 24 bytes a zone):

| Bits | Meaning |
|---|---|
| 0-6 | the map type |
| 14 | Dig |
| 15 | Fly and Teleport |

| Move | Result, in this order |
|---|---|
| Fly (19) | 2 without badge 2 (badge byte bit 2); 1 without header bit 15; 3 with flag 0x961; 1 with flag 0x967 or 0x979; else 0 |
| Teleport (100) | 1 without bit 15, or with map type 1; 3 with flag 0x961; 1 with 0x967 or 0x979; else 0 |
| Dig (91) | 1 unless the map type is 3 and bit 14 is set; 3 with flag 0x961; else 0 |
| Sweet Scent (230) | 1 with flag 0x979; else 0 |
| Flash (148) | 0 when the weather word (script-commands/100-199.md, Commands 195 and 196) is 16; else 1. No badge |
| Defog (432) | 2 without badge 4; 0 when the weather word is 14; else 1 |
| Chatter (448) | 1 with map kind 9, the Distortion World's ([map-blocks.md](map-blocks.md)); else 0, with flags 0x961, 0x967 and 0x979 too |

Run (the header changed in the RAM copy of the zone table):

| Case | Results |
|---|---|
| Every move on Route 201 with no badge | Fly 2, Defog 2, Flash 1, Teleport 0, Dig 1, Sweet Scent 0 |
| Every badge | Fly 0, Defog 1 |
| The weather word 14 with every badge | Defog 0 |
| The weather word 16 | Flash 0 |
| Flag 0x961 | Teleport 3 |
| Bit 15 cleared, or map type 1 | Teleport 1 |
| Map type 3 with and without bit 14 | Dig 0 and 1 |

- Flags 0x967 and 0x979 change the start menu, so the run did not reach the check with them: their results, and the
  order of the tests, are `likely` (the explainer's reading).
- Chatter's row is `confirmed` by `tools/harness/audio_chatot_script.py`, each flag and the kind written as its check
  starts.
- A check that also refuses during a link (field system +0x70) is not played.

### What each does

- **Flash and Defog** start scripts 10015 and 10014 (file 409, as the faced tile's), with the member's party slot in
  variable 0x8000, which their 214 and 197 read. Run: both start, and the weather word is 0 afterwards (A pressed
  through their messages).
- **Chatter** (448) starts script 8900 (file 424) with the member's slot in variable 0x8000 (`confirmed` for slots 0
  and 1 by `tools/harness/audio_chatot_script.py`, on Route 201 with no badge; what the script does:
  script-commands/000-099.md, Commands 89 to 92). The engine refuses it in the Distortion World's zones.
- **Sweet Scent** on a grass tile draws the encounter slot on frame 320 and a wild battle starts, with the field
  generator pinned after the menu to five values: no rate check. On plain ground it draws nothing and starts script
  2028 (the running event's number, script-commands/200-299.md, Command 228; the explainer read 2029). That the slot
  and Pokémon are drawn as a step's is `likely`.
- **Fly** opens the town map; see [Fly](#fly).

### Teleport

| Fact | Value |
|---|---|
| The warp | on frame 405, to the outside tile of heal point *n*: *n* the u16 at the zone word's record +0x68 (RAM 0x0227F498) |
| Run with *n* 1 | heal point 1's: zone 411, (116, 886) |
| Run with +0x68 set to 2 | heal point 2's: zone 418, (177, 843) |
| The location record's facing | 1 |
| After the warp | the player spins and stops facing down |
| The pad read again | from frame 702 (left held, the turn shows on 703) |

Frame by frame (`confirmed` by `tools/harness/field_move_spin.py teleport`): as Dig's below, a frame earlier up to the
warp and two after it, except that the fade before the warp is to black.

| Part | Frames |
|---|---|
| Black | 6-16 |
| Back | 88-98 |
| The cut-in | 125-221 |
| The spin | from 224 to the last turn up on 403 |
| The fade before the warp, to black | 378-388 |
| Back from black | 545-555 |
| The arrival spin | 545-697 |

The engine plays both spins (`sim::kTeleportSpin`, `sim::kTeleportArrivalSpin`) and the fades (`apps::useFade`).

### Dig

| Fact | Value |
|---|---|
| The warp | on frame 406, to the escape location: the zone word's record +0x50 (RAM 0x0227F480, 20 bytes: zone, warp -1, x, z, facing) |
| Run | to zone 411, (105, 876) |
| The spin and the end facing down | as Teleport's |
| The pad read again | from frame 704 (left held, the turn shows on 705): the first frame the pad is read 297 or more frames after the warp, as Teleport's 702 |

Frame by frame (`confirmed` by `tools/harness/field_move_spin.py`, the same case to frame 760). Each fade has six
steps two frames apart.

| Part | Frames |
|---|---|
| The upper screen fades to black | 7-17 |
| The field back | 89-99 |
| A dark shape grows and goes (the cut-in, not drawn: O97) | 112-222 |
| The player spins | from 225, a turn every 10 frames, then 6 from 265, then 2 from 289, then in tens from 307 (up, right, down, left, two frames apart, left held 4); the last turn up on 404 |
| The screen fades to white, and stays white through the warp | 379-389 |
| Fades back | 547-557 |
| The player spins again (right, down, left, up, slowing from 595) | from 547 |
| Stops facing down | 699 |

The engine plays both spins (`sim::kDigSpin`, `sim::kDigArrivalSpin`) and the fades (`apps::useFade`).

### The saved words

| Word | Fact | Evidence |
|---|---|---|
| +0x68, the heal point | 190 into a Pokémon Center's zone (420) makes it that heal point's index (2) | `field_party_use.py` |
| The heal points | the table at ARM9 0x020E97B4, 20 rows of 16 bytes (battle.md, Losing, reads the same table) | |
| +0x50, the escape location | walking up through a door from (106, 886) and from (116, 876) of zone 411 (outdoors: grid 0) makes it (411, -1, x, z, 0): the tile walked from and the facing | `field_party_use.py` |
| +0x50 | 190 from a house into zone 411 leaves it | `field_party_use.py` |
| +0x50 | a white-out sets it to the heal point's outside tile with facing 1 | both white-out states |
| +0x50 | only a warp tile from an outdoor zone into one that is not writes it | `likely`, the explainer's reading; 190 into a building from outdoors is not run |
| +0x50 | Command 693 writes it too (script-commands/600-699.md, Command 693), and the Escape Rope then leads there | see below |

The Escape Rope after 693 (`confirmed` by `tools/harness/field_escape_point.py`, from `grass-jit.dst` made a cave as
`bag_use_rope.py` does): with the record written as 693 writes it, (33, -1, 58, 714, 1) and (266, -1, 762, 714, 1),
the rope's warp on frame 289 put the player on that zone and tile, and with the record left as it was, on
(411, (105, 876)). Dig reads the same record (above); after 693 it is not run.

### In the engine

- `sim::partyUseOf` names a move's use, and `FieldWorld::check` answers the table above from the zone's header flags
  (`FieldSource::zoneFlags`), the badges and the flags.
- `FieldWorld::use` makes the use on the frame of the A. Flash, Defog and Chatter start their scripts with the slot in
  0x8000. Teleport (to a tile the caller gives, the heal point's outside), Dig (to `FieldState::escape`) and Sweet
  Scent keep `FieldState::partyUse`, during which the pad and the rules wait.
- The warp is made on frame `teleportFrames` (405) or `digFrames` (406), facing down, and the pad is read again
  `partyArrivalFrames` (297) frames after it.
- Sweet Scent sets `FieldState::scented` on frame `sweetScentFrames` (320) for one step: the caller draws the slot with
  `sim::scentDraw` on an encounter tile, or starts script 2028.
- A warp the rules make from a grid-0 zone into a zone of another grid keeps the tile left and its facing in
  `FieldState::escape` (saved, field state version 20).

## Fly

`confirmed` by `tools/harness/field_fly.py` unless marked: from `grass-jit.dst` with every badge, Fly picked as above;
the explainer named the routines. A frame number counts the first frame of the town map's A as 1.

**Which towns.** A destination is a heal point: the table at ARM9 0x020E97B4 (`sim::kTowns` at ARM9 offset 0xE97B4).
It is open while event flag 0x9B0 + number is set.

| Row offset | Meaning |
|---|---|
| +6 | the outside zone |
| +8 | x |
| +0xA | z |
| +0xD | 0 in rows 15, 19 and 20 (below) |
| +0xE | the town's number |

| Fact | Confidence | Evidence |
|---|---|---|
| In the state Twinleaf's flag (0x9B0) is set and Sandgem's (0x9B1) clear | `confirmed` | `field_fly.py` |
| 190 into Sandgem's outside zone 418 sets 0x9B1 | `confirmed` | `field_fly.py` |
| With 0x9B0 cleared before the map opens, picking Twinleaf does nothing | `confirmed` | `field_fly.py` |
| Every entry into a zone, by warp or by walking over a border, sets the flag of the first row whose outside zone it is and whose +0xD is non-zero | `likely` | the explainer's reading |
| Rows 15, 19 and 20 have +0xD 0: 190 into zone 172, their outside zone, sets neither 0x9C0 nor 0x9F4 | `confirmed` | `field_fly.py` |
| So scripts must set those | `guess` | |
| The map's slots list the flags in another order (ARM9 0x020EFA84); that order is the drawing's | `likely` | |

**Where it lands.** The chosen town's row (the map's zone and block matched against the rows, 0x0203A8A0): its outside
tile, location facing 1. Run: Twinleaf to (411, (116, 886)); the lookup given row 6's zone and block to
(3, (180, 777)). The heal point (+0x68) and the escape location (+0x50) do not change.

**When.**

| Fact | Frame |
|---|---|
| The location changes | 346 |
| The player lands and ends facing down; the pad is read again (left held, the turn shows on 638), 291 frames after the warp | 637 |

Frame by frame (`confirmed` by `tools/harness/field_move_spin.py fly`). The player does not spin.

| Part | Frames |
|---|---|
| The town map fades to black, in four steps | 23-29 |
| The field back | 105-115 |
| The cut-in | 140-296 |
| The player turns up | 344 |
| The screen fades to white, and stays white through the warp and the turn down on 348 | 311-321 |
| Fades back | 488-498 |

The engine plays the turn (`sim::kFlySpin`) and the fades (`apps::useFade`); the cut-in and the flight and landing
pictures between are not drawn (O97).

In the engine:
- `FieldSource::towns` reads the table.
- `FieldWorld::place` opens the entered zone's town with its flag (with Strength's flag cleared, on any zone change it
  sees and on 190's warp).
- `FieldWorld::flyTowns` gives the open towns' outside tiles.
- `FieldWorld::use` with Fly takes one of them, on the frame of the town map's A: the warp on frame `flyFrames` (346)
  facing down, the pad read again `flyArrivalFrames` (291) frames after.

## The Pastoria Gym

`confirmed` by `tools/harness/field_water.py`, from the test-bed script: a warp (190) into the gym, zone 122, whose
level script runs 367 and so puts the water at level 1, then the player's height written or not and one step up
pressed; the explainer named the rule and the plane.

The water (script-commands/300-399.md, Commands 367 and 368) has a level of 0, 1 or 2:

| Level | Height |
|---|---|
| 0 | 0 |
| 1 | 32.0 |
| 2 | 64.0 |

| Tiles | Entered only from | Run |
|---|---|---|
| 0x57 | the height of level 1 | from (13, 36) at 32.0 the player stepped onto (13, 35); at 0 or 64.0, written first, stayed |
| 0x56 | 0 | from (13, 22) at 0 onto (13, 21); at 32.0 the player stayed |
| 0x58 | 64.0 | with the water at level 2 the player stepped onto (6, 27) from the south and (6, 25) from the north, and stayed at 32.0 and 0; with the water at level 0 they stayed at 64.0 too |

**The ground over the water's plane**, tiles x 1-25 and z 2-39 (the explainer's reading of 0x02054D0C):
- the plane's height where the map has none;
- the map's where the plane is not above it;
- else whichever is nearer the player's height.

Run: up from the door, (13, 42) at 64.0, the stairs took the player to 32.0 at (13, 37), and they stayed at 32.0
across the 0x57 tiles to (13, 26).

- The water is one model, 0xF2, placed at the block's middle, (16, 16) in tiles, at the level's height (`confirmed` by
  `tools/harness/field_water_move.py`, which follows it as a switch is pressed). Play draws it there
  (`play_drawing_water.cpp`).
- Leaving for Pastoria City, the map block was 0 again.
- The engine gives the level to the field rules (`scripts/field/step.lua`) in zone 122 only; `tests/field_test.cpp`
  walks the same steps.

## Warps

`confirmed` by `field_timing.py` and by `make_states.py`'s run, which walks through these tiles and checks where the
player ends up, unless a row says otherwise.

| Tile | Warps when | Evidence |
|---|---|---|
| **Exit mats (behaviour 0x65)** | walking onto the mat does not warp, from any side. Walking down off it does, even though the tile below is a wall: facing another way, the press first turns the player (a turn's 6 frames), then the exit starts | `field_timing.py`, `make_states.py`'s run |
| **Stairs (0x5E, 0x5F)** | the same, walking off right from 0x5E and left from 0x5F | `make_states.py`'s run: the bedroom and the rival's house; `likely` for other stairs, only these three were tried |
| **Side and lower exits (0x62, 0x6C, 0x63, 0x6D, 0x6F)** | the same, walking off right from 0x62 and 0x6C, left from 0x63 and 0x6D, down from 0x6F | `confirmed` by `tools/harness/field_exits.py`: zone 109's (10, 7) and (1, 7), zone 33's (63, 754), zone 3's (128, 758), zone 45's (300, 795): a step onto the tile stays in the zone, the press after it changes zone |
| **Doors outside** | walking into the door tile from below | `make_states.py`'s run, both houses |
| **Plain tiles (behaviour 0)** | a walk onto a warp's tile does not warp | Hearthome's Gym (zone 91), across (3, 17) (`tools/harness/field_gym_leftover.py`); onto (1, 17), zone 21's (15, 3) and zone 559's (60, 62) in scratch runs of the same kind |

In the rival's house, after the mat's exit starts, the screen changes zone about 40 frames later and the player stands
on the door outside 46 frames after that, then steps one tile out of it on their own.

**The ROM's 1,213 warps, by the tile's behaviour:**

| Behaviour | Warps | The engine takes them |
|---|---|---|
| 0x65, 0x5E or 0x5F | 389 | |
| The side and lower exits above | some 330 | |
| Others: 0x6E 189, 0x69 177, 0x6A, 0x67, 0x6B, 0x2C, 0x60 | the rest | on stepping onto the tile (`guess`, question 8; for 0x6E seen in a scratch run at zone 350's (304, 576): the step warps, and a press while standing on it does nothing) |
| 0 | 54 | never |

| Fact | Confidence | Evidence |
|---|---|---|
| A warp a script moved (394) follows the same rule at its new tile | `guess` | |
| A blocked tile (bit 15) is entered only while a warp stands on it, so a warp moved away closes its old tile | `confirmed` | `tools/harness/field_signs.py` at Valley Windworks' door (zone 200, (243, 654), 0x8069), whose level script moves the warp away until the door opens (flag 271): with up held from (243, 655), the player stays there |
| Where several warps stand on a tile, one moved away is passed over and the next opens | `confirmed` | `tools/harness/warp_shared_tile.py` at Lake Verity's front (zone 334, (80, 843)), which leads to zone 311, and to 312 once the entry script has moved warps 0 and 1 away (flag 318) |

### Out of a door

`confirmed` by a harness run from `whiteout-center.dst` (the field_level_scripts.py walk: B through the nurse's talk,
then down off the mat), the person record of the player (0x022A1A18) and the sound routine (0x02005748) read each
frame, and the door's pixels compared frame by frame. Frames after the zone changes to 418:

| Frames | What |
|---|---|
| +2 | the player is on the door tile (177, 842), facing down |
| +117 to +150 | the record's flag 0x200 is set (hidden) |
| +123 | sound 1544 |
| +130 to +150 | the door's picture changes every 2 frames (opening) |
| +154 to +168 | the player walks to (177, 843), 2 units every 2 frames |
| +170 to +198 | the door's picture changes again (closing; no sound) |
| from +199 | the player is free |

The rest is the explainer's reading (`likely`):
1. The warp's arrival tests the tile's behaviour for 0x69, unless it leads from a cave (map type 3) outdoors
   (types 1-2).
2. On 0x69 the player is hidden and the door is found by model as 360 finds one
   (script-commands/300-399.md, Commands 360-364).
3. The fade-in, the door's opening animation and its sound start together (the sound by the model, as 363's).
4. When the opening ends, the player is shown and walks one tile down.
5. When the walk ends, the door closes (with 364's sound).
6. The arrival ends when the closing and the fade have ended.

A door with four animations uses its third and fourth here (a script's 363 and 364 use the first two). With no door
found, the player is shown with no walk. Off 0x69, see [Fades of a warp](#fades-of-a-warp).

In the engine `sim::DoorExit` holds the walk. It starts on the arrival frame, with the fade, by the measured frames from
the sound:

| Constant | Frames |
|---|---|
| `kExitShown` | 28 |
| `kExitWalk` | 31 |
| `kExitClose` | 47 |
| `kExitEnd` | 76 |

- The pad and the rules wait until it ends (`play_test`, `walksOutOfDoor`).
- Play draws the door's poses, hides the player until it is open, and asks the door's sounds as the walk starts and
  as the door closes (`script::doorSound`).
- A door whose animations are longer or shorter than this Pokémon Center's keeps these frames (`guess`).

### Fades of a warp

`confirmed` by `tools/harness/field_warp_fades.py`, twelve walked warps, one or more of each kind; the explainer named
the kinds and the routines. Every fade has 6 steps, one every 2 frames, the first 2 frames after it begins. The kind is
the tile's or, for the rest, comes from the two zones' map types (indoors is any type but 1-3):

| Kind | Taken from | The way out | The way back |
|---|---|---|---|
| 0 | indoors to outdoors or a cave | black, evenly | a black screen opens from the side faced: from the top line facing up, the bottom line facing down, the left column facing left, the right column facing right; on a door tile evenly, with the door's walk |
| 1 | a push at a door (0x69) ahead | the door opens, a tile's walk in (16 frames), the player hidden, the door shuts; then black | from black |
| 2 | 0x6A, 0x6B: escalators | sound 1557 and a ride, black 32 frames later | from black, 1557 again |
| 3 | stairs at the side (0x5E, 0x5F) | a tile's slow walk (32 frames), then black | from black, with a slow walk onto the tile from beside it |
| 4 | outdoors into a cave | a circle closes on the middle: radius 213, 170, 128, 85, 42, then black | from black |
| 5 | a cave to outdoors | white, the player hidden | from white |
| 6 | any other | black | from black |

| Fact | Value |
|---|---|
| An even fade out | shows 2, 5, 7, 10, 13 and 16 sixteenths of its colour |
| An even fade in | 13, 10, 8, 5, 2 and 0 |
| An opening | shows 32 lines more a step, or 42, 85, 127, 170, 212 and 255 columns (`likely` for the exact columns) |
| Sound 1539 | starts with the fade out, but not at a door or an escalator, which have their own |
| The zone change | 26 frames after the fade out begins, in every case |
| The map's load | then keeps the screen dark for 45 to 125 frames more, by the zone |
| A house's door (sound 1541) | opens in 16 frames and shuts in 16 |
| A Pokémon Center's glass door (1544) | opens in 30 and shuts in 30 |
| Arriving facing down, off a door tile | the player is hidden, shown 16 frames after the fade in begins, and walks one tile down in 16 frames |
| Out of a cave | they walk during the fade (`likely`: the case measured faced up) |
| The camera's angle | narrows by 108 of 65536 in 9 steps on the way out of kinds 1, 4 and 5, and begins 96 low on the way in of kinds 0 and 5 and of a door, back after 6 |

In the engine:
- `sim::Passage` in the saved state holds all this when `FieldInput::passages` asks for it, as `pt_play` does; without
  it a warp is made at once, as tests and tools have it.
- The rules ask for the warp (`passing`), the engine plays the way out, and the rules go through it (`through`).
- The pad, the scripts, sights and menus wait (`sim::passing`).
- `sim::passageCover` says what covers the screen and `apps::warpPicture` draws it (`play_test`, `warpPassages`, checks
  the twelve warps).
- Not as the game: the screen is not kept dark for a load the engine has not; the camera's angle and the escalator's
  ride are not played (O25).

### Warps that lead back

`confirmed` by `tools/harness/field_warp_back.py`, from the TV station's floor zone 11 into its lift's car, zone 18;
the explainer named the routines and the records. Six warps of the ROM have target zone 0xFFF and arrival 0x100, all
at (3, 6) of event files 17, 104, 113, 141, 442 and 492: the lift cars, zones 18, 105, 114, 142, 463 and 516.

| Fact | Run |
|---|---|
| Arriving on a warp whose own arrival is 0x100 copies save section 6's record 1 (+ 0x14, the warp just taken: zone, warp, x, z, facing) into record 3 (+ 0x3C), word for word | through the floor's door (warp 2 at (18, 3)), record 3 was (11, 2, 18, 3, 0) |
| Taking a warp of zone 0xFFF leads to record 3: onto its warp's tile in its zone. Record 3 is kept | out of the car the player stood on the door at (18, 3) and stepped out of it to (18, 4), facing down, as from any door. Set in the car to zone 11, warp 0, the player came out of warp 0's tile (9, 18) at (9, 19) |
| With record 3's warp -1 and tile (12, 8), the player came out at (0, 1), not at the record's tile: placed at (0, 0) and stepped out | the landing is `confirmed`; by the explainer's reading the warp's task is handed only the zone and the warp and fills x and z with 0 (`likely`) |
| Command 283 writes record 3 (script-commands/200-299.md, Command 283) | |

In the engine:
- `sim::FieldState::returnPoint` keeps record 3, read from the save and written back to it.
- `step.lua` follows a warp of zone 0xFFF to the record's warp, and copies the warp taken into the record when the warp
  arrived on leads back. A record with no warp leads to the zone's tile (0, 0). A record whose zone or warp does not
  exist is not followed.
- Play puts 283's point there, so in play the TV station's lift rides: the attendant's menu picks a floor, its script's
  283 makes that floor's door the return point, and the exit leads there. The Veilstone store's lift rides the same
  way, and Hearthome's car takes the player to its other floor by its own script (`play_test`, `liftsRide`).
- The step out of the door is the door's walk ([Out of a door](#out-of-a-door)).

### Lifts

The lifts of 603 and 604 (script-commands/600-699.md, Commands 603 and 604): Iron Island's and the Pokémon League's.
`confirmed` by `tools/harness/field_lift_ride.py`, the player on the lift's tile:

| Fact | Iron Island (zone 291) | The League (zone 176) |
|---|---|---|
| The player's height first changes | 4 frames after the 604, then once every 2 frames | the same |
| Each change | 1.0 | 2.0 |
| The ride | down from 144.0 to 16.0, 128 changes | up from 0 to 160.0, 80 changes |

- The first change puts the player at the lift's height, 143.0 from the ground's 16.0 there.
- The script goes on 4 frames after the last change.

By the explainer's reading (`likely`):
- the ride moves the first placement of model 0x102 or 0x1F6 in the loaded blocks, and sets the player's height to its
  y at each step;
- the field's collision plane takes the new height only at the end;
- the sound starts 2 frames after the 604 and stops with the last step; 0x61A plays 2 frames before the end.

In the engine, `sim::FieldState::lift` keeps the ride. `FieldWorld::follow` starts it when 604 changes
`ScriptState::rideLift`'s floor and steps it each frame, the player's height with it; the player stands still until it
ends. Play plays its sounds and draws the first placed lift model (0x102 or 0x1F6) at the ride's height, its still copy
hidden (`field_test`, `liftRides`; `play_test`, `liftRidesInPlay` and `liftDrawn`). What differs is in O119.

### Zone 5

A room no warp of the ROM leads to. It shares its room (grid 123) with zones 416 and 417, whose warps sit on the mat at
(4, 8). Zone 5's own warp is at (4, 14), six tiles below the floor, on open tiles outside the room. Started there
(pt_play starts on a zone's first warp), the player walks in the empty part of the block. Likely an unused zone with
stale data, not a rule to follow.

## Step triggers

A trigger of the zone's event file (events.md, Triggers) runs its script when a walk ends on a tile of its area while
its variable equals its value. `confirmed` by `tools/harness/field_trigger.py` on zone 291's trigger, (11, 23), variable
0x4000:

| Case | What happens |
|---|---|
| Down held from (11, 22) | the tile is reached on the walk's 16th frame, and the script's first command (604) runs 2 frames later. The player stays on the tile with the pad still held |
| The variable 1 | the player walks on to (11, 24) on frame 32, and nothing runs |
| Standing on the tile after a warp, or moved onto it by a script's movement list (94) | nothing runs |
| Running (from (11, 20), B held) | the tile is reached on frame 24 and 604 runs on 26 |
| On the bike | the tile on 17, 604 on 19 |
| A warp under it | a trigger beats a warp under it. The ROM has six warps under triggers, in zones 203, 284, 414, 464 and 494. Down onto those of zones 203, 284 and 494: the warp leads on while the variable does not match; while it does, the trigger's script starts on the frame after the tile is reached and the player stays on the warp's tile |

By the explainer's reading (`likely`):
- the check runs once, on the frame a step onto the tile ends;
- a trigger that fires comes before the Great Marsh's step count, the repel and the encounter, none of which then
  happen;
- of two triggers over a tile, the first in the file whose variable holds its value runs;
- the word at +10 is not read.

Not run in the harness: two triggers over one tile.

In the engine:
- `FieldWorld::trigger` finds the script. Play asks it when a walk ends on a new tile with no script running, starts
  the script with a frame's wait, and skips the Great Marsh's step, the repel and the encounter.
- The field step is given the tiles beside the player where a trigger would run (`trigger0`-`trigger3`), and a walk
  onto one takes no warp there.
- The bike's run pressed on the other parity from the walk's in the harness (the pad is read every other frame,
  [Timings](#timings)); started on that parity, the engine's bike gives 17 and 19 too (`field_test`, `triggers`;
  `play_test`, `liftRidesInPlay`, `triggerRunAndBike` and `warpUnderTrigger`).

## Walkways

The Sunyshore Gym's walkways (zones 154-156, rooms 0-2 of commands 373 and 374, game-scripts.md) block tiles by their
rotation; the map's own collision is not changed. Overlay 8 (loaded at 0x02249960) holds the tables, read at run time
(`sim::readWalkways`):

| Address | Holds |
|---|---|
| 0x0224C740 | a pointer per room to its props, 8 bytes each: a u32 model, then bytes x, y, z (tiles) and flags. Rooms 0-2 have 3, 6 and 13 (the code's counts) |
| 0x0224C74C | a pointer per room to its rectangles, 4 bytes each: x0, z0, width, depth (2 x 1, 1 x 2 or 1 x 5) |
| 0x0224E740 | 20 bytes per room: a u32 count (6, 11, 14), then a pointer per rotation to that many bytes, the rectangles that block at that rotation (room 1's rotations 1 and 3 repeat entries to fill the count) |

While the map block is the walkways' (kind 5), a tile inside a listed rectangle is blocked, ahead of the map's own test,
which then decides the others. The rectangles lie on each side of a prop's tile, so a rotation leaves two of its four
sides open.

| Rotation | Open sides |
|---|---|
| 0 | left and down |
| 1 | right and down |
| 2 | right and up |
| 3 | left and up |

Evidence, `confirmed` by `tools/harness/field_walkways.py`: in zone 154, from room 0's first prop's tile (3, 8), at each
rotation (373's 2, then `374` 0, 1 or 2 for 3, 1 and 0), a step each way: the 16 steps moved or stayed as the tables
say; `field_test` checks the same against the player's ROM. Where to look came from the explainer, which also read,
`likely`, not run:
- the test runs in any zone while the block is kind 5;
- the props stand at the tile's middle, raised half a tile and turned about x with flag bit 3, at an angle of
  (flags & 3) + R quarter turns, R taken away with bit 2;
- 374 plays 0x63F, and every prop of the room turns 0x400 (1/64 of a turn) a step, the other way for turn 1 and bit 2,
  16 steps a quarter turn (overworld-view.md, The Sunyshore Gym's walkways).

In the engine, `FieldWorld::walkwayBlocks`, from the rules' `walkways` input; play draws the props by the same tables
(overworld-view.md, The Sunyshore Gym's walkways).

## Deep mud

`confirmed` by `tools/harness/field_mud.py` on Route 212 (zone 371), unless marked. Frames count from the walk's
decision.

| Case | What happens |
|---|---|
| Arriving on a tile of behaviour 0xA5 or 0xA7, walking or running and from any side | holds the player; sound 0x651 plays on the next frame |
| 0xA4 and 0xA6 | are walked over (0xA4 with sound 0x655 a step) |
| While held, the direction the player faces | does nothing (120 frames) |
| While held, X | does not open the menu |
| While held, any other direction | turns the player as an ordinary turn does, 6 frames, and counts one press; held on, it counts once |
| The fifth press | frees the player: they face the new way and hop on the spot, with sound 0x60B on its first frame, 0x647 14 frames later and 0x652 on the next. The pad is read again 18 frames after that press |
| A free player | turns on the tile and walks off it; the next deep tile holds them again |
| The presses | on 0xA7 meet wild Pokémon, and on 0xA5 none ([The draws](#the-draws)) |

In the engine: `FieldState::mud` counts, `Motion::Struggle` is the hop, both in `scripts/field/step.lua`. The sounds and
the battles are play's (`play_mud.cpp`). The hop is drawn at the height of the surfer's, which the game's is
(`tools/harness/character_sunk.py`).

### Sunk in mud and snow

`confirmed` by `tools/harness/character_sunk.py`: on these tiles the map object adds a height below 0 to its place
(+0x98), and the ground hides the feet, or all but the head.

| Behaviour | Units below the ground | Sprite rows seen in the game's pictures |
|---|---|---|
| 0xA1 (snow), 0xA4, 0xA6 (mud) | 12 | 19 |
| 0xA2 (snow), 0xA5, 0xA7 (deep mud) | 14 | 15 |
| 0xA3 (snow) | 16 | 11 |
| 0xA8 (snow) and others | 0 | |

- It changes as a step ends, to that of the tile stood on.
- Through the hop that frees the player the 14 stay under the hop's height, and are 0 after it till the next step
  ends.
- For other people it is `likely`: the field is the map object's.
- In the engine: `apps::sunkBy`, for the drawing alone. The engine has the same rows seen with the sprite 10 units
  toward the camera, as everywhere ([play.md](../design/play.md), Where).

### The draws

`confirmed` by `tools/harness/field_mud_draws.py` in the Great Marsh (zone 506), five seeds:

| Case | Draws |
|---|---|
| A tile of behaviour 0xA7 catches the player | nothing |
| Each of the next four presses | a step's draws ([encounters.md](encounters.md)): the gate with its counter, the general check and the rate. When they pass, a battle starts. When one fails, the slot is drawn and a wild Pokémon built all the same, and nothing comes of it |
| The press that frees the player | a step's draws 8 frames later, with nothing built on a failure |
| A press on 0xA5 | nothing |
| A turn on the tile after that | a step's draws too, in three runs of three; the engine makes none (O264) |

In the engine: `sim::wild::struggle` for the presses, and `wild::arrive` or `beginMarsh` for the hop.

## Fishing

`confirmed` by `tools/harness/fishing_rods.py` before the water of Twinleaf Town (zone 411), unless marked: the zone's
record in RAM given a rate and slots, the field generator set, the rod on Y. Frames count from the rod's check.

**Where.** A rod (items 445 Old, 446 Good and 447 Super) is used facing a water tile.

| Case | What happens | Confidence |
|---|---|---|
| Not facing water | the message is bank 213's entry 36 | `likely`, the explainer's reading |
| On a bridge, the tile faced water | the rod is refused with that message: walked onto zone 354's bridge from its end, the player's status word has bit 0x10000000, and the rod is not used | `confirmed` |
| The bit cleared, or the player set down on the same tile | the rod is used | `confirmed` |
| The bit set by hand | the rod is not used | `confirmed` |
| With a companion | bank 7's entry 111 | `likely`, not run |
| In zones 573-583 | bank 7's entry 112 | `likely`, not run |

**The bite** is settled as the rod is used, by the field generator:
1. One draw ÷ 656 must be below the record's rate for the rod (no draw at a rate of 0).
2. A second ÷ 656 picks the slot (both sides of every edge tried, 27 cases).
3. A third gives the level:

       level = lowest + draw % (highest − lowest + 1)

| Rod | Slot weights |
|---|---|
| Old | 60, 30, 5, 4 and 1 |
| Good, Super | 40, 40, 15, 4 and 1 |

The wild Pokémon is built then ([battle.md](battle.md), The wild Pokémon).

**The course:**

| Frame | What |
|---|---|
| 20 | sound 0x650 |
| 306 | with no bite, the line: bank 213 entry 0x36 |
| 68 | with a bite, one more draw: the wait is 58 + 60 × (draw % 4) frames. A before it does nothing |
| in the wait | A ends the try: entry 0x38, too early |
| the wait's end | the "!" with sound 0x5DD. A must come within 87 frames with the Old Rod, 57 with the Good and 27 with the Super |
| past them | entry 0x37, too late; the "!" stays with it |
| A in time + 34 | entry 0x39; A on it begins the battle 11 frames later |

- A or B closes a line, and a direction or X does not. After any other line the player has the pad 41 frames later.
- The battle is on terrain 7, its seed is the field generator's state as it begins, and the encounter's step counter
  is kept.
- The player's look while the rod is out: [looks.md](looks.md#the-players-looks).

In the engine: `sim/fishing.cpp` has the draws and the course, a handler for each stage; the cast is
`sim::wild::State::cast`, begun by `castRod` and ended by `endCast`. Play has the check, the sounds and the lines
(`play_fishing.cpp`) from Y and from the bag's USE; `FieldState::onBridge` refuses the rod. Not made: O263.

## Great Marsh steps

While flag 0x967 is set (a Great Marsh visit, script-commands/500-599.md, Commands 514 and 795), each step that ends on
a tile counts. The flag is the only test: the steps count on Route 201 too.

| Case | What happens |
|---|---|
| Balls left (save section 6 + 0x98) | the steps (+ 0x96) gain one on the step's last frame (24 of a walk) |
| Balls left, the steps 500 or more | script 8801 starts on that frame |
| No balls | the steps stay, and script 8802 starts |

In the engine, `apps::marshStep` from `Game` after a step; a step that starts either script meets no repel step and
no encounter.

Evidence, `confirmed` by `tools/harness/field_marsh_steps.py` from `grass-jit.dst`, one step left: the flag clear,
nothing; set, 5, 498, 499 and 600 steps become 6, 499, 500 and 601 on frame 24, with 8801 started (RAM 0x0203E880, r1)
at 500 and 601; 0 balls, the steps kept and 8802 started; the upper screen shows each script's message. Where to look
came from the explainer, `likely` from its reading, not run: the count is part of the game's after-step chain, which
does not reach it when an earlier event of the step fires or the player's state bit 0 is set (`guess`: forced and
sliding moves). `guess`: the order against the repel's step and the encounter.

**After a Marsh battle** that leaves no balls, 8802 starts if the Pokémon was caught and 8809 if not; with balls left
nothing starts. `confirmed` by `tools/harness/field_marsh_end.py` from battle_marsh.py's state: the last ball's catch
started 8802 and its miss 8809, a catch with one ball left started nothing (the explainer's reading: the battle's end
task tests the balls, then the battle's result word, 4 for a catch).

In play (O123):
- while flag 0x967 is set a step's battle starts with `sim::wild::beginMarsh` and the visit's balls;
- its menu is BALL, BAIT, MUD and RUN (the battle bank's entries 931, 932, 933 and 936; their places in the menu
  `likely`);
- each turn's balls left go back to `ScriptState::marsh.balls`, a catch adds one to the record's byte 7, and a battle
  that leaves no balls starts 8802 or 8809 as above.

Run by `tests/play_test.cpp` (`marshBattle`) on Route 201's grass, not against the game.

## Egg cycles

| Fact |
|---|
| Save block 0's byte + 0x1830 counts walking steps. Each step that ends on a tile adds 1 |
| The step that brings it to 255 sets it to 0 and makes a cycle |
| On a cycle each egg in the party, in slot order, loses 1 from its counter (its friendship, section A + 0x0C) |
| An egg whose counter is already 0 stops the cycle there and starts common script 2031 (file 211 entry 31), which runs 428 (script-commands/400-499.md, Command 428) |
| So a counter that reaches 0 on a cycle hatches on the next cycle, 255 steps later |

Evidence, `confirmed` by `tools/harness/field_eggs.py` from the house state with an egg given by 151:
- with the byte at 250 and the counter 3, the counter is 2 after the fifth step and the byte 0, then 1;
- with the counter 0 the fifth step starts 2031 (RAM 0x0203E880, r1) and the counter stays 0;
- with the state's own byte (45) 4 steps change nothing;
- a long walk with the counter at 3 dropped it at steps 210, 465 and 720: 255 apart.

From the explainer's reading, `likely`, not run: the check is in the after-step chain after the Great Marsh count, and
does not run when an earlier event of the step fires; a cycle also adds 1 to game record 0xB and sends score event 0xF
before 2031 starts.

**The amount:**

| Case | Amount | Confidence |
|---|---|---|
| A party member that is not an egg has ability 49 (Flame Body) | 2 | `confirmed` by the fourth case of `tools/harness/field_eggs.py` (a Magmar given by 150 after the egg: the counter 3 became 1 on the cycle) |
| Ability 40 (Magma Armor) | the same | `likely` from the explainer's reading, not run |
| An egg whose counter is below the amount | loses only what it has | `likely` |
| Today one of 12 dates (month and day 1/12, 2/14, 3/3, 4/1, 5/1, 6/11, 7/7, 8/21, 9/7, 9/28, 11/21, 12/14) and save block 0 + 0x10's word + 0x34 is 0 | the cycle is 230 steps | `likely`, not run |

**The hatch writes**, `confirmed` by the fifth case of `tools/harness/field_eggs.py` (2031 run to its end with B, so no
nickname). Of the member's decrypted sections only these change:

| Field | Value |
|---|---|
| Friendship (A + 0x0C) | 120 |
| The IV word's egg bit (B + 0x13 bit 6) | cleared |
| The name | the species' over the egg's |
| The met place (B + 0x1E and D + 0x18) | the same value in both |
| The met date (D + 0x13-0x15) | |

The egg's own place and date stay. The Pokédex's caught and seen bits for the species are set. From the explainer's
reading, `likely`: the met place is the zone's place (3002 above 2000); score event 0x16 when the species was not
caught before; a nickname counts game record 0x31.

In the engine, `sim::eggs::step`, `ready` and `hatch`. `Game::step` runs the cycle after the Great Marsh's count and
before the repel's (`guess`: the order against the repel and the encounter), with the count in the game state and the
save; 428's hatch is played at once, with no nickname (O108); a hatched egg's save entry is written as above. Run by
`tests/play_test.cpp` (`eggHatched`) on Route 201, not against the game. Not done: the 230-step dates.

## Poison

`confirmed` by `tools/harness/field_poison.py`: from box_deposit.py's start, the members given with 150 and their
status, HP and friendship set in the save's party, the player walking left and right in the house; each case from a
fresh load.

| Fact |
|---|
| Poison is the first link of the step chain |
| On every 4th finished step each member that is poisoned (status bit 0x08) or badly poisoned (0x80), is no egg and has HP loses 1 HP, and the party's routine (0x02054B04) runs on those steps only |
| Over 12 steps a member at 20 HP is at 17, for both kinds |
| A member at 0 HP and an egg, both poisoned, are not touched; a second member beside them is |
| A member at 1 HP stays at 1 |
| When a member is at 1 HP after the step (reached now, or there before it), script 2003 (file 211, entry 3) starts on that step |
| Three members reaching 1 HP together start it once, and each leaves it with status 0 and 1 HP |
| A party whose only member is at 1 HP is not whited out: 331 is not run and the player stays where the script started |
| The member at the end loses friendship by its band: 100 became 95, 200 became 190, and 3 became 0 (event 7, the same numbers as a faint far above's, battle.md, Friendship) |

The explainer's reading, `likely`, not run:
- The routines that read and keep the count are at 0x0203A790 and 0x0203A78C. It counts every step, poisoned or not,
  and nothing here clears it. No generator is drawn.
- The step that starts 2003 runs nothing else of the chain: no Great Marsh step, egg step, repel step or encounter. A
  step that only hurts goes on through the chain.
- 2003 holds the people, calls 503 for each party place and shows message 213:66 with the member's name for each it
  cures, each waiting for A or B, then counts the members able to fight (411 with 6). With none it would white out by
  331, which a member left at 1 HP never allows.
- Sound 1552 plays on a hurting step.

The picture's shake on such a step: `confirmed` by `tools/harness/poison_shake.py`.

| Fact | Value |
|---|---|
| Start | 4 frames after the HP falls |
| What moves | the main screen's 3D layer, sideways, in bands of 10 lines |
| Direction | the first band to the right, the next to the left, by turns |
| Shift, a frame each | 1, 0, 2, 0, 3, 0, 2, 0 and 1 pixels |
| The field | does not wait for it |

**The count** is a u16 of the save's section 6, at + 0x94. `confirmed` by `tools/harness/script_poison_count.py`: it goes
up by 1 a step and round from 3 to 0, the HP falls on the steps that bring it to 0, and with 3, 2, 1 or 0 written there
the first HP falls on step 1, 2, 3 or 4.

Play keeps the count in the script state (`ScriptState::poisonSteps`), reads it from a save and writes it back, and
runs the rule in `sim::poison::step`; the shake is drawn (`apps::poisonShake`) and sound 1552 played.

## After a battle beside a companion

`confirmed` by `tools/harness/field_companion_heal.py`, from a wild battle by 701 won with one Pokémon while a second
waits with 5 HP, poison and 1 PP in its first move:

| Flag 0x961 | The second after the battle |
|---|---|
| set | all its HP and PP and no status; command 334's routine (0x02097284) ran once |
| clear | as before the battle |

A battle that ends in another way but a loss does the same (`likely`, the explainer's reading). Play heals in
`Game::afterTurn`, before the field starts again; a Frontier battle is left out (`guess`).

## Friendship by walking

| Fact |
|---|
| A u16 at save block 0 + 0x0E40 counts walking steps. Each counted step adds 1 (0xFFFF goes to 0) |
| When that makes it 128 or more, it goes to 0 and each party member, in slot order, draws once from the field's generator |
| An egg and a fainted member draw too |
| An odd draw does nothing |
| An even draw gives 1 friendship, up to 255: 2 in a Luxury Ball, and half as much again, rounded down, with a Soothe Bell held (3 with both) |
| An egg's counter does not change |

`confirmed` by `tools/harness/field_friendship.py` from the house state, an egg and four others in the party:
- the count set to 127 and the generator pinned on the step, six seeds: every member's friendship as the draws say;
- at 126 no draw;
- from 0x017F and 0x01FF the count goes to 0 with five draws;
- in grass these draws come on the step's frame just before the encounter's first.

`likely`, the explainer's reading (`~/pt-explainer/out/field-code-gaps.txt`, part D; `friendship-rule.txt`), not run:
1 more at the place its egg was had; a step that starts a trigger's, an egg's or a repel's script, or a warp, is not
counted.

**Variables.** The same address is script variable 0x404A. The same routine then adds 1 to variable 0x403A, the walked
steps that command 534 reads and 533 clears (script-commands/500-599.md); it stops at 10,000. `confirmed`, a write
watch over 90 steps of a new game: both on the same frame of each; 9998 became 9999 and 10,000 and stayed, 0xFFFF
became 10,000; a step onto a trigger or a warp counts in neither.

**The step out of a door** counts for nothing: with a repel of 100 (written) the repel, the egg cycle's count, this one
and 0x403A all stay over it, and all four move with the next step (`confirmed`, out of the player's house, zone 414 to
411). That it does not count for the Day Care, poison, the Great Marsh and the Poké Radar either is `likely`, the same
chain. Whether a trigger on that tile starts was not run, and play starts it.

In the engine, `sim::eggs::befriend`, with the count in `sim::wild::State::friendshipSteps` and the save.

## People who move by themselves

A person's movement code (the event's u16 at 4, [events.md](events.md#people-32-bytes)) says how they move with no
script running. The field moves its people on every second frame (an **update**), one after the other in the order of
their records, and all their draws are from the field's generator. On a frame that ends a step, the encounter's draws
come first.

| Codes | What they do |
|---|---|
| 2, 6-0xD, 0x2D, 0x2E | Look round. A wait is drawn: 16, 32, 48 or 64 updates (the draw mod 4). When it is over, two draws: the next wait, then the way (the draw mod the number of ways). The turn is at once |
| 3, 4, 5 | Wander. The same wait, then the way, drawn wait - 1 updates after it, or a whole wait after the first of all (below). They turn, and walk a tile that way in 16 frames, unless it is out of their range or something is on it. The next wait is drawn 9 updates after the way, or 2 if they stayed |
| 0x12, 0x13 | Spin, a quarter every 46 frames, with no draw |
| 0x14 | There and back: the way they were placed facing, to the end of their range, and back home |
| 0x15-0x2C | A round of four ways, but for the nine codes named under Patrols |
| 0x32 | Behind a partner, the other person whose script names the same trainer: as the partner starts a step, they start theirs onto the tile it leaves |

The ways, in the order the draw or the round counts them (U up, D down, L left, R right):

| Code | Ways | Code | Ways | Code | Ways | Code | Ways |
|---|---|---|---|---|---|---|---|
| 2, 3 | U D L R | 0xD | D L R | 0x1A | L R D U | 0x24 | D L R U |
| 4, 0x2D | U D | 0x12 | U L D R | 0x1B | D U L R | 0x25 | U L D R |
| 5, 0x2E | L R | 0x13 | U R D L | 0x1C | R D U L | 0x26 | D R U L |
| 6 | U L | 0x15 | U R L D | 0x1D | L U D R | 0x27 | L D R U |
| 7 | U R | 0x16 | R L D U | 0x1E | U D R L | 0x28 | R U L D |
| 8 | D L | 0x17 | D U R L | 0x1F | R L U D | 0x29 | U R D L |
| 9 | D R | 0x18 | L D U R | 0x20 | D R L U | 0x2A | D L U R |
| 0xA | U D L | 0x19 | L R D U | 0x21 | R U D L | 0x2B | L U R D |
| 0xB | U D R | | | 0x22 | U D L R | 0x2C | R D L U |
| 0xC | U L R | | | 0x23 | L R U D | | |

| Topic | Rule |
|---|---|
| **Range** | The event's u16s at 20 (x) and 22 (z), -1 for any: the tiles they may go each side of the tile they were placed on |
| **Patrols** (0x14-0x2C) | Walk with no pause, a tile in 16 frames. They go on to the next way when the next tile is out of the range, or when they are back on home's column (a way left or right) or row (up or down). A round starts from home with the first way of its list. Where something else is in the way they walk on the spot and try again every 18 frames |
| **Nine codes walk no closed round** | 0x16, 0x17, 0x19, 0x1A, 0x1B, 0x1E, 0x1F, 0x22 and 0x23, whose second way is the first one back. They walk past home and go on along the edges of their range; what they choose there is not known |
| The nine codes, more | The game's list is L R D U for both 0x19 and 0x1A (U L R D has no code), and the two still part after some steps. No person on the ROM's events has one of the nine, and no command 109 sets one. The engine does not walk them as the game does: it lets them stand (O266) |
| **Trainers who look round on patrol** | By the event's sight kind, with codes 0x14-0x2C. They see the player the way they look. Kinds below |
| **The first wait** | Those who look round draw it when the map places them, in order; those who wander at their first update. All waits start with the first update; the wanderers' own first draw is not counted as one |
| **A load** | Between the zone's change and the first update the game reads the map for about 60 frames, and nobody moves or draws but for the first waits drawn as they are placed. The engine has no such load |
| **A step's two tiles** | From its first frame a step holds the tile left and the tile walked to: the player can walk onto neither. Only the tile walked to counts for an A press and for a trainer's sight |
| **Scripts** | 96 stops everyone where they are, mid-step too, and does not wait for them. The one talked to, and a trainer who has seen the player, first end their step; the talk goes on (and they turn) after it. The field's menu stops everyone too. All go on from there when it ends |
| **A running player** | Inside the square of a trainer's sight range (sight kind 1 or 2), turns one who looks round toward them at once, left or right before up or down. While they are there the wait stops and nothing is drawn. A walking player changes nothing |

Trainers who look round on patrol, by sight kind:

| Kind | What they do |
|---|---|
| 4 to 6 | stop after as many steps as the event's u16 at 16 says (after each with 0), for four looks 16 frames apart, and walk on 14 frames after the last begins |
| 4 | looks to the two sides of its way in turn (left and right, or up and down); each stop starts with the other side than the one before, the first with left or up |
| 5 | turns up, left, down, right, starting after its way |
| 6 | the other way round from 5 |
| 7 | does not stop: it turns a quarter, as kind 5, with each step, and keeps its way |

The first wait is `confirmed` for the wanderers by `field_match.py` in Twinleaf Town (zone 411, one of code 3): entered
three times, first waits of 64, 32 and 32, the way 64, 32 and 32 updates after the draw, and each later one wait - 1.

### Far people

The game holds four map blocks of 32 x 32 tiles, two each way: the block of the player's tile less 16, and the next.

| Case | What happens |
|---|---|
| A person placed on another block | has no ground (status 0x1000): draws their first wait, then nothing, and stands still until their block is held |
| Someone who has had ground, when the block goes | keeps it, and goes on turning and drawing, but never steps onto a block not held |
| One in the middle of a step | loses it at once |

`confirmed` by `tools/harness/field_far_people.py`, two walks over a block's middle and back in zone 45: 28 people, a
draw by none of those without ground, 190 by those left behind and no step. There the ground came 12 to 26 frames into
the player's step over the middle, as the blocks were read from the card, and went 4 frames into it.

### Evidence

| Claim | Confidence | Evidence |
|---|---|---|
| Every draw's frame, person and result for codes 2-0xD, 0x2D and 0x2E over 1,200 frames in eight zones; every tile of twelve patrols over 700 frames; both codes that spin; the two tiles; the talk | `confirmed` | `tools/harness/field_own_movement.py` |
| The lists of ways of codes 0x15-0x2C, the rounds of every person on the ROM's events who has one, and all 24 codes given to one person on open ground | `confirmed` | `tools/harness/field_rounds.py` |
| The trainers who look round on patrol, and those who follow a partner | `confirmed` | `tools/harness/field_lookouts.py` |
| Kind 8, kind 7 the other way round, is on no event | `likely` | the explainer's reading |
| The running player, with codes 7 and 0xB and the player to the right | `confirmed` | `tools/harness/field_runner_turns.py` |
| The first waits, the walk on the spot, the menu, and a trainer's sight mid-step | `likely` | seen in harness runs that were not kept as a script |
| Spinning trainers turn to a runner too; 98 stops a person as 96 does; people placed by walking into a zone start as after a warp | `likely`, not run | the explainer's reading (`~/pt-explainer/out/people-own-movement.txt`) |

In the engine, `sim::moveOwn` (`src/sim/field_own_movement.cpp`), a handler for each kind, with the state in
`sim::OwnMovement`. Those who look round draw the first wait at the first update, not when placed: the same draws in
the same order. `OwnMovement::far` holds those without ground; it changes with the player's step over the middle, with
no time for the card (O266).

## Level scripts

A zone's level script file (game-scripts.md, Level scripts) holds entries of four types. The game runs them so:

| Type | When | How |
|---|---|---|
| 2 | every zone change, by warp or by walking across a border, before the zone's people are made | at once, to its end |
| 4 | each start of the field: after a warp, a load, a battle, a screen that closed the field | at once, to its end |
| 3 | the same starts, after 4, once the map is built and its music started | at once, to its end |
| 1 | each idle frame, before talking, signs, steps and the menu: the first row whose variable holds its value | as an event |

- Types 2-4 take the first entry of the type; its value's low half is the script number.
- A script run at once runs in its own context, its step called until it ends, inside one frame.
- A walk across a border runs only type 2: the field does not start again.
- A load from a save runs 4 and 3, not 2 (`likely`, the explainer: 2 also runs there when a flag at 0x0206ADBC says the
  game starts elsewhere).
- Type 1 runs only while no screen is over the field, the field's start is over and no field task runs: not during
  the fade-in or the walk out of a door.
- Nothing marks a row done: one whose script leaves its variable runs again on the next idle frame.

Evidence, `confirmed` by `tools/harness/field_level_scripts.py`, the runner (0x0203F5C0, r1 the type) and the number
routine (0x0203EB20, r2) hooked, with a zone's level script file changed by writing its header's +6 before entering:

| Start | Case | Seen |
|---|---|---|
| `grass-jit.dst` | walking down from Route 201 (342) into Twinleaf (411) | the zone word changes on the frame the player reaches the first tile; type 2 runs the frame after and starts Twinleaf's script 1; no type 3 or 4 runs (also with files 907 and 917, which hold them). That step takes 19 frames, not 16; with file 897 (no entries) 18 |
| the same | file 985 (type 2, and rows 0x40A4 = 0 for script 2, 0x410F = 1 for 11, 0x40A4 = 3 for 3) | no row holding, no script; 0x40A4 0, script 2 four frames after type 2's; 0x410F 1 alone or with 0x40A4 3, script 11; 0x40A4 0 and 0x410F 1, script 2, the first. Written mid-walk, 0x40A4 0 starts script 2 on the next frame |
| Twinleaf | 917 (type 3 script 2, no type 4), the bag opened and closed | the runner for type 4, then 47 frames later for type 3, which starts the script; no 2 |
| Twinleaf | 1045 (types 2, 4 and 3), its type 4 entry changed in RAM to Twinleaf's script 1, which ends at once | type 4 starts it, and type 3 follows on the same frame as with 917 |
| Twinleaf | 1045's type 4 left at script 2, an event that waits | type 4 never ends and the field's start stops there: type 3 is never called (also with 907 and 713). The game's own type 4 scripts end at once |
| `whiteout-center.dst` | out of the Pokémon Center's door into 418 with 907 or 917 | type 2 the frame after the zone changes, 4 thirteen frames later, and with 917 3 sixty frames after the zone |
| the same | 985 with its row holding | script 2 starts only once the walk out of the door is over (about 200 frames after the zone) |

The routines and the field's conditions came from the explainer (`likely`):

| Part | Routine |
|---|---|
| Run at once | 0x0203F5A4 |
| Type 2 | at the end of the zone entry 0x020531C0, before the people are made (0x02053320) |
| Types 4 and 3 | in the field's start 0x021D0DA4 (overlay 5) |
| Type 1 | from the field's per-frame control 0x0203CF5C |

`guess`: which other screens close the field (the party, the Pokédex, the trainer card, the options); the bag is seen.

In the engine:
- `sim::FieldWorld::levelScript` gives the number for a kind (`sim::LevelKind`).
- `apps::Game` runs Entry on every zone change (the field's step, 190's warp, a white-out, a game not loaded from a
  save) and places the zone's people again after it; Start and Built after a warp, a battle's end, a start and
  `fieldStarted` (the field menu's screens); and the rows on a frame with no script, no message, no party use and no
  walk out of a door, before talking.
- A script run at once that waits on more than frames, or fails, is dropped with its error kept (`scriptError`), and
  the zone is entered all the same.
- Entering each zone from a new game, 40 zones' scripts failed so when counted: 34 on a command with no meaning yet, 3
  on 811 with no party event bits (O132), 2 on 568's kinds 6 and 9, 1 on 447 with no save. Kind 6 now answers; kind 9
  waits on section 14's records, which play now gives from the save.
- The rows wait while a warp passes (`!sim::passing(state)` in `Game::runScripts`, `src/apps/play_step.cpp`). The
  door's walk is modelled ([Out of a door](#out-of-a-door)).
- Not made: the dark screen of a load that play does not
  model ([Fades of a warp](#fades-of-a-warp), O25).

## A script's walk over a border

`confirmed` by `tools/harness/script_border.py`: a script walks the player from Route 201 (342) down into Twinleaf Town
(411), alone or while a person walks 12 tiles left. Frames count from the player's 94.

| Frame | What changes |
|---|---|
| 34 | the third step begins: the player's location takes the tile over the border and the zone's number changes; the player's own record is still on the tile before |
| 35 | variables 0x4000-0x401F are cleared, the type 2 level script runs (no type 4 or 3), and the people are exchanged |
| 36 | the last of the new zone's people are up |
| 157 | the old zone's music has faded out, 123 frames after the change; the new zone's starts |

The walk does not stop, and the script goes on in both zones.

People on a walk over a border:

| A person | What happens | Evidence |
|---|---|---|
| Both zones list: the same id, and one of the two has script 0xFFFF and names the other's zone ([events.md](events.md)) | stays where they are and goes on with their movement list; the script waits for it | `confirmed`, id 3 of Route 201 |
| Kept by 108 | the same | `confirmed`, id 2 of Route 201 |
| Of the old zone only | gone. The rest of their list moves whoever takes their record, and the script still ends | `confirmed`, id 2 of Route 201; the new person walked off in their place |

By a static scan of the ROM's scripts, following each walk (94) of the player from every trigger, person, sign and level
script row, only the Great Marsh tram's six stop scripts (8803-8808) cross a border: `likely`. The scan does not follow
Surf, Rock Climb, Waterfall, or a person named by a variable. The place name shown on entering was not looked at.

In the engine: `Game::crossBorder` for a step a script makes, `sim::FieldWorld::enter` for the people, on a step from the
pad too. The zone, the clear and the people change in one frame. The list of a person who goes ends at once, and no one
takes it over. Whether a script's walk makes the game stand still as the pad's step does was not measured; ours does not.

## A step over a border

`confirmed` by `tools/harness/field_border.py`: the player steps between Twinleaf Town (411) and Route 201 (342) with the
pad. Frames count from the zone's change. On foot both ways, running and riding north, and with the pad let go at the
change, the frames are the same:

| Frame | What changes |
|---|---|
| -1 | the step begins; the old zone's people have their last update, draws too |
| 0 | the zone's number and the player's location, which is the tile over the border |
| 1 | variables 0x4000-0x401F are cleared and the type 2 level script runs |
| 2 | the new zone's people are up, and those whose kind draws as it is placed have drawn |
| 4 | the player moves on; frames 1 to 3 moved nothing, so the step takes 19 frames on foot, not 16 |
| 5 | the new people's first update, with the first waits of those who wander |

The 3 frames are 2 where the new zone has no entry script ([Level scripts](#level-scripts)). They look like the time the
game needs for the work (`guess`): the Great Marsh's tram crosses two borders and loses none of them.

In the engine: `Game::frame` calls `Game::crossBorder` on the step's second frame, and `FieldState::standstill` holds the
whole field for the frames after it. A ledge, ice and a slope over a border go the same way; they were not measured.

## Listed people

The Distortion World's zones 573-577 and 579-583 have people outside their event files: commands 785 and 786 add and
remove them ([script-commands/700-799.md](script-commands/700-799.md), Commands 785 and 786), and the zone's load puts
some up. Overlay 9 (loaded at 0x02249960) holds the table at 0x02252EB4: pairs of a u32 zone and a pointer, ended by a
null pointer. Each pointer leads to a null-ended list of pointers to 0x28-byte records (records are shared between
lists):

| Offset | Size | Meaning |
|---|---|---|
| +0x00 | 2 | When the person is up, the kind (below) |
| +0x02 | 2 | The kind's value |
| +0x04 | 2 | 1: a pose of the overlay's for the person, with +0x06 its parameter; 0 in every record (`guess`) |
| +0x08 | 32 | A person as in an event file ([events.md](events.md)): id, look, movement, kind, flag, script, facing, ..., tile x and z at +0x20 and +0x22, height (s32 16.16) at +0x24 |

| Kind | The person is up |
|---|---|
| 0 | always |
| 1 | while a bit (the value) of the Distortion World's own progress word is clear |
| 2 | while that bit is set |
| 3 | while variable 0x4055 is equal to the value |
| 4 | while variable 0x4055 is at most the value |
| 5 | while variable 0x4055 is at least the value |
| 6 | only when 785 adds it, never at the load |
| 7 | a flag test (`guess`; no record has it) |
| 8 | while variable 0x405B is the value |

A record whose condition holds is put up unless its flag is set, as an event file's person; of the records with one id,
the first that holds. The ROM's 10 zones' lists hold 45 entries.

`confirmed` by `tools/harness/field_listed_people.py`, from the house state with a warp (190) to the zone after setting
0x4055:

| Case | Seen |
|---|---|
| Zone 579, 0x4055 0 | 128-130 (kind 2, bits 0-2) up at their records' tiles (75, 68), (98, 67) and (86, 56), facing up; the tile height is the record's height / 0x8000 (258 for 0x810000). 131-133 (kind 6) are not up |
| `785 131` | 131 up at its record's (86, 58), height 226 (0x710000) |
| Zone 580, 0x4055 at 6 | 134 up at (85, 80) facing up |
| Zone 580, 0x4055 at 7 | 134 up at (84, 84) facing right: kind 3's two records of one id |
| Entering 579 | also puts up zone 580's 135-143 (kind 0) |
| Entering 580 | puts up 581's 129 (kind 4, 0x4055 at most 8) |

- The zone's list and the zone below's are both loaded (the zone below in overlay 9's lift table,
  [distortion-world.md](distortion-world.md), Lifts; 582 has none).
- Zone 580's kind-2 records (bits 3-8 and 13-15) are not up, so after a warp from the house state the progress word has
  bits 0-2 set and those clear.

The explainer named the table, the creator and the conditions (`likely`; the table's lists of pointers were read from
the ROM, the explainer's answer had them as lists of records). Not settled: where the progress word is kept and what
sets it, what the status bits the overlay sets on these people change (blocking, the floors on walls), 785's frame
before a new person is drawn, and 785's status 0x40000 in zone 580 for 135-143.

In the engine (`sim::parseListed`, `FieldWorld::listed`):
- The zone's records then the zone below's are placed with the event file's people, the progress word taken as bits
  0-2 set (`kDistortionBits`); 785 and 786 change them in `FieldWorld::place`.
- A listed person's index is `kFirstListedIndex` plus its place in those records, and talking to one runs its record's
  script.
- The records' tiles are the Distortion World's shared space, so the zone's origin is taken off them for its grid
  (distortion-world.md, tw_arc; `confirmed` for 579's 0x80 by `tools/harness/field_listed_people.py`).
- That the height word is the shared space's too is `likely`, as the objects' y is. Its high half is in tiles, as x and
  z (0x81 for 579's 129, a tile over the zone's 128).
- The engine took the height as 16ths of a tile until 2026-12-19, which put the people 60 to 110 tiles down and kept
  them only where a floor near that was found. 581's Cyrus at (85, 70) found none near and stood far below the player,
  so after his walk down to (85, 74) he could not be talked to; the game starts his battle there
  (`tools/harness/distortion_581.py`).
- A listed person stands at the record's height, whatever floor is there. Until 2027-01-01 the engine put them on the
  nearest floor: in 579 the zone below's people stood on 579's own, and A on them ended in an error.

## Hidden people

Bit 0x200 of a person's flag word (record + 0) hides the person from drawing only (`confirmed` by
`tools/harness/field_hidden_person.py`, from the house state of `script_commands.py`):

| Case | What happens |
|---|---|
| 434 | sets it; the person's render object's visible byte (+0x24) is 0 the next frame and the screen no longer draws her |
| 433 | clears it, and she is drawn again |
| The bit set | she still blocks the player's step, and A still starts her script |

By the explainer's reading (`likely`), her shadow and the other effects attached to her are hidden with her, and the
routine that rebuilds people from their stored records clears the bit. Whether a hidden person still moves is not run.

In the engine: 433 and 434 ask it in `ScriptState::peopleShown`; `FieldWorld::place` sets `Person::unseen` on the
person with the id, which the state saves and play does not draw (with her shadow and reflection). A zone's people are
placed again on entering it, unseen cleared.

## People named by id

A script names a person by local id (94 and the other commands that act on a person; game-scripts.md, Movement
lists).

| Fact | Confidence | Evidence |
|---|---|---|
| The game takes the first person record in use with the id, in array order, but never one with status bit 0x02000000 | `confirmed` | `tools/harness/field_scriptless.py`: Route 201 (zone 342) has two people with id 5, the professor (event 5, script 15) and event 7 (script 0xFFFF, the bit set). A 94 on id 5 moved the professor, and with the bit swapped between the two records the other one moved, though the professor's record comes first |
| The bit is set when the person is made from an event whose script is 0xFFFF | `confirmed` | the same run |
| Such people are still drawn and still block | `confirmed` | the same run |
| Such people are placed whatever the flag of their word 8 says, which is a zone's number ([events.md](events.md)) | `confirmed` | `tools/harness/script_zone_flag.py`: with flag 342 set in zone 411, and 411 or 418 in zone 342, they are up; flag 370, a real one, hides its person |
| The lookup is 0x0206251C, and where the bit is set | `likely` | the explainer named them |
| No two people share an id once those without a script are left out, so the order never decides | | the explainer's reading of every event file |
| Which other commands use the same lookup | | the explainer's reading, not run |

The engine skips them in every lookup by id (`sim::namedBy`).

## Trainer sight

Who sees the player, and the walk up after: [trainer-sight.md](trainer-sight.md).

## In the engine

Play walks and runs, rides the Bicycle, jumps ledges, takes warps and doors (with the lifts' exits that lead back),
runs step triggers, and keeps the Pastoria Gym's water levels, each with the timings above.

### The state and the world

`src/sim/field.*`:
- The state (`sim::FieldState`: zone, tile x and z on the zone's grid, height y in 20.12, facing, motion, the motion's
  frame and length, frames so far), saved and loaded whole (versioned, checksummed).
- The world (`sim::FieldWorld`) answers from the ROM, once read and then kept: a tile's permission word, the ground's
  height at a tile's middle, the zone of a tile's cell, the warp on a tile and a warp's fields.
- `sim::position` gives where to draw the player (20.12 from the grid's corner), for the zone viewer later.
- `FieldState::previousZone` is save section 6's record 2's zone (script-commands/500-599.md, Commands 512 and 284): a
  warp (a move of more than one tile into another zone), 190, a party move and a white-out set it to the zone left; a
  walk across a border does not. `FieldState::returnPoint` is record 3 ([Warps that lead back](#warps-that-lead-back)).
- A step keeps every part of the state the rules do not set.
- Heights: block-local, the tile's middle at ((tile × 16 + 8) − 256) units from the block's centre, rows by z
  (maps.md, both guesses). The grid's height plane lifts only the drawing.

### People

- `FieldState::people` holds the zone's people (`sim::Person`: index in the event file, the event's id, look and
  movement word, tile, height, facing, motion, frame and length, hidden), saved with the player (field state version
  5).
- `sim::movementOf` gives the movement word by local id for script command 685, as the game reads it from its records
  (`confirmed`, game-scripts.md). The game skips records with bit 0x02000000, the bit of a person whose event has no
  script ([People named by id](#people-named-by-id); an older reading here, a person hidden by a script, was a
  `guess`). `movementOf` uses `sim::namedBy` (`src/sim/field.h`), which skips hidden people and those with no script.
- Entering a zone, by a warp or by a cell of another zone, places them anew from its event file: standing, on the
  ground nearest the event's height word, in tiles ([events.md](events.md), People) (at that height, marked as without
  ground, where there is none and the person is not a listed one: script-commands/800-899.md, Command 813), facing as
  the event's facing word with 0 up, 1 down, 2 left, 3 right, and down for any other value.
- `FieldWorld::enter` places them for a state made by hand, as a game's start.
- Placing reads the script state (`script::ScriptState`, passed to `FieldWorld::enter` and `Field::step`): a person
  whose event flag (word 8) is set is not placed, as the game makes no record for them (`likely`, [looks.md](looks.md)),
  and a look of 101-116 is replaced by saved variable 0x4020-0x402F (101 `confirmed`, the rest a guess, looks.md).
- The overloads without a script state use a new game's (no flag set, every variable 0) for callers that keep none
  yet. With the ROM, every zone's people place from a new game's state (3,555 people).
- `sim::position` gives where to draw a person.
- The facing values are `confirmed` (the game's people records use the player's encoding,
  [game-scripts.md](game-scripts.md), command 104). Tile and facing as placed match the event for the one person
  compared (the rival's mother), so placement is `likely`; the height and the facing for values above 3 are guesses.
- Hiding: `Person::hidden` and `Person::unseen` (`src/sim/field.h`; [Hidden people](#hidden-people), 433 and 434).

### The rules

`scripts/field/step.lua`: the movement rules in Lua over that state ([scripting.md](../design/scripting.md)), with the
world's answers as host functions. `scripts/field/timing.lua`: the frames each motion takes, from
[Timings](#timings). Inputs:

| Input | Holds |
|---|---|
| `warp0`-`warp3` | the zone a warp of the zone leads to after command 645 sent it elsewhere, -1 for one as the event file has it ([script-commands/600-699.md](script-commands/600-699.md), Command 645) |
| `moved0`-`moved7` | the tile (x \| z << 16) a warp stands on after command 394 moved it, -1 for one where the event file has it (Command 394) |

The rules as they stand:
- A press in a new direction turns in place.
- A press in the facing direction walks (runs with B, once `ScriptState::runningShoes` is set:
  script-commands/300-399.md, Commands 345 and 346) one tile, unless the tile is blocked, when the player bumps.
  Blocked: off the grid, bit 15 set and no warp, or in the Eterna Gym its grid for the count of turns
  (script-commands/700-799.md, Commands 713 and 714).
- On arriving, the zone becomes the cell's zone, the height that of the plate under the tile's middle nearest the old
  height, and a warp on the tile moves the player to its target zone's arrival warp, except on mats and stairs, whose
  warp is taken by walking off them as [Warps](#warps) says.
- A warp to 0xFFF ("elsewhere") is followed to the return point when its arrival is 0x100 and the record's zone and
  warp exist, and not followed otherwise (`leads` in `scripts/field/step.lua`;
  [Warps that lead back](#warps-that-lead-back)).
- A warp takes its time in play ([Fades of a warp](#fades-of-a-warp)).
- Each motion decides on one frame and ends `timing.lua`'s length later; the next is decided on the frame after, so the
  engine's frames match [Timings](#timings) (`tests/field_test.cpp` replays `field_timing.py`'s cases), and the pad is
  read on even frames of the state's count.
- Turning, walking, running, bumping, input and mats are as the harness shows; blocking, heights, other warps and
  arrival are guesses where no section above names a run.

### Talking and movement lists

- Talking (`FieldWorld::talk`, called on a press of A): when the player stands and no script runs, the person on the
  tile ahead with a script has it started (`formats::resolveScript` with the zone's own file and bank), its script
  number becomes the event's number (`ScriptState::number`, read by 228), and `FieldState::talking` keeps their event
  index (saved, field state version 4).
- `FieldWorld::follow`, after each frame of the scripts, makes what they asked of the field, so far 104's turn: the
  person talked to faces the player, the player's facing turned round (`confirmed` from three sides, game-scripts.md),
  and forgets the talk once no script runs.
- While a script runs `Field::step` reads no pad (`confirmed`: during the test-bed script the player does not move).
- With the ROM, talking to her from below starts file 1053 entry 0, the script the harness runs.
- Which frame of a press starts the talk is not modelled. Talking across a counter is (`kCounter` in
  `src/sim/field_place.cpp`; [talking.md](talking.md)).
- Movement lists (script command 94, [game-scripts.md](game-scripts.md), Movement lists): `FieldWorld::follow` takes
  each request on the frame the script makes it, for the player (255) or the first person present, not hidden, with
  that local id; a request for an id no one has is counted done at once.
- `FieldState::scripted` keeps each running list with the frames it has run (saved, field state version 6).
- A list plays a frame after it is taken, each repeat for its measured frames, and is counted done
  (`ScriptState::moving` less 1) on the frame of its 94 plus the repeats plus 2, as the harness counts it
  (`confirmed`, `script_movement.py`).
- A walk sets the facing, moves the tile at the end of each tile's share of the repeat, and ignores collision
  (`confirmed` for the test-bed person). A turn sets the facing and shows the turn's motion (what the game shows is a
  guess). A wait changes nothing.
- Action 71 locks the object's facing and 72 frees it (`facingLocked`, saved, field state version 14): while locked,
  faces, walks and turns keep the facing (`confirmed`, `script_movement.py`; game-scripts.md, Movement lists).
- While a list moves the player `Field::step` runs no rules and reads no pad. A warp drops the running lists (O40).

## Questions

For the harness, from `grass-jit.dst` (harness-rng's state, standing in the overworld). The player's record is in
[Timings](#timings).

1. ~~Walking~~, 2. ~~Running~~, 3. ~~Turning~~, 4. ~~Bumping~~, 5. ~~Between steps~~: answered in
   [Timings](#timings). Still open from them: whether a run can start on a tile entered by a turn, and the bump's
   drawing. The bump's sound is 0x601 (`BUMP` in `tools/harness/field_side_walls.py`; [Side walls](#side-walls)).
6. **Blocking**: clear bit 15 under a wall and walk through it (maps.md's question); which behaviour bytes block too
   (water; ledges are answered in [Ledges](#ledges), side walls in [Side walls](#side-walls)) and which change
   movement (ice, sand, tall grass).
7. **Heights**: the player's y on a slope and on a bridge; which plate wins where they overlap; the grid's height
   plane and its unit.
8. **Warps**: mats, the two stairs and doors are answered in [Warps](#warps); so are 0x62, 0x63, 0x6C, 0x6D and 0x6F
   (`field_exits.py`), what 0xFFF leads to ([Warps that lead back](#warps-that-lead-back)) and the frames of the fade
   ([Fades of a warp](#fades-of-a-warp)). Open: the other behaviours under warps (0x6E, 0x6A, 0x6B, 0x67, 0x2C, 0x60,
   0); where the player faces on arrival. The step out of a door: [Out of a door](#out-of-a-door).
9. **Zones by cell**: when walking across the outdoor grid, the frame the zone changes.
10. ~~Input~~: answered in [Timings](#timings).
