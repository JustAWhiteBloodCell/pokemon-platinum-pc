# Ice and deep snow

Two kinds of ground that change how the player moves on foot (the rest: [field-movement.md](field-movement.md)).

## Ice

`confirmed` by `tools/harness/field_snow_ice.py` (zone 283, a row of ice, behaviour 0x20, from (2, 8) to (15, 8) with
a wall at (16, 8); the player warped by command 190 to (2, 8) facing right): right held 2 frames walks onto the ice
in 16 frames, and the player then goes on right a tile every 8 frames with no key held, to (15, 8), and stands there.
With up held instead of let go, the slide is the same, and up is taken only once it has ended.

The slide is decided when a step ends, by the tile arrived on; it never turns. The player's walk picture is held while
sliding (the explainer's reading, `likely`).

### Rises

A slide keeps a count, 0-3, in the player's record + 0x24, the word that holds the bike's speed level. `confirmed` by
`tools/harness/field_snowballs.py` and its walk below, in the Snowpoint Gym (zone 167):

- The count sets the pace: 8, 6, 4 and 4 frames a tile for 0, 1, 2 and 3.
- Leaving a tile whose own ground slopes changes it: 1 up when the slide goes down, 1 down when it goes up, seen
  going up, down, left and right. A step onto a slope from level ground does not count, though the next tile is higher.
- With a count of 0 a rise is not climbed: the player slides back a tile in 32 frames, still facing up the rise, and
  is then free, on ice too.
- The count is 0 again when the slide ends.

`likely`, not run: a count above 0 meeting a rise into a barred tile also slides back.

### Snowballs

The 19 people of look 118 in zone 167 are snowballs. `confirmed` by `tools/harness/field_snowballs.py`: sliding along
row 8 with a count of 0 the player stops before the first, and all 19 stay; with 1, 2 or 3 each ball ahead is removed
as the step onto its tile begins, with sound 0x65B, and the slide goes on without a stop.

They are back when the zone is entered again (`likely`, seen in one run not kept: 15 left, out by the door to zone 165
and in: 19).

The picture is model member 78 of fldeff.narc; breaking plays the pattern animation in member 165, 11 pictures (the
explainer's reading, `likely`). That each picture stays 2 frames is a `guess`.

The Gym can be walked from the door to the leader's front, (11, 4), in 54 presses: the harness tool gives them in the
game, and each ends on the tile, and leaves the snowballs, that the engine's rules give.

### In the engine

`scripts/field/step.lua`: a step that ends on 0x20 sets `FieldState::sliding`; at the next decision the player slides a
tile (`Motion::Ice`, `FRAMES.ice` by the count, which is `FieldState::speed`) the way they face unless that tile is
barred or someone stands there, the pad not read; a slide that cannot go ends it, or on a rise goes back a tile
(`Motion::IceBack`). The slope of a tile is asked with `rise` (the world's ground at the tile's middle and near its
edge). A snowball in the way of a slide with a count does not stop it: `Field::step` takes it from the people and
keeps it in `FieldState::brokenSnowballs` while `PlayDrawing::drawSnowballs` draws it breaking, from the same model and
its 11 pictures; `AudioCues` asks for sound 0x65B. No stride while sliding is a `guess`.

## Deep snow

`confirmed` by `tools/harness/field_snow_ice.py` (Route 217, zone 340, right held along rows of one kind): a step
begun on behaviour 0xA3 takes 64 frames, on 0xA2 32, on 0xA1 16, decided by the tile the step begins on (a step from
0xA1 onto 0xA8 is a walk's, the next from 0xA8 a run's). With the running shoes (command 346) and B held, the player
still walks from 0xA1 and 0xA2 at those paces; on 0xA8 between them and on Twinleaf's ground the run takes 8. On the
bike in zone 340 the player bumps (sound 0x601) every 34 frames and stays, on 0xA1-0xA3 and on 0xA8 alike, so the
bike's pace on snow is not seen; by the explainer's reading (`likely`) snow does not slow the bike. Sand (0x21) and
0xA8 change no pace by the explainer's reading (`likely`).

In the engine (`scripts/field/step.lua`, `SNOW`): a step on foot begun on 0xA1-0xA3 walks at `FRAMES.walk`,
`FRAMES.snow` or `FRAMES.deep_snow`, running or not.
