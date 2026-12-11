# The mart's screen

Script commands 328 and 327 open a mart (script-commands/300-399.md, Commands 328 and 327): a menu to buy or sell, the list of
what it sells, a quantity box, YES/NO, and selling from the bag's screen. The script waits until the mart closes and
reads nothing back. This page says what the game does, as the harness showed it, and what the engine does of it:
the rules in `src/apps/shop_screen.*` (`apps::stepShopScreen`), the deal in `src/sim/mart.*`, tested by
`tests/shop_screen_test.cpp`, `tests/mart_test.cpp` and the mart cases of `tests/play_test.cpp`.

How the runs open a mart: from the house state of `tools/harness/script_commands.py`, the test-bed script is rewritten
as her command 73 starts, to `328 8` and a cry (as `tools/harness/script_shop.py`). List 8 sells items 17, 26, 25, 24,
28, 18, 22, 19, 20, 21 and 27.

## The flow

The mart opens on a menu of three entries at the top left: BUY, SELL and SEE YA! (bank 543 entries 15-17). No line is
shown on opening.

- **BUY** shows the list: the items, each with its price (entry 9, the number in a field 4 digits wide), then CANCEL
  (entry 8). 7 rows show. Down moves the cursor to row 4, then the list scrolls until its last row shows, then the
  cursor moves on; Up mirrors it. The cursor does not go round. The money window (entries 18 and 19, the number 6
  digits wide) shows at the top left, and the description and icon of the item under the cursor at the bottom.
- **An item**: with too little money for one, line 3, then back to the list. Otherwise line 4 and the quantity box:
  the count (entry 21, 2 digits with zeros) and the total (entry 22, 6 digits wide), and how many the bag holds
  (entry 20, 3 digits wide). Up adds 1 and Down takes 1, each going round between 1 and the most; Right adds 10 and
  Left takes 10, each stopping at the end. The most is 99, or what the money buys if less.
- **A in the quantity box**: with no room in the bag, line 7, then the list. Otherwise line 5 and YES/NO (bank 361
  entries 41 and 42). B in the box goes back to the list.
- **YES** makes the purchase: line 6 (two pages, the second naming the pocket), and for 10 Poké Balls or more line 10,
  the Premier Ball that comes with them. Then the list. NO goes back to the list.
- **SELL** opens the bag's screen ([pocket-screen.md](pocket-screen.md)) on its own kept place. A on an item: with a
  price of 0, bank 7 entry 74, refused; one held goes straight to entry 76 (the offer, half the price) and YES/NO;
  more go to entry 75 and the quantity box (bank 7 entries 80 and 81), up to what is held or 99. YES makes the sale
  and says entry 77. Closing the bag goes back to the menu.
- **SEE YA!**, or B on the menu, says line 1, and A or B then closes the mart. B or CANCEL in the list, or closing the
  bag, goes back to the menu with line 2 under it.

The deal (`sim::mart`): a purchase takes the price times the count from the money and puts the items in the bag; it is
refused for a price of 0, too little money or no room. 10 Poké Balls (item 4) or more bring one Premier Ball (item 12)
when it fits. A sale pays half the price, rounded down, for each, and money stops at 999,999.

Evidence:

- `confirmed` by `tools/harness/shop_picture.py` (The picture, below): the list on opening; 10 Downs leave the list at
  scroll 5 and the cursor on row 5, as the rule above says; in the quantity box for item 25 (price 1,200, money 3,000)
  Right gives 2, the most, and three Ups then give 1, 2, 1; A then shows line 5 and YES/NO.
- `likely`, from harness runs not kept in the repository (screens taken, the sound hook at 0x02005748 and the message
  hook at 0x0200B1EC logged): the lines named above at each step, the money check, the sell lines, B in each stage,
  the Premier Ball line, and the money's cap. That selling refuses a price of 0 is the explainer's reading, not run;
  the game also refuses items with an important-item field, which the engine does not read.

## Sounds

A cursor move, in the menu, the list or the quantity box, plays 0x638; a move that changes nothing plays nothing. A,
and B going back, play 0x5DC. A purchase or a sale plays 0x644. Selling plays the bag screen's own sounds.

Evidence: `likely`, from the sound hook in the runs above (not kept). Not run: the YES/NO cursor's sound.

## The picture

The upper screen, from `graphic/shop_gra.narc` (`apps::shopPicture`; `pt_menu --shop`):

- On the menu, the field shows, with the menu's window (13 x 6 tiles at tile (1, 1)) over it.
- From BUY on: member 2's screen in member 0's tiles and member 1's colours covers the screen. The list's text sits on
  it at x 96, y 16 + 16 x row, the prices ending at x 248. The list's window is not filled, but CANCEL's row is,
  in the window's colour 15. The description starts at (40, 144), its letters 0x7FFF and their shadow 0x0000, and
  the item's icon is at (22, 172) (as the bag's).
- The money window: 9 x 4 tiles at tile (1, 1), its words at (8, 8) and the money ending at x 80, y 24.
- The cursor: cell 0 of cells 8 and tiles 7, centred on (172, 16 x row + 24), in member 10's colour row 0 in the list
  and row 1 (grey) once an item is chosen. The list's arrows: cells 0 and 1 of cells 5 and tiles 4, at (177, 6) and
  (177, 133), shown while there is more above or below, in the list only.
