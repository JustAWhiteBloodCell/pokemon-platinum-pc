# The map block's kinds

The map block's kinds as the field sees them; the commands are in [script-commands](script-commands/300-399.md).
The explainer's reading (`map-block-kinds.txt`, `canalave-kind3.txt`) says where to look; each claim below says how
it was seen.

| Fact | Value |
|---|---|
| Place | save section 10 + 0x700 |
| Layout | a u32 kind, then 0x20 bytes of data |
| Set by | a zone's set-up command (367, 369, 371, 372, 373, 603, 713, 752 or 754): it empties the block and gives it a kind on every entry |
| Handlers the field calls by kind | start, end, and a wall test inside the step's blocking test |
| Emptied | when the player leaves the zone by a warp: outside, the kind is 0 (Leaving, below) |
| Other uses | the field asks "is the kind K?" at points of its step |

| Kind | Where | Set by | Here |
|---|---|---|---|
| 1 | the Pastoria Gym's water | 367 | [field-movement](field-movement.md) |
| 2 | the Hearthome Gym | 369 | below |
| 3 | the Canalave Gym's lifts | 371 | below |
| 4 | the Veilstone Gym's bags | 372 | below |
| 5 | the Sunyshore Gym's walkways | 373 | [field-movement](field-movement.md) |
| 7 | the lifts of 603 and 604 | 603 | [field-movement](field-movement.md) |
| 9 | the Distortion World | 754 | [distortion-world](distortion-world.md) |

### Leaving

`confirmed` by `tools/harness/map_block_bags.py` with `leave`: a warp (190) to the tile before a gym's door, then out
by the pad. The block's kind and the objects of id 0xFD, read inside and outside:

| Zone | Kind inside | Bags inside | Zone outside | Kind outside | Bags outside |
|---|---|---|---|---|---|
| 133, the Veilstone Gym | 4 | 20 | 132 | 0 | 0 |
| 35, the Canalave Gym | 3 | 0 | 33 | 0 | 0 |
| 89, a dark room of the Hearthome Gym | 2 | 0 | 88 | 0 | 0 |

In again at zone 133's door, the kind is 4 and the 20 bags are back.

`likely`, not run:

- the other kinds (1, 5, 6, 7) go the same way;
- a lost battle's warp empties it too;
- a walk over a border keeps it. The Great Marsh's areas are zones side by side with one tram, and its set-up command,
  526, changes nothing when the block already holds its kind
  ([Commands 526 and 528](script-commands/500-599.md)). That would have no use if a border emptied the block.

### In a save

The block lies in the save at block 0 + 0x27C4. Continue runs no entry script, so the block stays as the file has it.
`confirmed` for kind 3 by `tools/harness/map_block_save.py`, a save in the Canalave Gym at (22, 12) loaded in the game:

| The save has | After Continue |
|---|---|
| no block, height 0 | no lift stands anywhere, and none rides; the player is on the ground floor |
| kind 3 with bits, height 0 | the lifts stand as the bits say; the player is on the ground floor |
| kind 3 with bits, height 20 tiles | the player is on that floor, and slider 14 rides from a step onto it |
| the same, with 0 for the location's warp ([saves.md](saves.md#the-location), 0x1284) | the player steps off the slider and cannot step back on |

The data of each kind, as its commands write it (evidence with each command):

| Kind | + 4 | + 8 |
|---|---|---|
| 1 | u8 water level | |
| 2 | u8 1 while the lift is up | |
| 3 | u32 the lifts' bits | |
| 4 | none | |
| 5 | u32 rotation | u32 room |
| 6 | u16 stop | |
| 7 | u16 floor, u16 row of the lift table | u32 1 while the lift can ride |
| 8 | the count of turns | |
| 9 | the Distortion World's words, not read here | |

What the game does with a save that lacks a block of the other kinds is not run.

## Kind 2: the Hearthome Gym

### The dark rooms' sight

`likely`: the run below agrees with every case the explainer named (`hearthome-kind2-sight.txt`), but only one
trainer was run. Zones 89, 90, 93 and 95 run 369 as they load.

`tools/harness/map_block_dark.py`:

1. Start from the test-bed script with a warp (190) into zone 89 near its trainer (event 0), the player facing a set
   way and then standing still.
2. A sighting is seen as the sight script's command 184 running.

