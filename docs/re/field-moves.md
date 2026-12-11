# Field moves' pictures

What the game draws for a field move: command 197's cut-in, 670's break and the surfing player. The commands
themselves are in [game-scripts.md](game-scripts.md) (Commands 154, 214 and 197; Command 670) and surfing's movement
in [field-movement.md](field-movement.md). The engine's drawing is in [design/field-moves.md](../design/field-moves.md).

Where the code is came from the explainer session (rule 2), `likely` until a harness run below checks it.

## Cut-in

`tools/harness/cutin_check.py` runs `197 0` with Turtwig and Piplup given, from the house state, and checks the rows
marked `confirmed`. Frame 1 is the frame after 197's; the cry comes at frame 73 and the script goes on at 122
(game-scripts.md).

| What | Where and how |
|---|---|
| Archive | `data/field_cutin.narc` (id 97). Member 0 the band's tiles, 1 its screen, 2 its colours; 13-15 the boy's figure (tiles, cells, animations) in the colours of member 3, 16-18 the girl's; 10-12 the streaks, in member 3's colours (`confirmed` by the pictures but for the girl's) |
| Step routine | 0x02244004, its work in r1; the work's state at +0, the window at +0x44 (x1), +0x48 (x2), +0x4C (y1), +0x50 (y2), fx32; the Pokémon's sprite at +0x1E8, its position the sprite's first three words (`confirmed`) |
| Pace | The steps run on odd frames from frame 5, one every second frame (`confirmed`) |
| Pokémon | Its battle front picture, 80 x 80, centred at (x, 96) (`confirmed` by the pictures, Turtwig) |

The steps (`confirmed`: each state's first frame and the window and the Pokémon's x at 21 frames):

1. Frames 1-4: the pictures load; the window is empty.
2. Frame 5: the window is x 254-255, y 95-97. Each step after, x1 goes 64 left, until it is 0 at frame 13.
3. The band opens: each step y1 goes up and y2 down by s, s starting at 2 and growing by 2 (at most 32), until
   y1 is 56 and y2 136 at frame 25.
4. Fifteen steps of waiting.
5. Frame 55: the Pokémon, at x 296, goes 64 left each step; when it is at 160 or less it is put at 192 (frame 61).
6. Each step the speed halves and the Pokémon moves by it (160, 144, 136, 132, 130); when the halved speed would be
   -1 the Pokémon is at 128 (frame 73).
7. Eight steps of waiting.
8. Frame 89: the Pokémon leaves left, its speed -1 doubling each step up to -64, until x is -40 or less (frame 103).
9. The band closes: y1 down and y2 up by s, s starting at 1 and growing by 4, to 88 and 104 at frame 113.
10. Frames 113-117: the sprites go, then the window; the state is 13 at 117.

The screen shows a step a frame after it runs: the picture after frame N + 1 shows the state of frame N
(`confirmed` by the pictures).

What the window shows, over a black backdrop: layer 3 (the band, its screen at scroll 0 in the colours of member 2),
then the sprites, in this order (`confirmed`: the engine's pictures, drawn this way, are the game's at every second
frame from 20 to 120, 0 pixels differing at 5 bits, for the boy and Turtwig):

- the streaks of sequence 0;
- the figure at (128, 96), sequence 6 of its animations (cells 6, 7, 8, 9, two animation frames each, then still).
  The animation runs a frame each step from frame 25, when the band is open; before that it shows cell 6;
- the Pokémon;
- the streaks of sequence 1.

The streaks are a table of 13 entries of 20 bytes in overlay 6 at 0x0224936C: x, y and speed (fx32), a priority and
a sequence of member 12 (the explainer's reading; the table's values give the pictures above). Each entry makes two
streaks, at x and x + 256. From frame 7 each step moves them right by their speed (16 for sequence 0, 24 for
sequence 1), x wrapping at 512; a streak past the right edge is not seen at the left (`confirmed` by the pictures
and by the sprite memory at 0x07000000).

A streak shows while its y - 2 and y + 2 lie within y1..y2 of the window a step before; the figure, while 88 and 104
do. From the step that starts closing the band, these rows stay as they were (`confirmed` by the pictures). The
window and all sprites are gone from the screen at frame 113, when the band has closed to rows 88-104.

The girl's figure is members 16-18 in the colours of member 4 (the explainer's reading, `likely`; not compared).

