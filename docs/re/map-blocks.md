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

**What the dark is.** The DS's 3D fog, the same at every depth: color (1, 1, 1), slope 10, offset 0, and all 32
entries of its table alike. `confirmed` by `tools/harness/map_block_gloom.py`: with the fog bit of the 3D control
register off the room is lit; `rooms` reads the registers and the table of zones 86 to 96, `badge` with badge 4.

| Where | Entries, of 128 |
|---|---|
| Zones 89, 93, 95 | 0x6D |
| Zone 90 | 0x77 |
| Zones 89 and 90 with badge 4, the gym's own (93 and 95 `likely`) | 0x5B |

- **How it mixes**: in 6 bits a channel, (color x (128 - entry) + fog x entry) / 128, rounded down. The floor's
  (15, 12, 7) of 31 becomes (3, 3, 2). `confirmed` on zone 89's floor; in 5 bits its green would be 2.
- **What it leaves out**: materials whose polygon attributes have bit 15 clear (models.md): the lamps' eyes, the mat at
  the door, the black round the room, the player and the beams. `confirmed` (`bit`): set in all, they go dark; clear in
  all, the room is lit. The trainers are dark. `likely`, the explainer (`hearthome-dark.txt`): the game sets the bit for
  people by their look, clear for looks 210, 211 and 272-275, and gives the player 210 or 211 here; the "!" over a
  trainer has none.
- **The Distortion World** (zones 573 to 583) has a fog of its own, by depth: black, slope 6, offset 0x7600, its table 0,
  2, 4 and so on to 0x3E. `confirmed` (`distortion`). It goes by z, not w: `likely`. The word that ends each 3D frame
  (0x04000540) is 0 (`depth`), and with the camera's planes the fog then starts 941 units away and is full at 1033: rocks
  about 700 units off in zone 582 have none, and far ones in zone 573 have the table's last entry, 35 of 63 to 18.
- **Set** as the field starts, a battle's end too, and never changed while it runs (`likely`).
- **No shadow** under the player (`beams`) or, `likely`, under anyone.

**The beams.** A see-through cone, model 115 of `fldeff.narc` with its texture moved by member 199 (a turn in 200
updates, `likely`). It takes the fog off what lies beneath: 486 of 505 pixels under a trainer's beam are the same with
the fog off. The player has one of 2 tiles, and each trainer of sight kind 1 one as long as its sight, beaten or not
(`likely`; seen for the player and one trainer).

The model's tip is up and its wide end at its origin, 64 units long and 32 wide. A tile is 16 units. It is turned so that
the tip comes to the person: about x, then y, then z by (270, 180, 0) facing up, (90, 180, 180) down, (0, 270, 270) left
and (0, 90, 90) right. The wide end's place from the ground under the person:

| Tiles | Up: north, long, wide | Down: south, long, wide | Left, right: out, south, long, wide |
|---|---|---|---|
| 0 | 15, 4, 24 | 13, 4, 24 | 13, 6, 8, 32 |
| 1 | 31, 20, 32 | 27, 20, 32 | 29, 9, 24, 32 |
| 2 | 47, 32, 32 | 44, 32, 32 | 45, 10, 40, 32 |

It is 1 unit above the ground facing up, 16 for the others. 3 to 5 tiles: `src/apps/play_drawing_dark.cpp`, `likely`, as
no trainer has them. When one of the tiles ahead stops a walk, the length is the distance to that tile's middle, or to
the person on it, less 1 tile, in tenths rounded down, and place and size lie in proportion between two rows.
`confirmed` (`beams`): the four ways in the open, and a walk left to a wall, where every picture but one a step is the
table's; that one, as the step ends, is up to 2 units off. Up and down before a wall, and people in the way, are `likely`.

Ours beside the game's pictures, four ways in zone 95: the floor's colors are the game's, and the beams lie in the same
place by eye. The lamps' eyes glow and fade in both: a moving texture, `yomawaru.1` (moving-textures.md).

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