On an idle frame, once the ordinary sight (trainer-sight.md) has found no one, a trainer is also seen when all hold.
Script 3928 then starts as for any sighting.

| Condition | Value |
|---|---|
| The trainer | sight kind 1 or 2, not beaten |
| Its place | 1 or 2 tiles ahead of the player, the way the player faces |
| Between them | nothing |
| The trainer's own facing | does not matter |

Seen with the trainer at (12, 7) facing left:

| Player | Facing | Trainer | Seen at frame | By |
|---|---|---|---|---|
| (12, 8) | up | (12, 7), 1 ahead | 129, the first idle frame | the dark rooms' sight |
| (11, 7) | up | (12, 7), to the right | 129 | the ordinary sight (it faces left) |
| (12, 8) | left | (12, 7), above | 155, 5 frames after it turned down | the ordinary sight |
| (10, 8) | right | (12, 8), 2 ahead after a step | 167, 17 frames after the step began | the dark rooms' sight |
| (11, 9) | down | (12, 7), then (12, 8) | none in 540 frames | — |
| (11, 9) | up | (11, 8), 1 ahead after a step | 311 | the dark rooms' sight |

- The trainers walk at random: movement code 3 after a walk-up, the field's random draws (the explainer).
- So the frames of a sighting depend on the seed (`likely`); the harness reads them only from the trainer's steps.
- A double trainer: whether it is seen this way, and how, is not run; the engine takes it as one trainer (`guess`).

### What the dark is

The DS's 3D fog, the same at every depth: color (1, 1, 1), slope 10, offset 0, and all 32 entries of its table
alike. `confirmed` by `tools/harness/map_block_gloom.py`: with the fog bit of the 3D control register off the room is
lit; `rooms` reads the registers and the table of zones 86 to 96, `badge` with badge 4.

| Where | Entries, of 128 |
|---|---|
| Zones 89, 93, 95 | 0x6D |
| Zone 90 | 0x77 |
| Zones 89 and 90 with badge 4, the gym's own | 0x5B |
| Zones 93 and 95 with badge 4 (`likely`) | 0x5B |

**How it mixes**, in 6 bits a channel, rounded down:

    channel = (color x (128 - entry) + fog x entry) / 128

The floor's (15, 12, 7) of 31 becomes (3, 3, 2). `confirmed` on zone 89's floor; in 5 bits its green would be 2.

**What it leaves out**: materials whose polygon attributes have bit 15 clear (models.md).

| Fact | Confidence | Evidence |
|---|---|---|
| Left out: the lamps' eyes, the mat at the door, the black round the room, the player and the beams | `confirmed` | `bit`: set in all, they go dark; clear in all, the room is lit |
| The trainers are dark | | |
| The game sets the bit for people by their look: clear for looks 210, 211 and 272-275 | `likely` | the explainer (`hearthome-dark.txt`) |
| The game gives the player 210 or 211 here | `likely` | the explainer (`hearthome-dark.txt`) |
| The "!" over a trainer has none | `likely` | the explainer (`hearthome-dark.txt`) |

**The Distortion World** (zones 573 to 583) has a fog of its own, by depth. `confirmed` (`distortion`):

| Fog | Value |
|---|---|
| Color | black |
| Alpha | 16 of 31: far floors let the backdrop through, too |
| Slope | 6 |
| Offset | 0x7600 |
| Table | 0, 2, 4 and so on to 0x3E |

It goes by z, not w: `likely`. The word that ends each 3D frame (0x04000540) is 0 (`depth`), and with the camera's
planes the fog then starts 941 units away and is full at 1033: rocks about 700 units off in zone 582 have none, and
far ones in zone 573 have the table's last entry, 35 of 63 to 18.

- **Set** as the field starts, a battle's end too, and never changed while it runs (`likely`).
- **No shadow** under the player (`beams`) or, `likely`, under anyone.

### The beams

| Fact | Confidence |
|---|---|
| A see-through cone, model 115 of `fldeff.narc` | |
| Its texture is moved by member 199: a turn in 200 updates | `likely` |
| It takes the fog off what lies beneath: 486 of 505 pixels under a trainer's beam are the same with the fog off | |
| The player has one of 2 tiles | `likely`; seen for the player and one trainer |
| Each trainer of sight kind 1 has one as long as its sight, beaten or not | `likely`; seen for the player and one trainer |

The model's tip is up and its wide end at its origin, 64 units long and 32 wide. A tile is 16 units. It is turned so
that the tip comes to the person, about x, then y, then z:

