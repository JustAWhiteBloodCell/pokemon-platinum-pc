# In-game trades

The engine's side of [trade.md](../re/trade.md): a person offers their Pokémon for one of the player's.

## What is built

- `formats::trade::readRecords` reads the four records of `fld_trade.narc` (trade.md, The records).
- `sim::trade::swap` makes the swap (trade.md, The swap): the record's Pokémon, at the given member's level, takes
  the member's place in `sim::wild::State::party`, and its species' caught and seen bits are set. It returns a
  `Traded`, what the save keeps beyond the battler: the other trainer's name, gender and language, the contest values
  and the met level. `trade_test` checks it on a synthetic record and party.

- `apps::stepTrade` steps the demo's logic a frame at a time (trade.md, The demo): a table of the harness's frames
  starts each phase, sound, cry, message and the fanfare, and ends it at frame 2825. `trade_screen_test` checks each
  against the table in trade.md. Nothing draws it yet, and play does not open it.

## The picture

`apps::tradePicture` draws the screen that holds the ball, the Pokémon and the messages, in phases 0 and 6 only:
the flat backdrop (members 21-23), the platform (cell 7 of members 7-10, centred at (128, 100)), the given Pokémon's
front sprite until the ball takes it at 353 or the received one's from its cry at 2281, and the message box the
caller makes with `messagePicture` (bank 350, the given Pokémon's name in buffer 0, the received one's in 1, the
other trainer's in 2). The sprite's top is row 41 plus its blank rows below, at x 128: the game's rule for Turtwig,
Haunter and Abra, whose heights and rises differ; the rise is not used. The other phases are black. Over every phase the master brightness of `apps::tradeBrightness` (trade.md, Fades)
darkens or whitens the picture.

`tools/harness/trade_check.py` compares the pictures `trade_screen_test` writes (`PT_TRADE_PICTURES`) with the
game's: trade 2 at frames 254 (phase 0, the second message), 2504 (phase 6, the third) and 2804 (the last fade, half
way), and trade 0 at 2504 (Abra). 0 px differ in all four. Not compared: the platform's and the sprite's first and
last frames, and frames with the ball.

## Not built yet

- The script commands that run a trade (550, 552, 553, 554, the party screen's choose mode 677 and 403, with 408):
  they are in the script runner.
- Keeping `Traded` in the saved state, and writing a traded Pokémon's save entry (met place 2001, ball 4, terrain 0,
  the trainer's name, gender and language, the contest values, the held item).
- The demo's picture past phases 0 and 6, and in them: the ball (member 27, 3D), the glows and flashes
  (cells of members 7-10) and the light streaks (11-14); and the request from 553 that opens it in play.
