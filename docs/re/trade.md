# In-game trades

A person in a town offers a Pokémon of their own for one the player has. What a trade reads, what it writes to the
party, and the demo it plays. The engine's side: [trade.md](../design/trade.md). The script that runs it is in
[game-scripts.md](game-scripts.md) (the Oreburgh trader, script file 60, entry 1).

## The records

`fielddata/pokemon_trade/fld_trade.narc` holds four records of 80 bytes, 20 u32 each, one a trade; command 550's
operand byte (0-3) picks one. `confirmed` for the layout and ranges by `tools/re/check_trade.py`, and for each field's
use by `tools/harness/trade_swap.py` (below), which compares the received Pokémon with its record in all four trades.

| Offset | Field | How it is used |
|---|---|---|
| +0x00 | Species given | `confirmed` |
| +0x04-0x18 | Six IVs, 0-31: HP, attack, defence, speed, special attack, special defence | `confirmed`, in this order |
| +0x1C | The ability the received Pokémon has in all four trades | not read by the trade (`likely`, the explainer's reading); the ability comes from the species and the personality as for any Pokémon |
| +0x20 | The original trainer's id, u32 | `confirmed` |
| +0x24-0x34 | Five contest values, a byte each, written to section A +0x16-0x1A in order | `confirmed`; they are the conditions 641 reads: after trade 1, whose values are all 20, 641 gave 20 for each n (`tools/harness/trade_condition.py`). The order is `likely`, as the five are equal |
| +0x38 | Personality value | `confirmed`; with the id it is never shiny (the checker), which the game requires |
| +0x3C | Held item | `confirmed` |
| +0x40 | The trainer's gender, 0 or 1: the received Pokémon's OT gender (bit 7 of section D +0x1C) | `confirmed` |
| +0x44 | Not read by the trade (`likely`); 50 in one record, 0 in the others | |
| +0x48 | Language (section A +0x0F); one record is 5, the others 2 | `confirmed` |
| +0x4C | The species the trainer wants | read by command 552 (`likely`, the explainer's reading) |

The Pokémon's nickname is entry n of message bank 370 (`msgdata/pl_msg.narc`) and its trainer's name entry n + 4,
for trade n. `confirmed`: the received entry's section C name and section D trainer name are those entries' character
codes, and bit 31 of the IV word (the nickname mark) is set.

## The swap

Run by command 553 with a party slot ([game-scripts.md](game-scripts.md)), before any demo frame is drawn. The given
Pokémon is replaced in its slot by a new one built from the record. `confirmed` by `trade_swap.py` in all four trades,
from the house state with `150 387 17 0 0x800C; 550 n; 553 0; 554` in the test-bed script (a level-17 Turtwig given
into slot 0, then traded):

- species, personality, IVs, the original trainer's id, gender and language, the contest values, the held item, the
  nickname and the trainer's name are the record's, as above;
- the level is the given Pokémon's (17), with the experience of that level for the species' growth rate;
- the moves are the last four the species learns by that level, the HP full, the friendship the species' base value,
  the ability by the personality as for any Pokémon;
- the met place is 2001 in both D +0x18 and B +0x1E, the met level the level, the ball 4 (Poké Ball), the terrain 0,
  the met date today's, the origin game 12 (C +0x17), as for a Pokémon of this game;
- the species' caught and seen bits are set.

The record's species is not checked against the given one by the swap: the script compares them first (command 408's
species against 552's) and skips 553 when they differ. A given Pokémon that evolves by trade does not evolve, and nor
does the received one (`likely`, the explainer's reading: nothing after the demo checks).

## The demo

Overlay 95 plays the trade, from its init (0x02246C20) to its exit (0x02246E1C), in seven phases from a table of
init, main and exit routines (`likely`, the explainer's reading). `confirmed` by `trade_swap.py`, the same in all
four trades within 3 frames and with A or B held throughout (no key changes it): it starts 30 frames after 553
starts the swap and runs 2825 frames. In frames from its init:

| Frame | Phase starts | Sounds and text |
|---|---|---|
| 0 | | music: sequence 1170 |
| 2 | 0: the given Pokémon on a platform, a message box under it | |
| 64 | | the first message |
| 187 | | the second message, and the given Pokémon's cry (0x0200590C: r0 the species, r1 15) |
| 353 | | 1704: the Pokémon goes into its ball |
| 427, 455, 471 | | 1510: the ball bounces |
| 537 | 1: the ball travels away over a drawn DS, light waves | 1710 at 543, 603, 663 and 723; 1712 at 867 |
| 1157 | 2: the ball leaves across a sky | 1708 at 1183, 1709 at 1345 |
| 1405 | 3: the crossing, a scrolled picture | 1490: 1705 |
| 1528 | 4: the ball arrives across the sky | 1707 at 1570 |
| 1778 | 5: the ball travels in over the drawn DS | 1710 at 1863, 1923 and 1983 |
| 2103 | 6: the received Pokémon | 1510 at 2231 |
| 2281 | | the received Pokémon's cry (r1 10 in trades 0 and 1, 0 in 2 and 3; what r1 is, is not known) |
| 2367 | | the third message, and fanfare 1156 (0x02006150) |
| 2641 | | the fourth message |
| 2825 | | the demo exits; the zone's music comes back 50 frames on |

With every frame drawn (`PT_TRADE_CHANGES`, trade 2), the bottom screen fades in one step every other frame from
11 to 43, and its message box changes 4 frames after each print: the first message shows at 68, the second at 191,
and the box is cleared at 312; on the top screen the third shows at 2371, the fourth at 2645, and the box is cleared at
2766 (`confirmed`). The four messages are entries 0-3 of message bank 350, printed whole at once (`likely`): the given Pokémon's
nickname, the received one's and the other trainer's name stand in them. The given and the received Pokémon are
front sprites that do not move, x-centred on 128 with their top at row 41 plus the sprite's blank rows below, over a
platform that is cell 7 of members 7-10 centred at (128, 100) (`confirmed` by `trade_check.py`, 0 px differ at three
frames in phases 0 and 6; [trade.md](../design/trade.md)). The ball is the archive's one 3D model, member 27 (`likely`); its paths
are computed, not animated from a file.

**Fades** (`confirmed` by `trade_swap.py`, both engines' master brightness read each frame, and by `trade_check.py`
at frame 2804). Each fade steps every 2 frames from its first step: the level, kept in 4096ths of a sixteenth, moves
by (to − from) × 4096 ÷ steps, rounded toward zero; the brightness shown is its whole part, and the last step lands on
the target. In frames from the demo's init, black (B) or white (W), from level to level in steps:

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

**The ball in phases 0 and 6** (`confirmed`: `tools/harness/trade_ball.py`, trade 2, finds the ball's record as the
one word of main RAM that holds 26.5 from frame 20 to 350, logs it each frame from 340 to 540 and 2095 to 2330, and
compares it with these rules: they give every frame's shown flag, place, angles and alpha but 2246 and 2247; the
rules are the explainer's reading, out/trade-ball.txt, and `apps::tradeBall` follows them). Frames from the demo's
init; places in fx32 (4096ths), angles in 65536ths of a turn about x, y and z; the record holds a shown flag, x, y,
z, three scales of 1.0 (in phases 0 and 6), the three angles and an alpha of 0-31. The ball moves a step every 2
frames. The model is turned about z first, then y, then x (`likely`: of that order and x, y, z, it is the one with
fewer pixels differing from the game's at all seven frames `trade_check.py` counts, 314 against 336 at 454 and 466
against 762 at 804; the rest is the game's lighting).

- Phase 0, shown from 388 to 535: from (0, 26.5, 115.5), turned 0xF000 about y, opaque. Its speed starts at 0x2F60;
  each step y goes up by the speed, then the speed goes down by 0x780. At y −4.0 or below it is set on −4.0 and its
  speed turns back at 44/100, rounded toward zero; 1510 starts the frame before (427, 455, 471). The first bounce
  starts a roll at 0xB0 a step; the third, or a speed under 0xFA0, adds 0x50 and settles the ball. Each step of the
  roll moves x and z by 5 × the rate and turns it about x by the rate and about z by minus the rate; once settled
  the rate goes down by 14 a step for 30 steps after the settling one (the last move at 532; the explainer's 31
counts the settling step).
- Phase 6, shown from 2144 to 2247 at (0, 19.0, 120.0), turned 0xF000 about y: its alpha is (k + 1) × 0x18CC >> 12 on
  step k, to 31. It turns about y by 0x1000 a step, and from 2188 by 123 less each step. From 2210 it falls from rest
  as in phase 0; below −0xB000 (2232, 1510 at 2231) its speed turns back whole and it rises at that speed to 19.0
  (2244). On 2246 the y angle jumps (0x9D42 where the rules give 0x5095): at the ease's end the game takes
its turn rate from a word of its work area that nothing writes, so leftover memory (`guess`, the explainer's
reading, not read in the harness). It shows for that one step; the ball opens at 2248. The engine keeps the eased rate.

The explainer's first start of (0, 26.5, 26.5) for phase 0 gave z wrongly; its later reading has 115.5.

**The ball in phase 1** (`confirmed`: `tools/harness/trade_phase1.py` finds the record as the one word that holds
y −55.5 with three scales of 1.75 after it, logs it each frame from 540 to 1160 and compares it with these rules: every
frame agrees; the path's work area, read in the harness, showed the order of a step; the legs are the explainer's
reading, out/trade-phase1.txt and trade-phase1b.txt). Frames from the demo's init. The ball steps every 2 frames from
598 at scale 1.75, its alpha 31 × k / 24 on step k up to 31, while the camera is turned 0xEBE0 about x round the
origin (`likely`: the explainer's reading; with it the ball's place on the picture matches the game's at 654 and 704).
Easing a value to a target over n steps takes (target − value) / n, rounded toward zero, each step, and the last step
sets the target; the radii and the orbit's speed take their first step when the easing starts.
- It circles: each step the orbit's speed (from 0x4000, eased to 0xD00 over 30 steps) is added to its turn and to
  the ball's turn about y; x is the x radius times the cosine and z the z radius times the sine of the turn's whole
  degrees (turn / 0xB6), each rounded (+0x800) >> 12. The sine is the hardware's table of 4096 steps a turn at step
  round(degrees × 65536 / 360) >> 4 (`confirmed`: this gives every logged x and z; the degree's own sine does not).
- It rises 30 steps from y −55.5 to −8.0 (0x1955 a step) with the radii eased from 0 to 41.0 and 20.0; on the 30th
  step its speed is set to 0 and it then gains 0x200 a step, the radii are eased to 4.0 over 60 steps and its turn
  rate about x to −0x800 over 30. Its last step, on 752, hides it.
- After the swap, from 758, it starts again at y −0x7A734 and scale 2.0 with the camera level: the radii are eased
  to 0 over 20 steps, its extra turn about y to minus the orbit's speed over 30 (so it stops turning about y) and
  about z to 0x100 over 50. It rises 0x58CC a step for 20 steps, holds 111 steps, sinks to −58.5 in 53 steps of
  (−0x3A800 − y) / 53, waits 2 steps and rises 2.0 a step; after its step on 1142 (y 165.4) it moves no more, and
  it is hidden on 1156, the phase's last frame.

**The streaks** (`confirmed` by the harness: `trade_phase1.py` logs their task each 2 frames from 847; the engine's
picture of 1104 differs from the game's only on the ball, in `trade_check.py`'s count and by eye; the rules are the
explainer's reading, out/trade-demo-light.txt). Phase 1 seeds the twister with 0x035947D1 and draws 20 pairs: x =
r % 232 + 12, y = r % 452 − 28, two draws a pair. A pair is a streak's upper half (cell 0 of member 11) at (x, y) and
its lower half (cell 1) 56 px under it, in tiles 13 and colours 14. Their task starts when the scroll has moved 128
px (its 60th step) and steps every 2 frames: every 13th step one more pair is armed, in order; each step every pair
falls 33 px, and from 424 it goes back up 452 px and is shown from then on if armed. y 0-191 is the top screen and
232-423 the bottom one (the explainer's reading, out/trade-phase1b.txt, `likely`); the engine draws the top one.

**Pictures and frames** (`confirmed` by `tools/harness/trade_check.py` and `trade_ball.py`). The picture the game
shows after it runs demo frame d is the engine's frame d + 1: the fade at 2804 matches only so, and the static
frames 254 and 2504 too. The 3D ball on it is the record of 5 or 6 frames before (the engine's frame N shows the
ball of N − 5; the two are not told apart, the ball moving every 2 frames): of lags 0 to 10, 5 and 6 give the
fewest pixels differing at 400, 420, 428, 440, 454, 472 and 500. A shot of the emulator alone shows the 3D of the
last frame it rendered, so both scripts render the frame before each shot.

**The glows** (`confirmed`: `tools/harness/trade_swap.py` shots of every frame from 350 to 373 and 2264 to 2296,
and `trade_check.py`, which finds the engine's pictures at 360, 368, 372, 380, 2258, 2262, 2266 and 2276 equal to
the game's; engine frames). The objects' animations (members 7-10) play one unit a frame, once, and stop on their
last cell, which is empty: animation 0 (cells 0-3 for 2 frames each, 4-6 for 4) at (128, 90) from 367 to 386, and
in phase 6 animation 2 (the same reversed) there from 2249 to 2268. The platform at (128, 100) is animation 1's one
cell, 7. The 3D layer, on which the Pokémon lies over the objects, brightens to white with 1704 (the explainer's
reading: a count in 4096ths gains 16 × 4096 / 12 a step and its whole part is the level, the last step setting 16):
the given Pokémon's level is 1 on 356, 2 on 357, 6 on 360, 14 on 366 and 16 on 367 and 368, and it is gone on 369.
In phase 6 the received Pokémon shows from 2273 at level 13 and comes down the same way to 0 on 2283 (the ramp
starting from 16 on 2271). The game's ball still covers the burst's first frames in phase 6 (from 2249 to about 2256),
being shown 5 frames late (Pictures and frames).

**Light** (`likely`, the explainer's reading, out/trade-demo-light.txt; the harness agrees as far as `trade_check.py`
goes: lit this way, the engine's ball differs from the game's on 40% fewer pixels at 454 and 2204, and any other sign
of the light's direction, or a light turned by the camera's tilt in phase 1, differs on more). The demo sets no
light or material: each phase's 3D start leaves light 0 white along (−0.578, −0.578, −0.578), and model 27's one
material lights it by light 0 alone, with diffuse and ambient (25, 25, 25) of 31 and the shape's normals. Phase 6's
blend registers (alpha blend of the 3D layer over BG 2, then brightening to white at the bounce and back as the
Pokémon shows) darken nothing.

**Phase 1's backdrop** (`confirmed` by `tools/harness/trade_check.py`: the engine's frames 548, 560, 576 and 590
equal the game's bottom screen; the task runs are logged by `tools/harness/trade_phase1.py`; the layout is the
explainer's reading, out/trade-phase1.txt, `likely` where not shown). BG 2 is a 1024 × 1024 affine map of 256
colours that wraps (members 2 and 0), BG 3 a 256 × 256 extended affine map (members 5 and 4) whose colours 0-47 are
extended palette 0 of slot 3; member 3's colours 0-15 are fixed and 16-47 are 32 from offset 32 + 64 × the time of
day (the harness's state matches with 0; which period that is was not read). BG 2 is blended over BG 3 at 16/16
plus 8/16 of BG 3.
- The zoom: BG 2's matrix is diag(v, v) about the centre (128, 144); v starts at 0x480 and each step adds
  ((v × rate) >> 12) / 32, then rate (from 1) gains 0x128, until v holds at 0x1000. The task steps every frame
  from 543; the picture of frame N shows the steps up to N − 1 (first on 544). The hardware's step is v >> 4, and
  the reference point is the centre less (v × centre) >> 4, taken before v is cut: the frames match only so.
- The light waves: a spawner and each wave step every 2 frames from 544; a wave starts every 30 spawner steps (544,
  604, 664 and 724, with sound 1710) and lights one colour of 0-14 at a time in white, the rest black, moving one
  colour every 2 of its steps. The picture of frame N shows colour m of the wave started on s when N is in
  s + 6 + 4m to s + 9 + 4m.
- The swap at 759: engine A goes to the top with BG 2 from row −256, and BG 3 is hidden on it. The scroll steps every
  frame from 789 for 121 steps, its speed gaining 0x120 a step (in 4096ths of a pixel) and moving the map up by the
  speed; the picture of frame N shows the steps up to N − 1. Frames 804 and 854 differ from the game's top screen
  only where the ball is.

**The sky and the crossing** (`confirmed` by `tools/harness/trade_check.py`: the engine's frames 1180, 1347, 1355,
1363, 1430, 1550, 1558, 1566 and 1720 equal the game's screen with engine A, the time of day 0; the members are the
explainer's reading, out/trade-demo.txt). Phases 2 and 4 show the sky, member 15 (256 × 512, tiles 16, colours 17),
not scrolled: the top screen shows its rows 0-191, the bottom one its rows 256-447, its colour 0 where the tiles are
clear. The flash is animation 3 of members 7-10 (cells 10 to 14, 4 frames each, then nothing), centred at (128, 96)
on the top screen, from 1347 in phase 2 (2 frames after 1709, with the ball gone) and from 1550 in phase 4 (as the
fade from white ends, 20 frames before 1707). Phase 3 shows member 18 (tiles 19, colours 20) on both screens, not
scrolled at any frame from 1414 to 1498 (every 4th compared at every x offset). Engine A's screen in the pictures follows the
register a frame late: at 1200 the ball and the sky's rows 256-447 are still on the bottom screen.

**The crossing's Pokémon** (`confirmed` by `tools/harness/trade_check.py`: the engine's frames 1436, 1460, 1490,
1491 and 1500 equal the game's top screen, and the positions of both pictures in the game's shots of 1426 to 1496
follow these rules on every frame; `tools/harness/trade_scroll.py` logs the layers and the blend; that the pictures are
BG layers, their columns and colour slots are the explainer's reading, out/trade-phase3-pictures.txt). The two
Pokémon's 80 × 80 front pictures are tiles in text layers over the crossing (BG 3, priority 3), on 256 × 512 maps at
map row 0:
- The sent one: engine A's BG 1 (priority 1) at x 160, and engine B's BG 1 at the same x with its Y scroll 192 more,
  so it runs as one strip from the bottom screen into the top one.
- The received one: engine A's BG 2 (priority 2) at x 16, turned left to right, and blended over the crossing with
  BLDCNT 0x0C44 and BLDALPHA 0x0810: 16/16 of its colour plus 8/16 of the one under it, at most 31.
- The Y scroll, in 4096ths of a pixel, starts at −384 for the sent one and at 80 for the received one; each run of
  the scroll adds 0x5999 and −0x2222. Run n shows at frame 1430 + n, for 60 runs; run 61 (frame 1491) sets both to
  −48 and they stay so. A picture's top row on its screen is minus the whole part (rounded down) of its scroll,
  modulo 512. So the sent one comes up from the bottom screen's foot at about 1434 and the received one comes down
  from above the top screen, and both stop with their top at row 48. The scroll registers read back 0, so their
  values are not logged; the explainer's start values for the two are the other way round.

**Phase 5's backdrop** (`confirmed` by `tools/harness/trade_check.py`: the engine's frames 1800, 2040, 2060, 2064,
2070, 2080 and 2090 equal the game's top screen, and 1840 and 1960 differ only on the ball; the rise's and the waves'
frames are fitted to the game's shots of every frame from 1780 to 1868 and every 2nd to 2104;
`tools/harness/trade_scroll.py` logs the zoom and its rate, found by scanning RAM; that BG 2's map is member 1 with
phase 1's tiles, colours and light is the explainer's reading, out/trade-phases25.txt). Engine A, on the top screen,
shows phase 1's layers and blend (Phase 1's backdrop) with member 1, also 1024 × 1024, as BG 2's map:
- The rise: run n of the scroll shows on 1819 + n, for 40 runs; the map's first row is −384 + n × 0x9999 / 4096,
  rounded down, so the drawn DS comes up 9.6 rows a frame (the explainer read 0.6). From 1860 the row is 0. Engine
  B's map runs 192 rows behind, so the DS rises from the bottom screen; the engine shows only the top one.
- The waves: one starts with each sound 1710, at 1863, 1923 and 1983. From 6 frames after it the wave lights colour
  15 of the light, then every 4 frames the next one in, down to colour 1, so the rings close on the ball. The
  light's row 67 is at the screen's top; its columns are not moved.
- The zoom: phase 1's zoom run the other way. v starts at 0x1000; each step v loses ((v × rate) >> 12) / 32, then
  rate (from 1) gains 0x128, until v holds at 0x400. One step a frame from 2056 (the first, with rate 1, changes
  nothing; the log shows 0xFF7 on 2057 and 0x400 from 2091), about the centre (128, 56).

**The flights** (`confirmed`: `tools/harness/trade_flight.py` logs the ball's record and the step tasks' runs, and
every logged record from 1192 to 1327, 1580 to 1722 and 1806 to 2105 equals these rules, the engine's frame being
the log's − 1; the camera is fitted to the game's pictures, the ball's centre within half a pixel at 51 frames; the
start values are the explainer's reading, out/trade-phases25.txt). In phases 2 and 4 the ball circles a base: x is
radius x × the table cosine and y gets radius z × the table sine of the orbit's turn in whole degrees (turn / 0xB6),
products rounded to the nearest 4096th; z gets no circle. The orbit starts at 0xD870 and moves 2736 a step after the
place is set, down in phase 2 and up in phase 4; the ball turns 0x300 a step about x from 0x2000, up in phase 2 and
down in phase 4, before it is placed, and holds 0xE000 about y. A step runs twice on the flight's first frame, then
every 2 frames, but the step 2 frames before the screens' swap is lost (1198 and 1705).
- Phase 2: steps from 1184, base (0, −175.125, 226.0) moving (0, +19.2979, −11.1665) after each of the first 59
  places, radii 18.5 and 24.75, scale 1.0. From step 61 the radii shrink to 0.5 and the scale to 0.125 in 12 steps
  of (end − start) / 12 (toward zero); step 72 (1326) hides it. The screens swap on 1200.
- Phase 4: steps from 1571, base (0, 982.75, −444.0), radii 0.5 and scale 0.125 grown to 18.5, 24.75 and 1.0 over
  the first 12 steps; the base moves (0, −16.8267, +9.2141) before each place from step 8; step 76 (1721) hides it.
  The screens swap on 1707.
- The camera: from 300 turned 0x18E3 about x round the origin, half field of view 0x7D2. Phase 2's swap turns it
  0x1150 further about x where it stands, and phase 4's turns it back; it does not move. The far ball (up to 1,311
  from the camera) is drawn, so the far plane is not the 1000 the explainer read, or is not applied (`guess`).
- Phase 5: shown from 1780 at (0, 140, 0), scale 2.0, turned 0x1000 about y every 2 frames from 1780; from 1800 it
  drops 5.625 every 2 frames for 16 steps to 50.0; from 1924 its alpha falls by 3174 4096ths every 2 frames from 31
  (40 steps, the last 0); it is hidden from 2102. The camera is phase 0's (no tilt, half field of view 0xFA4): the
  ball's place matches the game's at 1840 and 1960 (`likely`, two pictures).

**The twister** (`confirmed`: `tools/harness/trade_mt.py`, trade 2, reads the Mersenne twister of
[rng.md](rng.md), G2, on the demo's frames 500, 1150 and 2900, once as the game left it and once with a chosen table written at
500). Before phase 1 the
demo draws one output from the twister and keeps it; phase 1 seeds the twister with 0x035947D1 for its light
streaks (on 1150 it holds that seed twisted once); when the demo ends it seeds the twister again with the output it
kept, so after the trade the twister is freshly seeded from what was its next output. The seed is that draw, not a
constant: the game's own twister gave 0xDDF34A5C, and a table written at 500 (0x12345678 seeded, twisted once, two
outputs drawn) gave 0xA73A24A4, in both runs the third output since the twister was seeded. The
main generator (G1) does not change. Where the demo draws, keeps and seeds is the explainer's reading,
out/trade-mt.txt (`likely`).

Which screen shows the 3D ball, the sprites and the text (bit 15 of 0x04000304, read each frame): the bottom from
phase 0's start, the top from 758 (inside phase 1, as the ball climbs), the bottom again at 1158 (phase 2), the top
from 1200, the bottom at 1707 (inside phase 4) and the top from 1779 (phase 5) to the end. The other screen shows the
same backdrop (`likely`).

The time of day (morning or day, evening, night by the hour) only picks the palettes of the sky in phases 2 and 4
and of the travelling ball's picture in phases 1 and 5 (`likely`, not yet changed in the harness). The pictures are
in `graphic/demo_trade.narc` (`likely`, the explainer's reading).
