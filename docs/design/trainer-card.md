# The trainer card

The field menu's player entry opens the trainer card. What the game builds and draws is
[re/trainer-card.md](../re/trainer-card.md); this page says what the engine does of it.

## The record

`sim::card::build` builds the card from a `formats::Save` and each species' regional number:
- the name, ID, money, gender and badges;
- the play time, the Pokédex count and the stars;
- the dates;
- the score and link counts from the records (`formats::readRecords` decrypts section 20 and checks its sum);
- the badges' polish and the signature.

`formats::readBlockZero` reads block 0's fields from block 0's bytes alone, as the game's memory holds them.
`card_screen_view --block` uses it to compare the engine's record with the game's (`tools/harness/card_picture.py`
RECOUT and BLOCKOUT). A save made by a new game has no records yet; a section of zeros counts as every record 0.

In play, `Game::liveSave` gives the save play started from with what play changes put in:
- the name, ID and gender;
- money, badges and flags;
- the Pokédex and the play time.

The records, dates, polish and signature are the loaded save's. Play does not count records, so the score and link
counts do not change in play (O100).

## The screen

`src/apps/card_screen.*` draws the upper screen as a 256 × 192 picture: the backdrop, the face (front or back) and the
top layer with the figure, the words and the signature. Tested in `tests/card_screen_test.cpp`.

`CardScreen` steps once every second frame, as the game's card does. A press waits for that tick.
- **Confirm** turns the card over: 8 ticks shrinking, 7 as a line (the side changes at the first), 7 growing.
- **Cancel** closes it.
- Neither key is read while the card turns.
- The colon blinks: it is on as the card opens, goes off after 11 ticks, then turns off and on every 15 ticks.
- The time follows the play time while the card is open.

The field menu (`FieldMenus`) opens it on the player entry. It plays sound 0x695 as it opens, 0x696 as it turns and
0x5DC as it closes. Cancel goes back to the menu with the cursor on the player. `tests/field_menu_test.cpp` (`cardInPlay`)
opens it in play, compares the front and back with the screen's pictures and closes it.

## Checking

`tools/harness/card_picture.py` opens the card in the game. With BLOCK=, RECORD= and REC= it changes the save or the
record first. With PICTURE= it compares the upper screen with the engine's picture from `card_screen_view`.
- Fronts and backs: 0 pixels differ in five runs (re/trainer-card.md).
- A turning card's frames: about 10% of pixels differ, from the hardware's scaling (O100).

## Not done

All of these are in O100:
- the lower screen: the badge case, its lid, rubbing the badges;
- the fades in and out;
- other versions' and Union Room figures;
- record caps per record;
- counting records in play.
