# The bag's screen

The field menu's BAG entry opens the bag's screen: one pocket's list of items at a time, eight pockets, and a cursor
that the game keeps for each pocket. This page says what the game does, as the harness showed it, and what the engine
does of it: `src/apps/pocket_screen.*`, tested by `tests/pocket_screen_test.cpp`.

## The list

A pocket's list has a blank row, the pocket's items in slot order, CLOSE BAG, and a blank row: its length is the item
count + 3. The screen shows 9 rows. The cursor is on an item or CLOSE BAG, never on a blank row, so it starts on row 1.

Up and Down move the cursor one row. The cursor keeps 3 rows of the list below it and above it while the list goes on:
going down it moves to row 5 and then the list scrolls, until the list's last row is shown, and then the cursor moves
again; going up it moves to row 3, then the list scrolls back to its start, then the cursor moves to row 1. The cursor
does not go round from one end to the other. Confirm on an item chooses it; Confirm on CLOSE BAG, or Cancel, closes the
screen.

Evidence, `confirmed` by `tools/harness/pockets_list.py` from `grass-old.dst`: twelve items written into the first
pocket's slots (block 0 + 0x630, RAM 0x0227E7E0), the bag opened from the field menu. The list object (found by its
length, 15 at +0x10, and its rows shown, 9 at +0x12) holds the first index shown at +0x2C and the cursor's row at +0x2E.
From scroll 0 and row 1, Up changed nothing. Twelve Downs gave (scroll, row) (0, 2), (0, 3), (0, 4), (0, 5), (1, 5),
(2, 5), (3, 5), (4, 5), (5, 5), (6, 5), (6, 6), (6, 7), and a thirteenth changed nothing. Thirteen Ups gave (6, 6),
(6, 5), (6, 4), (6, 3), (5, 3), (4, 3), (3, 3), (2, 3), (1, 3), (0, 3), (0, 2), (0, 1), then nothing.

Not run: what Confirm on an item opens (its menu: not done), the list of a pocket whose kind draws numbers (TMs and
berries), and keys held down (the game repeats Up and Down while they are held; the engine moves once a press).

## Pockets

Left and Right change the pocket, round from the last to the first and back. L and R do nothing. Pockets are in the
save's order (saves.md, The bag): 0 Items, 1 Medicine, 2 Poké Balls, 3 TMs & HMs, 4 Berries, 5 Mail, 6 Battle Items,
7 Key Items.

Evidence, `confirmed` by the same run: the caller's block (found as the word that points to the first pocket's slots,
the second pocket's 12 bytes on, less 4) holds the pocket shown at +0x64. From 0, Left gave 7, Right 0, Right 1; L and
R left it at 1.

## The cursor kept

The game keeps each pocket's first index shown and cursor row, and the pocket shown last, in a 0x24-byte object while
it runs; the caller's block points to it at +0x6C. Each pocket's first index shown is its byte at its pocket number, its
row the byte 8 on, and the pocket shown a u16 at +0x10. The screen opens where it says; a row of 0 opens as row 1.

Evidence, `confirmed` by the same run: after the run above and B, the object read scroll 6 and row 7 for pocket 0, and
row 1 for the others. With scroll 2 and row 4 written into it, the bag opened again at scroll 2 and row 4. Not run:
whether it is in the save, and opening on a
pocket other than 0.

The engine fits a kept place to the list it opens on: no scroll past the list's end, the cursor on an item or CLOSE
BAG. What the game does with a kept place that no longer fits (items used up) is not run.

## Sounds

A cursor move plays 0x6CC, 0x6CD and 0x6CE in turn, a pocket change 0x6CA, and Cancel or Confirm 0x5DC. A move that
changes nothing plays nothing.

Evidence, `confirmed` by the same run, with a hook on 0x02005748 logging its r0: the moves above played 0x6CC, 0x6CD,
0x6CE and round again, each pocket change 0x6CA, B 0x5DC, and the Ups and Downs that changed nothing, L and R played
nothing. Opening the bag played 0x5DC, the field menu's choice. Whether the turn of the three sounds starts again at
each opening is not run.

## The picture

The upper screen, from `graphic/pl_bag_gra.narc` (`apps::pocketPicture`; `pt_menu --bag`):

