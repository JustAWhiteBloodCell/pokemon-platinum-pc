# The Pokédex's screen

The Pokédex's list page: what the game draws on the upper screen, as the harness showed it, and what the engine does
of it: `src/apps/dex_screen.*`, tested by `tests/dex_screen_test.cpp`. What the list holds and in what order is
[pokedex.md](../re/pokedex.md), The list; this page is only its picture. The lower screen's buttons, the entry page,
the area page and the hookup to the field menu are not done.

## The list page

Every file is a member of `resource/eng/zukan/zukan.narc` unless the text names another archive.

**Background.** BG3 (priority 3): screen 38 at (0, 0), and screen 39 at tile (1, 4), with tiles 28 and the colours of
member 0. BG2 (priority 1), the same tiles: rows 29-31 of screen 40 at screen rows 0-2, and its rows 0-5 at rows 18-23.
BG1 (priority 0) holds the bottom text in `pl_font.narc` member 0, colour 2 with shadow 1 of BG row 0: bank 697
messages 0 and 1 at (8, 152) and (128, 152), and the seen and caught counts in three digits at (48, 170) and (180, 170).
BG0 is the 3D layer that draws the Pokémon's picture.

**Rows.** The cursor's row is always in the middle; four rows show above it and four below, while the list has them.
The sprites (priority 2) are tiles 81, cells 79 and the colours of member 3, which the game loads from hardware row 1
on, and it adds 1 to a cell's own row. Row k from the middle (k = -4 to 4) has its centre at entry k + 5 of
X {189, 185, 181, 177, 175, 170, 175, 177, 181, 185, 180} and Y {12, 22, 26, 42, 58, 82, 106, 122, 138, 142, 152}, and
the hardware palette 1 for the middle, else 7 + min(|k|, 3). At each centre: cell 0, the plate; a 120 x 16 text bitmap
from 64 left and 8 above it, with the row's number in three digits at x 22 and the name at x 49; and, for a caught
species, cell 1 at 54 left of the centre. Rows farther from the middle lie under nearer ones.

The number is the species' regional number (`poketool/pl_pokezukan.narc`), or in the national order the species. A row
for a number not seen shows the row's place (index + 1) and the name of species 0 (bank 412 message 0). The text is
`pl_font.narc` member 2, whose glyph values 1, 2 and 3 take the row's colours 3, 2 and 1; 0 is clear.

**Other sprites.** The knob, cell 2, at (248, 58 + cursor x 54 / row count), hardware palette 1. When the middle row is a
number not seen, the picture box shows cell 0 of cells 109 with tiles 111 at (56, 80), the cell's own row (10, so
hardware 11).

Evidence, `confirmed` by `tools/harness/dexscreen_picture.py` from `grass-jit.dst` with the Pokédex given: the engine's
picture (`dex_screen_view`) equals the game's upper screen at every pixel, at 5 bits a colour, for the state's own two
species (cursor 0), and with 9 and 12 more species marked seen and some caught at cursors 7 and 25. The layers,
sprites and palettes were found by dumping VRAM, OAM and palette RAM in the same runs, and the font by matching the
text bitmap's tiles with each font's glyphs.

Not run: the national order's picture, a list longer than 54 rows (the knob's division), the game's repeat while Up or
Down is held, and what the list does at its ends. The harness's screenshots do not show the 3D layer, so the Pokémon's
picture in the box is not compared and the engine draws none (open item O99).

## Keys

Up and Down move the cursor one row, and Cancel closes the page. The engine stops at the list's ends; the game's
behaviour there is not run.
