# In-game trades

The engine's side of [trade.md](../re/trade.md): a person offers their Pokémon for one of the player's.

## What is built

- `formats::trade::readRecords` reads the four records of `fld_trade.narc` (trade.md, The records).
- `sim::trade::swap` makes the swap (trade.md, The swap): the record's Pokémon, at the given member's level, takes
  the member's place in `sim::wild::State::party`, and its species' caught and seen bits are set. It returns a
  `Traded`, what the save keeps beyond the battler: the other trainer's name, gender and language, the contest values
  and the met level. `trade_test` checks it on a synthetic record and party.

## Not built yet

- The script commands that run a trade (550, 552, 553, 554, the party screen's choose mode 677 and 403, with 408):
  they are in the script runner.
- Keeping `Traded` in the saved state, and writing a traded Pokémon's save entry (met place 2001, ball 4, terrain 0,
  the trainer's name, gender and language, the contest values, the held item).
- The demo (trade.md, The demo): 2825 frames with its music and sounds; what it draws is not described yet.