- The quantity box: 12 x 4 tiles at tile (19, 13), the count at (152, 112), the total ending at x 248, and the up and
  down arrows at (162, 108) and (162, 132). The In Bag window: 14 x 2 tiles at tile (1, 15), its words from (8, 120).
- YES/NO: 7 x 4 tiles at tile (23, 13). The line box as the field's message box.
- A number field is as wide as its digits ('0' in the font), the number at its right end; the words before the number
  stand before the field.

Evidence, `confirmed` by `tools/harness/shop_picture.py`, the game's upper screen against the engine's picture at 5
bits a colour, 0 pixels differing in each of these runs (money 3,000):

| Keys | `pt_menu --shop` | Shows |
|---|---|---|
| none | `0,0,0` | the menu over the field |
| `a` | `1,0,0` | the list on opening |
| `a..dddddddddd` | `1,5,5` | the list scrolled to its end, both arrows' places |
| `a..dd.a.....ruuu.....` | `2,0,2` | the quantity box, In Bag, the grey cursor |
| `a..dd.a.....ruuu....a..........` | `3,0,2` | YES/NO with line 5 |

The windows' places and the members came from where the explainer said to look; the runs above confirm the drawing.

Not compared: the selling screens, the lines after a deal, and line 2 under the menu.

## In play

`apps::ShopPlay` opens the screen when a script opens a mart (`script::ScriptState::shop`), with what it sells from
`Game::shopStock` (`script::shopItems`, by the badges for 327). While it is open it has the frame and the field
waits; play draws it over the field and no message box. A deal goes through `Game::buy` and `Game::sell`, which change
the simulation's money and bag. When the screen closes, `Game::closeShop` clears the mart and the script goes on at the
next step. The bag's kept place for selling is kept between marts while play runs.

## Shops of goods

Commands 329, 330 and 728 open the same screen as shops of goods
([script-commands/300-399.md](../re/script-commands/300-399.md), Commands
329 and 330, and 728): kind 1 Underground goods, kind 2 seals, kind 3 bag items paid in Battle Points. Evidence:
`tools/harness/shop_goods_buy.py` (`confirmed`) buys the first of list 0 of each from the test-bed script, and the
explainer named the tables and lines (`likely` where not run).

- **What they sell.** The ARM9's word table at 0x02100AF8 holds 329's 2 lists then 330's 7, and 0x02100AF0 728's 2,
  each of u16 numbers ended by 0xFFFF (`sim::mart::parseGoods`). Run: 329's list 0 starts with goods 7, 330's with
  seal 1, 728's with item 333.
- **Prices.** Goods: the u32 at + 0 of the goods table's row (0x020EC5A8, 0x1C bytes a goods id); seals: the u16 at
  + 6 of the seal record (0x020F64D0, 10 bytes a seal id, 81 records); items: overlay 7's table at 0x0224F3F8, 41
  pairs of item and points. Run: goods 7 costs 500 and seal 1 50, taken from the money; item 333 costs 32 points,
  taken from the points (100 to 68) with the money unchanged.
- **What a purchase writes.** Goods: one id into the first 0 of section 12's 200 bytes (the store, `Save::store`),
  one at a time; with no 0 left nothing changes. Seals: the count byte of the seal (section 21 + 0x120 + id - 1) rises
  by the count; at 99 held, with those placed on the capsules (section 21's first 0x120 bytes, `likely`), nothing
  changes. Items: into the bag, paid from section 23's u16 at + 0x954 (`Save::battlePoints`); with 0 points nothing
  changes. Run for each: the change and its refusal.
- **The flow.** As the mart's, but (from the game's screen, frame by frame): goods and seals have BUY and SEE YA!, no
  SELL; goods go straight from the list to the total (entry 5) and YES/NO, one at a time; seals have the quantity box.
  The Battle Points' menu is YES (29) and NO (30), its NO says entry 31; its lines are 33 (how many), 35 (the total),
  37 (too few points) and 6 (thanks). The thanks and refusals of goods are 11 and 12, of seals 13 and 14.
- **The picture.** Goods and seals: shop_gra member 3's screen, names and descriptions from banks 626 (entry the id,
  description the id + 0x8A) and 12 and 542 (the seal record's + 2 and + 8), the description at the box's left with no
  icon. The Battle Points: the points in one window ("{n} BP", entry 32), the list's prices and the quantity box's
  total as "{n} BP" (34 and 38).

In play, `ShopPlay` opens the screen for `ScriptState::goodsShop` with `Game::goodsStock`, and deals go through
`Game::buyGoods` (`sim::mart::buyGoods`). `Game` holds the goods, seal counts, capsules and points
(`sim::mart::Holdings`) from the save, keeps them in the game's state and writes the store, counts and points back
when saving. `pt_menu --shop STAGE,S,R --goods KIND,LIST` draws one.

## Not done

See O125 for the shops of goods.
See O65: the selling screens' picture, line 6's plural names and pocket icon, keys held down, and the fades.
