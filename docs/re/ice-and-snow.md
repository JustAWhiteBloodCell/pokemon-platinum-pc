# Ice and deep snow

Two kinds of ground that change how the player moves on foot (the rest: [field-movement.md](field-movement.md)).
ROM `CPUE` rev 0 (the tools do not record another). Every run starts from the house state of
`tools/harness/script_commands.py` (`.harness/work/field-house-jit.dst`), with the test-bed script rewritten to warp
the player by command 190, and runs in the interpreter (both tools open the ROM with `jit=False`).

## Runs

| Tool | Case | Set-up |
|---|---|---|
| `tools/harness/field_snow_ice.py` | ice | zone 283, a row of ice, behaviour 0x20, from (2, 8) to (15, 8), a wall at (16, 8); the player warped to (2, 8) facing right |
| `tools/harness/field_snow_ice.py` | snow | Route 217, zone 340; right held along rows of one kind |
| `tools/harness/field_snowballs.py` | counts, rise, walk | the Snowpoint Gym, zone 167 |

## Ice

`confirmed` by `field_snow_ice.py`, ice case:

1. Right is held 2 frames: the player walks onto the ice in 16 frames.
2. With no key held, the player goes on right a tile every 8 frames, to (15, 8), and stands there.

With up held instead of let go, the slide is the same, and up is taken only once the slide has ended (`confirmed`,
same run).

These rules are the explainer's reading, `likely`, not run (the scope of the first two is from commit 670ea594, which
gave all three as the explainer's):

| Rule | Confidence |
|---|---|
| The slide is decided when a step ends, by the tile arrived on | `likely` |
| A slide never turns | `likely` |
| The player's walk picture is held while sliding | `likely` |

### Rises

A slide keeps a count, 0-3, in the player's record + 0x24, the word that holds the bike's speed level (`confirmed`).
The runs: `tools/harness/field_snowballs.py` and its walk ([Gym walk](#gym-walk)), in the Snowpoint Gym (zone 167).

| Rule | Confidence | Evidence |
|---|---|---|
| The count sets the pace: 8, 6, 4 and 4 frames a tile for count 0, 1, 2 and 3 | `confirmed` | `field_snowballs.py` |
| Leaving a tile whose own ground slopes, while the slide goes down: the count goes 1 up | `confirmed` | seen going up, down, left and right |
| Leaving a tile whose own ground slopes, while the slide goes up: the count goes 1 down | `confirmed` | seen going up, down, left and right |
| A step onto a slope from level ground does not change the count, though the next tile is higher | `confirmed` | `field_snowballs.py` |
| With a count of 0 a rise is not climbed: the player slides back a tile in 32 frames, still facing up the rise, and is then free, on ice too | `confirmed` | `field_snowballs.py` |
| The count is 0 again when the slide ends | `confirmed` | `field_snowballs.py` |
| A count above 0 meeting a rise into a barred tile also slides back | `likely` | not run; the explainer's reading (commit 670ea594) |

### Snowballs

The 19 people of look 118 in zone 167 are snowballs.

| Fact | Confidence | Evidence |
|---|---|---|
| Sliding along row 8 with a count of 0, the player stops before the first snowball, and all 19 stay | `confirmed` | `field_snowballs.py` |
| With a count of 1, 2 or 3, each ball ahead is removed as the step onto its tile begins, with sound 0x65B, and the slide goes on without a stop | `confirmed` | `field_snowballs.py` |
| They are back when the zone is entered again | `likely` | one run, not kept: 15 left, out by the door to zone 165 and in: 19 |
| The picture is model member 78 of fldeff.narc | `likely` | the explainer's reading |
| Breaking plays the pattern animation in member 165, 11 pictures | `likely` | the explainer's reading |
| Each picture of the breaking stays 2 frames | `guess` | |

### Gym walk

The Gym can be walked from the door to the leader's front, (11, 4), in 54 presses. `field_snowballs.py` gives them in
the game, and each press ends on the tile, and leaves the snowballs, that the engine's rules give.

### In the engine

`scripts/field/step.lua`:

1. A step that ends on 0x20 sets `FieldState::sliding`.
2. At the next decision the player slides a tile the way they face (`Motion::Ice`, `FRAMES.ice` by the count, which is
   `FieldState::speed`), the pad not read, unless that tile is barred or someone stands there.
3. A slide that cannot go ends; on a rise it goes back a tile instead (`Motion::IceBack`).

| Part | Where |
|---|---|
| The slope of a tile | `rise`: the world's ground at the tile's middle and near its edge |
| A snowball in the way of a slide with a count does not stop it | `Field::step` takes it from the people and keeps it in `FieldState::brokenSnowballs` |
| The breaking snowball's picture | `PlayDrawing::drawSnowballs`, from the same model and its 11 pictures |
| The breaking sound, 0x65B | `AudioCues` asks for it |
| No stride while sliding | a `guess` |

## Deep snow

`confirmed` by `field_snow_ice.py`, snow case (Route 217, zone 340, right held along rows of one kind), except where a
row names the explainer. The pace is decided by the tile the step begins on: a step from 0xA1 onto 0xA8 is a walk's,
the next from 0xA8 a run's.

| Step begun on | Frames, right held | Frames, running shoes (command 346) and B held |
|---|---|---|
| behaviour 0xA3 | 64 | not stated |
| behaviour 0xA2 | 32 | 32 (still a walk) |
| behaviour 0xA1 | 16 | 16 (still a walk) |
| behaviour 0xA8, between them | not stated | 8, a run |
| Twinleaf's ground | not stated | 8, a run |

| Fact | Confidence | Evidence |
|---|---|---|
| On the bike in zone 340 the player bumps (sound 0x601) every 34 frames and stays, on 0xA1-0xA3 and on 0xA8 alike, so the bike's pace on snow is not seen | `confirmed` | `field_snow_ice.py` |
| Snow does not slow the bike | `likely` | the explainer's reading |
| Sand (0x21) changes no pace | `likely` | the explainer's reading |
| 0xA8 changes no pace | `likely` | the explainer's reading |

In the engine (`scripts/field/step.lua`, `SNOW`): a step on foot begun on 0xA1-0xA3 walks at `FRAMES.walk`,
`FRAMES.snow` or `FRAMES.deep_snow`, running or not.
