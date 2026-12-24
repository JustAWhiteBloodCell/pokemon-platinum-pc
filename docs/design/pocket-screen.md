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

Not run: the list of a pocket whose kind draws numbers (TMs and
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
  Key Items show no count (`confirmed` by the item menu's picture check below with the Bicycle and three other key
  items). CLOSE BAG is bank 7's entry 41. All of them are in colours 1 and 2 of row 3.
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
field menu, its cursor still on BAG. Confirm on an item plays the choice's sound and opens its menu ([The item menu](#the-item-menu)). The screen's
sounds go to play's audio. `field_menu_test` checks the opening, the picture, a pocket change, the closing and the
place kept for the next opening.

In battle, `apps::BattlePlay` opens the same screen for Bag in the command menu, with a cursor kept apart from the
field's, in place of the game's lower-screen bag; Confirm on an item there is the turn's choice
([battle-view.md](battle-view.md), Catching).

Evidence for the return to the field menu, `confirmed` by a harness run from `grass-old.dst`: the upper screen taken
90 frames after B shows the field menu with BAG chosen, still fading in. The fades into and out of the screen are not
drawn (as for the party screen).

## The item menu

Confirm on an item in the field's bag opens its menu (`apps::itemChoices`, `apps::stepItemMenu`,
`src/apps/pocket_screen_menu.*`). Its entries, in order, from the item's record ([items.md](../re/items.md)) and the
pocket:

1. CHECK TAG, in Berries.
2. If the record's field use (0x0A) is not 0: CHECK in Mail, OPEN for the Poffin Case (item 449), WALK for the
   Bicycle while riding, else USE.
3. Unless bit 5 of 0x08 is set: GIVE, and TRASH outside TMs & HMs.
4. If bit 6 of 0x08 is set: REGISTER, or DESELECT when the item is the registered one (the bag's word at + 0x770, RAM
   0x0227EF50).
5. CANCEL.