**What is drawn.** The map holds the ground floor alone. Three models are the floors above it, 0x12C, 0x12D and
0x12E, at x 16, z 16 and heights 10, 20 and 30 tiles, and each lift is its record's model at the middle of its tile,
or with the player while ridden (the explainer's reading, `likely`). A floor and the lifts on it are hidden until
the player is 1, 11 or 21 tiles up. The harness's pictures from (11, 14) show it for floor 1 (`confirmed`): at
height 0 nothing stands over the player, and as lift 1 rises floor 1 is there with its lifts. Floors 2 and 3 are not
seen (`likely`). A rising lift counts to its lower floor until it arrives: lift 1's floor byte (work + 0x10 + i)
turned from 0 to 1 at height 10 (`confirmed`).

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
(1) or holds a stack (a fixed bag), or it reaches a 4. The player does not move. Seen: (16, 10) right 2 tiles to the
wall at 19; (8, 7) right 3 to the 4 at 11; (16, 10) left 3 to the 4 at 13; (21, 24) up 4 to the 4 at 20; (20, 17) up 5;
(23, 11) down 16; (4, 22) pushed down stays, (4, 23) being a wall. That the bags that move do not stop each other,
and that only the first tile's value is tested, are the explainer's reading (`likely`).

**Its frames.** Counted from the first frame the pad is held, with the player already facing the bag (pushes up,
the warp leaving the player facing up): the bag's tile changes 61 + 16 × tiles frames later (125 for 4 tiles, 141 for
5). A push needing a turn first takes 6 frames more (99 for 2 tiles, 115 for 3, 323 for 16). A walk held back from
frame 10 first changed the player's tile 115 frames after the 2-tile slide's end and 117 after the 3-tile one's; a walk
from standing changes the tile 12 frames after its press, so the player is held about 104 frames past the slide's end
(`likely`).

**A stack is broken.** When a slide stops with a stack on the next tile, that stack goes: sound 0x62A starts 8 frames
after the stop, and 98 frames after it the stack's object is gone and the tile is free. Seen for (16, 10) right (the
stack at (19, 10)), (16, 10) left (from the 4 at 13, the stack at (12, 10)) and (23, 11) down (`confirmed`). The player,
the pad held on, then walked from (15, 10) to (17, 10). That a bag with a stack beside it when pushed breaks nothing,
and that the stacks are back when the gym is entered again, are the explainer's reading (`likely`).

**The way to the leader.** With the stacks left standing the bags' tables, the rails and the map's permissions give no
way from the door to the leader's tile (12, 5): the first pushes open nothing. With stacks that break there is one of
twelve pushes, eight of them breaking a stack, found by a search over the player's tiles and the bags' places.
`play_test` (`bagWay`) walks it by the rules; the game was not walked through it (`likely`).

**A at a bag or a stack** starts script number 0, once, which shows and sounds nothing: a walk away is as early as
without A. A pressed while a push holds the player starts nothing (`confirmed` by the same tool). That script 0 is
file 402's first, a lone command 2, is the explainer's reading (`likely`). The engine starts no script.

**A push's updates.** The push plays one update every 2 frames, update u in frame 1 + 2u, with u the count since the
push. Frames below are from the push with no turn. `confirmed` by the same tool for the frames; the speeds and the
animations' rates are the explainer's reading (`veilstone-bags-drawn.txt`), which gives the measured ends, and
`likely`:

| When | What |
|---|---|
| Frame 3 (1 when the bag cannot move) | Sound 0x557 |
| Updates 1-30 | The bag's speed starts at 0x44 (a tile is 0x10000) and grows by 0x44 an update |
| Frame 61 (update 30) | Sound 0x54C |
| Updates 31-36 | The speed is 0x83C once, then doubled, 0x1078 |
| Update 37 on | 0x2000: 8 updates a tile |
| Frame 61 + 16 × tiles | The bag stops on its tile; 0x54C is stopped, 0x557 and 0x54D start |
| 104 frames later, or 106, or 110 | The swing is over |

The swing's animation goes on 1 frame an update, but 13 / (8 × tiles) during updates 31 to the stop. It is 93 frames
long, 96 for a push down, and the rate is rounded down to 1/0x1000: so 104 frames after the stop for 2 and 4 tiles, 106
for 3 and 5, and 110 for 16 down. A bag that cannot move swings 54 frames, and the player is free after 107 frames; the
pad held on starts the next such push 110 frames after the last.

**The camera.** When the bag goes more than 3 tiles up, or more than 4 another way (`likely`; seen for 4 and 5 up and 16
down, and not for 3 right), the camera's target leaves the player and goes with it: an eighth of a tile every 2 frames
from frame 65. Once the swing is over it comes back at a quarter of a tile every 2 frames, and the player is free 4
frames after it is back (`confirmed` by the target at 0x021C5CE4).

**What draws them.** The objects have no sprite. Members of `data/mmodel/fldeff.narc` stand on them, 6 units above the
ground, a tile being 16 units (the explainer's reading; our picture of the gym beside the game's: see
[the design](../design/map-blocks.md)):

| Part | Model | Animations |
|---|---|---|
| A bag only swinging | 0x71 | 0xB7 pushed up, 0xB6 down, 0xB9 left, 0xB8 right |
| A bag sliding | 0x71 | 0xBB pushed up, 0xBA down, 0xBD left, 0xBC right |
| A stack | 0x72 | none |
| A stack breaking | 0x70 | 0xBE, 0xC3, 0xC4 and 0xA8 together, a frame every 2 frames, 45 frames |
