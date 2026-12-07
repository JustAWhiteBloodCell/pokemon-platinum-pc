# Field menus

The menus the field shows over the overworld, drawn by `src/apps/field_menu.*` from the player's ROM. They are
pictures only: what a menu does is the scripts' (`script::ScriptState`) or, for the field menu, play's. `pt_menu`
writes each picture for comparing with the game's; `tools/harness/menu_*.py` compares them.

Positions are on the DS's upper screen, in 8-pixel tiles of BG layer 3. Where a claim says `likely`, it is the explainer
session's reading of the game's code, not run here.

## The menus' window

The window the menus share (`apps::MenuArt`, `apps::menuWindow`): `graphic/pl_winframe.narc` member 0's tiles 0-8 drawn
one tile outside the window, 0, 1 and 2 along the top, 3 and 5 down the sides, 6, 7 and 8 along the bottom, in member
24's colours, the frame's colour 0 clear; inside, the window is filled with its colour 15. The window's colours are
`graphic/pl_font.narc` member 6's: BG palette 13 in the game equals it (read in VRAM at command 62), not member 7,
which the message box uses. `confirmed` with the YES/NO menu below.

## YES/NO menu

Command 62 ([game-scripts.md](../re/game-scripts.md), Command 62) shows it (`apps::yesNoPicture`): the window 6 x 4
tiles at tile (25, 13), so its picture 64 x 48 at (192, 96); bank 361 of `msgdata/pl_msg.narc`, entry 41 (YES) at the
window's pixel (8, 0) and entry 42 (NO) at (8, 16), in font 0; the cursor is a letter of the font, character code
0x11F (the right-pointing arrow), at (0, 0) or (0, 16). The question's message box stays drawn below it.

`confirmed` by `menu_yesno.py`: with 62 written into the friend's mother's script, every pixel of the engine's
picture, the cursor on YES and then, after Down, on NO, equals the game's (2,636 pixels each, 0 differ). Its sound
(1500 on a move or an answer, `likely`) is not played: play plays no sound yet (O50).

## Signboard

Commands 54-57 ([game-scripts.md](../re/game-scripts.md), Signboards) build, open, close and remove a board in the
message box's place, the screen's tile rows 18-23 (`apps::boardPicture`). Its art is `graphic/field_board.narc`'s:
member 0's frame tiles, member 1's colours, 16 a style (the style's row is BG palette 9). The tilemap the game writes,
read in VRAM with a board open:

- the top row: frame tiles 0 and 1, then 2 to column 28, then 3, 4 and 5; the bottom row the same with 12-17;
- rows 19-22: 6 and 7 on the left, 9, 10 and 11 on the right;
- styles 0 and 1: the picture's 6 x 4 tiles in columns 2-7, tile 8 in column 8, and the text window, 20 x 4 tiles, in
  columns 9-28; the picture is member picture + 33 (style 0) or picture + 2 (style 1);
- style 2 and up: no picture, the text window 27 x 4 tiles from column 2;
- the window filled with the style's colour 15, the letters in its colours 1 (ink) and 2 (shadow).

`confirmed` by `menu_board.py` for styles 0 and 2 with picture 0: every pixel of the frame, the picture and the
fill outside the text window equals the game's (5,848 and 4,056 pixels, 0 differ), and the letters on the game's board
are the style's colours 1 and 2. The letters' font (font 1 in the game, `likely`; the engine draws them with the message
box's font 0) and the text's place in the window are not compared. The board slides in and out over 3 frames each,
layer 3 scrolled by 16 pixels a frame (`likely`, not drawn).

## In play

`apps::FieldMenus` gives `pt_play` the menus to draw over the field (`PlayDrawing::at`'s overlays, in the DS screen's
pixels, drawn after the message box, their clear pixels showing the field):

- while `ScriptState::choice` is set, the YES/NO menu with its cursor at (192, 96); the scripts move the cursor and
  take the answer from A, B, up and down;
- while `ScriptState::board` is set and a message is shown, the board with the message's page in the message box's
  place, and no message box. The board's open and closed requests are not drawn apart: it shows from 54 to 56's
  removal whenever a message is up, with no slide.

Each picture is made again only when what it shows changes. `field_menu_test` draws both over Route 201 on a software
device with PlayDrawing and finds every opaque pixel of each picture in its place (0 differ). Not seen in a window.

## Not done

No sound for the YES/NO menu: play plays none (O50). The field menu on X and the party screen (O49) are not started.
