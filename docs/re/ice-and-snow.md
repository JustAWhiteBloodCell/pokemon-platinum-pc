# Ice and deep snow

Two kinds of ground that change how the player moves on foot (the rest: [field-movement.md](field-movement.md)).

## Ice

`confirmed` by `tools/harness/field_snow_ice.py` (zone 283, a row of ice, behaviour 0x20, from (2, 8) to (15, 8) with
a wall at (16, 8); the player warped by command 190 to (2, 8) facing right): right held 2 frames walks onto the ice
in 16 frames, and the player then goes on right a tile every 8 frames with no key held, to (15, 8), and stands there.
With up held instead of let go, the slide is the same, and up is taken only once it has ended.

By the explainer's reading (`likely`, not run): the slide is decided when a step ends, by the tile arrived on; it never
turns; it keeps a momentum count 0-3 that a slope's rise lowers and its fall raises, with 4-frame slides at 2 or 3, and
when the count runs out going up, or a rise is barred, the player slides back a tile in 32 frames. The player's walk
picture is held while sliding.

In the engine (`scripts/field/step.lua`): a step that ends on 0x20 sets `FieldState::sliding`; at the next decision
the player slides a tile (`Motion::Ice`, `FRAMES.ice`) the way they face unless that tile is barred or someone stands
there, the pad not read; a slide that cannot go ends it. Not made: the momentum count and the slide back on a rise
(the ROM's ice zones are flat where measured), and the held picture is a guess: no stride while sliding.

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
