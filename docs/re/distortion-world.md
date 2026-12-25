# The Distortion World

The Distortion World (zones 573-583) runs in its own map code, overlay 9, loaded at 0x02249960. The player walks on
floors, walls and a ceiling in one shared space, and step triggers start sequences that move the story on. How our
engine does it: [docs/design/distortion-world.md](../design/distortion-world.md). Related: the listed people and
the progress word ([field-movement.md](field-movement.md), Listed people), the boulder holes
([boulder-holes.md](boulder-holes.md)), and commands 785, 786, 801 and 802 (script-commands/700-799.md,
800-899.md).

Evidence: `confirmed` claims are checked by `tools/re/check_tornworld.py` on every record of the ROM. The rest is the
explainer's reading of overlay 9 (2026-12-14), `likely` unless marked `guess`, and is not yet run in the harness.

## The data files

**tw_arc.narc** (fielddata/tornworld/, archive 181) has 11 members (`confirmed`).

Member 0 is the zone index: a u32 count (10), then 12-byte rows of a u32 zone, a u16 member - 1, and an s16 x, y and z,
the zone's origin in the shared space, in tiles (`confirmed` for the layout; zones 573-583 without 578, row k naming
member k + 1). The zones stack downward in y: 573 at y 288, 582 at 0. A tile of the shared space is the zone grid's tile
and its ground height in tiles, plus the origin (`likely`: zone 574's trigger tile, (15, 257, 58), is its grid's (15,
23), whose ground is 1 tile high with origin (0, 256, 35); `distortion_test` reads it). The player's record, the
objects' records and 190's x and z hold the shared space's tiles (`confirmed` by `tools/harness/distortion_lift.py`: 190
to 573 at (40, 53) puts the player's record on (40, 53), the lift object holds (40, 289, 54), and a step down onto it
rides). So do the listed people's records: `tools/harness/field_listed_people.py` saw 579's 0x80 put up on its record's
(75, 68), with 579's origin at (57, 128, 34) (`confirmed`).

Members 1-10, one a zone, are a zero word, four u32 section sizes, then sections A, B, C and D, which fill the member
(`confirmed`). A, B and C each start with a u32 count, then records:

| Section | Record | Fields |
|---|---|---|
| A, regions | 20 bytes | s16 face (0 floor, 1 and 2 walls, 3 ceiling); u16 grid (a member of tw_arc_attr); s16 x0, y0, z0; s16 dx, dy, dz (the box is x0 to x0 + dx, both ends included, and so on); u16 grid width and height (32) |
| B, plane transitions | 40 bytes | u16 kind (0); s16 key, the direction pressed (0 up, 1 down, 2 left, 3 right); +8 s16 x, y, z, the tile; +0x14 s16 dx, dy, dz, the move in tiles; +0x1A s16 turn in degrees (±90); +0x1C s16 steps (16), of 2 frames; +0x22 s16 the direction faced at the end; +0x24 s16 the new face; +0x26 s16 the new region's index in A, or -1 |
| C, camera areas | 24 bytes | s16 x, y, z, dx, dy, dz; three s16 at +0x0C (`guess`: camera angles); s16 key at +0x12; s16 frames at +0x14. Drawing only |

`confirmed`: every region has a face 0-3, a grid of tw_arc_attr, a box of positive size and a 32 x 32 grid; every
transition has kind 0, a key 0-3, 16 frames, a face 0-4 and a region of its zone or -1. The ROM has 10 regions and
20 transitions, in zones 574-577 and 583. A transition's face 4, always with region -1, leaves the regions for the
normal map (`guess`, from the values; the reading names faces 0-3 only). Moves reach ±2 on an axis (zone 576).