Up and Down move the cursor. A menu of 4 entries or more goes round from one end to the other; a shorter one stops at
its ends, and a move that changes nothing plays nothing. A move, Confirm and Cancel each play 0x5DC. Opening it plays
0x5DC (the list's Confirm).

The picture (`apps::drawItemMenu`): the window at tile x 24, 7 tiles wide (Berries: 23 and 8), 2 tiles an entry, its
last row tile row 22, in the menu frame of `pl_winframe.narc` members 0 and 24 (as the YES/NO menu's), filled and
written in the bag's colour row 3 (colours 15, 1 and 2). The entries are bank 7's entries 4 (CHECK TAG), 0 (USE), 16
(CHECK), 96 (OPEN), 6 (WALK), 3 (GIVE), 1 (TRASH), 2 (REGISTER), 18 (DESELECT) and 8 (CANCEL), at the window's x 8,
16 pixels apart; the cursor is the font's arrow (0x11F) at x 0. The description gives way to a message box at tile
(6, 19), 14 x 4 (Berries: 13 wide), in the message box's frame: bank 7's entry 42, "<item> is selected.". The list's
bar and the pocket's mark take the next colour row of member 20 (the game's OAM: row 2 for row 1).

Evidence, `confirmed` by `tools/harness/pockets_menu.py` from `grass-jit.dst`, for 16 items in all 8 pockets, one
with the Bicycle registered:

- The menu's entries: the codes the game's builder lists (ov84 0x0223D716) are the ones predicted from each record.
  Each code was named by matching the lists to the entries the screen showed.
- The window the game makes (0x0201A7E8): BG 0, x 24 (23 in Berries), width 7 (8), height 2 an entry, ending at row 23.
- The sounds: 0x5DC on opening. Up on the first entry wraps, with 0x5DC, only in the menus of 4 entries or more.
- The picture: for 9 of the items (`pt_menu --bag P,0,1 --item ITEM --menu 0`), 0 of 48,768 pixels differ from
  the game's upper screen, outside the moving arrows' boxes. Berries' and TMs' rows were not compared: their
  numbers and the TMs' move details are not drawn.
- The bar's and mark's colour rows: the game's OAM before and after A.

Where to look came from the explainer (code addresses, the bit meanings, the labels' entries, the frame's members).
`likely`, not run: WALK (the Bicycle while riding), PLANT (a berry by soft soil, not done), the window's colours as
the game loads them (the picture agrees).

In play (`apps::FieldMenus`), the choices:

- USE and WALK hand the item to play (`takeItemUse`; `stepMenusInPlay`). On the Bicycle play makes its check
  (`Game::checkBike`) and answers with `answerItemUse`: allowed closes the bag and the field menu, and play gets on or
  off (`Game::useBike`); refused shows the check's message (`Game::bikeRefusal`) in the bag's box until A or B.
  The rods go the same way (`Game::checkRod`, `useRod`, `rodRefusal`).
  Medicine opens the party screen; repels and the Escape Rope are used as [field-menus.md](field-menus.md) says
  (Medicine, Repel, Escape Rope). Other items' uses are not done: the bag stays open.
- REGISTER and DESELECT set the item the Y button uses, or none (`takeRegister`, `Game::setRegistered`), and go back
  to the list.
- CANCEL and B go back to the list.
- TRASH asks how many and whether to throw them away (Trash, below); play takes them out (`takeTrash`,
  `Game::throwAway`).
- GIVE opens the party screen to give the item ([field-menus.md](field-menus.md), Giving an item).
- CHECK TAG, CHECK and OPEN go back to the list (not done).

`pocket_screen_test` checks the entries for synthetic records and for the harness's items in the player's ROM, and the
cursor's steps. `field_menu_test` checks REGISTER, DESELECT, USE, a refusal and an allowed use, and the Bicycle's use
through play's step. Not run: whether the game
goes back to the list after REGISTER.

## Trash

TRASH (`apps::openTrash`, `apps::stepTrash`, `apps::drawTrash`; frames count from the A, frame 1):

- The item menu stays until frame 11 (`kTrashCounterAt`); at frame 10 the bag's box shows bank 7's entry 52, "Throw
  away how many <item>(s)?", buffer 0 the item's name. Keys wait.
- From frame 11, the counter: a window at tile (24, 19), 7 x 4, in the menu frame and the bag's row 3, with entry 84
  ("x" and buffer 0) and the count in 3 digits at the window's (16, 8). Its arrows are cells 0 (up) and 4 (down) of
  `graphic/shop_gra.narc`, centred at (220, 156) and (220, 180); they move out by 2, 3, 0 and 1 pixels, 8 frames
  each, from the counter's first frame. Up and Down add and take 1, going round between 1 and the stack; Left and
  Right take and add 10, stopping at 1 and the stack. A change plays 0x638; no change, no sound. B plays 0x5DC and
  goes back to the list. A stack of 1 has no counter.
- A plays 0x5DC and prints entry 54, "Throw away <count> <item(s)>?", in the full message box (the field's, tile (2,
  19), 27 x 4) at the text speed: buffer 1 the count, buffer 0 the name from bank 392, or 394 (the plural) when the
  count is not 1. YES/NO opens at tile (23, 13), 7 x 4 (bank 361's entries 41 and 42): Up and Down move without
  going round, B is NO, each with 0x5DC. NO goes back to the list.
- YES plays 0x5DC and prints entry 53, "Threw away <count> <item(s)>.". The items go one frame after it is done;
  then A or B goes back to the list, without a sound.

The printing is play's (`printFrame`), started as if `max(0, L - 2)` frames before the A, L the frames a letter (8, 4
and 1 at SLOW, MID and FAST); no letter shows before frame 3. A message is done L frames after its last letter;
YES/NO opens 2 frames after the question is done.

Evidence, `confirmed` by `tools/harness/pockets_trash.py` from `grass-jit.dst`, on 15 Repels at each text speed:

- The counter: the count's halfword after Up, Up, Down, Left, Right, Right and Right (2, 3, 2, 1, 11, 15, 15) and
  0x638 for each change but the last. The counter's frame and the arrows' moves: the screen each frame after the A.