| Facing | Turn (x, y, z) |
|---|---|
| up | (270, 180, 0) |
| down | (90, 180, 180) |
| left | (0, 270, 270) |
| right | (0, 90, 90) |

The wide end's place from the ground under the person:

| Tiles | Up: north, long, wide | Down: south, long, wide | Left, right: out, south, long, wide |
|---|---|---|---|
| 0 | 15, 4, 24 | 13, 4, 24 | 13, 6, 8, 32 |
| 1 | 31, 20, 32 | 27, 20, 32 | 29, 9, 24, 32 |
| 2 | 47, 32, 32 | 44, 32, 32 | 45, 10, 40, 32 |

- It is 1 unit above the ground facing up, 16 for the others.
- 3 to 5 tiles: `src/apps/play_drawing_dark.cpp`, `likely`, as no trainer has them.
- When one of the tiles ahead stops a walk, the length is the distance to that tile's middle, or to the person on it,
  less 1 tile, in tenths rounded down, and place and size lie in proportion between two rows.

| Case | Confidence | Evidence |
|---|---|---|
| The four ways in the open | `confirmed` | `beams` |
| A walk left to a wall | `confirmed` | `beams`: every picture but one a step is the table's; that one, as the step ends, is up to 2 units off |
| Up and down before a wall | `likely` | |
| People in the way | `likely` | |

Ours beside the game's pictures, four ways in zone 95: the floor's colors are the game's, and the beams lie in the
same place by eye. The lamps' eyes glow and fade in both: a moving texture, `yomawaru.1` (moving-textures.md).

## Kind 3: the Canalave Gym

`confirmed` by `tools/harness/map_block_canalave.py`, from the test-bed script with a warp (190) into zone 35 at
(11, 14), facing up; the explainer named the routines and tables.

### The block

After the zone's command file runs 371, the block holds kind 3 and data word 0 = 0xAD0DC0, the 24 bytes of the ARM9
table at 0x020F04CC as bits.

### The fog

The depths under the gym are black by a fog like the Distortion World's (Kind 2). `confirmed` by
`tools/harness/map_block_gloom.py`, canalave:

| Fog | Value |
|---|---|
| Color, slope, table | as the Distortion World's: black, 6, and 0, 2, 4 and so on to 0x3E |
| Offset | 0x76A0 |
| Alpha | 0 of 31, without effect: BLDCNT is 0, so nothing beneath the 3D picture is blended with it (`likely`) |

On the way in the fog darkens the pit wall at the back, and nothing on the player's own floor.

### The lifts

Overlay 8's table at 0x0224CB68 has 24 records of 16 bytes, one a lift:

| Offset | Size | Field |
|---|---|---|
| 0 | 4 | the model: 0x128 and 0x129 rise and fall, 0x127 slides along x, 0x126 along z |
| 4 | 3 | the lift's tile when its bit is 0: x, height in tiles, z |
| 7 | 3 | the same when its bit is 1 |
| 0xA, 0xB | 1 each | the floor (0-3) at each end |
| 0xC | 1 | the default bit, as 0x020F04CC holds it (`likely`) |

- Lift i's bit is bit i of data word 0.
- The kind's work (reached from the field system + 4, then + 0x24) keeps each lift's tile at + 0x40 + 3i; in the
  harness all 24 are the record's end for the lift's bit.
- Lifts rise 10 tiles, or 30 (lifts 0 and 19, model 0x129); sliders move between the two ends' x or z.
- `map_block_test` reads the table and checks lifts 1 and 10 on the ROM.

### A ride

A walk that ends on a lift's tile, at its height, rides it.

In the harness, a step up from (11, 14) onto lift 1 at (11, 13):

1. The step ended 16 frames after the press, and in that frame lift 1's bit flipped (0xAD0DC0 → 0xAD0DC2).
2. From 2 frames later the player's height rose 0.5 tile on every other frame, 20 times, to 10 tiles; x and z
   stayed.

A slider, lift 10 (bit set: at x 18, height 10, z 22), stepped onto from (19, 22) going left (the height written to
10 for the test): from 4 frames after the step's end the player's x went down a tile every 4 frames, 18 to 11, facing
left all the while.

