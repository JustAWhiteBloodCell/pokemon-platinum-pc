# In-game trades

A person in a town offers a Pokémon of their own for one the player has: what a trade reads, what it writes to the
party, and the demo it plays. Runs start from the house state with the test-bed script of [The swap](#the-swap),
trade 2 unless a section names others; the harness scripts open the emulator with `jit=False`.

The engine's side: [trade.md](../design/trade.md). The script that runs a trade is in [game-scripts.md](game-scripts.md)
(the Oreburgh trader, script file 60, entry 1).

## The records

`fielddata/pokemon_trade/fld_trade.narc` holds four records of 80 bytes, 20 u32 each, one a trade. The operand
byte (0-3) of command 550 picks one.

Evidence: the layout and ranges are `confirmed` by `tools/re/check_trade.py`; each field's use is `confirmed` by
`tools/harness/trade_swap.py` ([The swap](#the-swap)), which compares the received Pokémon with its record in all four
trades, except where a row says otherwise.

| Offset | Field | Use | Confidence |
|---|---|---|---|
| +0x00 | Species given | | `confirmed` |
| +0x04-0x18 | Six IVs, 0-31 | in this order: HP, attack, defence, speed, special attack, special defence | `confirmed`, the order too |
| +0x1C | The ability the received Pokémon has in all four trades | not read by the trade; the ability comes from the species and the personality as for any Pokémon | `likely`, the explainer's reading |
| +0x20 | The original trainer's id, u32 | | `confirmed` |
| +0x24-0x34 | Five contest values, a byte each | written to section A +0x16-0x1A in order | `confirmed`; the order is `likely`, as the five are equal |
| +0x24-0x34 | (the same) | they are the conditions 641 reads: after trade 1, whose values are all 20, 641 gave 20 for each n (`tools/harness/trade_condition.py`) | `confirmed` |
| +0x38 | Personality value | with the id it is never shiny (the checker), which the game requires | `confirmed` |
| +0x3C | Held item | | `confirmed` |
| +0x40 | The trainer's gender, 0 or 1 | the received Pokémon's OT gender (bit 7 of section D +0x1C) | `confirmed` |
| +0x44 | 50 in one record, 0 in the others | not read by the trade | `likely` that it is not read |
| +0x48 | Language | section A +0x0F; one record is 5, the others 2 | `confirmed` |
| +0x4C | The species the trainer wants | read by command 552 | `likely`, the explainer's reading |

The names come from message bank 370 (`msgdata/pl_msg.narc`), for trade n. `confirmed`: the received entry's section
C name and section D trainer name are those entries' character codes, and bit 31 of the IV word (the nickname mark)
is set.

| Name | Entry of bank 370 |
|---|---|
| The Pokémon's nickname | n |
| Its trainer's name | n + 4 |

## The swap

It is run by command 553 with a party slot ([game-scripts.md](game-scripts.md)), before any demo frame is drawn. A
new Pokémon built from the record replaces the given one in its slot.

`confirmed` by `trade_swap.py` in all four trades, from the house state with `150 387 17 0 0x800C; 550 n; 553 0; 554`
in the test-bed script (a level-17 Turtwig given into slot 0, then traded):

| Field of the received Pokémon | Value |
|---|---|
| Species, personality, IVs, the original trainer's id, gender and language, the contest values, the held item, the nickname and the trainer's name | the record's ([The records](#the-records)) |
| Level | the given Pokémon's (17) |
| Experience | that of the level for the species' growth rate |
| Moves | the last four the species learns by that level |
| HP | full |
| Friendship | the species' base value |
| Ability | by the personality, as for any Pokémon |
| Met place | 2001, in both D +0x18 and B +0x1E |
| Met level | the level |
| Ball | 4 (Poké Ball) |
| Terrain | 0 |
| Met date | today's |
| Origin game | 12 (C +0x17), as for a Pokémon of this game |
| Pokédex | the species' caught and seen bits are set |

What the swap does not do:

| Not done | Confidence |
|---|---|
| Check the record's species against the given one: the script compares them first (command 408's species against 552's) and skips 553 when they differ | |
| Evolve a given Pokémon that evolves by trade, or the received one: nothing after the demo checks | `likely`, the explainer's reading |

## The demo

Overlay 95 plays the trade, from its init (0x02246C20) to its exit (0x02246E1C), in seven phases from a table of
init, main and exit routines (`likely`, the explainer's reading). Frames in this section count from the demo's
init.

The timeline is `confirmed` by `trade_swap.py`: the same in all four trades within 3 frames, and with A or B held
throughout (no key changes it). The demo starts 30 frames after 553 starts the swap and runs 2825 frames.

| Frame | Event |
|---|---|
| 0 | music: sequence 1170 |
| 2 | phase 0 starts: the given Pokémon on a platform, a message box under it |
| 64 | the first message |
| 187 | the second message, and the given Pokémon's cry (0x0200590C: r0 the species, r1 15) |
| 353 | 1704: the Pokémon goes into its ball |
| 427, 455, 471 | 1510: the ball bounces |
| 537 | phase 1 starts: the ball travels away over a drawn DS, light waves |
| 543, 603, 663 and 723 | 1710 |
| 867 | 1712 |
| 1157 | phase 2 starts: the ball leaves across a sky |
| 1183 | 1708 |
| 1345 | 1709 |
| 1405 | phase 3 starts: the crossing, a scrolled picture |
| 1490 | 1705 |
| 1528 | phase 4 starts: the ball arrives across the sky |
| 1570 | 1707 |
| 1778 | phase 5 starts: the ball travels in over the drawn DS |
| 1863, 1923 and 1983 | 1710 |
| 2103 | phase 6 starts: the received Pokémon |
| 2231 | 1510 |
| 2281 | the received Pokémon's cry (r1 10 in trades 0 and 1, 0 in 2 and 3; what r1 is, is not known) |
| 2367 | the third message, and fanfare 1156 (0x02006150) |
| 2641 | the fourth message |
| 2825 | the demo exits; the zone's music comes back 50 frames on |

With every frame drawn (`PT_TRADE_CHANGES`, trade 2), the screens change on these frames (`confirmed`). The bottom
screen's message box changes 4 frames after each print.

| Frame | Screen | Change |
|---|---|---|
| 11 to 43 | bottom | fades in, one step every other frame |
| 68 | bottom | the first message shows |
| 191 | bottom | the second message shows |
| 312 | bottom | the box is cleared |
| 2371 | top | the third message shows |
| 2645 | top | the fourth message shows |
| 2766 | top | the box is cleared |

The four messages are entries 0-3 of message bank 350, printed whole at once (`likely`): the given Pokémon's
nickname, the received one's and the other trainer's name stand in them.

| Thing | How it is drawn | Confidence |
|---|---|---|
| The given and the received Pokémon | front sprites that do not move, x-centred on 128 with their top at row 41 plus the sprite's blank rows below | `confirmed` by `trade_check.py`, 0 px differ at three frames in phases 0 and 6 ([trade.md](../design/trade.md)) |
| The platform under them | cell 7 of members 7-10, centred at (128, 100) | `confirmed`, as above |
| The ball | the archive's one 3D model, member 27 | `likely` |
| The ball's paths | computed, not animated from a file | |

### Fades

`confirmed` by `trade_swap.py` (both engines' master brightness read each frame) and by `trade_check.py` at frame
2804. Each fade steps every 2 frames from its first step. The level is kept in 4096ths of a sixteenth and moves each
step by:

    step = (to − from) × 4096 ÷ steps, rounded toward zero

The brightness shown is the level's whole part; the last step lands on the target. Toward black (B) or white (W):

| First step | Toward | Levels | Steps |
|---|---|---|---|
| 10 | B | 16 → 0 | 16 |
| 461 | B | 0 → 16 | 24 |
| 545 | B | 16 → 0 | 8 |
| 1147 | W | 0 → 16 | 4 |
| 1163 | W | 16 → 0 | 3 |
| 1371, 1494, 1744 | W | 0 → 16 | 16 |
| 1414, 1534, 1785 | W | 16 → 0 | 8 |
| 2085 | B | 0 → 16 | 8 |
| 2111 | B | 16 → 0 | 16 |
| 2789 | B | 0 → 16 | 16 |

Before frame 10 both screens are black. Both engines fade alike but for phase 6, where the screen without the
Pokémon stays black from 2099.

### The ball

Its record, as `trade_ball.py` reads it ([The ball in phases 0 and 6](#the-ball-in-phases-0-and-6)): a shown flag,
x, y, z, three scales (1.0 in phases 0 and 6), the three angles and an alpha of 0-31. Places are in fx32 (4096ths);
angles in 65536ths of a turn about x, y and z.

The model is turned about z first, then y, then x (`likely`). Evidence: of that order and x, y, z, it is the one with
fewer pixels differing from the game's at all seven frames `trade_check.py` counts, 314 against 336 at 454 and 466
against 762 at 804; the rest is the game's lighting.

#### The ball in phases 0 and 6

`confirmed`: `tools/harness/trade_ball.py`, trade 2, finds the ball's record as the one word of main RAM that holds
26.5 from frame 20 to 350, logs it each frame from 340 to 540 and 2095 to 2330, and compares it with these rules. They
give every frame's shown flag, place, angles and alpha but 2246 and 2247. The rules are the explainer's reading
(out/trade-ball.txt), and `apps::tradeBall` follows them. The ball moves a step every 2 frames.

Phase 0:

| Rule | Value |
|---|---|
| Shown | from 388 to 535 |
| Start | (0, 26.5, 115.5), turned 0xF000 about y, opaque. The explainer's first start, (0, 26.5, 26.5), gave z wrongly; its later reading has 115.5 |
| Speed | starts at 0x2F60; each step y goes up by the speed, then the speed goes down by 0x780 |
| Bounce | at y −4.0 or below, y is set on −4.0 and the speed turns back at 44/100, rounded toward zero; 1510 starts the frame before (427, 455, 471) |
| Roll | the first bounce starts a roll at 0xB0 a step |
| Settling | the third bounce, or a speed under 0xFA0, adds 0x50 and settles the ball |
| Each step of the roll | x and z move by 5 × the rate; the ball turns about x by the rate and about z by minus the rate |
| Once settled | the rate goes down by 14 a step for 30 steps after the settling one (the last move at 532; the explainer's 31 counts the settling step) |

Phase 6:

| Rule | Value |
|---|---|
| Shown | from 2144 to 2247, at (0, 19.0, 120.0), turned 0xF000 about y |
| Alpha | on step k, to 31: (k + 1) × 0x18CC >> 12 |
| Turn | about y by 0x1000 a step, and from 2188 by 123 less each step |
| Fall | from 2210 it falls from rest as in phase 0 |
| Bounce | below −0xB000 (2232, 1510 at 2231) its speed turns back whole and it rises at that speed to 19.0 (2244) |
| 2246 | the y angle jumps (0x9D42 where the rules give 0x5095). It shows for that one step; the ball opens at 2248. The engine keeps the eased rate |
| Why 2246 jumps | at the ease's end the game takes its turn rate from a word of its work area that nothing writes, so leftover memory (`guess`, the explainer's reading, not read in the harness) |

#### The ball in phase 1

`confirmed`: `tools/harness/trade_phase1.py` finds the record as the one word that holds y −55.5 with three scales of
1.75 after it, logs it each frame from 540 to 1160 and compares it with these rules: every frame agrees. The path's
work area, read in the harness, showed the order of a step; the legs are the explainer's reading,
out/trade-phase1.txt and trade-phase1b.txt.

| Rule | Value |
|---|---|
| Steps | every 2 frames from 598, at scale 1.75 |
| Alpha | 31 × k / 24 on step k, up to 31 |
| Camera | turned 0xEBE0 about x round the origin (`likely`: the explainer's reading; with it the ball's place on the picture matches the game's at 654 and 704) |
| Easing | each step takes the value below, rounded toward zero; the last step sets the target |
| First eased step | the radii and the orbit's speed take their first step when the easing starts |

Easing a value to a target over n steps:

    step = (target − value) / n

The circle:

- Each step, the orbit's speed (from 0x4000, eased to 0xD00 over 30 steps) is added to its turn and to the ball's
  turn about y.
- x is the x radius times the cosine, and z the z radius times the sine, of the turn's whole degrees (turn / 0xB6),
  each rounded (+0x800) >> 12.
- The sine is the hardware's table of 4096 steps a turn, at step round(degrees × 65536 / 360) >> 4 (`confirmed`: this
  gives every logged x and z; the degree's own sine does not).

The legs, in order:

1. It rises 30 steps from y −55.5 to −8.0 (0x1955 a step), with the radii eased from 0 to 41.0 and 20.0.
2. On the 30th step its speed is set to 0, and it then gains 0x200 a step; the radii are eased to 4.0 over 60 steps,
   and its turn rate about x to −0x800 over 30.
3. Its last step, on 752, hides it.
4. After the swap, from 758, it starts again at y −0x7A734 and scale 2.0, with the camera level: the radii are eased
   to 0 over 20 steps, its extra turn about y to minus the orbit's speed over 30 (so it stops turning about y), and
   about z to 0x100 over 50.
5. It rises 0x58CC a step for 20 steps, holds 111 steps, sinks to −58.5 in 53 steps of (−0x3A800 − y) / 53, waits
   2 steps and rises 2.0 a step.
6. After its step on 1142 (y 165.4) it moves no more; it is hidden on 1156, the phase's last frame.

### The streaks

`confirmed` by the harness: `trade_phase1.py` logs their task each 2 frames from 847; the engine's picture of 1104
differs from the game's only on the ball, in `trade_check.py`'s count and by eye. The rules are the explainer's
reading, out/trade-demo-light.txt.

Phase 1 seeds the twister with 0x035947D1 and draws 20 pairs, two draws a pair:

    x = r % 232 + 12
    y = r % 452 − 28

| Rule | Value |
|---|---|
| A pair | a streak's upper half (cell 0 of member 11) at (x, y), and its lower half (cell 1) 56 px under it, in tiles 13 and colours 14 |
| Task start | when the scroll has moved 128 px (its 60th step) |
| Task step | every 2 frames |
| Arming | every 13th step one more pair is armed, in order |
| Each step | every pair falls 33 px; from 424 it goes back up 452 px, and is shown from then on if armed |
| Screens | y 0-191 is the top screen and 232-423 the bottom one (the explainer's reading, out/trade-phase1b.txt, `likely`); the engine draws the top one |

### Pictures and frames

`confirmed` by `tools/harness/trade_check.py` and `trade_ball.py`.

| Fact | Evidence |
|---|---|
| The picture the game shows after it runs demo frame d is the engine's frame d + 1 | the fade at 2804 matches only so, and the static frames 254 and 2504 too |
| The 3D ball on it is the record of 5 or 6 frames before (the engine's frame N shows the ball of N − 5; the two are not told apart, the ball moving every 2 frames) | of lags 0 to 10, 5 and 6 give the fewest pixels differing at 400, 420, 428, 440, 454, 472 and 500 |
| A shot of the emulator alone shows the 3D of the last frame it rendered, so both scripts render the frame before each shot | |

### The glows

`confirmed`: `tools/harness/trade_swap.py` shots of every frame from 350 to 373 and 2264 to 2296, and
`trade_check.py`, which finds the engine's pictures at 360, 368, 372, 380, 2258, 2262, 2266 and 2276 equal to the
game's. Frames here are engine frames.

The objects' animations (members 7-10) play one unit a frame, once, and stop on their last cell, which is empty:

| Animation | Cells | Place | Frames |
|---|---|---|---|
| 0 | 0-3 for 2 frames each, 4-6 for 4 | (128, 90) | 367 to 386 |
| 2, in phase 6 | animation 0's, reversed | (128, 90) | 2249 to 2268 |
| 1: the platform | its one cell, 7 | (128, 100) | |

The 3D layer, on which the Pokémon lies over the objects, brightens to white with 1704. How, in the explainer's
reading: a count in 4096ths gains this each step, its whole part is the level, and the last step sets 16.

    step = 16 × 4096 / 12

| Frame | The given Pokémon's level |
|---|---|
| 356 | 1 |
| 357 | 2 |
| 360 | 6 |
| 366 | 14 |
| 367 and 368 | 16 |
| 369 | gone |

In phase 6 the received Pokémon shows from 2273 at level 13 and comes down the same way to 0 on 2283 (the ramp
starting from 16 on 2271). The game's ball still covers the burst's first frames in phase 6 (from 2249 to about
2256), being shown 5 frames late ([Pictures and frames](#pictures-and-frames)).

### Light

`likely`, the explainer's reading, out/trade-demo-light.txt. The harness agrees as far as `trade_check.py` goes: lit
this way, the engine's ball differs from the game's on 40% fewer pixels at 454 and 2204, and any other sign of the
light's direction, or a light turned by the camera's tilt in phase 1, differs on more.

| What | Value |
|---|---|
| Light or material set by the demo | none |
| Light 0 | white along (−0.578, −0.578, −0.578), as each phase's 3D start leaves it |
| Model 27's one material | lit by light 0 alone, with diffuse and ambient (25, 25, 25) of 31 and the shape's normals |
| Phase 6's blend registers (alpha blend of the 3D layer over BG 2, then brightening to white at the bounce and back as the Pokémon shows) | darken nothing |

### Phase 1's backdrop

`confirmed` by `tools/harness/trade_check.py`: the engine's frames 548, 560, 576 and 590 equal the game's bottom
screen. The task runs are logged by `tools/harness/trade_phase1.py`. The layout is the explainer's reading,
out/trade-phase1.txt, `likely` where not shown.

| Part | Value |
|---|---|
| BG 2 | a 1024 × 1024 affine map of 256 colours that wraps (members 2 and 0) |
| BG 3 | a 256 × 256 extended affine map (members 5 and 4), whose colours 0-47 are extended palette 0 of slot 3 |
| Member 3's colours | 0-15 are fixed; 16-47 are 32 from offset 32 + 64 × the time of day (the harness's state matches with 0; which period that is was not read) |
| Blend | BG 2 over BG 3, at 16/16 plus 8/16 of BG 3 |

The zoom:

- BG 2's matrix is diag(v, v) about the centre (128, 144). v starts at 0x480; each step, until v holds at 0x1000:

      v = v + ((v × rate) >> 12) / 32, then rate = rate + 0x128   (rate from 1)

- The task steps every frame from 543; the picture of frame N shows the steps up to N − 1 (first on 544).
- The hardware's step is v >> 4, and the reference point is the centre less (v × centre) >> 4, taken before v is cut:
  the frames match only so.

The light waves:

- A spawner and each wave step every 2 frames from 544. A wave starts every 30 spawner steps (544, 604, 664 and 724,
  with sound 1710).
- A wave lights one colour of 0-14 at a time in white, the rest black, moving one colour every 2 of its steps. The
  picture of frame N shows colour m of the wave started on s when N is in:

      s + 6 + 4m to s + 9 + 4m

The swap at 759:

- Engine A goes to the top with BG 2 from row −256, and BG 3 is hidden on it.
- The scroll steps every frame from 789 for 121 steps, its speed gaining 0x120 a step (in 4096ths of a pixel) and
  moving the map up by the speed; the picture of frame N shows the steps up to N − 1.
- Frames 804 and 854 differ from the game's top screen only where the ball is.

### The sky and the crossing

`confirmed` by `tools/harness/trade_check.py`: the engine's frames 1180, 1347, 1355, 1363, 1430, 1550, 1558, 1566 and
1720 equal the game's screen with engine A, the time of day 0. The members are the explainer's reading,
out/trade-demo.txt.

| Phases | Picture |
|---|---|
| 2 and 4 | the sky, member 15 (256 × 512, tiles 16, colours 17), not scrolled: the top screen shows its rows 0-191, the bottom one its rows 256-447, its colour 0 where the tiles are clear |
| 3 | member 18 (tiles 19, colours 20) on both screens, not scrolled at any frame from 1414 to 1498 (every 4th compared at every x offset) |

The flash is animation 3 of members 7-10 (cells 10 to 14, 4 frames each, then nothing), centred at (128, 96) on the
top screen:

| From | Phase | When |
|---|---|---|
| 1347 | 2 | 2 frames after 1709, with the ball gone |
| 1550 | 4 | as the fade from white ends, 20 frames before 1707 |

Engine A's screen in the pictures follows the register a frame late: at 1200 the ball and the sky's rows 256-447 are
still on the bottom screen.

### The crossing's Pokémon

`confirmed` by `tools/harness/trade_check.py`: the engine's frames 1436, 1460, 1490, 1491 and 1500 equal the game's
top screen, and the positions of both pictures in the game's shots of 1426 to 1496 follow these rules on every frame.
`tools/harness/trade_scroll.py` logs the layers and the blend. That the pictures are BG layers, their columns and
colour slots are the explainer's reading, out/trade-phase3-pictures.txt.

The two Pokémon's 80 × 80 front pictures are tiles in text layers over the crossing (BG 3, priority 3), on 256 × 512
maps at map row 0:

| Picture | Layer | x | Other |
|---|---|---|---|
| The sent one | engine A's BG 1 (priority 1), and engine B's BG 1 with its Y scroll 192 more | 160 on both | it runs as one strip from the bottom screen into the top one |
| The received one | engine A's BG 2 (priority 2) | 16 | turned left to right; blended over the crossing with BLDCNT 0x0C44 and BLDALPHA 0x0810: 16/16 of its colour plus 8/16 of the one under it, at most 31 |

The Y scroll, in 4096ths of a pixel:

| | The sent one | The received one |
|---|---|---|
| Start | −384 | 80 |
| Each run of the scroll adds | 0x5999 | −0x2222 |

- Run n shows at frame 1430 + n, for 60 runs; run 61 (frame 1491) sets both to −48 and they stay so.
- A picture's top row on its screen:

      top row = −(the scroll's whole part, rounded down), modulo 512

- So the sent one comes up from the bottom screen's foot at about 1434, the received one comes down from above the
  top screen, and both stop with their top at row 48.
- The scroll registers read back 0, so their values are not logged; the explainer's start values for the two are the
  other way round.

### Phase 5's backdrop

`confirmed` by `tools/harness/trade_check.py`: the engine's frames 1800, 2040, 2060, 2064, 2070, 2080 and 2090 equal
the game's top screen, and 1840 and 1960 differ only on the ball. The rise's and the waves' frames are fitted to the
game's shots of every frame from 1780 to 1868 and every 2nd to 2104. `tools/harness/trade_scroll.py` logs the zoom and
its rate, found by scanning RAM. That BG 2's map is member 1 with phase 1's tiles, colours and light is the
explainer's reading, out/trade-phases25.txt.

Engine A, on the top screen, shows phase 1's layers and blend ([Phase 1's backdrop](#phase-1s-backdrop)) with member
1, also 1024 × 1024, as BG 2's map.

The rise:

- Run n of the scroll shows on 1819 + n, for 40 runs. The map's first row, rounded down:

      row = −384 + n × 0x9999 / 4096

- So the drawn DS comes up 9.6 rows a frame (the explainer read 0.6). From 1860 the row is 0.
- Engine B's map runs 192 rows behind, so the DS rises from the bottom screen; the engine shows only the top one.

The waves:

- One starts with each sound 1710, at 1863, 1923 and 1983.
- From 6 frames after it, the wave lights colour 15 of the light, then every 4 frames the next one in, down to colour
  1, so the rings close on the ball.
- The light's row 67 is at the screen's top; its columns are not moved.

The zoom, phase 1's run the other way:

- v starts at 0x1000; each step, until v holds at 0x400:

      v = v − ((v × rate) >> 12) / 32, then rate = rate + 0x128   (rate from 1)

- One step a frame from 2056, about the centre (128, 56). The first, with rate 1, changes nothing; the log shows 0xFF7
  on 2057 and 0x400 from 2091.

### The flights

`confirmed`: `tools/harness/trade_flight.py` logs the ball's record and the step tasks' runs, and every logged record
from 1192 to 1327, 1580 to 1722 and 1806 to 2105 equals these rules, the engine's frame being the log's − 1. The
camera is fitted to the game's pictures, the ball's centre within half a pixel at 51 frames. The start values are the
explainer's reading, out/trade-phases25.txt.

In phases 2 and 4 the ball circles a base:

- x is radius x × the table cosine, and y gets radius z × the table sine, of the orbit's turn in whole degrees
  (turn / 0xB6); products are rounded to the nearest 4096th. z gets no circle.
- The orbit starts at 0xD870 and moves 2736 a step after the place is set: down in phase 2, up in phase 4.
- The ball turns 0x300 a step about x from 0x2000, before it is placed: up in phase 2, down in phase 4. It holds
  0xE000 about y.
- A step runs twice on the flight's first frame, then every 2 frames, but the step 2 frames before the screens' swap
  is lost (1198 and 1705).

| | Phase 2 | Phase 4 |
|---|---|---|
| Steps from | 1184 | 1571 |
| Base | (0, −175.125, 226.0) | (0, 982.75, −444.0) |
| Base moves | (0, +19.2979, −11.1665) after each of the first 59 places | (0, −16.8267, +9.2141) before each place from step 8 |
| Radii and scale | 18.5 and 24.75, scale 1.0; from step 61 the radii shrink to 0.5 and the scale to 0.125 in 12 steps of (end − start) / 12 (toward zero) | radii 0.5 and scale 0.125, grown to 18.5, 24.75 and 1.0 over the first 12 steps |
| Hidden | step 72 (1326) | step 76 (1721) |
| The screens swap | 1200 | 1707 |

The camera:

- From 300, turned 0x18E3 about x round the origin, half field of view 0x7D2.
- Phase 2's swap turns it 0x1150 further about x where it stands, and phase 4's turns it back; it does not move.
- The far ball (up to 1,311 from the camera) is drawn, so the far plane is not the 1000 the explainer read, or is not
  applied (`guess`).

Phase 5:

| Rule | Value |
|---|---|
| Shown | from 1780 at (0, 140, 0), scale 2.0 |
| Turn | 0x1000 about y every 2 frames from 1780 |
| Drop | from 1800, 5.625 every 2 frames for 16 steps, to 50.0 |
| Alpha | from 1924 it falls by 3174 4096ths every 2 frames from 31 (40 steps, the last 0) |
| Hidden | from 2102 |
| Camera | phase 0's (no tilt, half field of view 0xFA4): the ball's place matches the game's at 1840 and 1960 (`likely`, two pictures) |

### The twister

`confirmed`: `tools/harness/trade_mt.py`, trade 2, reads the Mersenne twister of [rng.md](rng.md), G2, on the demo's
frames 500, 1150 and 2900, once as the game left it and once with a chosen table written at 500. Where the demo
draws, keeps and seeds is the explainer's reading, out/trade-mt.txt (`likely`).

1. Before phase 1 the demo draws one output from the twister and keeps it.
2. Phase 1 seeds the twister with 0x035947D1 for its light streaks (on 1150 it holds that seed twisted once).
3. When the demo ends it seeds the twister again with the output it kept. So after the trade the twister is freshly
   seeded from what was its next output.

The seed is that draw, not a constant; in both runs it was the third output since the twister was seeded:

| Twister | Seed at the end |
|---|---|
| the game's own | 0xDDF34A5C |
| a table written at 500 (0x12345678 seeded, twisted once, two outputs drawn) | 0xA73A24A4 |

The main generator (G1) does not change.

### Which screen

Which screen shows the 3D ball, the sprites and the text (bit 15 of 0x04000304, read each frame):

| From | Screen |
|---|---|
| phase 0's start | bottom |
| 758 (inside phase 1, as the ball climbs) | top |
| 1158 (phase 2) | bottom again |
| 1200 | top |
| 1707 (inside phase 4) | bottom |
| 1779 (phase 5) to the end | top |

The other screen shows the same backdrop (`likely`).

### Time of day and archive

| Fact | Confidence |
|---|---|
| The time of day (morning or day, evening, night by the hour) only picks the palettes of the sky in phases 2 and 4 and of the travelling ball's picture in phases 1 and 5 | `likely`, not yet changed in the harness |
| The pictures are in `graphic/demo_trade.narc` | `likely`, the explainer's reading |

## Open

- What the received Pokémon's cry's r1 is ([The demo](#the-demo), frame 2281).
- Which period of the day the harness's time of day 0 is ([Phase 1's backdrop](#phase-1s-backdrop)).
- Why the y angle jumps on 2246 ([The ball in phases 0 and 6](#the-ball-in-phases-0-and-6)), and the far plane
  ([The flights](#the-flights)): both rest on a `guess`.
