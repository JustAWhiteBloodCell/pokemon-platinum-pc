# Drawing a zone

How the engine draws the overworld of one zone, from the player's ROM: the first scene of the game it shows. What is
known comes from [maps.md](../re/maps.md), [models.md](../re/models.md) and [textures.md](../re/textures.md); the rest
is marked here, with its evidence, and what is open is gathered in [open-items.md](../open-items.md) O22.

## From a zone to triangles

`assets::loadZone` (`src/assets/zone.*`) builds one still scene:

1. The zone header (encounter-tables.md) gives the zone's area and grid.
2. The grid gives the zone's cells: every cell of a grid without a zone plane, else the cells that name the zone
   (maps.md, "Zones to blocks").
3. Each cell's block is drawn with its own model at the cell's centre. Cells are 512 units apart, with columns along
   x and rows along z. The 4 blocks of zone 3 meet without a seam or overlap this way, and the buildings on them stand
   on their plots, so the layout is `likely` (seen in our own pictures; no harness comparison yet).
4. Each building the block places is drawn at the block's centre plus its position (maps.md, "Placed buildings").
   Rotation and scale are always zero and 1.0 in this ROM, so they are not applied.
5. Every model is posed at rest, moved to its place, and merged into one list of triangles. Batches are merged by
   texture and blending, opaque ones first, so a zone is a few dozen batches (77 for zone 3).

Textures are looked up by name in a list of texture sets: the model's own set first, if it has one. Then, for buildings,
the area's building texture set (member *n* of `areabm_texset.narc`, where *n* is the area's building list), then the
area's map texture set. For blocks the order is the map texture set, then the building texture set. The first set that
has both the texture and its palette is used. That *n* is the building list's index is a `guess`. So is the order.
With them, every texture of every block and building of zone 3 and zone 411 is found. Across the ROM 65 notes remain,
counted by `tests/zone_test.cpp`.

`ZoneOptions::around` draws every cell of the grid near a point instead, whatever zone each is in, each with its own
zone's area for textures: what the camera sees from the player (`pt_zone --at X,Y,Z --around R`).

What is not drawn yet: lighting (O21),
and anything that moves (characters, animated tiles, water).

## Doors