No trainer sees the player on a lift: a trainer looks only at its own height (trainer-sight.md, The player's height),
and none of the 24 lifts has an end at a trainer's height within its range (from the zone's events). `confirmed` by
`tools/harness/map_block_sight.py`, ride: from (23, 12) onto slider 14 at (22, 12), height 20, with trainer 257 of the
ground floor facing it from (22, 16), the bit flips as the step ends and the ride goes on to (7, 12).

The sounds (0x611 at the start, 0x61A at the end) and the frames after the last move are the explainer's reading
(`likely`), not measured.

### The walls

The kind's wall test replaces the map's collision in the whole gym (`confirmed`). The byte at overlay 8's address
blocks when it is 1:

    floor = the player's height in tiles / 10
    address = 0x0224D035 + 0x400 × floor + 32 × z + x

- The grids block 638, 678, 773 and 925 tiles.
- In the harness, at height 10 on lift 1, a step left onto (10, 13) (free on floor 1's grid) was taken, and the next,
  onto (9, 13), refused, though floor 0's grid frees it.
- The map's own collision bit is not read there (`likely`: the step up onto (11, 13) is taken in the game, and the
  engine's map collision refuses it).

### What is drawn

The map holds the ground floor alone. The explainer's reading (`likely`):

| Part | Model | Place |
|---|---|---|
| The floors above it | 0x12C, 0x12D and 0x12E | x 16, z 16 and heights 10, 20 and 30 tiles |
| Each lift | its record's model | the middle of its tile, or with the player while ridden |

A floor and the lifts on it are hidden until the player is 1, 11 or 21 tiles up:

| Floor | Hidden until the player is, tiles up | Confidence | Evidence |
|---|---|---|---|
| 1 | 1 | `confirmed` | the harness's pictures from (11, 14): at height 0 nothing stands over the player, and as lift 1 rises floor 1 is there with its lifts |
| 2 | 11 | `likely` | not seen |
| 3 | 21 | `likely` | not seen |

A rising lift counts to its lower floor until it arrives: lift 1's floor byte (work + 0x10 + i) turned from 0 to 1 at
height 10 (`confirmed`).

### 0x59

By the explainer's reading (`likely`; not checked), a step onto a tile of behaviour 0x59 is refused when all hold:

- the ground found there is an extra floor layer, not the map's plates;
- the height change is under 1.25 tiles;
- the tile's collision bit is clear.

This is in the common step test only where the kind has no wall test, so never in this gym's walk.

## Kind 4: the Veilstone Gym

`confirmed` by `tools/harness/map_block_bags.py`, from the test-bed script with a warp (190) into zone 133 beside a
bag, the pad held toward it; the explainer named the tables and the rule (`veilstone-kind4-bags.txt`).

### The bags

The bags are objects the kind makes, not the zone's events. A dump of zone 133's records after the warp
(`confirmed`):

| Field | Value |
|---|---|
| Count | 20 |
| Id | 0xFD |
| Look | 0x2000 |
| Facing | up (word 0) |
| Order | the 11 fixed ones first, then the 9 that move |
| Tile | each on its table's tile |

Overlay 8's tables, each entry a pair of u32: x, then z + 2.

| Bags | Count | Address |
|---|---|---|
| That move | 9 | 0x0224C90C |
| That do not move | 11 | 0x0224C99C |

In the harness the 20 bags are objects of id 0xFD whose records hold (x, z), 2 tiles above the tables' z. Pushing a
bag moves its record; the map's own collision is not what stops it.

### The rails

Overlay 8's 0x0224E33C is a 32 × 32 grid of bytes, z × 32 + x, in the records' tiles:

| Value | A bag on the tile |
|---|---|
| 0 | moves any way |
| 1 | a wall: no bag enters |
| 2 | moves only left or right |
| 3 | moves only up or down |
| 4 | moves any way; a bag that slides onto it stops there |
| 5 | moves any way but left |

### A push

With the player on the tile beside a bag that moves, facing it with the pad held toward it, the bag slides. The
player does not move.

1. The bag leaves its tile if the tile's value lets it go that way.
2. It goes tile by tile until the next is a wall (1) or holds a stack (a fixed bag), or it reaches a 4.

Seen:

| Bag | Pushed | Tiles | Stops at |
|---|---|---|---|
| (16, 10) | right | 2 | the wall at 19 |
| (8, 7) | right | 3 | the 4 at 11 |
| (16, 10) | left | 3 | the 4 at 13 |
| (21, 24) | up | 4 | the 4 at 20 |
| (20, 17) | up | 5 | |
| (23, 11) | down | 16 | |
| (4, 22) | down | none: it stays | (4, 23) being a wall |

That the bags that move do not stop each other, and that only the first tile's value is tested, are the explainer's
reading (`likely`).

### Its frames

Counted from the first frame the pad is held, with the player already facing the bag (pushes up, the warp leaving the
player facing up), the bag's tile changes this many frames later:

    frames = 61 + 16 × tiles

A push needing a turn first takes 6 frames more.

| Push | Tiles | Frames |
|---|---|---|
| no turn | 4 | 125 |
| no turn | 5 | 141 |
| a turn first | 2 | 99 |
| a turn first | 3 | 115 |
| a turn first | 16 | 323 |

A walk held back from frame 10 first changed the player's tile 115 frames after the 2-tile slide's end and 117 after
the 3-tile one's. A walk from standing changes the tile 12 frames after its press, so the player is held about 104
frames past the slide's end (`likely`).

### A stack is broken

When a slide stops with a stack on the next tile, that stack goes: sound 0x62A starts 8 frames after the stop, and 98
frames after the stop (not the sound: `map_block_bags.py` tests the slide's end + 98) the stack's object is gone and
the tile is free. `confirmed` for:

| Push | The stack |
|---|---|
| (16, 10) right | at (19, 10) |
| (16, 10) left, from the 4 at 13 | at (12, 10) |
| (23, 11) down | |

The player, the pad held on, then walked from (15, 10) to (17, 10). That a bag with a stack beside it when pushed
breaks nothing, and that the stacks are back when the gym is entered again, are the explainer's reading (`likely`).

### The way to the leader

With the stacks left standing the bags' tables, the rails and the map's permissions give no way from the door to the
leader's tile (12, 5): the first pushes open nothing. With stacks that break there is one of twelve pushes, eight of
them breaking a stack, found by a search over the player's tiles and the bags' places. `play_test` (`bagWay`) walks
it by the rules; the game was not walked through it (`likely`).

### A at a bag or a stack

| Fact | Confidence |
|---|---|
| A at a bag or a stack starts script number 0, once | `confirmed` by the same tool |
| It sounds nothing | `confirmed` by the same tool |
| It shows nothing | |
| A walk away is as early as without A | `confirmed` by the same tool |
| A pressed while a push holds the player starts nothing | `confirmed` by the same tool |
| Script 0 is file 402's first, a lone command 2 | `likely`, the explainer's reading |

The tool's `a_at_bags` checks each `confirmed` row, at a bag and at a stack; it looks at no picture. The engine starts
no script.

### A push's updates

The push plays one update every 2 frames, update u in this frame, with u the count since the push:

    frame = 1 + 2u

Frames below are from the push with no turn. `confirmed` by the same tool for the frames; the speeds and the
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
long, 96 for a push down, and the rate is rounded down to 1/0x1000. So the swing is over this many frames after the
stop:

| Push | Frames after the stop |
|---|---|
| 2 and 4 tiles | 104 |
| 3 and 5 tiles | 106 |
| 16 down | 110 |

A bag that cannot move swings 54 frames, and the player is free after 107 frames; the pad held on starts the next such
push 110 frames after the last.

### The camera

When the bag goes more than 3 tiles up, or more than 4 another way (`likely`; seen for 4 and 5 up and 16 down, and not
for 3 right), the camera's target leaves the player and goes with it:

1. From frame 65, an eighth of a tile every 2 frames.
2. Once the swing is over it comes back at a quarter of a tile every 2 frames.
3. The player is free 4 frames after it is back.

`confirmed` by the target at 0x021C5CE4.

### What draws them

The objects have no sprite. Members of `data/mmodel/fldeff.narc` stand on them, 6 units above the ground, a tile
being 16 units (the explainer's reading; our picture of the gym beside the game's: see
[the design](../design/map-blocks.md)):

| Part | Model | Animations |
|---|---|---|
| A bag only swinging | 0x71 | 0xB7 pushed up, 0xB6 down, 0xB9 left, 0xB8 right |
| A bag sliding | 0x71 | 0xBB pushed up, 0xBA down, 0xBD left, 0xBC right |
| A stack | 0x72 | none |
| A stack breaking | 0x70 | 0xBE, 0xC3, 0xC4 and 0xA8 together, a frame every 2 frames, 45 frames |
