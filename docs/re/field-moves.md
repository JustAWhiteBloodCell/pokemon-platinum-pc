# Field moves' pictures

What the game draws for a field move: command 197's cut-in, 670's break, the surfing player and reflections.
ROM `CPUE` rev 0; every run starts from the house state of `script_commands.py` (`field-house-jit.dst`) in interpreter
mode.

The commands: [script-commands/100-199.md](script-commands/100-199.md) (Commands 154, 214 and 197) and
[script-commands/600-699.md](script-commands/600-699.md) (Command 670). Surfing's movement:
[field-movement.md](field-movement.md). The engine's drawing: [design/field-moves.md](../design/field-moves.md).

Where the code is came from the explainer session (rule 2): `likely` until a harness run below checks it.

## Cut-in

Run: `tools/harness/cutin_check.py` runs `197 0` with Turtwig and Piplup given and checks the rows marked
`confirmed`. Frame 1 is the frame after 197's. The cry comes at frame 73 and the script goes on at frame 122
([100-199.md](script-commands/100-199.md), Command 197).

### Archive

`data/field_cutin.narc` (id 97).

| Member | Holds | Confidence |
|---|---|---|
| 0 | the band's tiles | `confirmed` by the pictures |
| 1 | the band's screen | `confirmed` by the pictures |
| 2 | the band's colours | `confirmed` by the pictures |
| 3 | colours of the boy's figure and of the streaks | `confirmed` by the pictures |
| 10-12 | the streaks (tiles, cells, animations), in member 3's colours | `confirmed` by the pictures |
| 13-15 | the boy's figure (tiles, cells, animations), in member 3's colours | `confirmed` by the pictures |
| 16-18 | the girl's figure (tiles, cells, animations), in member 4's colours | `likely`, the explainer's reading; not compared |

### Work and timing

| What | Value | Confidence |
|---|---|---|
| Step routine | 0x02244004, its work in r1 | `confirmed` |
| Work's state | work + 0 | `confirmed` |
| Window | work + 0x44 x1, + 0x48 x2, + 0x4C y1, + 0x50 y2; fx32 | `confirmed` |
| Pokémon's sprite | work + 0x1E8; its position is the sprite's first three words | `confirmed` |
| Pace | the steps run on odd frames from frame 5, one every second frame | `confirmed` |
| Pokémon's picture | its battle front picture, 80 x 80, centred at (x, 96) | `confirmed` by the pictures, Turtwig |
| Screen delay | the picture after frame N + 1 shows the state of frame N | `confirmed` by the pictures |

### Steps

`confirmed`: each state's first frame, and the window and the Pokémon's x at 21 frames.

1. Frames 1-4: the pictures load; the window is empty.
2. Frame 5: the window is x 254-255, y 95-97. Each step after, x1 goes 64 left, until x1 is 0 at frame 13.
3. The band opens: each step y1 goes up by s and y2 down by s, until y1 is 56 and y2 136 at frame 25. s starts at 2:

   s(next) = min(s + 2, 32)

4. Fifteen steps of waiting.
5. Frame 55: the Pokémon is at x 296 and goes 64 left each step; when it is at 160 or less it is put at 192
   (frame 61).
6. Each step the speed halves and the Pokémon moves by it: x 160, 144, 136, 132, 130. When the halved speed would be
   -1, the Pokémon is at x 128 (frame 73).
7. Eight steps of waiting.
8. Frame 89: the Pokémon leaves left. Its speed starts at -1 and doubles each step, up to -64, until x is -40 or less
   (frame 103).
9. The band closes: each step y1 goes down by s and y2 up by s, to 88 and 104 at frame 113. s starts at 1:

   s(next) = s + 4

10. Frames 113-117: the sprites go, then the window. The state is 13 at frame 117.

### What the window shows

Over a black backdrop, drawn in this order. `confirmed`: the engine's pictures, drawn this way, are the game's at
every second frame from 20 to 120, 0 pixels differing at 5 bits, for the boy and Turtwig.

1. Layer 3: the band, its screen at scroll 0, in the colours of member 2.
2. The streaks of sequence 0.
3. The figure at (128, 96), sequence 6 of its animations: cells 6, 7, 8, 9, two animation frames each, then still.
   Before frame 25 it shows cell 6; from frame 25, when the band is open, the animation runs a frame each step.
4. The Pokémon.
5. The streaks of sequence 1.

### Streaks

A table of 13 entries of 20 bytes in overlay 6 at 0x0224936C: x, y and speed (fx32), a priority and a sequence of
member 12 (the explainer's reading; the table's values give the pictures above).

`confirmed` by the pictures and by the sprite memory at 0x07000000:

| Fact | Value |
|---|---|
| Streaks an entry makes | two, at x and x + 256 |
| Movement | from frame 7, right by the entry's speed each step |
| Speed | 16 for sequence 0, 24 for sequence 1 |
| x | wraps at 512 |
| Past the right edge | a streak is not seen at the left |

### What shows inside the band

`confirmed` by the pictures:

| Sprite | Shows while, in y1..y2 of the window a step before |
|---|---|
| A streak | its y - 2 and y + 2 lie within |
| The figure | rows 88 and 104 lie within |

- From the step that starts closing the band, these rows stay as they were.
- The window and all sprites are gone from the screen at frame 113, when the band has closed to rows 88-104.

## Break

Command 670's break. Run: `tools/harness/break_check.py`, from the test-bed script: the player warped by 190 to
Twinleaf facing down, then `670 K 0x8005` for K 0 and 1, the top screen kept after every frame. `confirmed`: the
engine's pictures drawn from the claims below lie within 2 pixels of the game's in 90% of the pixels the break
changes, at every frame (Cut's to frame 47). The explainer named the archive and members.

### Models and timing

Archive: `graphic/hiden_effect.narc`.

| K | Move | Model member | Animation members |
|---|---|---|---|
| 0 | Cut | 3 | 0-2: joint, material and texture SRT (a slash, a flash and six spinning leaves) |
| 1 | Rock Smash | 8 | 4-7: joint, material, texture pattern and texture SRT (fragments and smoke) |
| 2 | — | K 1's (the explainer's reading, `likely`) | K 1's |