Section D is the floating floors ([Floating floors](#floating-floors)): a header of three u32, the count of floors, the
count of areas and the groups shown at first (bit n for group n); then the floors, 12 bytes each: u32 group (0-23), u16
kind (0-24), s16 x, y, z; then the areas, 20 bytes each: u32 group, s16 key (as B's), s16 1 to show or 0 to hide, s16 x,
y, z, dx, dy, dz, the box as A's. They fill the section in all ten zones, 212 floors and 144 areas (`confirmed`,
`tornworld_test`).

**tw_arc_attr.narc** has 12 members of 32 x 32 u16 permission words, index u + 32 v (`confirmed`). As in a map's
permission words, bit 15 blocks and the low byte is the behaviour. Only three grids have behaviours (`confirmed`):
grid 7 six 0x5A and six 0x5B (zone 575's region at (47, 233, 0)), grid 8 two 0x08, grid 10 fifty 0x15 (zone 577's
ceiling).

**The normal map's 0x15** (`likely`, the explainer, 2026-12-18; seen in the walk, not run in the harness). The zones'
own maps have 0x15 (water elsewhere) without the block bit, such as 577's (33-37, 20-25). On the normal map (plane 1)
a step stops only on the block bit or a height step of 0x14000 or more to the ground plate at the tile; 0x15 is tested
only on planes 2-5. 577's map has a flat plate over those tiles, so they are floor: the way from 577's right side to
its wall walk into 579. In the engine the rules do not take water's behaviours as stopping in the Distortion World;
the plates' test is not made.

## Planes

The player's plane is bits 8-12 of a word of the player's record: 0 and 1 the normal map, 2 a region's floor, 3 and 4
the walls, 5 the ceiling. A region's face f gives plane f + 2; no region gives plane 1. The current region's index is
saved in the kind-9 save data, bits 25-28 of its first word (`likely`).

The next tile of a step, by plane (`likely`; directions 0 up, 1 down, 2 left, 3 right):

| Plane | Up | Down | Left | Right |
|---|---|---|---|---|
| 0-2 | z - 1 | z + 1 | x - 1 | x + 1 |
| 3 | y + 1 | y - 1 | z + 1 | z - 1 |
| 4 | y + 1 | y - 1 | z - 1 | z + 1 |
| 5 | z + 1 | z - 1 | x - 1 | x + 1 |

The grid cell of a tile in the current region (`likely`), u across and v down:

| Face | u | v |
|---|---|---|
| 0 | x - x0 | z - z0 |
| 1 | dy - (y - y0) | z - z0 |
| 2 | y - y0 | z - z0 |
| 3 | dx - (x - x0) | z - z0 |

In planes 2-5 a tile outside the box, or a cell with bit 15, blocks. A blocked step looks once into another region of
the same face that holds the tile, and uses it if it does not block: floors that cross region boxes are walkable.
Faces never change by walking alone (`likely`).

## Plane transitions

On each direction press in the Distortion World, before the walk, the overlay checks the camera areas, then the
transitions, then two fixed press spots (`likely`). Standing on a transition's tile and pressing its key: the player
turns, the camera turns, and the position moves by the move / 16 in each of the record's 16 steps. A step is 2 frames,
so a turn takes 32 (`confirmed` by `tools/harness/distortion_scenes.py`, 574's onto the wall). At the end the region,
the plane (new face + 2), the drawn rotation and the facing are set, and sound 0x647 plays. The press is used up: no
step follows (`likely`).

## Step triggers and sequences

After each step in the Distortion World: a lift on the tile, then the zone's step triggers, then two fixed spots
(`likely`).

**The trigger table** is at 0x02252D38: 8 rows of a u32 zone and a pointer, then a null pointer (`confirmed`). Its
zones are 573, 574, 575, 576, 577, 579, 581 and 582. Each pointer leads to 16-byte rows ended by a row whose
sequence pointer is 0 (`confirmed`, 45 rows):

| Offset | Size | Meaning |
|---|---|---|
| +0 | 2, 2, 4 | the tile: s16 x, s16 y, u32 z |
| +8 | 2 | the condition kind (below) |
| +0xA | 2 | the condition's value |
| +0xC | 4 | the sequence |

A row fires when the player's tile is its tile and its condition holds (`likely`). Condition kinds (`likely`): 0
always; 1 progress bit v clear, 2 set; 3 variable 0x4055 = v, 4 ≤ v, 5 ≥ v; 6 never; 7 event flag 0x9AE + v clear; 8
variable 0x405B = v.

**A sequence** is a list of 8-byte (u32 op, u32 argument) entries ended by op 18 (`confirmed`: ops 0-17, each list
ends). Table 0x02253BE4 has one pointer per op, to its list of step routines (`likely`). Each step the runner calls
the current routine, which moves the routine index on itself and returns 0 (stop for this step), 1 (run the new
routine in this step) or 2 (the op is done; the next op starts in this step). So ops that only change data take no
step. The ops, as the explainer read them (`likely`, but for what Steps confirms):

| Op | Argument points to | Does | Steps |
|---|---|---|---|
| 0 | person (0xFF the player), action | gives the action and waits for it; in 575, actions 0x75-0x78 are the player's 3-tile hop up, down, left, right | the action's |
| 1 | a 0x18-byte record: object, carry (1), unused, s16 move in tiles, fx32 speed a step | a platform judders, then moves; carrying, the player's tile moves with it and the region is picked again | 1 + 12 + tiles × 16 ÷ speed |
| 2 | u16 zone, u16 person | puts up the zone's listed person | none |
| 3 | u32 person | takes the person away | none |
| 4, 10 | a 0x24-byte walk record | the wall walks of 577 and 579, started by a press, not a trigger ([Wall walks](#wall-walks)) | op 10 681, op 4 86, then the actions |
| 5 | u32 n | starts the zone's script n and waits for it to end | 1, then the script |
| 6 | u32 n | sets variable 0x4055 to n | none |
| 7 | a 0x24-byte effect record, life at +0x20 | drawing and sound only | 1 + life |
| 8 | u32 n | sets event flag 0x9AE + n (a map-load flag) | none |
| 9, 17 | u32 n | sets, clears progress bit n | none |
| 11 | 0 | Giratina (582's 0x80) put up, its descent, a fade and a wait | 1 + 297 |
| 12-14 | 0 | 579's boulders: each puts up a person of 579, plays, takes it away, sets two progress bits (10 and 13, 11 and 14, 12 and 15) and puts up a person of 580 (0x84, 0x85, 0x83); 14 leaves the player facing left | 1 + 378, 322, 371 |
| 15, 16 | 0 | 582's floors to Giratina, shown and hidden ([Floating floors](#floating-floors)) | 132, 168 |

`confirmed`: ops 5, 6, 8, 9 and 17 each point to a word in the overlay; zone 575's 24 sequences are op 1 on one axis,
op 0 for the player with an action 0x75-0x78, and op 1 (`distortion_test` on the ROM).

**Steps.** A sequence's step routine runs in every second frame, and the last column counts its runs (`confirmed` by
`tools/harness/distortion_scenes.py` for ops 1, 11, 12, 13 and 14). So a boulder's scene lasts 12.6, 10.8 or 12.4
seconds, and op 1 over two tiles 90 frames. Op 0's hop takes 48 frames, 3 tiles (`confirmed`). The boulders' people
move about in ops 13 and 14 (`likely`: seen in a run, not checked by
the tool); the engine only waits.

**The story's chain.** The triggers that set 0x4055, by condition kind 3, are (`confirmed` for the table's rows): 573
(40, 289, 52) at 1 sets 2; 574 (15, 257, 58) at 3 sets 4; 576 (65, 193, 41) at 4 or 5 sets 6; 581 (84-86, 65, 76) at 8
sets 9; 582 (15, 1, 24) at 10 sets 11, (15, 1, 17) at 11 sets 12, and (15, 1, 14) at 12 sets 13. Zone 575's 24 rows have
condition 0 and run ops 1, 0, 1 (between its moving platforms: each sequence takes one out and brings the same one back,
`confirmed` in the ROM's tables). Zone 579's six rows run ops 12, 13 and 14 while bits 10, 11 and 12 are clear.

**580: 6 to 7 by talking** (`confirmed` by `tools/harness/distortion_580.py`, 2026-12-18). No trigger or level script
moves 0x4055 from 6 to 7: zone 580's level script file has only a type 2 entry, and its event file only a type 1
trigger on variable 0x400F. Person 134, on 580's grid (29, 42) above the lift down, does it when the player talks to
it with flag 0x9AD set, which the last of the three holes sets as it fills ([boulder-holes.md](boulder-holes.md)):
from (85, 79) facing down, with A tapped through its messages, 134 walks down and off the column to world (84, 84),
then 0x4055 is 7. With the progress word at bits 5-7 (the holes' bits) but flag 0x9AD clear, the same taps change
neither 134 nor 0x4055. So the way on from 580 is the boulder puzzle: three boulders sunk in 579, then pushed into
580's three holes. That 134's own script tests the flag is the reading of these runs, not seen in the script.

## Wall walks

`likely`, the explainer's reading (`distortion-wall-walks.txt`); not run. A warp (190) to 577's spot puts the player
on the ground at y 161, and writing the record's height to 170 there did not start the walk on holding right, so the
overlay keeps the position it tests elsewhere. The harness needs the story's way to the spot.

**The press.** On a direction press, after the transitions: holding right (the key, not the facing) in zone 577 on
x 0x68, y 0xAA, z 0x4C-0x4F starts the sequence at 0x02251438 (op 10, then op 18); in 579 on x 0x68, y 0x80, the same
z, the sequence at 0x022513D8 (op 4). Nothing else is tested. The press is used up.

**The record** (0x24 bytes): +0 the axis of the move in its low 2 bits (1, y, in both); +4 a flag, 1 for the zone
below (op 10) and 0 for the zone above (op 4); s16 +6, +8, +0xA the tile move at the end ((0, -42, 0), (0, 42, 0));
s16 +0xC-+0x10 the target in units (-664, 664 on y); s16 +0x12-+0x16 the mid target in tiles (-21, 20); fx32
+0x18-+0x20 the speed a step (1 unit for op 10, 8 for op 4; a unit is 1/16 tile). `distortion_test` reads both
records from the ROM (`confirmed` for the values).

**The walk.** Its frames are the sequence's steps, of 2 frames each. The player is held. Frame 1 starts it (a camera
turn and sound 0x5D0 for op 10); a tile follows at half speed (32 frames for op 10, 4 for op 4); then full speed until
a tile is left (632 and 79 frames); then the last tile (16 and 2). Then the tile moves by the record all at once, the
region is picked at the new tile, the plane is set (1 after op 10, 5 after op 4), and the player is free. On the frame
after the move reaches the mid target the zone becomes the one below (577 to 579) or above: frame 354 of op 10, 44 of
op 4. Then the player's actions, the usual action codes given one after the other: 0x0A and 0x06 after op 10, walks
left of 32 and 64 frames, so the player ends at x 0x66 facing left; 0x97, 0x93 and 0x73 after op 4, slides. A slide
faces the player right and moves the tile a tile toward -x as it starts, with no plane table, while the drawn position
follows over 2, 4 and 8 frames; the plane stays 5. The drawn position moves every frame; the camera turns and op 10's
70-frame drift are drawing only. The actions are the explainer's reading (`likely`); a frame or two between them as
the next is given is a `guess`.

## Lifts

The lift table at 0x022530A4 has 12-byte rows of a zone, the zone above and the zone below, 593 for none
(`confirmed`, 10 rows, above and below agreeing): 573 → 574 → 575 → 576 → 577 → 579 → 580 → 581, and 582 and 583
alone.

Each zone's lifts are listed at 0x02252C38: 8 rows of a u32 zone and a u32 pointer to a list of record pointers
ending with 0 (`likely`, the explainer; `distortion_test` reads every list and row of the ROM, and 573's lift 0
matches the harness's object). A record is 0x18 bytes: u16 id, s16 x, y and z in the shared space, u16 the
ride's row, u16 kind (0 up, 1 down, 2 a platform that does not ride), u32 an argument, u32 a link (the same at both
ends) and u32 a condition (0xB always). The rows at 0x02253830 are 0x20 bytes: u16 key, u16 a word, s16 move x,
y and z in tiles, then at + 0x10, + 0x14 and + 0x18 an s32 speed per step for each axis in 1/16 tiles as 20.12, and
u16 bits at + 0x1C and + 0x1E. Row 0's move is (0, -32, 0) and its speed (0, -0x4000, 0).

**The conditions** (`likely`, the explainer; `distortion_test` finds them in the ROM's lists). A condition k of 0-10
is bit k of an 11-bit word the overlay keeps in the game's save (+0xA of its data): the lift is placed only while the
bit is set, and one not placed is not there to step on or ride. The rides change the bits: at the zone change, when
the row's word is 22, the ride sets bit (+0x1C) and clears bit (+0x1E), 11 for none. 579's down lift sets bit 9 and
580's up lift (condition 9) clears it; 580's down lift sets bit 10 and 581's up lift (condition 10) clears it; keys
0-5 do the same for bits 0-2. So an up lift is there only after the player came down by its down lift. That a lift
placed stays until its zone's objects go, even when its bit is cleared meanwhile, is a `guess`.

**The first bits** (`confirmed` by `tools/harness/distortion_lift_bits.py`, 2026-12-18: 221's own tail into 573, as
`distortion_lift.py` runs it). Overlay 9's first setup (0x02249CC4) runs once, in 573, and calls the routine that writes
the whole word (0x02249D68) with 0x88: bits 3 and 7. By the explainer's reading (`likely`) it runs while bit 0 of the
data's +0 is clear, and writes 0x69F instead when the zone is 581. So 579's lift up to 577 (condition 7) and 577's
lift up to 576 (condition 3) are there from the start, and the loop 579, 577, 576's lower-right part, 577's right part
is open: the way to 577's wall walk into 579's right side, where the third scene and boulder 129 are.

**Other changes** (`likely`, the explainer; not run). As a ride starts (the moment is a `guess`), by the lift's key:
key 10 clears bit 5; key 11 sets 6 and clears 3 and 5; key 13 sets 3 and clears 4. The end of a ride of row 9 (the
second leg of 576's key 8) and op 10's wall walk down into 579 set bit 7 and put up 579's objects again.

**Rows in a chain** (`likely`, the explainer, 2026-12-18; not run in the harness). A row's word (+2) names the next
row, and 22 marks the last. At a row's end, when the word is not 22, the player is set to the row's end tile, the
lift's key becomes the word, and the ride runs again with that row; only the last row places the new zone's objects
and changes the bits, and those are the first row's (`guess`, from the ROM's rows: row 9 and row 16, the second rows of
the two chains, name no bit, while rows 8 and 15 set 5 and clear 5, the condition of 579's lift back to 576). 576's lift at (49, 22) (key 8, word 9) rides row 8 then row 9, 32 tiles each, past 577 into 579
at world (96, 129, 43); 579's up lift (key 15, word 16) rides back the same way. Our walk agrees: 577's map is blocked
around that tile, and 579's floor at height 1 holds it.

A ride (`confirmed` by `tools/harness/distortion_lift.py`, from 221's own way into 573, then a step down onto lift 0 at
(40, 289, 54)): the step ends on the lift's tile; 69 frames after the press (the walk takes 16) the height starts to
drop by 0.25 tile on every other frame, 128 times, to 257. The current zone is 574 from the frame after the 65th drop,
when the height is below 273; the 66th and 71st drops come a frame late as 574 loads. The record's y word stays 289
until the last drop. That the riders and the sound 0x5C9 are as the explainer reads them is `likely`.

## Floating floors

Floors, trees and rocks that are drawn beside the map. The explainer read them (2026-12-24); what is `confirmed` is by
`tools/harness/distortion_floors.py`. Where the player may walk does not depend on them (`likely`).

**Groups.** Each is in a group, shown or hidden as a whole. A press of a direction, before the plane transitions, looks
at every area of the zone in order: one that holds the player's tile and has that key shows or hides its group
(`likely`). In 582 only group 0, five floors, is shown at first; the floors at z 20, 17 and 14 are groups 1, 2 and 3
(`confirmed`). The step up onto (15, 1, 23) starts op 15, which shows them 86, 182 and 278 frames after the press; the
player is free 286 frames after it. The step back down onto (15, 1, 24) starts op 16, which hides 3, 2 and 1 at 46, 142
and 238, the player free at 358 (`confirmed`). The game keeps the hidden groups in its save, so that they are the same
after a battle (`likely`). Sound 0x5CC plays as a floor starts to appear or to go (`likely`).

**Models** (`likely`). Kind k is member 124 + k of `data/mmodel/fldeff.narc`. Its origin is the middle of the tile, 8
units over its foot, moved by the kind: (0, -25, -6) units, but (-8, -25, 2) for kinds 8 and 16, (-8, -25, 10) for 18,
(0, -32, -6) for 20-23 and (0, -14, 8) for 24. The trees and rocks, kinds 22 and 23, grow by members 191 and 192. A
lift's link (Lifts) is the kind of its model.

**Bobbing.** Floors of kinds 0-19 go down 0, 1, 2, 4, 5, 5.5, 5.75 and 6 units and back, 4 frames at each, 64 frames in
all (`confirmed`); lifts do not (`likely`). A floor of kind 0 goes half as far while someone stands on it (`likely`).
Where in this each starts is a draw of the field generator as the field is built, one for each floor of the zone that
bobs, shown or not, and of the zone below it: 39 draws into 573, 23 into 579, 11 into 582 (`confirmed`). A ride down
puts up only the next zone's below, a ride up the new zone's own (`likely`).

**Fading** (`likely`). A floor appears and goes in 31 steps of opacity, one every 2 frames; a tree or rock in half that.

**Single models** (`likely`): the way in and out, kind 24 by animation 193, at (55, 289, 39) in 573 and (116, 65, 74) in
583, and at (15, 1, 12) in 582 once 0x4055 is 14 or more; and a waterfall, kind 21 by animation 200, at (106, 153, 78) in
579. Their animations loop.

**The zone below** shows too: its map, floors, lifts and people, each at its place in the shared space.

| Fact | Confidence |
|---|---|
| Below 573 and 580 the next zone's map and floors stand where the two origins put them | `confirmed` for these two: `distortion_backdrop.py`'s places, our pictures beside the game's, by eye, 2026-12-25 |
| Which zones have one: every one of the way down but the last; 582 and 583 have none | `likely`, the explainer |
| Its people stand there | `likely`; the same pictures of 580 have one |

## The backdrop

Behind everything, in every zone: a still picture on background layer 2 and nine sprites over it, all from
`data/tw_arc_etc.narc`. `confirmed` by `tools/harness/distortion_backdrop.py` in 573, 580 and 582.

| Members | Hold |
|---|---|
| 0, 1, 2 | the picture's tiles, colours and map, 256 x 256; its first 192 lines show |
| 3 to 23, by threes | seven sprites: a cell, its tiles, an animation of one frame. The first is not used |
| 24 | the sprites' colours, 5 rows |

Each sprite goes round a circle and turns with it, a step every 2 frames. Angles are clockwise from the right; a
picture's turn is its angle on the circle and the rest.

| Cells | Centre | Radius | Start | Rest | Size | Degrees a step | 582 at 0x4055 = 10-12 | at 13 |
|---|---|---|---|---|---|---|---|---|
| 21, four times | (128, 108) | 104 | 0, 90, 180, 270 | 135 | double | 1.25 | +5 | -12.5 |
| 6; 9 | (128, 128) | 60 | 0; 180 | 90 | 1 | 1 | +3 | -7 |
| 12; 15 | (128, 128) | 42 | 315; 135 | 90 | 1 | 0.75 | +1.5 | -4.5 |
| 18 | (128, 128) | 0 | 0 | 90 | 1 | 0.5 | +0.5 | -2 |

The speeds are those of the value as the zone is put up (11 and 13 were run; that 10 and 12 are as 11 is `likely`, the
explainer's reading); a new value alone changes none. That the story's scene changes them by 0.125 degrees a step is
`likely`, the same reading, and not made (O274).

The colours get darker with height. Level = (tile - 65) x 3 / 56, rounded down, from 0 to 12, with the player's tile in
the shared space; in 582 at 0x4055 = 13 it is 12. A colour's part goes from the file's by (goal - part) x level / 16,
rounded down; the goal is (4, 4, 8) for the picture and (6, 6, 8) for the sprites, of 31. Levels 0, 2 and 12 were run.

## Fixed spots

Not in a table; the overlay's code tests them (`likely`):
- after a step: zone 581, facing up, 0x4055 ≥ 10, on (0x59, 0x41, 0x38 or 0x39) → the zone's script 2, which warps to
  582; zone 582, facing down, on (0xF, 1, 0x19 or 0x1A) → script 4, which warps back to 581;
- on a press facing down at (0xF, 1, 0x19) in zone 582 → script 4.

## The hop on 0x5A-0x5D

In the Distortion World the walk turns the bike's ramp flag (the tile ahead is 0x5A going up, 0x5B down, 0x5C left,
0x5D right) into action 0x75: a hop of 0x2000 in every second frame for 48 frames, 3 tiles, with no sound (`likely`;
op 0's same action takes 48, `confirmed`).

## Harness checks

Not run yet, but for the lift (Lifts). Each starts from the story's way in: zone 221's own tail (800, 161, 808 1 and
190 into 573), as `tools/harness/distortion_lift.py` runs it from the test-bed script.
a. In zone 575, the plane bits and region bits on the floors: plane 2, a region 0-3.
b. On a transition tile, the key pressed: the position for 32 frames, sound 0x647, and the plane after.
c. A walk onto 0x5A in 575's region: action 0x75 and the player 3 tiles on after 48 frames.
d. In 579, a step on (0x56, 0x81, 0x35): bits 10 and 13 set after op 12 ends.
e. The chain: 0x4055 at each zone change and script start from 573 to 582.

## Listed people at a field start

(`confirmed` for 582 after Giratina's battle by `tools/harness/distortion_582.py`; the routines are the explainer's.)
Each start of the field in a Distortion World zone runs the special map's start routine (overlay 5, 0x021D19FC, by the
map's kind), which for this place calls overlay 9's setup (0x02249960). The setup places the zone's listed people by
their conditions again: it adds those whose condition holds. In the run, from the house state with 0x4055 at 13 in 582
and a level 100 Pokémon, the battle with Giratina began at frame 814. Back on the field, the setup ran at 2509 with
nothing added; at 2577 0x4055 became 14 and person 0x80 was taken away (the field start's level script); at 2591 the
start routine ran the setup again, and at 2594 0x83 stood at (15, 13) and 0x84 at (15, 15), both of look 0x2000
(nothing drawn). Neither was there before the battle. That the setup keeps a person already there with the same id,
and takes no one away whose condition no longer holds, is the explainer's reading (`likely`), not run. Play does this
(`sim::FieldWorld::placeListed`, from `Game::startField`, after the Start level script and before the Built one) in
zones 573-583.

**Walked in from below** (`confirmed` by `tools/harness/distortion_582_walk.py`, 2026-12-24: the house state, a warp to
579 then to 582 at (15, 25) facing up with 0x4055 at 10, up held and A tapped). The scene on the way sets 0x4055 to 11,
then 13; the player reaches (15, 14), and the only person 0x80 seen in 582 is Giratina (look 230) at (15, 13). A
below it starts the battle. The other zone whose list is loaded is the zone below in the lift table (Lifts), not
zone + 1: 582 has none, so 583's 0x80 (look 0x2000 at (116, 74)) is not up (`confirmed` by the same run). The
engine took zone + 1 until 2026-12-24, and Giratina did not appear in play. The
setup tests a person already up by its zone and id together (the explainer's reading, `likely`); play does so, so a
zone's own record and the zone below's of one id are both up.

**A loss** (`confirmed` by `tools/harness/distortion_582_loss.py`, 2026-12-24: as the first run, the lead's HP held at
1 and its move Splash). After the battle the script that asked for it goes on at once: 236 and 235 run, and the player
wakes in zone 414. 0x4055 stays 13, and 0x83 and 0x84 never come up. Play does the same: after a lost battle the field
does not start, and the script's 235 whites out.
