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

## Not built yet

- The script commands that run a trade (550, 552, 553, 554, the party screen's choose mode 677 and 403, with 408):
  they are in the script runner.
- Keeping `Traded` in the saved state, and writing a traded Pokémon's save entry (met place 2001, ball 4, terrain 0,
  the trainer's name, gender and language, the contest values, the held item).
- The demo's picture: the backdrops of `demo_trade.narc`, the two front sprites, the ball (member 27), the message
  window and the fades; and the request from 553 that opens it in play.