| Fact | Value |
|---|---|
| Place | the centre of the tile the player faces, at the player's height |
| Quads | billboards facing the camera (render command 0x07, [models.md](models.md)) |
| Animation length | 45 frames |
| Picture changes | on odd frames from frame 5 after 670 |
| End | at frame 91 the break is gone: in animation frame 44 every material's alpha is 0 |
| V | set at frame 92 ([600-699.md](script-commands/600-699.md), Command 670) |
| Sound | 1611 for Cut, 1610 for the others (the explainer's reading, `likely`, not run) |

At frame k (k from 5) the break shows animation frame:

    animation frame = (k - 3) / 2

So animation frame 1 shows first, and frame 43 at frame 89.

### Depth: what hides the late leaves

In the game, Cut's leaves falling past the player from about frame 49 are hidden behind the player.

| Finding | Evidence |
|---|---|
| The model stands on the faced tile, (108, 889) here, south of the player and so nearer the camera. Its placing routine is called once, with x, y and z (20.12) of 1736, 16 and 14232 units | a harness exec hook, `confirmed` |
| The field adds about 4 units of depth before it draws its people and effects, and takes it away again before the frame ends: people are drawn a little nearer the camera than they stand | the explainer's reading, `likely` |
| The break is drawn after that, without the bias: in each drawn frame, the bias's start (0x021D16A0), its end (0x021D16B8), the people's list (0x02020C08) and the model's draw (0x02017294) run in that order | exec hooks at those four addresses, `confirmed` for the order |
| The field sorts translucent polygons last, by y, and they write no depth. The leaves' material is opaque at full alpha and fades out later; the slash and flash are always translucent. Moving the model 16 units along z moves it on screen too, so that run does not tell depth from order | the explainer's reading, `likely` |
| No one shift of the break toward the camera fits both: `break_check.py`'s comparison passes Cut's frames 5-47 only from 4 units up, and frames 69-89 only at 0 | the engine drew the break brought 0, 2, 4, 6, 8 or 16 units toward the camera (people are brought 16, and 6 south) |
| What differs is not yet known: the engine's billboards keep each node's place as the DS's do | |
| The player is not what hides the late leaves | `confirmed`, see below |
| Drawing the engine's break 6 units further south, as the game draws it relative to its placing, is not the difference either | it fails `break_check.py` for both Cut and Rock Smash |

The player run: the same script, with an exec hook on the field's object draw (0x020212A8) and the player record
written every frame.

- The record's three offsets (+0x7C, +0x88, +0x94) are 0; its place is z 14216 and it is drawn at 14222.
- A second object, drawn from 670's start to at least frame 259, stands at 14238: the faced tile's centre plus the
  same 6. By its place it is the break's model.
- Moving the player 6 or 12 units along z each way through +0x7C moves its picture by 194-339 pixels, but leaves the
  pixels the leaves change at frames 5-89 the same in every case.

## Surfing

Run: `tools/harness/surf_draw.py`, from the test-bed script: Surf's cut-in, the player warped onto Twinleaf's pond bank
facing down, then `192 0`; the player's record read every frame from 192's, frame 0.

### The player's record

`confirmed` by `surf_draw.py`:

| Field | Behaviour |
|---|---|
| Hop start | frame 127 |
| Place along z (+0x78, 20.12) | grows by 2 units every second frame from frame 127: 16 units by frame 141 |
| Height (+0x80) | 8, 11, 12, 11, 9 and 6 units, two frames each from frame 127, then 0 |
| Look (+0x10), boy | becomes 178, the boy's seated look, at frame 143 |
| Look (+0x10), girl | the player warps in her walking look, 97, and the look becomes 179, the girl's seated look, at frame 143 |
| Girl's hop and rise | the same as the boy's |
| Rise (+0x8C) | from frame 144, from 8 units up to 11 and back down, a quarter unit every second frame: a cycle of 48 frames, without end |

- The girl's run: the profile's gender byte set to 1 as the test-bed script starts (`surf_draw.py ROM girl`).
- In the look table ([design/play.md](../design/play.md), The look table), 97 and 263 both name member 91
  (`pl_girl01c`), and 179 names member 160.

### The ride

By the game's pictures (`likely`; frames 118-175 of the same run, looked at):

| Fact | Value |
|---|---|
| When it shows | on the faced water from the hop's start; the player hops onto it |
| Model | member 81 of `data/mmodel/fldeff.narc` (named `sea_ride`); drawn by the engine it matches the game's dark shape by eye |
| Reflection | the game also draws a reflection of the player and the ride on the water |

Where it sits, fitted by eye to the game's frame 175, facing down (`guess` for the other facings):

| What | Place |
|---|---|
| The ride's centre | at the rise (+0x8C) above the water, 4 units south of the player |
| The ride's turn | half round from its rest |
| The seated look | 8 units lower than the rise |

By the explainer's reading (`likely`, not run):

| Fact | Value |
|---|---|
| Girl's seated look | 179 |
| The ride | a field-effect model (resource 0x21), placed from the player's position with an offset |
| Bob | the player and the ride bob together, between 1 and 4 units |

## Reflections

A person standing on, or just north of, a still or watery tile is drawn a second time below the surface: the same
picture hung upside down, darker, a little north of the feet.

Run: `tools/harness/reflect.py`, from the test-bed script: the player warped onto Twinleaf's pond bank, facing down,
with the pond's water, behaviour 0x10, on the tile south.

### What the run shows

`confirmed` by `reflect.py`, except where a row says otherwise:

| Fact | Value |
|---|---|
| Made by | ov5 0x021F1800, once, with the player's record and kind 1 |
| Person's flag word (+0) | gets bit 0x01000000, which says the person has a reflection |
| Effect record | 0x38 bytes, at 0x02335174 in this run |
| Record + 0x08 | the look |
| Record + 0x10 | the kind |
| Record + 0x20 | the person |
| Record + 0x24 | its drawable |
| x scale (+0x28, 20.12) | moves by 1/64 every second frame, up to 1.125, down to 0.875 and back: a cycle of 64 frames |
| x scale on the effect's first frame | 1.0 in one probe run (`likely`) |
| Drawable's x | the person's x |
| Drawable's height | the person's height less 16 units |
| Drawable's z | the person's z less 7 units |
| Drop table | at 0x0220032C, read when the effect is made: 12, 16 and 12 units for kinds 0, 1 and 2 |
| Drop written to 8.0 for kind 1 as the make routine starts | the drawable stands at the person's height less 8 |
| Bit 0x01000000 cleared | the reflection's 140 pixels go |
| Person's bit 0x200 set | the same pixels are hidden |
| Where the pixels lie | in the pond just below its north bank, x 124-136 and y 111-122, under the player's feet |

### By the explainer's reading

`likely`, not run:

| Fact | Value |
|---|---|
| Kind | from the behaviour of the person's own tile, else of the tile south of it |
| Behaviour 0x16 | kind 0 |
| Behaviour 0x10 | kind 1 |
| Behaviours 0x1D and 0x2C | kind 2 |
| Kind 2's x scale | does not move |
| The check | runs as a step starts |
| The bit | cleared as a step ends if the tile south is not reflective |
| A look change | ends the effect without clearing the bit |
| Looks with no reflection | 91-96, 118, 183, 202, 209 and 258-262, by a table of looks |
| Surfing looks 178 and 179 | may have one |
| The Pokémon a surfer rides | has none |
| The drawable | the person's own picture and animation frame on member 20 of `data/mmodel/fldeff.narc` (`mirror`) |
| The drawable's shape | the person's quad hanging down from the drawn point, its rows reversed, so the feet are at the top |
| The drawable's material | about 25/31 of the light the person's gets, and fog |
