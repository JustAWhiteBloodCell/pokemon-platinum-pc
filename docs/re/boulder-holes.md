# Boulder holes

The Distortion World's boulders (zones 579 and 580) can be pushed into holes. This page is what a hole is, which
pushes it allows and how a boulder falls into it. Pushing itself is in [field-movement.md](field-movement.md),
Strength.

## The table

Overlay 9 holds the holes at file offset 0x97BC (RAM 0x0225311C, the overlay loaded at 0x02249960): 12-byte rows of a
u32 zone, an s16 x, an s16 z and a u32 value, ended by a row of zone 593 (the zone count). The ROM has 14: three in
zone 579, each value 17, and eleven in zone 580, of values 6, 7, 8 and 0xFFFFFFFF. `confirmed`: the harness reads them
from RAM after a warp into zone 579; the engine reads them from the ROM (`sim::parseHoles`), and `field_test` finds
the rows the harness shows.

## The push

In those zones a boulder is pushed onto a hole tile even when the tile would stop it (the hole tiles are walls), and
whatever the row's value. The explainer's reading (`likely`).

## The fall

The value picks the fall. In each, the boulder moves an update every 2 frames from 3 frames after it reached the hole's
tile, which is 31 frames into the push, as any push; boulder k is id 0x80 + k. `confirmed` where marked, by
`tools/harness/field_holes.py` (zone 579, boulder 0x80 pushed right from (75, 68) onto (76, 68)) and
`tools/harness/field_fill.py` (zone 580 with the progress word written to bits 3-5 as it loads, as after all three
boulders sank in 579; boulder 0x82 from (86, 56)).

- **17, a pit** (`confirmed`). Its height drops 0x8000 an update until it is at most 0x730000, which it then takes
  (from 0x810000: 28 drops, the last 57 frames after it reached the tile). On that frame boulder k sets bit 3 + k of
  the progress word and clears bit k, and its record's zone word (+0x0C, which the explainer first read as a movement
  code) becomes 0x244, zone 580, whose list then holds it; it stays on the tile as floor. The player does not move.
  Sound 0x623 plays then (`confirmed` by `tools/harness/audio_boulder.py`).
- **6, 7 or 8, a hole filled once**, while progress bit 6, 7 or 8 is clear (`confirmed` for 8, pushed left onto
  (85, 60)). It drops 0x2000 an update for 8 updates, as its drawn x moves 0x2000 on the way it was pushed each time
  (a tile in all), then 0x4000 for 4. On the last of those (25 frames after it reached the tile) it sets that bit and
  clears bit 3 + k, its id becomes 0x90 + k, its tile moves one on and 4 tile heights (0x20000) down, and sound 0x623
  plays. 32 updates later (89 frames after it reached the tile) progress bit 15, 14 or 13 is cleared and zone 580's own
  script 5, 7 or 6 starts (script file 387: a cry, a message, and a figure leaves). By the explainer's reading
  (`likely`), it shakes for 7 of those 32 updates, and on the update after the script starts, with bits 6, 7 and 8 all
  set, flag 0x9AD is set.
- **Any other value, 0xFFFFFFFF included, or 6-8 with the bit set: the boulder falls through** (`confirmed` for
  0xFFFFFFFF, pushed left onto (85, 56)). It drops 0x2000 an update for 8 updates, 0x4000 for 4 and 0x8000 for 40. On
  the last (105 frames after it reached the tile) it sets bit k, clears bit 3 + k and is deleted, with no sound; the
  hole stays, and the player and the zone do not change.

Each push counts game record 0x37 and asks sound 0x627 on the frame it starts, hole or not (`confirmed` by
`field_fill.py`, for its pushes in zone 580, and by `audio_boulder.py` in zone 579 and, with no hole, in zone 245).

## In the engine

`FieldWorld::holeAt` answers from the table. In the rules' input a boulder beside the player is pushable when the tile
past it is a hole, whatever stops it. When a push ends on a hole, `FieldState::fall` starts and plays the fall of the
hole's kind, one handler a kind, as above; a filled hole's script is asked in `FieldState::holeScript`, which play
starts, setting flag 0x9AD with it when bits 6-8 are all set (`sim::allFilled`). People's heights there are the zone's
own, so the pit's floor is 0x730000 less zone 579's origin of 128 tiles ([distortion-world.md](distortion-world.md)).
`FieldState::distortion`, the progress word, is kept and saved (it starts at bits 0-2, as after a first warp) and
decides which listed people are up. Play sounds both (`apps::AudioCues`). Not copied (O96): the fill's slide and shake
in the drawing, and game record 0x37.
