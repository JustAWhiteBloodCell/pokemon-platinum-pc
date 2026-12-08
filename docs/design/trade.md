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
  against the table in trade.md.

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

## The ball

`apps::tradeBall(frame)` gives the 3D ball's place, angles and alpha on a demo frame of phases 0 and 6, or none while
it is not shown, by the rules of trade.md (The ball), stepped from the phase's start. `trade_screen_test` checks it at
30 frames of the harness's log: the throw, the three bounces and the roll, and phase 6's fade in, spin, drop and rise.

`apps::TradeDrawing` draws it: model 27 (`assets::loadPosedModel`), turned about x, then y, then z and moved to its
place, through the demo's camera (`apps::tradeView`: from (0, 0, 300) toward the origin, half the field of view 0xFA4,
aspect 4:3, clip planes 1 and 1000 where the game's near plane is 0), over the 2D picture as a quad at the far end of
the view; its alpha below 31 mixes it. In play `TradePlay::scene` draws the demo's frame this way.
`tools/harness/trade_ball.py` with `PT_BALL_SHOTS` and the engine's pictures compares them with the game's screen:
the ball has the game's place, size and turn (`likely`, seen side by side), but 645 px differ at 454 and 505 at 2204,
all the ball's: the game lights it (the DS's lights, not read; ours is unlit), it stands a few pixels higher at 454
(not explained), and at 2204 the game shows it much darker (not explained; the explainer reads a write of the blend
register in phase 6). `tools/harness/trade_check.py` does not compare frames with the ball: its shots in phase 0
were found not to be the frames it names while the ball moves.

## In play

`apps::TradePlay` follows 553's request (`script::TradeDemo`, which `Game::trade` fills on 553's step and the game
clears 2928 frames later, game-scripts.md, Commands 550-554). From the request's frame 30 the demo has the whole
screen for its 2825 frames, stepped to the request's frame on each game step; the field and its script wait under it,
and the script goes on when the request ends, 74 frames after the demo. Its music holds the field's as a battle's
does, and its sounds, fanfare and cries go to the cues. The message box shows the given Pokémon's species name in
buffer 0 (not its nickname), the received one's nickname in 1 and the trainer's name in 2; the sprites are drawn plain
(no gender or shiny form), and a message shows whole at once, not printed letter by letter. `trade_screen_test` runs a
trade in play and finds the demo on 2825 frames in order, the music, the fanfare at 2369 and the cries at 187 and 2281.
Not run: pt_play on a real trader with a window (the field's frames before and after are play_test's).

## Not built yet

- The ball's lighting and phase 6's darkening, above.
- The demo's picture past phases 0 and 6, and in them: the glows and flashes
  (cells of members 7-10) and the light streaks (11-14).
