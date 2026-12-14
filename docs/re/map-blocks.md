# The map block's kinds

Save section 10 + 0x700 holds the map block: a u32 kind, then 0x20 bytes of data. A zone's set-up command (367, 369,
371, 372, 373, 603, 713, 752 or 754) empties it and gives it a kind on every entry. The field calls three handlers
by kind (start, end, and a wall test inside the step's blocking test) and asks "is the kind K?" at points of its
step. Commands are in [script-commands](script-commands/300-399.md); this page is the field's side. The explainer's
reading (`map-block-kinds.txt`, `canalave-kind3.txt`) says where to look; each claim below says how it was seen.

| Kind | Where | Set by | Here |
|---|---|---|---|
| 1 | the Pastoria Gym's water | 367 | [field-movement](field-movement.md) |
| 2 | the Hearthome Gym | 369 | not made |
| 3 | the Canalave Gym's lifts | 371 | below |
| 4 | the Veilstone Gym's bags | 372 | not made |
| 5 | the Sunyshore Gym's walkways | 373 | [field-movement](field-movement.md) |
| 7 | the lifts of 603 and 604 | 603 | [field-movement](field-movement.md) |
| 9 | the Distortion World | 754 | [distortion-world](distortion-world.md) |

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
