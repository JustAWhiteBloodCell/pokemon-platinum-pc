# Starter screen

The screen that command 180 opens on Route 201 (script-commands/100-199.md, Commands 180 and 181): a briefcase opens, three
balls lie in it, the player picks one and takes it with YES. The engine draws it from the player's ROM:
`src/apps/starter_screen.*`. `pt_play` runs it while the scripts wait at 180, and hands the pick back with
`Game::chooseStarter` (In play).

The game's screen is overlay 78. Where its routines and files are came from the explainer (`likely`). Each claim below
says how the harness checked it.

## Files

All are members of `graphic/ev_pokeselect.narc`.

| What | Members |
|---|---|
| The case, shut, and its opening (a joint animation, 41 frames) | model 1, animation 0 |
| The case, open | model 8 |
| The three balls, and the animation of the ball under the cursor (73 frames) | models 3, 5, 7; animations 2, 4, 6 |
| The surface under the case | model 9 |
| The hand over the cursor's ball (a sprite) | tiles 10, colours 11, cells 12 |

`confirmed` for every row: the engine draws these members, and its pictures match the game's (Checked). Members 13 to
17 are not used: an animation of the hand's cells, the frame of the Pokémon's picture, and palettes (O83).

## Layout

- The surface is at (0, -28, 40), scaled 3.5 by 1 by 3.5, and turned half a turn about y. The case is at the origin.
- The balls are at (-44, -4, 32), (0, -4, 62) and (38, -4, 26). The ball under the cursor plays its animation, round
  and round. The others show the animation's first frame.
- The camera looks at the origin from 300 units, 30 degrees down (pitch 0xEAAB of 65536). Half its field of view is
  0xFA4. After the case opens, the camera moves to 200 units and 50 degrees down (0xDC72), looking at (0, 0, 36),
  over 7 ticks. The steps between are a `guess`: the engine moves in even steps. The near and far planes are not
  known: the engine uses 16 and 1024 (`guess`).
- The screen is cleared to colour 0x08C3.
- The hand is centred at (78, 55), (130, 82) or (172, 50), by the cursor. It moves up and down by 8 times the sine of
  an angle, rounded down, and the angle grows 0x800 each tick (a cycle in 32 ticks). `confirmed` by 48 frames of the
  game: the top of the hand fits this, pixel for pixel. The angle does not start again when the cursor moves.
  Where the angle starts is a `guess`: 0 when the choice opens.
- The message window is 23 tiles wide from tile (4, 19), in the field's frame (two frame tiles on its left, three on its
  right). The YES/NO window is 5 tiles wide at tile (23, 12). Text after the colour command (0xFF00) is drawn in the
  window's colours 2p+1 and 2p+2. `confirmed` by the pictures.

## Timeline

DS frames from the frame that runs 180. The screen's routine runs on odd frames from frame 23: one tick every two
frames. `confirmed` by `tools/harness/starter_timeline.py`, which logs the routine's states. Its log matches the
engine's timeline (`stepStarter`) frame for frame where the engine has a stage.

| Frames | What |
|---|---|
| 0 to 22 | black |
| 27 to 37 | the fade in, six steps. That it starts at 27 is `confirmed`. The step levels are a `guess`, as play's fades |
| 41 to 115 | the case, shut |
| 117 to 197 | the case opens, a frame of its animation each tick; sound 1738 at 117 (the sound is `likely`, its frame a `guess`) |
| 199 to 227 | the camera moves in (201 to 213), then holds |
| 229 | message 0 of bank 360. At its end it waits for A |
| after A | message 7, then the choice |
| the choice | Left and Right move the cursor. They stop at the ends and play sound 1500. A plays 1500 and picks |
| the zoom | 10 ticks from the tick after A. The cry of the ball's species is 6 ticks on. The question (message 1, 2 or 3) is 7 ticks on. The YES/NO is 10 ticks on |
| YES/NO | Up and Down move its cursor. A on YES fades out. A on NO, or B, goes back to the choice in 4 ticks, under message 7 |
| the close | 9 ticks from the tick after the A, the fade out in the third to the eighth; then the pick goes to the scripts |

Measured with A at 601 and on YES at 631: the cry at 615, the screen's last tick at 649. The script's own cry, after
181, is at 655. The engine shows each message whole, where the game types it (O34). After A on message 0, the game
types message 7 for 130 frames. The engine opens the choice 2 frames after A.

Presses between ticks are kept for the next tick. The screen reads no other key. The game reads the touch screen, which
the engine does not (O83).

## In play

`pt_play` makes a `StarterScreen` when the scripts' `starterScreen` is set by 180. While it is open, it has the frame,
as a battle does. The field and its scripts wait, the presses go to the screen, and its sounds and its cry go to the audio. When
the screen is done, `Game::chooseStarter` gives `script::chooseStarter` the cursor. That sets the species (387, 390 or
393) for 181 and closes the screen. The script goes on at its next step. A saved state that is loaded without the
screen open closes it.

The screen's state is not part of the game's state: a state saved while it is open loads with the screen at its
start (O83).

## Checked

`tools/harness/starter_pictures.py` takes the game's top screen at the choice on the first and the second ball, and at
the question for the second ball. With `PT_ROM` and `PT_STARTER_PICTURES`, `starter_screen_test` draws the engine's
for the same states. At 5 bits a colour:

- In the message box's tile rows 19 to 22, 34 pixels differ. Each is a clear pixel of the frame, where the 3D behind
  shows.
- In the YES/NO window, 0 pixels differ.
- The case, the balls, the surface and the hand are where the game draws them. Their colours differ: the game
  lights the models, and the engine does not (O21). Below the box's frame, in its last two rows, the game shows grass
  where the engine shows the case.

## Not done

O83: the Pokémon's picture in the zoom, typed text, the cry (play plays no cries yet, O55), the touch screen, the
fade's step levels, lighting (O21), and the screen's state in the game's saved state.
