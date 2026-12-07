# Title screen

The screen after the opening, drawn from the player's ROM: `src/apps/title_screen.*`, and `pt_title` to draw it
alone. The game draws the title on both screens. The logo is on the top screen, and a 3D model on the bottom
(O81). The engine draws the top screen.

## Layers

These were read from the game's display registers, palette RAM and VRAM on the title, and matched to the ROM's files
(`confirmed`, below). The files are in `demo/title/titledemo.narc`.

| Layer | What | Members |
|---|---|---|
| Backdrop | colour 0 of the palette | palette 7 |
| BG3, at the back | the cracked bands, top and bottom | tiles 23, screen 24, palette 7 |
| BG1 | a gradient blended over BG3: 10/16 of each colour channel, plus 10/16 of BG3's, capped at 31; where BG3 is clear, the gradient alone | tiles 23, screen 25, palette 7 |
| BG2 | the logo: 8-bit tiles, 256 colours | tiles 12, screen 22, palette 11 |
| BG0, in front | PRESS START | bank 609 entry 0, font 0 |

PRESS START is written in colour 0x0015 in a text window 224 pixels wide at x 16. The text is centred in that
window, with one pixel between letters and its top at y 152.

## Timing

PRESS START is hidden when the title appears. It first shows 66 frames later, then switches every 32 frames: 32
frames on, 32 off. `confirmed` by tracing the sub engine's DISPCNT every frame.

## Evidence

`tools/harness/title_picture.py` runs the comparison. It boots the game with the fixed clock and an empty battery,
then ends the opening with A at frame 1,995. It traces the switches above, then compares the top screen with
`pt_title`'s pictures at frame 138 (PRESS START shown) and frame 170 (hidden) after the title appears. In both,
0 of 49,152 pixels differ at 5 bits a colour.

## Not done

- The bottom screen: the 3D model with its animations, and the GAME FREAK line (O81).
- The title's music, and the sound when A or Start is pressed.
- What the title does with no input for a long time, the entry animation that follows, and the key combination that
  deletes the save (O81).
