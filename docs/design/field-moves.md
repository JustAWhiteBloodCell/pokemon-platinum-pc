# Field moves' pictures

What the engine draws for a field move: command 197's cut-in, 670's break and the surfing player. The game's
behaviour is in [re/field-moves.md](../re/field-moves.md); the scripts and the field's state are rom-files'
([game-scripts.md](../re/game-scripts.md), [field-movement.md](../re/field-movement.md)).

## Cut-in

`src/apps/cut_in.*`. In play, while `ScriptState::cutIn` is set, the field has a picture over it of 256 x 192, clear
outside the cut-in's window: the band from the ROM, the streaks from overlay 6's table, the player's figure (the
girl's when the scripts' gender is 1) and the party member's battle front picture, female by its personality.
`cutInLook(elapsed)` runs the game's steps (re/field-moves.md, Cut-in) to the frame the scripts have reached, so the
picture follows the simulation at any speed.

Checked: `cut_in_test` steps the window and the Pokémon's x against 21 frames of the harness log;
`tools/harness/cutin_check.py ROM ENGINE_DIR` compares the pictures the test writes (`PT_CUTIN_PICTURES=DIR`) with
the game's top screen every second frame from 20 to 120: 0 pixels differ, for the boy and Turtwig.

## Break

`PlayDrawing::showBreak` (`src/apps/play.*`). In play, while `ScriptState::breakEffect` is set, the field draws 670's
model from `graphic/hiden_effect.narc` on the tile the player faces: Cut's (model 3 with animations 0-2) for kind 0,
Rock Smash's (model 8 with animations 4-7) for kinds 1 and 2. `assets::loadPosedModel` bakes every frame of the model
with its joint, material, texture SRT and texture pattern animations ([animations-3d.md](../re/animations-3d.md)),
billboard nodes turned to the field camera; a material whose alpha is 0 in a frame is left out. `breakFrame(elapsed)`
picks the frame the game shows: none before frame 5, then frame (elapsed - 3) / 2, none once the animation is over.
Its quads are brought 16 units toward the camera, as a character's billboard is (play.md), or the player hides them.

Checked: `tools/harness/break_check.py ROM ENGINE_DIR` with the pictures `pt_play --zone 411 --at 108,888 --picture
eK.ppm --break K,0,100` writes, for kinds 0 and 1: at every frame from 5 to 90 (Cut's to 47), 90% or more of the
pixels the break changes in each picture lie within 2 pixels of those it changes in the other. `field_effect_test` checks the frame timing and that both kinds'
models and animations load from the ROM with no texture missing.

## Surf

`PlayDrawing::drawSurf` (`src/apps/play.*`). While `FieldState::ride` is Surf, the field draws the ride, member 81 of
`data/mmodel/fldeff.narc` ([field-moves.md](../re/field-moves.md), Surfing): on the faced water from the start of a hop
onto it, under the player while surfing, and where it was through the hop back to the bank. The player is drawn seated while surfing and not
hopping: the boy in look 178, the girl in 179 (`kSurfLooks`, `surfLookOf`). `surfRise(frames)` gives the rise, 8 to 11 units and back over 48 steps, from
`FieldState::frames`, so its phase is not the game's; the ride's centre is drawn at the rise and 4 units south, turned
to the player's facing (its rest faces up), and the seated look 8 units lower. While hopping, `hopHeight(frame)` lifts
the player in its walking look, and `sim::position` moves it along the hop's way as a walk's, steadily, as the
harness's +0x78 grows.

Checked: `tools/harness/surf_draw.py ROM` confirms the hop's heights, the seated look and the rise that the code uses;
`field_effect_test` checks `surfRise`, `hopHeight` and each look's seat and that the ride's model loads from the ROM. The ride's place
was fitted by eye on one picture of the game, facing down, with `pt_play --zone 411 --at 108,891 --facing down
--picture OUT.ppm --surf 32`; `--surf N` draws the player surfing, N steps in.

## Rock Climb and Waterfall

The rules and frames are in [100-199.md](../re/script-commands/100-199.md), Commands 191 and 193.

| What | Where |
|---|---|
| The climb's part and its frame | `sim::climbMove` of `FieldState::climb` |
| The waterfall's ride | `FieldState::fallRide` |
| Where the player is | `sim::position`, with the ground's height from `FieldWorld::followGround` on a climb |
| 191's ride, model 82 | `PlayDrawing::drawClimb`; on the wall's first tile (`Climb::foot`), under the player, or on its last |
| 193's ride | `PlayDrawing::drawSurf`, as on water |

Not drawn: the climb's dust and the waterfall's splashes (O94).

## Reflection

`PlayDrawing::drawReflection` (`src/apps/play.*`), from [field-moves.md](../re/field-moves.md), Reflections. Each
person and the player drawn as a billboard gets a reflection when the behaviour of their tile, else of the tile south,
is reflective (`kReflectiveTiles`, `reflectionOn`): their frame hung upside down from a point 7 units north of the
feet and, by kind, 12 or 16 units below them (`kReflectionLooks`), with colours at 25/31. Its width is
`reflectionWidth(kind, frames)`, from `FieldState::frames`, so its phase is not the game's. Its batches go first in the
scene: the DS draws opaque polygons before translucent ones, so the water mixes over it where our renderer would
otherwise hide it behind the water's depth.

Checked: `tools/harness/reflect.py ROM` confirms the place, the drop and the width's swing; `field_effect_test` checks
`reflectionOn` and `reflectionWidth`. With `pt_play --zone 411 --at 108,890 --facing down --picture OUT.ppm` the
reflection lies where the game's does, x 124-136 and y 111-120 against 111-122, by eye.

## Not done

O92: the girl's figure is not compared with the game; the Pokémon is never shiny, as in
battle (O41); the break's colors are not lit or tinted as the DS does (O21), a frame's alpha 0 hides a quad where the
DS draws its edges, and which of the player and a falling leaf is nearer is not the game's. O94: the ride's place facing up, left or right is
not compared with the game. The reflection is drawn wherever its tile is reflective, without the game's step-start and
step-end checks or its table of looks; its shade is not lit as the DS does, and kinds 0 and 2 and a surfer's
reflection are not compared with the game. In play, talking to a Cut tree or a Rock Smash rock with a party member
that knows the move runs its script through 197's cut-in, and the tree or rock goes ([talking.md](../re/talking.md),
The person talked to). With them the README's Field moves row counts all 12 of the field moves as working in play.