## Break (670)

`confirmed` by `tools/harness/break_check.py`, from the test-bed script: the player warped by 190 to Twinleaf facing
down, then `670 K 0x8005` for K 0 and 1, the top screen kept after every frame; the engine's pictures drawn from the
claims below lie within 2 pixels of the game's in 90% of the pixels the break changes, at every frame (Cut's to 47).
The explainer named the archive and members.

- Cut (K 0) draws model member 3 of `graphic/hiden_effect.narc` with members 0-2 (joint, material and texture SRT
  animations: a slash, a flash and six spinning leaves); Rock Smash (K 1) model 8 with members 4-7 (joint, material,
  texture pattern and texture SRT: fragments and smoke). K 2 uses K 1's (the explainer's reading, `likely`).
- The model stands at the centre of the tile the player faces, at the player's height; its quads are billboards
  (render command 0x07, [models.md](models.md)) facing the camera.
- The animations are 45 frames. The picture changes on odd frames from 5 after 670: at frame k (from 5) it shows
  animation frame (k - 3) / 2, so frame 1 first and frame 43 at 89; at 91 the break is gone (in frame 44 every material's
  alpha is 0). V is set at 92 (script-commands/600-699.md, Command 670).
- In the game, Cut's leaves falling past the player from about frame 49 are hidden behind the player.
- The model stands on the faced tile, (108, 889) here, south of the player and so nearer the camera: its placing
  routine is called once, with x, y and z (20.12) of 1736, 16 and 14232 units (a harness exec hook, `confirmed`).
- People are drawn a little nearer the camera than they stand: the field adds about 4 units of depth before it draws
  its people and effects, and takes it away again before the frame ends (the explainer's reading, `likely`). The
  break is drawn after that, without it: in each drawn frame, exec hooks at the bias's start (0x021D16A0) and end
  (0x021D16B8), the people's list (0x02020C08) and the model's draw (0x02017294) run in that order (`confirmed` for
  the order).
- By the explainer's reading (`likely`): the field sorts translucent polygons last, by y, and they write no depth;
  the leaves' material is opaque at full alpha and fades out later, while the slash and flash are always
  translucent. Moving the model 16 units along z moves it on screen too, so that run does not tell depth from order.
- Drawn by the engine with the break brought 0, 2, 4, 6, 8 or 16 units toward the camera (people are brought 16, and
  6 south), `break_check.py`'s comparison passes Cut's frames 5-47 only from 4 up, and frames 69-89 only at 0: no one
  shift fits both. The engine's billboards keep each node's place as the DS's do, so what differs is not yet known.
- The player is not what hides the late leaves (`confirmed`, from the same script with an exec hook on the field's
  object draw, 0x020212A8, and the player record written every frame): the record's three offsets (+0x7C, +0x88,
  +0x94) are 0, its place is z 14216 and it is drawn at 14222. A second object drawn from 670's start to at least
  frame 259 stands at 14238, the faced tile's centre plus the same 6, so by its place it is the break's model.
  Moving the player 6 or 12 units along z each way through +0x7C moves its picture by 194-339 pixels, but leaves the
  pixels the leaves change at frames 5-89 the same in every case.
- Drawing the engine's break 6 units further south, as the game draws it relative to its placing, fails
  `break_check.py` for both Cut and Rock Smash, so that is not the difference either.

The sounds, 1611 for Cut and 1610 for the others, are the explainer's reading (`likely`, not run).

## Surfing

`confirmed` by `tools/harness/surf_draw.py` (from the test-bed script: Surf's cut-in, the player warped onto Twinleaf's
pond bank facing down, then `192 0`; the player's record read every frame from 192's, frame 0):

