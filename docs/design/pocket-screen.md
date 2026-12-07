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

## Not done

The picture (the backgrounds, the list's words and counts, the bag, the pocket's icons, the item's icon and its
description), opening it in play from the field menu, the menu after Confirm, and the battle's bag, which is another
screen (O66).
