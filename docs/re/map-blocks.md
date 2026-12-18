# The map block's kinds

Save section 10 + 0x700 holds the map block: a u32 kind, then 0x20 bytes of data. A zone's set-up command (367, 369,
371, 372, 373, 603, 713, 752 or 754) empties it and gives it a kind on every entry. The field calls three handlers
by kind (start, end, and a wall test inside the step's blocking test) and asks "is the kind K?" at points of its
step. Commands are in [script-commands](script-commands/300-399.md); this page is the field's side. The explainer's
reading (`map-block-kinds.txt`, `canalave-kind3.txt`) says where to look; each claim below says how it was seen.

| Kind | Where | Set by | Here |
|---|---|---|---|
| 1 | the Pastoria Gym's water | 367 | [field-movement](field-movement.md) |
| 2 | the Hearthome Gym | 369 | below |
| 3 | the Canalave Gym's lifts | 371 | below |
| 4 | the Veilstone Gym's bags | 372 | below |
| 5 | the Sunyshore Gym's walkways | 373 | [field-movement](field-movement.md) |
| 7 | the lifts of 603 and 604 | 603 | [field-movement](field-movement.md) |
| 9 | the Distortion World | 754 | [distortion-world](distortion-world.md) |

## Kind 2: the Hearthome Gym

`likely`. The run below agrees with every case the explainer named (`hearthome-kind2-sight.txt`), but only one trainer
was run. The harness is `tools/harness/map_block_dark.py`, from the test-bed script with a warp (190) into zone 89 near
its trainer (event 0) with the player facing a set way and then standing still. A sighting is seen as the sight
script's command 184 running. Zones 89, 90, 93 and 95 run 369 as they load.

**The dark rooms' sight.** On an idle frame, once the ordinary sight (trainer-sight.md) has found no one, a trainer
(sight kind 1 or 2, not beaten) is also seen when it stands 1 or 2 tiles ahead of the player, the way the player
faces, with nothing between; script 3928 starts as for any sighting. The trainer's own facing does not matter. Seen
with the trainer at (12, 7) facing left:

| Player | Facing | Trainer | Seen at frame | By |
|---|---|---|---|---|
| (12, 8) | up | (12, 7), 1 ahead | 129, the first idle frame | the dark rooms' sight |
| (11, 7) | up | (12, 7), to the right | 129 | the ordinary sight (it faces left) |
| (12, 8) | left | (12, 7), above | 155, 5 frames after it turned down | the ordinary sight |
| (10, 8) | right | (12, 8), 2 ahead after a step | 167, 17 frames after the step began | the dark rooms' sight |
| (11, 9) | down | (12, 7), then (12, 8) | none in 540 frames | — |
| (11, 9) | up | (11, 8), 1 ahead after a step | 311 | the dark rooms' sight |

The trainers walk at random (movement code 3 after a walk-up, the field's random draws, the explainer). So the frames
of a sighting depend on the seed (`likely`), and the harness reads them only from the trainer's steps. Whether a
double trainer is seen this way, and how, is not run; the engine takes it as one trainer (`guess`).

## Kind 3: the Canalave Gym

`confirmed` by `tools/harness/map_block_canalave.py`, from the test-bed script with a warp (190) into zone 35 at
(11, 14), facing up; the explainer named the routines and tables.

**The block.** After the zone's command file runs 371, the block holds kind 3 and data word 0 = 0xAD0DC0, the 24
bytes of the ARM9 table at 0x020F04CC as bits.

**The lifts.** Overlay 8's table at 0x0224CB68 has 24 records of 16 bytes, one a lift:

| Offset | Size | Field |
|---|---|---|
| 0 | 4 | the model: 0x128 and 0x129 rise and fall, 0x127 slides along x, 0x126 along z |
| 4 | 3 | the lift's tile when its bit is 0: x, height in tiles, z |
| 7 | 3 | the same when its bit is 1 |
| 0xA, 0xB | 1 each | the floor (0-3) at each end |
| 0xC | 1 | the default bit, as 0x020F04CC holds it (`likely`) |

Lift i's bit is bit i of data word 0. The kind's work (reached from the field system + 4, then + 0x24) keeps each
lift's tile at + 0x40 + 3i; in the harness all 24 are the record's end for the lift's bit. Lifts rise 10 tiles, or 30
(lifts 0 and 19, model 0x129); sliders move between the two ends' x or z.
`map_block_test` reads the table and checks lifts 1 and 10 on the ROM.

**A ride.** A walk that ends on a lift's tile, at its height, rides it. In the harness, a step up from (11, 14) onto
lift 1 at (11, 13): the step ended 16 frames after the press, and in that frame lift 1's bit flipped (0xAD0DC0 →
0xAD0DC2). From 2 frames later the player's height rose 0.5 tile on every other frame, 20 times, to 10 tiles; x and
z stayed. A slider, lift 10 (bit set: at x 18, height 10, z 22), stepped onto from (19, 22) going left (the height
written to 10 for the test): from 4 frames after the step's end the player's x went down a tile every 4 frames, 18 to
11, facing left all the while. The sounds (0x611 at the start, 0x61A at the end) and the frames after the last move
are the explainer's reading (`likely`), not measured.

**The walls.** The kind's wall test replaces the map's collision in the whole gym (`confirmed`): the floor is the
player's height in tiles / 10, and the byte at overlay 8's 0x0224D035 + 0x400 × floor + 32 × z + x blocks when it is
1. The grids block 638, 678, 773 and 925 tiles. In the harness, at height 10 on lift 1, a step left onto (10, 13)
(free on floor 1's grid) was taken, and the next, onto (9, 13), refused, though floor 0's grid frees it. The map's
own collision bit is not read there (`likely`: the step up onto (11, 13) is taken in the game, and the engine's map
collision refuses it).

**0x59.** By the explainer's reading, a step onto a tile of behaviour 0x59 is refused when the ground found there is
an extra floor layer, not the map's plates, the height change is under 1.25 tiles and the tile's collision bit is
clear; in the common step test only where the kind has no wall test, so never in this gym's walk (`likely`; not
checked).

## Kind 4: the Veilstone Gym

`confirmed` by `tools/harness/map_block_bags.py`, from the test-bed script with a warp (190) into zone 133 beside a
bag, the pad held toward it; the explainer named the tables and the rule (`veilstone-kind4-bags.txt`). The bags are
objects the kind makes, not the zone's events: a dump of zone 133's records after the warp shows 20 of id 0xFD, look
0x2000, facing up (word 0), the 11 fixed ones first and then the 9 that move, each on its table's tile
(`confirmed`).

**The bags.** Overlay 8 lists the 9 bags that move at 0x0224C90C and the 11 that do not at 0x0224C99C, each a pair
of u32: x, then z + 2. In the harness the 20 bags are objects of id 0xFD whose records hold (x, z), 2 tiles above the
tables' z. Pushing a bag moves its record; the map's own collision is not what stops it.

**The rails.** Overlay 8's 0x0224E33C is a 32 × 32 grid of bytes, z × 32 + x, in the records' tiles:

| Value | A bag on the tile |
|---|---|
| 0 | moves any way |
| 1 | a wall: no bag enters |
| 2 | moves only left or right |
| 3 | moves only up or down |
| 4 | moves any way; a bag that slides onto it stops there |
| 5 | moves any way but left |

**A push.** With the player on the tile beside a bag that moves, facing it with the pad held toward it, the bag
slides: it leaves its tile if the tile's value lets it go that way, then goes tile by tile until the next is a wall
(1) or holds a fixed bag, or it reaches a 4. The player does not move. Seen: (16, 10) right 2 tiles to the wall at
19; (8, 7) right 3 to the 4 at 11; (16, 10) left 3 to the 4 at 13; (21, 24) up 4 to the 4 at 20; (20, 17) up 5;
(23, 11) down 16; (4, 22) pushed down stays, (4, 23) being a wall. That the bags that move do not stop each other,
and that only the first tile's value is tested, are the explainer's reading (`likely`).

**Its frames.** Counted from the first frame the pad is held, with the player already facing the bag (pushes up,
the warp leaving the player facing up): the bag's tile changes 61 + 16 × tiles frames later (125 for 4 tiles, 141 for
5). A push needing a turn first takes 6 frames more (99 for 2 tiles, 115 for 3, 323 for 16). A walk held back from
frame 10 first changed the player's tile 115 frames after the 2-tile slide's end and 117 after the 3-tile one's; a walk
from standing changes the tile 12 frames after its press, so the player is held about 104 frames past the slide's end
(`likely`). The sounds (0x557, 0x54C looping, 0x54D) and the shake of a bag that cannot move (the player's action
0x28 + way, sound 0x557) are the explainer's reading (`likely`), not measured.