A placement whose model is a door (play's `doorModels`, script-commands/300-399.md, Commands 360-364) becomes a `ZoneDoor`: its
tile, batches of its own in the scene, and its poses. The poses come from `arc/bm_anime_list.narc`, whose member for
the model holds four bm_anime.narc members as s32 from +4 (-1 none): the first opens the door, the second shuts it.
Each is a joint animation (BCA0), and the door is posed at each of its frames, where it stands. For model 67,
Twinleaf's house door, the members are 7 and 8, eight frames each. By the explainer's reading (`likely`, not run in
the harness): each animation plays forward once and holds its last frame, one step per field tick; with no script on
it the door has no animation and is drawn at rest. Play draws a door `ScriptState::doors` names, from 363 on, at the
pose of (frames since the animation started + 1) / 2, held at the last, in place of its still copy; that a field tick
is two frames is a `guess` that fits 361's wait of 13 (O79). An animation that is a texture SRT animation (BTA0) is
read as one and moves the textures, and a texture pattern animation (BTP0) as one that changes them; any other that is
not a BCA0 file leaves the door drawn shut, with a note.

### 602's balls

Command 602 (script-commands/600-699.md, Command 602) places balls on the Hall of Fame machine, model 0x1FB. A scene
keeps the places of the models in `assets::ZoneOptions::anchors` (`ZoneScene::anchors`). The ball, model 0x205, loads
alone as a prop of `ZoneOptions::posed`: at rest, then at each of the 68 frames of its bm_anime_list entry's first
animation, bm_anime member 31, a BTP0 (four rounds of four pictures, four frames each, then the rest picture again).
`zone_test` finds the machine in zone 187 and the ball's 68 frames, which wear other pictures than the ball at rest.

`tools/harness/script_league_balls.py` watches the game's upper screen over the machine's tray each frame after 602
(`confirmed` for V 1, 3 and 6): ball n (from 0) shows 7 + 34 n frames after 602; the balls' animation starts 32 frames
after the last shows and steps a frame every 2, and the balls are gone 136 frames later, a frame after the script goes
on. The run reads the balls' places from overlay 6's table at 0x022498E4 (the explainer named it): two columns
0x4800 left and right of the machine, rows 0x4800 behind, level and in front, all 0xC000 up (20.12 units), filled
left then right, back to front. `ScriptState::leagueProp` keeps the balls and the frames since 602; play draws them at
the machine's place in the zone (`play_drawing_league.cpp`), none where the zone has no machine. Above 6 balls the
engine draws and waits as for 6 (`guess`: the party's size is at most 6).

### 572's prop

Command 572 (script-commands/500-599.md, Command 572) plays animation A of the zone's prop of model 0x1F2. Play loads that model
as a door (`kAnimatedPropModel`), so the prop has its poses. Its bm_anime_list entry names bm_anime members 35 and 36,
both BTA0 (texture moves), of 31 poses each.

Measured with `.harness/work`'s copy of `script_prop_animation.py`'s run, 572 0 4 in zone 105, counting the
top-screen pixels that change each frame (`confirmed` for that run): the prop first changes 7 frames after the 572,
then every other frame, with the same counts every 62 frames (31 poses, two frames each). The last change is 253
frames after the 572, then nothing but a 44-pixel change every 64 frames that is not the prop. So the poses go round
four times, and the last step comes back to the first pose. Play draws the prop still until 5 frames after the 572
(`kPropFirstFrame`). From then it draws pose (frames - 5) / 2, wrapping round the poses, and after four rounds (the
set; see below) it holds the first pose until the animation ends at 316 frames. Whether the first pose is shown on
frame 5 or 6 is `likely`, because a frame's picture can lag its frame by one. The script asks for sounds 0x612 4 frames
after the 572 and 0x5F1 250 frames after it (`ScriptState::sounds`), as measured.

`tools/harness/field_prop_zones.py` ran 572 in every zone whose scripts use it (`confirmed` for those runs): in zones
18, 105, 114, 142, 463 and 516, all with set 4, both animations give the same sounds and wait as above. The Battle
Tower's zone 327 uses set 3: 0x5F1 starts 188 frames after the 572, the script goes on at 254, and the prop's last
change is 191 frames after it, against 253 in zone 105. That is one round of 62 frames less, so the set is the number
of rounds, and play goes round the poses as many times as the set; the script's wait and 0x5F1 follow the set too.

### The Sunyshore Gym's walkways

The walkways' props are not in the zone's map: the game's code places them while the map block holds the walkways
(field-movement.md, Walkways). While `ScriptState::walkways` is set, play loads the room's models alone with the zone's
textures (`assets::ZoneOptions::props`, the first time in a zone) and draws each prop where `apps::walkwayPlace` puts it
at the rotation. Compared by eye with the game's upper screen in zone 154, from room 0's first prop's tile at each of
the four rotations (`tools/harness/field_walkways.py ROM SHOTS`, after 373 and a 374): the walkways' arms lie the same
way in all four, with the camera framed a little differently. That run drew play's props with the walkways set by hand;
play sets them up as the game does, by the zones' entry scripts (373). During 374's turn (`script::WalkwayTurn`) the
props are drawn short of the new rotation by the steps still to come (`apps::walkwayQuarters`).
`tools/harness/field_walkway_turn.py` draws the game's upper screen every frame of each turn in zone 154 (`confirmed`
for those runs): above the sparks, which change on their own, nothing changes without a turn; with one, the picture
changes every other frame from 5 frames after the 374, 16 times for a quarter turn (to 35, either way) and 32 for the
half (to 67), about 4,200-4,400 pixels each, a 1/64 turn a step. As for 572's prop, play takes a picture to show its
state two frames before: a step 3 frames after the 374 and every 2 frames on, the last on frame 33 (65), the frame
before the turn ends at 34 (66). That two-frame lag is `likely`.

### At a Pokémon Center

The heal of common script 2021, from `whiteout-center.dst`, filmed every 2 frames with parties of 1, 2 and 6 and of three
with an egg. The commands and movements are `confirmed` by `tools/harness/script_center.py` (`scene`); the times of pictures
are read off the film and are good to 2 frames.

- **The player** wears look 200 from 203 0x100 and 204 to 203 0x0001 and 204. In it movement action 102 shows
  pictures 0 to 4 of its twelve: from the side twice, the arms up twice, then half down, 8 frames each but the first, 6.
  Action 104 shows pictures 6 to 10, the same the other way about. At rest the arms are down: 5 (11 is the same).
- **The nurse** bows by action 100: picture 16 of her look for 16 of its 20 frames.
- **The balls** (model 0x205) stand on the machine (0x7B) in 602's places: ball n shows with sound 0x5FE, 4 + 34 n frames
  after 571. An egg has none: 571 gets the count of 410.
- **The glow**: from 32 frames after the last ball, the balls and the monitor (0x7C) go once through their animations, a
  frame every 2. The balls then rest until the script goes on.

The engine: `ScriptState::handingOver` and `healMachine` (the balls and the frames since 571) are in the saved state; the
pictures come from the movement under way, so nothing more is kept. The balls are `drawBalls`, shared with 602. The girl's
look is 201 ([looks.md](../re/looks.md#the-players-looks)).

## The field camera

Read in the harness on Route 201 (`grass-jit.dst`, zone 342) by `tools/harness/zone_camera.py`. The game keeps a camera
block in RAM (found by its up vector (0, 1, 0) and the shape of what comes before it; one such block). In 4096ths:

| Field | Route 201 | What it is |
|---|---|---|
| sin, cos | 576, 4055 | Of half the vertical field of view: exactly the DS's 4096-entry sine table at 0x5C1 >> 4, the value the block keeps further on; 16.2 degrees in all |
| aspect | 5461 | 4/3 |
| near, far | 150, 900 units | Clipping planes |
| eye | target + (0, 571.5, 342.9) units | 59 degrees above the horizon, 666.6 units away, south of the target |
| target | the player's position | The block holds a pointer to the player's position and a copy of it |
| distance, angles | 0x29AEC1, (0xD602, 0, 0) | The eye's height above the target is distance × sin(−0xD602) by the same table, exactly; its depth is within a unit of distance × cos |

Evidence, `confirmed` for Route 201: from the block's eye, target and projection, `pt_zone` draws the same picture as the
game (below). Two things the harness showed that a reader might assume otherwise: changing the distance or angles in
RAM does not move the eye, even after the player walks a tile (the eye keeps its offset from the target), and changing
the block's field of view or eye between frames does not change the game's picture (`--wide`). So the block records
the camera as it was set up; the game does not rebuild its view from it every frame.

**The settings.** Byte 0x15 of a zone's header picks one of 17 rows of 24 bytes in overlay 5, at offset 0x27D64 (RAM
0x021F8AE4, named by the explainer):

| Offset | Size | What |
|---|---|---|
| 0x00 | 4 | The distance, in 4096ths of a unit |
| 0x04 | 2 x 3 | The angles, in 65536ths of a turn; only the first is not 0 |
| 0x0C | 1 | 1 for a flat camera, without perspective: row 4 alone |
| 0x0E | 2 | Half the vertical field of view |
| 0x10, 0x14 | 4, 4 | The near and far planes |

`confirmed` by `tools/harness/field_cameras.py`: warped into a zone of each of rows 0 to 15, the block's distance,
angles, field of view and flat mark are the row's, and its eye is the distance times the sine table's entries (the
height by the angle negated, the depth by the angle as it stands). The planes are the row's too, but in the Canalave
Gym (zone 35, row 3), which has 100 and 1700. No zone names row 16. Row 0 is most outdoor zones' (189), row 4 the
insides' (300), row 12 the caves' (60).

**The Distortion World** does not use its setting. Zones 573 to 583 name row 4, the insides' flat one, and the game sets
up row 0's distance and angles there, with the planes at 150 and 1700 and half a field of view of 1665; zone 582 keeps
row 0's 1473. `confirmed` by `tools/harness/distortion_camera.py`, one tile of each zone on its floor. The turns on the
walls and ceilings are not drawn (O274).

A flat camera's picture is as high as its field of view is at the target: with row 4, 192 units, a pixel each. The
game's projection matrix, whose copy is at 0x021C5A94, has no perspective there and has it with every other row
(`confirmed`, the same run).

**Over a zone's edge** the game keeps the setting of the last warp. `confirmed` by `tools/harness/zone_camera_edge.py`:
with settings 0 and 11 in the headers of Routes 206 and 207, a walk over their edge and back changes neither the distance,
the angle nor the field of view, and a warp into either sets its own; 8 of 8. The block is the same after the bag, the
trainer card and the options were open past the edge (one run, 2026-12-25). After a battle or a saved game's start it
was not looked at. Only Sunyshore, the League and its shore (zones 150, 468, 172) have another setting than the zones
around them.

`assets::readCameras` reads the settings, and the drawing takes that of `FieldState::cameraZone`, which every entry of a
zone but a walk sets; a game begins with its zone's.

**Its height comes late.** The point it looks at has the player's x and z a frame or two later, as they move on every
other frame, but their height 12 frames after that; the player's own height is the ground's at their very place, not
the tile's. `confirmed` by `tools/harness/zone_camera_late.py` on every frame of a slope down and up and of a lift's
ride; running down the slope of zone 356 the picture is up to two tiles of height behind. A ledge's jump moves neither.
The engine does the same: `FieldWorld::followGround` ends each frame of play with `groundRise` and `cameraHeights`, in
the field's state, so a rewind shows them right. Of people other than the player only the tile's height is drawn (O22).

## Compared with the game

`tools/harness/compare_zone.py ROM` draws the state's zone from the camera block read in the harness and compares it
with the game's top screen at 256x192: pixels within 24 of 255 per channel, and edges (a color step between neighbours)
of each picture with one of the other's within a pixel. Pictures stay in `.harness/work`. On Route 201, 2026-12-06:

| | Pixels alike | At the best shift | Game's edges matched | Ours matched |
|---|---|---|---|---|
| Before texels of alpha 0 were skipped | 66.0 % | 68.5 % (1, 0) | 88.9 % | 86.7 % |
| After | 75.4 % | 78.9 % (1, 0) | 96.7 % | 88.6 % |

What is left: the player and a sign, which are not part of the map (they are the game's people and things, not drawn
yet); thin lines along the edges of every shape, where the DS antialiases (DISP3DCNT is 0x0039: textures, alpha
blending, antialiasing and edge marking on, fog off; O11); and the trees' shading, which comes from lighting (O21).
Route 201's blocks are all polygon ID 0, so edge marking (below) changes nothing there. The best shift being one pixel to the right means the engine's pixels sit about a pixel left of the DS's: a
rasterization rule, not the camera, as the edges agree within a pixel everywhere (O22).

The game's shapes are also one or two pixels larger than ours, mostly at the right and the bottom, 2026-12-25, zones 3
and 411: a sign's post is 4 pixels wide and ours 2, its board 16 and 15, a door 20 by 17 and ours 19 by 15, and a whole
building is as wide as ours. It is the same with antialiasing and edge marking off (DISP3DCNT 0x0009, written each
frame). So it is no scale but how the DS, or the emulator, fills a polygon's edges: `likely` (O286).

The Canalave Gym from (11, 14) shows the same: the front of a bar is 6 rows high in the game and 4 or 5 in ours, and the
floor begins a row lower at the pit wall. A fit of the bars' corners to the game's picture gives the game's own camera
(59 degrees down), so nothing there stands elsewhere. The pit wall's texture is a row lower too and up to 2 of 31
darker in the picture's top rows, whose cause was not looked for.

The comparison found one real difference, now fixed: the DS draws nothing for a texel of alpha 0, not even its depth,
so what lies behind shows through. The renderer used to write the depth of such texels, and the trees behind others were
lost (the first row above). Both renderers now skip them (`tests/render_test.cpp`).

### Edge marking

The DS draws a dark line where a building meets what is behind it. Read in the harness: in the field DISP3DCNT is
0x0039 (edge marking and antialiasing on) and the eight edge colors (0x04000330-0x0400033F) are all 0x1084, 5-bit
(4, 4, 4); in battle and on the title screen it is 0x0019, without edge marking (`confirmed`, read from RAM in
the field, battle and title states).

The rule, from GBATEK (`guess` as written there, `likely` as the picture below agrees): a pixel whose polygon ID
(material polygon attribute bits 24-29; models.md, Materials) differs from a neighbour's one pixel up, down, left or
right, and is nearer than that neighbour, takes edge color ID / 8. A translucent pixel keeps the ID beneath it. With
antialiasing on, the game's marked pixels are the edge color and the color behind mixed half and half in 5 bits:
0x888888 where the roof meets white ground (31 and 4 give 17), 0x388858 where it meets grass (`confirmed` as the
values in the game's picture; the exact coverage of each pixel is not modelled).

**The harness's line lies one pixel farther out.** In DeSmuME's pictures the line is on the farther pixel, just outside
the nearer thing: on a house of Twinleaf Town and on the mat of zone 89, 2026-12-25. By the reading of their renderers,
DeSmuME marks the farther pixel, and melonDS, as GBATEK, the nearer one. So ours stays on the nearer one (`likely`), and
the difference is the harness's. No picture of melonDS or of a DS was compared (O2).

With fog, in melonDS each of the two has its own first, the line by the nearer thing's flag and what is beneath by its
own, and then they are mixed (`likely`, by the same reading). Ours does the same (`render_test`):
the line of zone 89's mat, which has no fog on a floor that has, went from (9, 8, 5) to (3, 3, 3) of 31, beside (2, 2, 2)
in DeSmuME's picture, 2026-12-25.

The same pass does two more things, for the screens that ask for them (`render_test`, both renderers):

| What | Field | How |
|---|---|---|
| A fog that thins | `Fog::alpha`, 31 unless set | the picture's share goes from 32 of 32 to (alpha + 1) of 32 by the fog's thickness |
| A shake | `Screen::shake`, none unless set | bands of lines are read from beside their place, the first moved right and the next left |

For either, `Screen::under` (the pictures behind the field) is drawn again over the clear color, and the finished picture
is blended over it. That costs those quads and a blend for each pixel, in the Distortion World and on the 5 shaken frames
of a step that hurts; no image more. A shake moves the pictures behind the field with it, which the DS would not.

The survey of the ROM's materials: the map blocks' are almost all ID 0 (6,876 of 7,345); building models use 0 (645),
8 (367), 16 (130) and others. Twinleaf's houses are all 8 over ground of 0, so they get a line; Route 201 has none.

The engine (`render::EdgeMarking`, `kFieldEdges` in `apps/pt_zone_draw.h`): both renderers draw each opaque pixel's
ID into a second image, then a pass over each screen with edges marks pixels by the rule and mixes the edge color half
and half with the farther neighbour's color, a stand-in for the color behind. Twinleaf Town, 2026-12-08, from a state
`script_door.py`'s warp makes:

| | Pixels alike | At the best shift | Game's edges matched | Ours matched |
|---|---|---|---|---|
| No edge marking | 69.1 % | 76.0 % | 91.5 % | 84.1 % |
| Edges of the plain edge color | 68.9 % | 75.9 % | 91.6 % | 84.3 % |
| Mixed with the color behind | 69.2 % | 76.2 % | 91.6 % | 84.3 % |

Not done: the DS's antialiasing of other polygon edges, which the game also shows along every shape.

Texture choice: every block of Route 201 draws with the textures the game shows, all from the area's map texture set.
Putting the building set first, for blocks or for buildings, changes nothing there. Buildings were not in view, so the
order for them, and which building texture set an area takes, are still a `guess`.

## Grass over the legs

In grass, a card stands in front of everyone's legs. `confirmed`
by `tools/harness/character_grass.py` (its eight cases and their pictures) where nothing else is said; the models are
the explainer's reading (`likely`).

| Grass | Tile behaviour | Model of `fldeff.narc` | Texture set | Pattern | Rustle, in updates of 2 frames | Then |
|---|---|---|---|---|---|---|
| tall | 0x02 | 0x53, 32 x 32 units | 0 | 0xAA | pictures 1, 2, 3, four each | picture 0 |
| very tall | 0x03 | 0x59, 16 x 16 units | 8 | 0xB0 | 0 and 1 in turn, two each, 12 in all | picture 0 |
| marsh | 0xA6, 0xA7 | 0x5A, 16 x 16 units | 9 | 0xB1 | picture 0, two | picture 1 |

- **Where**: on the tile, not on the person. Its foot is 8 units east and 18 south of the tile's north-west corner on
  the ground, 10 south of a person's middle, so it is nearer and hides the legs. Marsh grass: 7.5, 13 and 8 lower.
- **When**: as a step onto the tile begins, it starts with the rustle, and it shows, and the card
  of the tile left goes, 2 frames into the step; the rustle's pictures count from there. Someone who stands in grass as
  the zone loads has the still picture at once. Ours beside the game's, by eye, each second frame: the start is the
  same in tall, very tall and marsh grass, and marsh grass's pictures change when the game's do.
- **How long**: until the person starts to leave the tile, but never before the rustle ends. A walked step is 16
  frames, so a walker has one still rustling behind them.
- **For whom**: everyone, walking, running or on the bicycle (all seen for the player, walking for another person), and
  the player with the hidden bit 0x200 set too.
- **In a jump** down a ledge it starts half way, as the player's tile becomes the ledge's, on the tile they land on, and
  again at the landing (`jump`, tall grass). `likely`, not run: no other grass starts at a landing. In ours the player
  walks out from behind the landing's card one picture, 2 frames, sooner than in the game.

The engine: `GrassUnderfoot` (`src/apps/play_grass.h`) follows everyone's tiles from picture to picture and holds the
cards, `PlayDrawing::drawGrass` draws them. Only the drawing keeps this: after a load, a rewind or another zone the
cards are made anew, without those still rustling behind someone. Reflections are of the people alone.

## Shadows

A round shadow lies on the ground under people. `confirmed` by `tools/harness/character_shadow.py` where nothing else
is said; what is marked `likely` is the explainer's reading.

- **What** (`likely`): model 17 of `fldeff.narc`, flat, 16 x 16 units with an ellipse of 14 x 10, the same for all.
- **Who**: people, by their look. Overlay 5 holds pairs {u32 look, u32 bits} from 0x2B414 to look 0xFFFF; a look whose
  bits 4 and 5 are 0 has none (`likely`): 29 of its 259, the boards (91 to 96)
  and berry patches (100) among them.
- **Which tiles have none**: 0x02, 0x03, 0x10, 0x13, 0x15 to 0x17, 0x1D, 0x73, 0x75, 0x7C and 0xA1 to 0xA8, of one
  tile of each of the 94 behaviours on the ROM's maps (`tiles`); ice, sand and 0xA0 have one. The warp did not land on
  0x2C and 0xA9: not checked. `likely`: also 0x11, 0x12, 0x14, 0x19, 0x22, 0x2A, 0x2C, 0x50 to 0x53 and 0x78.
- **On a bridge**: who walks over Route 208's keeps the shadow, on its tiles of 0x73 too, which have none for who is
  not up on it (`bridge`; `likely` for 0x75, 0x78 and 0x7C).
- **In a jump** down a ledge onto open ground it stays on the ground, over the ledge's face too, and is never off
  (`jump`). Onto tall grass it goes half way, 2 frames after the game's tile for the player becomes the ledge's
  (`tools/harness/character_grass.py`, `jump`).
- **When**: it goes 2 frames after the press, as a step onto such a tile begins, and is back as the step off it ends
  (`step`).
- **Which zones have none**: the Distortion World (574, 578 and 579 tried), the Hearthome Gym's dark rooms (89 tried;
  88 beside it has them) and the Underground (zone 2). Caves have them (199, 244 and 285 tried). None was made in zone
  197 either, but the warp there draws no map, so that says nothing of a visit in play (`rooms`).
- **By the hour** (alphas of 31; the hours and sizes are `likely`, and pictures at 7, 12, 18 and 21 fit them):

| Hours | Alpha | East to west | North to south |
|---|---|---|---|
| 4 to 9 | 14 | 1 | 1 |
| 10 to 16 | 18 | 1.25 | 1.25 |
| 17 to 19 | 18 | 1.25 | 1 |
| 20 to 23 | 8 | 1.125 | 1 |
| 0 to 3 | 4 | 0.875 | 0.875 |

- When the hours change it eases there, 1/8 of alpha and 1/256 of size every 2 frames (`ease`): from 12 to 18 the depth
  is there in 64 steps, from 18 to 21 the alpha in 80. Reflections have none (`likely`).

The engine (`PlayDrawing::drawShadows`) sets it 0.5 west, 5 down and 1 south of a person's place: of 21 places tried,
the one nearest the game's picture of the player at noon. Its south edge is the game's; the others are up to a pixel
off. It eases as above while the field goes on in one zone (`easedShadow`), and is there at once in another. What is not
checked is O278.

## Prints

People leave prints in sand and snow. From the pictures and checks of `tools/harness/character_prints.py`, `confirmed`
where nothing else is said.

- **Who**, by bits 6 to 9 of the look's word in the table above: 1 leaves feet, 2 a bicycle's track, 0 nothing (`looks`
  changes the player's in RAM).
- **Where**: on the tile a step leaves. Which tiles, for more than those tried, is the explainer's reading (`likely`).

| Ground | Tried | `likely` | Feet, by the step's way | Track, with a bicycle |
|---|---|---|---|---|
| sand | 0x21 | 0x74, 0x79 and 0x7D, for who is not up on the bridge | models 59 to 62 of `fldeff.narc` | 63 to 68 |
| light snow | 0xA8, 0xA9 | 0x75, as those | 93 to 96 | 150 to 155 (0xA9 tried; the player cannot ride on 0xA8) |
| deep snow | 0xA1 | 0xA2, 0xA3 | a trench, 97 to 102 | (no riding there) |

- **Which model**: feet go up, down, left and right. A track or trench is up and down, across, then the corners open to
  the south east, south west, north east and north west. A corner is left where a step goes another way than the one
  before it; after a turn on the spot the track is straight (`likely`: one start on the bicycle seen).
- **How long**: whole, then from 36 frames after the step's start 2 of 31 lighter every 2 frames; gone at 66 (`fade`).
- **Other people** leave them too: seen of one who walks by themselves on sand, on light snow and in deep snow (`others`).
- Not run: jumps and slides; the engine leaves none.
- **Where on the screen**: the engine sets the model 0.5 west and 5.5 south of the tile's middle, for the game's columns
  and rows (to a pixel, on foot and by bicycle), and just over the ground. The game also shows a print's first row again
  under its last; the engine does not.

The engine: `Prints` (`src/apps/play_prints.h`) follows everyone from picture to picture, `PlayDrawing::drawPrints` draws
them. Only the drawing keeps them: a load, a rewind or a warp takes them away.

## Dust

A jump down a ledge raises dust where it lands. `confirmed` by `tools/harness/character_prints.py` (`dust`, two landings
and their pictures) where nothing else is said.

- **When**: from the frame the jump ends. Three pictures of 6 frames each, then nothing.
- **Where**: at the middle of the landing tile's south edge, on the ground, one puff to each side of the feet.
- **What** (`likely`): model 88 of `fldeff.narc` with the picture keys 175 and the textures 7; 175 names a fourth picture
  at its end, which is not seen.
- **On which tiles**: open ground and tall grass, whose card rustles too. `likely`, the explainer's reading: on all but
  water, 0x17, 0x20, mud, marsh grass and snow (0xA1 to 0xA8).
- Not run: the hop between water and bank, jumps on the spot that a script makes, and other people's jumps. The engine
  raises dust for anyone's jump down a ledge alone.

The engine: `Traces` (`src/apps/play_traces.h`) and `PlayDrawing::drawTraces`, as for prints.

## Rings and splashes

`confirmed` by `tools/harness/character_prints.py` (`water`: the calls that start them, and pictures) where nothing else
is said. The models, keys and textures are the explainer's reading (`likely`); drawn, they look as the game's do.

| On | Tiles | Models of `fldeff.narc` | How long |
|---|---|---|---|
| puddles | 0x16, 0x1D | a ring, 15 with the pattern 160 | 24 frames: pictures from 0, 2, 12 and 18 |
| mud | 0xA4; `likely` 0xA5 | a ring, 16 with the pattern 161 | the same |
| shallow water | 0x17 | a splash, 86 with the keys 170 and the textures 5 | goes round, three pictures of 8 frames |

- **Rings**: one on the tile a step leaves, shown from the step's frame 2, and one on the tile it reaches, from its end. By
  bicycle too, on 0x1D.
- **The splash** goes with the person, one for as long as they are in shallow water: from frame 2 of the step onto it to
  frame 2 of the step off it.
- Not run: jumps, and other people's rings. Other people in shallow water have a splash (calls as zone 373 loads).

The engine: `Traces` again. The places are fitted to the game's pictures (zones 371, 313 and 373, to the pixel). A
puddle's ring is drawn before the water, as a reflection is; the water over it makes it faint in zone 261, as in the
game. The splash's list of keys ends with a key for a fourth picture of three: such a last key only ends the round.
Over the edge of a zone the player's traces stay, as their prints do.

## Dark rooms

What the game does is in [map-blocks.md](../re/map-blocks.md) (Kind 2). `zoneFog` gives the scene of zones 89, 90, 93 and
95 its fog, by the badges that play tells the drawing (`PlayDrawing::showBadges`). `Material::fogged` is each model
material's bit 15; people have it, the player in these rooms and the marks over heads do not. `drawBeams` draws each
beam last, before the reflections on water, the triangles nearest first: the beam is see-through, so a farther side then
adds nothing where a nearer one is drawn.

## Translucent parts last

The DS draws translucent polygons after the opaque ones (GBATEK; a `guess` as written there). A model's translucent
parts are those whose material alpha is below 31 (buildings' shadows, `h_kage`, alpha 9; the Pokémon Center door,
27) and those whose texture has texels neither clear nor opaque (A3I5 and A5I3: Jubilife's lamps and fountain,
Twinleaf's lake edge, Route 201's ledge fringe). `ZoneBuilder` puts them after the rest of each scene. Drawn in
texture order instead, a translucent part in front of an opaque one hid it with its depth: the swirl of command 800
lost its wall behind the dark ring (field-menus.md, The swirl).

`likely`, from the harness on 2026-12-11: with `compare_zone.py` on Route 201 (grass-jit), Twinleaf (twinleaf-edge,
zone 411) and Sandgem (sandgem-out, zone 418), the engine's pictures from the game's camera are the same before and
after, pixel for pixel. In `pt_zone`'s own view, 299 pixels change in Jubilife (the tower's lamps) and 301 on
Route 201 (the ledge fringe, now lighter over the grass, as the game's picture has it). Jubilife was not compared with
the game. The swirl, where the order showed, matches the game with it.

## The viewer

`pt_zone --zone N` shows a zone through the field camera; `--game-camera` takes a block as the harness reads it. The arrows walk the point looked at at running speed (a tile in 8 DS frames), `[` and
`]` turn the camera, `=` and `-` move it nearer and farther, O shows the whole zone from above, and N and P go to the
next and previous zone. `--picture OUT.ppm` draws one picture without a window.

## R1's benchmark

`tools/bench.py --zone N` measures steps a second with every step drawn (docs/design/pc.md R1). Each step runs the
stand-in simulation and draws zone N through the field camera, which walks a loop around the zone's middle at running
speed. Until `pt_play`, `tools/check.py` ran it on zone 3 with `--require 10` when `PT_ROM` was set, and
failed below 10x until `pt_play` took its place ([play.md](play.md#r1)); it stays for drawing a whole zone.

Measured 2026-12-06 on the machine `docs/harness.md` names (Intel Iris Pro Graphics 580), 10 steps a picture, with the
game's camera and texels of alpha 0 skipped:

| Zone | Triangles | Scale | Vulkan | OpenGL |
|---|---|---|---|---|
| 3 | 10,625 | 1 | 4,977 steps/s (83.2x) | 2,438 steps/s (40.7x) |
| 3 | 10,625 | 4 | 1,844 steps/s (30.8x) | 1,095 steps/s (18.3x) |
| 0, the largest | 103,596 | 1 | 841 steps/s (14.1x) | 524 steps/s (8.8x) |

Zone 0 under OpenGL is below 10x: it is the whole of a zone of over 100,000 triangles drawn every step, ten times what
any view of the game holds, and skipping transparent texels costs the driver its early depth test (before, 10.9x). The
gate's zone 3 is far above. `pt_play` draws only the cells near the player, as the game does ([play.md](play.md)).

The whole zone is drawn each step, with no culling, so these are worst cases: the DS itself draws only what is near
the player.
