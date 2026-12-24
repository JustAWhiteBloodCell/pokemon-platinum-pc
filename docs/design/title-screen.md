# Title screen and main menu

The screen after the opening, and the menu after it, drawn from the player's ROM: `src/apps/title_screen.*`, and
`pt_title` to draw either alone. The game draws the title on both screens. The logo is on the top screen, and a 3D model on the bottom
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

## Main menu

After A on the title, with a battery save, the game shows the main menu on the top screen. It is one background
layer over a backdrop. Each row is a window whose frame runs from tile column 2 to 29. CONTINUE is 10 tile rows
inside its frame, and NEW GAME is 2. Each row starts 2 tile rows below the inside of the row above it. These were
read from the game's registers, palette RAM and VRAM, and the colours were traced every frame (`confirmed`, below).

| Part | Source |
|---|---|
| Backdrop | 0x7D8C |
| Frame, no cursor | `graphic/pl_winframe.narc` tiles 0 (nine: corners, edges), palette 24 with colour 1 set to 0x6B5A |
| Frame, cursor | tiles 1, palette 24 with colour 6 pulsing: green and blue 0x5380, red 1, 3, ... 31, 29, ... 1 over 60 frames |
| Inside | colour 15 of `graphic/pl_font.narc` palette 6 (white) on the cursor's row, 0x6B5A on the others |
| Lines | bank 550: the row's name (0, 1) at the inside's (0, 0) in colours 1 and 2; CONTINUE's labels (12, 13, 15) at x 32 on y 16, 32 and 48, and values (16, 17, 19) right-aligned to x 176, in colours 7 and 8 for the boy and 3 and 4 for the girl |

The pulse's phase runs from the menu's frame 0, which is 8 frames before the backdrop is first set (138 frames after
A on the title in the harness run). Moving the cursor does not change its phase. The screen shows the palette one
frame late, so the picture at the menu's frame N has the pulse of frame N - 1.

`tools/harness/title_menu.py` checks this from a battery save. It checks the pulse every frame from the backdrop on.
It compares the rows above y 128 with `pt_title --menu` at frame 60 with the cursor on CONTINUE, and at frame 100
after Down, with the cursor on NEW GAME. For a boy's save (0:00, 0 badges) and a girl's (0:14, 0 badges), 0 of
32,768 pixels differ in each picture.

Up and Down move the cursor and stop at the ends. A chooses, and B goes back to the title.

## The save's notice

When a load does not give the newest save, a message stands on the menu's backdrop between the title and the first main
menu, until A or B. It is shown once a start.

| `SaveFallback` | Words | Whose |
|---|---|---|
| `Older` | bank 406 entry 0 | the game's (`confirmed`, [saves.md](../re/saves.md#which-copy-loads)) |
| `Damaged` | the engine's two lines | ours ([pc.md](pc.md), R7) |

The game prints it in a message box at the player's text speed; the engine draws the lines at once in a menu window at
the screen's bottom, not compared with the game's picture. `pt_title --notice older|damaged` draws it, and `pt_play` also
writes a line to the terminal, which is all that `--continue` shows. With no loadable save, `pt_play` stops with the
reason and leaves the file alone; the game says the save is erased (entry 1).

## Sounds

`confirmed` by `tools/harness/audio_title.py`, which reads the sequence players each frame from the opening's end:

| When | What |
|---|---|
| The title | sequence 1173, on until a key |
| A at the title | the cry of 487, and a fade of the music with the count 60, which falls every second frame; the title ends the music and the cry 99 frames after A |
| No key at the title | the same fade begins 1,860 frames after the music, which ends 120 frames later; the opening's music, 1172, starts 37 frames after that. Not made: the title waits for ever (O81) |
| Up or Down in the menu, where the cursor moves | 1500; at either end the cursor stays and nothing sounds |
| A or B in the menu | 1500; the menu itself is silent, and after B the title's music starts anew |

`TitleFlow::cue` says what each frame starts, and `pt_play` hears it. The engine shows the menu at once, so the music
and the cry end over it, the music after the fade's whole 120 frames.

## Flow

`pt_play` opens on the title (`apps::TitleFlow`). Confirm (A) on the title opens the main menu, its cursor on the first
row; with no save file it starts NEW GAME at once and the menu is never drawn, as the explainer reports of the game
(`likely`, not run in the harness). B in the menu goes back to the title, whose PRESS START count starts again. A on
CONTINUE starts from the save; A on NEW GAME builds a new game's save ([new-game.md](../re/new-game.md)) with the
game clock's date and hour (`PlayOptions::date`, `hour`; minute and second 0) and, for every frame counter, the frames
the title and menu ran. The title's frames do not count as play time. The flow is tested by `title_screen_test`; the
window was run with OpenGL, but no key was pressed in it.

## Not done

- The bottom screen: the 3D model with its animations, and the GAME FREAK line (O81).
- What the title does with no input for a long time, the entry animation that follows, and the key combination that
  deletes the save (O81).
- The menu's other rows: the game shows NINTENDO WFC SETTINGS and Wii MESSAGE SETTINGS after NEW GAME, and other rows
  when their conditions hold; the POKéDEX line of CONTINUE; and the fade in and out (O81).
- In play: the fades between the title, the menu and the field; the wait of at least ten frames before
  the title moves on; Rowan's talk between NEW GAME and the naming screens (O82).
