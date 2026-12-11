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

`apps::tradePicture` draws the screen that holds the ball, the Pokémon and the messages, in phases 0 and 6:
the flat backdrop (members 21-23), the platform (cell 7 of members 7-10, centred at (128, 100)), the burst (their
animation 0 from 367 in phase 0 and 2 from 2249 in phase 6, at (128, 90)), the given Pokémon's front sprite
whitening from 355 until the ball takes it at 369 or the received one's from 2273, coming back from white by 2283
(trade.md, The glows), and the message box the
caller makes with `messagePicture` (bank 350, the given Pokémon's name in buffer 0, the received one's in 1, the
other trainer's in 2). The sprite's top is row 41 plus its blank rows below, at x 128: the game's rule for Turtwig,
Haunter and Abra, whose heights and rises differ; the rise is not used. In phase 1 `apps::tradePathPicture` draws
the drawn DS (trade.md, Phase 1's backdrop): BG 2 zoomed, the light waves on BG 3 under it until the swap at 759, the
map scrolled up after it, and the streaks over it (trade.md, The streaks, from `sim::Twister`); the time of day is
always 0. In phases 2 and 4 `apps::tradeSkyPicture` draws the sky, its rows as the screen with engine A shows them
(`apps::tradeOnTop`), and `tradePicture` the flash over it; in phase 3 `apps::tradeCrossingPicture` draws the crossing
(trade.md, The sky and the crossing) and `tradePicture` the two Pokémon over it where `apps::tradeCrossingTops` puts
them (trade.md, The crossing's Pokémon). In phase 5 `tradePathPicture` draws phase 1's layers with phase 5's map
as `apps::tradeFinaleView` gives them: the map rising, the waves closing on the ball and the zoom at the end
(trade.md, Phase 5's backdrop). Over every phase the master brightness of `apps::tradeBrightness` (trade.md, Fades)
darkens or whitens the picture.

`tools/harness/trade_check.py` compares the pictures `trade_screen_test` writes (`PT_TRADE_PICTURES`) with the
game's: trade 2 at frames 254 (phase 0, the second message), 360 and 368 (the whitening, the burst), 372 and 380
(the burst), 548, 560, 576 and 590 (phase 1's zoom and waves), 760 (after the swap), 2258, 2262 and 2266 (the burst
closing), 2276 (the received Pokémon coming back from white), 2504 (phase 6, the third message) and 2804 (the last
fade, half way), 1180 and 1720 (the sky on the bottom screen), 1347, 1355, 1363, 1550, 1558 and 1566 (the
flashes), 1430 (the crossing), 1436, 1460, 1490, 1491 and 1500 (its Pokémon), 1800, 2040, 2060, 2064, 2070, 2080
and 2090 (phase 5's map and zoom), and trade 0 at 2504 (Abra). 0 px differ in all thirty-eight. Not compared: the platform's first frames.
Frames with the ball are counted, not failed (The ball).

## The ball

`apps::tradeBall(frame)` gives the 3D ball's place, angles, scale, alpha and the camera's tilt, turn and field of
view on a demo frame, or none while it is not shown, by the rules of trade.md (The ball, The ball in phase 1, The
flights), stepped from the phase's start; `apps::flightBall` holds phases 2, 4 and 5. `trade_screen_test` checks it
at frames of the harness's logs: the throw, the three bounces and the roll, phase 1's circling, its return after the
swap and its end, both flights with their ramps and swaps, phase 5's drop and fade, and phase 6's fade in, spin, drop
and rise.

`apps::TradeDrawing` draws it: model 27 (`assets::loadPosedModel`) scaled, turned about z, then y, then x and moved
to its place, through the demo's camera (`apps::tradeView`: from (0, 0, 300) turned by the tilt about x round the
origin, toward the origin, then turned in place by the turn, aspect 4:3, clip planes 1 and 4000 where the game's near
plane is 0 and its far plane would hide the far ball of phases 2 and 4), over the 2D picture as a quad at the far end
of the view; its alpha below 31 mixes it. In play
`TradePlay::scene` draws the demo's frame this way. The picture of frame N draws the ball of N − 5 (`tradeBallShown`;
trade.md, Pictures and frames). `trade_check.py` counts the pixels of `trade_screen_test`'s pictures with the ball
that differ from the game's: 180 at 454, 284 and 290 at 654 and 704, 334, 325 and 405 at 804, 904 and 1104 (with the
streaks), 117, 224, 65 and 21 at 1200, 1230, 1290 and 1320 (phase 2), 28, 100, 547 and 1446 at 1590, 1640, 1700
and 1715 (phase 4, the last two a large ball near the swap, and at 1715 the sky behind it), 382 and 701 at 1840
and 1960 (phase 5, the second with a wave) and 107 at 2204, all on the ball: 5,556 in all, 6,738 before the renderer
multiplied colors as the DS does (below), when only 1840 and 1960 had fewer (373 and 671). The game also edges the ball
in white near the camera (its 3D edge marking), which ours does not. The ball is lit: model 27's normals
(`convert::MeshVertex::normal`), turned as the ball is, are lit by light 0 (`assets::lit`; models.md, Lighting;
trade.md, Light). What still differs: the ball's edges.

The renderer multiplies a texel by its vertex's color as the DS does (GBATEK's rule, public knowledge, a `guess` that
the counts above support): each 5-bit color widened to 6 bits (doubled, plus 1 if not 0), then ((t + 1)(v + 1) − 1)
/ 64, rounded down, and shown at 5 bits (`src/render/shaders/color.frag` and the OpenGL copy in `src/render/gl.cpp`;
`tests/render_test.cpp`). A white vertex leaves a texel as it is.

## In play

`apps::TradePlay` follows 553's request (`script::TradeDemo`, which `Game::trade` fills on 553's step and the game
clears 2928 frames later, script-commands/500-599.md, Commands 550-554). From the request's frame 30 the demo has the whole
screen for its 2825 frames, stepped to the request's frame on each game step; the field and its script wait under it,
and the script goes on when the request ends, 74 frames after the demo. Its music holds the field's as a battle's
does, and its sounds, fanfare and cries go to the cues. The message box shows the given Pokémon's species name in
buffer 0 (not its nickname), the received one's nickname in 1 and the trainer's name in 2; the sprites are drawn plain
(no gender or shiny form), and a message shows whole at once, not printed letter by letter. `trade_screen_test` runs a
trade in play and finds the demo on 2825 frames in order, the music, the fanfare at 2369 and the cries at 187 and 2281.
Not run: pt_play on a real trader with a window (the field's frames before and after are play_test's).

## Not built yet

- The DS's own rounding when the ball's lit color modulates its texture, above.
- The time of day; the 3D edge marking. The streaks' part on the bottom screen: the engine shows one screen.