- The question: its letters change from frame 3 to 242, 122 and 31; YES/NO opens at 252, 128 and 34.
- YES: the answer's last letter at 147, 75 and 20; the slot's count drops to 13 at 156, 80 and 22.
- The pictures (`pt_menu --bag 0,0,1 --item 79 --trash N,STAGE`): the counter, the question with YES/NO and the
  answer, 0 of 48,768 pixels differ from the game's upper screen at MID.

Where to look came from the explainer (the entries, the windows, the arrows' archive, the buffers, the keys).
`pocket_screen_test` checks the counter's keys and every frame number above against the ROM's messages;
`field_menu_test` checks that play takes the items out. Not run: the stack of 1 (whether the question also waits 10
frames), the counter's keys held down (the game repeats them), A or B held to print faster.

## The mouse

Our own, as the game touches only its lower screen (controls.md, Party, bag, Pokédex, boxes, the trainer card), hit
by the places the picture draws things at; the right button is Cancel. Tested in `pocket_screen_test` (`pointing`).
- The list (`pointedPocket`): a click on a row of an item or CLOSE BAG walks the cursor to it by the screen's own
  Up and Down steps, so the list scrolls and sounds as with keys; on the cursor's row it presses Confirm. A click on
  a pocket's icon walks Right to that pocket; one on an arrow presses Left or Right.
- The item menu (`pointedItemMenu`): a click on an entry puts the cursor there and presses Confirm.
- TRASH (`pointedTrash`): counting, the arrows press Up and Down and a click elsewhere Confirm; YES/NO takes a click
  on either; the messages go on at a click, as the bag's own message does.

## Berries' numbers

In the Berries pocket each row starts with the berry's number, its item less 148 (Cheri, 149, is No.01), in two
digits: the "No." mark (graphic/pl_font.narc member 4, tiles 13 and 14) at the row's x 0, the digits (tiles 0-9) at
16 and 24, all 5 pixels below the row's text, the tiles' values 1 and 2 in the list's letter colour and shadow; the
name starts 35 on (`drawBerryNumber`). Sources the explainer's reading; `confirmed` by the picture below (0 pixels
differ for the Pecha and the Oran Berry).

## Picking for a script

Script command 376 opens the bag for a berry patch (script-commands/300-399.md, Commands 376 and 377): with 0 on the
Items pocket to pick a mulch, with another byte on the Berries pocket to pick a berry. The screen shows that pocket
alone: its icon by itself at x 46 (`kOnePocketIconX`), the mark around it, and no arrows; Left and Right do nothing.
A on a mulch (Damp Mulch) or a berry closes the bag and 377 gives that item; B or CLOSE BAG gives 0. A on another item
in the Items pocket (a Potion) shows the professor's "not now" (bank 213 entry 36, as the field's USE) in the bag's
message box, and the bag stays open after it. In play, `FieldMenus::openBagPick` opens it on the place the bag keeps,
and `Game::closeBagPick` gives the item to the script.

Evidence, `confirmed` by a harness run from `script_commands.py`'s house state, 376 written after the test-bed
script's 73 as `script_berry_patch.py` does, with a Potion, a Damp Mulch, a Growth Mulch and a Repel in the Items
pocket and a Pecha and an Oran Berry in the Berries pocket: Right left the pocket as it was; A on the Damp Mulch gave
96, A on the Oran Berry 155, A on the Potion the message and no pick; the upper screen on opening and `pt_menu --bag
0,0,1 --slots 17:2,96:2,95:1,79:3 --one-pocket 1` agree in all 49,152 pixels at 5 bits a colour, and on the Berries pocket (`--bag 4,0,1 --slots 151:3,155:1
--one-pocket 1`) too, the berries' numbers drawn. Which items count as a mulch (items 95-98) is a `guess` beyond the Potion and the Damp Mulch; where the
cursor starts (the place the bag keeps) is a `guess`. Tested in `field_menu_test` (`bagPick`) and
`pocket_screen_test`.

## Not done

The TMs' and HMs' numbers in their pocket's list (the same mark with item − 327, the explainer's reading); the item
menu's CHECK TAG, CHECK, OPEN, PLANT, held keys in TRASH's counter, and USE of items other than those above;
the fades, the movements above, and the game's own battle bag, a touch screen on the lower screen, which is not drawn
(O66).