- the hop starts at frame 127. Along z the player's place (+0x78, 20.12) grows by 2 units every second frame from
  127, 16 units by 141. Its height (+0x80) is 8, 11, 12, 11, 9 and 6 units, two frames each from 127, then 0;
- the look (+0x10) becomes 178 at frame 143, the boy's seated look. With the profile's gender byte set to 1 as the
  test-bed script starts (`surf_draw.py ROM girl`), the player warps in her walking look, 97, and the look becomes 179
  at frame 143, the girl's seated look; her hop and rise are the same as the boy's. In the look table
  (design/play.md, The look table) 97 and 263 both name member 91 (`pl_girl01c`), and 179 member 160;
- from 144 the record's +0x8C goes from 8 units up to 11 and back down, a quarter unit every second frame, a cycle of
  48 frames, without end.

By the game's pictures (`likely`, frames 118-175 of the same run, looked at): the Pokémon the player rides shows on
the faced water from the hop's start, and the player hops onto it. Its model is member 81 of `data/mmodel/fldeff.narc`
(named `sea_ride`); drawn by the engine it matches the game's dark shape by eye. Where it sits was fitted by eye to the
game's frame 175, facing down: its centre at the rise (+0x8C) above the water and 4 units south of the player, turned
half round from its rest, and the seated look 8 units lower than the rise (`guess` for the other facings). The game
also draws a reflection of the player and the ride on the water.

By the explainer's reading (`likely`, not run): the girl's seated look is 179. The ride is a field-effect model
(resource 0x21) placed from the player's position with an offset, and both bob together, between 1 and 4 units.

## Reflections

A person standing on, or just north of, a still or watery tile is drawn a second time below the surface: the same
picture hung upside down, darker, a little north of the feet.

`confirmed` by `tools/harness/reflect.py` (from the test-bed script: the player warped onto Twinleaf's pond bank, facing
down, with the pond's water, behaviour 0x10, on the tile south):

- the effect is made once, by ov5 0x021F1800 with the player's record and kind 1, and the player's flag word (+0)
  gets bit 0x01000000, which says the person has a reflection;
- the effect's record (0x38 bytes, at 0x02335174 in this run) holds the look at +0x08, the kind at +0x10, the person
  at +0x20 and its drawable at +0x24;
- its x scale (+0x28, 20.12) moves by 1/64 every second frame, up to 1.125, down to 0.875 and
  back: a cycle of 64 frames. One probe run saw it 1.0 on the effect's first frame (`likely`);
- its drawable stands at the person's x, the person's height less 16 units, and the person's z less 7 units. The
  drop is read from a table at 0x0220032C, 12, 16 and 12 units for kinds 0, 1 and 2, when the effect is made: written
  to 8.0 for kind 1 as the make routine starts, the drawable stands at the person's height less 8;
- clearing bit 0x01000000 takes the reflection's 140 pixels away, and setting the person's bit 0x200 hides the same
  pixels. In the game's picture they lie in the pond just below its north bank, x 124-136 and y 111-122, under the
  player's feet.

By the explainer's reading (`likely`, not run):

- the kind comes from the behaviour of the person's own tile, else of the tile south of it: 0x16 gives 0, 0x10 gives
  1, and 0x1D and 0x2C give 2. Kind 2's x scale does not move;
- the check runs as a step starts; the bit is cleared as a step ends if the tile south is not reflective, and a look
  change ends the effect without clearing it;
- a table of looks says which may have a reflection: not 91-96, 118, 183, 202, 209 or 258-262; the surfing looks 178
  and 179 may. The Pokémon a surfer rides has none;
- the drawable is the person's own picture and animation frame on member 20 of `data/mmodel/fldeff.narc` (`mirror`):
  the person's quad hanging down from the drawn point, its rows reversed, so the feet are at the top. Its material
  gives about 25/31 of the light the person's gets, and fog.
