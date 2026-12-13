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

The value picks the fall (the explainer's reading, `likely`, except where marked):

- **17, a pit.** `confirmed` by `tools/harness/field_holes.py` (zone 579, boulder 0x80 pushed right from (75, 68) onto
  (76, 68)). The boulder reaches the tile 31 frames into the push, as any push. From 3 frames later its height drops
  0x8000 every 2 frames until it is at most 0x730000, which it then takes (from 0x810000: 28 drops, the last 57 frames
  after it reached the tile). On that frame boulder k (id 0x80 + k) sets bit 3 + k of the progress word and clears bit
  k, and its movement code becomes 0x244; it stays on the tile as floor. The player does not move. By the
  explainer's reading, sound 0x623 plays then.
- **6, 7 or 8, a hole filled once**, while progress bit 6, 7 or 8 is clear. The boulder drops (8 updates of 0x2000,
  4 of 0x4000), sets that bit, clears bit 3 + k, its id becomes 0x90 + k, it moves one tile on and 4 tiles down,
  shakes for 7 of 32 updates, clears progress bit 15, 14 or 13 and starts zone 580's own script 5, 7 or 6 (script
  file 387: a cry, a message, and a figure leaves); with bits 6, 7 and 8 all set, flag 0x9AD is set. Sound 0x623
  plays as it moves down. Not run.
- **Any other value, 0xFFFFFFFF included, or 6-8 with the bit set: the boulder falls through.** It drops (8 updates of
  0x2000, 4 of 0x4000, 40 of 0x8000), sets bit k, clears bit 3 + k and is removed, with no sound; the hole stays,
  and the player and the zone do not change. Not run.

A push also counts game record 0x37 and plays sound 0x627 as it starts (the explainer's reading, `likely`).

## In the engine

`FieldWorld::holeAt` answers from the table. In the rules' input a boulder beside the player is pushable when the tile
past it is a hole, whatever stops it. When a push ends on a hole, `FieldState::fall` starts; a pit's sinking, its bits
and movement code are copied, and `FieldState::distortion`, the progress word, is kept and saved (it starts at bits
0-2, as after a first warp) and decides which listed people are up. Not copied (O96): the fill and fall-through holes
(a push into one is an error once the boulder reaches it), sound 0x623, and game record 0x37.