- BG layer 3: member 13's screen; layer 1: member 14's. Both take member 11's tiles in member 12's colours, with
  member 22's 16 colours as row 13. Layer 2 holds the list and lies between them, so layer 1 covers the list's top
  and bottom rows in part.
- The list: a window of 17 x 18 tiles at tile (14, 0), rows 16 pixels apart from its top. An item's name (bank 392)
  starts at the window's x 0. Its count is bank 7's entry 38 at x 109 and then the digits, which end at x 134.
  CLOSE BAG is bank 7's entry 41. All of them are in colours 1 and 2 of row 3.
- BG layer 0: the pockets' icons, from member 21, a sheet 32 tiles wide. Pocket k's icon is 10 x 10 at x 32k, and
  its look as the pocket shown is 16 pixels on. They are drawn at (7 + 11k, 91) in row 13. The pocket's name
  (bank 395) is centred on x 50 at y 106, in colours 1 and 2 of row 3. The description (bank 391 by item, or bank
  7's entry 94 on CLOSE BAG) starts at (40, 144), with lines 16 apart, its letters 0x7FFF and their shadow 0x0000.
- The sprites, by their centres. The bag is at (48, 50): cells 1, tiles 2, colours 3 (a girl's are 5, 6 and 7), in
  cell 1, 3, 4, 7, 2, 6, 5 or 0 for pockets 0-7. The cursor's bar is at (177, 16 x row + 8): cells 27, tiles 28. The
  arrows are at (1, 96) (cell 1) and (99, 96) (cell 0): cells 9, tiles 10. The pocket's mark is at
  (13 + 11 x pocket, 97): cells 24, tiles 25. The bar, the arrows and the mark take member 20's colours. The item's
  icon is at (22, 172), from `itemtool/itemdata/item_icon.narc`: member 1's cells, with the tiles and colours named
  by the ARM9 table at 0x020F0CC4 (8 bytes an item: +2 tiles, +4 colours). CLOSE BAG's icon is members 709 and 710.

Evidence, `confirmed` by `tools/harness/pockets_picture.py` from `grass-old.dst`. The game's upper screen and the
engine's picture agree at 5 bits a colour in these runs:

- 12 items, on opening: 0 of 49,152 pixels differ.
- After 12 Downs, on CLOSE BAG at scroll 6 and row 7: 0 differ.
- After 8 Downs, and with no items: 0 differ, outside the arrows' two boxes. The arrows move (see below).

How the places were found:

- The layers' places and order: BG0-BG3 read from the game's registers (priorities 0, 1, 2, 3 by layer number), and
  BG0's screen and tiles read from VRAM. The icons in that window are member 21's pixels.
- The sprites' places and cells: the game's OAM, read with the bag open on each pocket. The cursor bar's tiles reach
  72 pixels left of its centre, so `apps::drawCellAt` draws up to 128 pixels from a centre.
- The rest (the tables, the members and the CLOSE BAG icon) came from where the explainer said to look. The runs
  above confirm the drawing.

Not drawn: the arrows' movement and the bag's movement. The arrows move out and back by a pixel or two every few
frames (the OAM read gave left x from -8 to -6). The bag's animations and the mark's move to a new pocket are not
run or drawn. The lower screen (touch buttons) is not drawn, because play shows one
screen (pc.md).

## In play

`apps::FieldMenus` opens the screen when BAG is chosen in the field menu, on the save's bag (`sim::wild::State::bag`),
where the last opening left it, and draws it over the whole screen. Cancel, or Confirm on CLOSE BAG, goes back to the
field menu, its cursor still on BAG. Confirm on an item plays the choice's sound and does nothing more. The screen's
sounds go to play's audio. `field_menu_test` checks the opening, the picture, a pocket change, the closing and the
place kept for the next opening.

In battle, `apps::BattlePlay` opens the same screen for Bag in the command menu, with a cursor kept apart from the
field's, in place of the game's lower-screen bag; Confirm on an item there is the turn's choice
([battle-view.md](battle-view.md), Catching).

Evidence for the return to the field menu, `confirmed` by a harness run from `grass-old.dst`: the upper screen taken
90 frames after B shows the field menu with BAG chosen, still fading in. The fades into and out of the screen are not
drawn (as for the party screen).

## Not done

The menu after Confirm, the fades, the movements above, and the game's own battle bag, a touch screen on the lower
screen, which is not drawn (O66).
