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

## Not done

O92: the girl's figure is not compared with the game; the Pokémon is never shiny and other forms are refused as in
battle (O41); the break of 670 and the surfing player are not drawn. In play no script reaches 197 yet: the field's
check that starts a field move is O94.
