# The Pokétch

The Pokétch on the PC (pc.md R2, controls.md, The PC interface): what the game keeps, what the simulation does with it,
and the panel that shows it on the one picture. In part built: `script::watch` (apps, paging, the pedometer;
`watch_test`) and the panel's screen and picture with the faces of all 23 apps (`apps::stepPoketch`,
`apps::poketchPicture`; `poketch_screen_test`). Play keeps the Pokétch in its state and save section 5, and the
pedometer counts its steps; play steps the panel with the player's presses and the mouse, and draws it over the field
(`apps::PoketchView`; `play_saves_test` steps it in play, not yet seen in a live window). The Controls row counts
the Pokétch as one of its seven parts; it is done when the panel and the 23 apps a game without gifts can hold (0-22) work with the keyboard, the
mouse and the pad, each with a test.

## What the game keeps

From the explainer's reading (`likely`, nothing run; `~/pt-explainer/out/poketch-apps.txt`), all in save section 5
(script-commands/300-399.md, Commands 305-308, has the header `confirmed`):

| Where | What |
|---|---|
| +0 | bit 0 the Pokétch is given, bit 1 the pedometer counts (set with app 3), bit 2 a dot picture is kept, bits 3-5 the colour (0-7) |
| +1, +2 | the count of apps held; the app on screen (0-24), so the Pokétch reopens on it |
| +3 + N | app N held (0 or 1), N 0-24 |
| +0x24 | the pedometer's steps, u32, back to 0 past 99,999 |
| +0x28 | the alarm: bit 0 on, bits 1-5 the hour, 6-11 the minute |
| +0x2A, 120 bytes | the dot artist's picture |
| +0xA4, +0xA8 | the calendar's marked days (bit day - 1) and its month |
| +0xA9, 12 bytes | the marking map's six marks, (x, y) bytes |
| +0xB8, 96 bytes | the Pokémon history: twelve records of species, icon value and form |

The memo pad, calculator, counter, kitchen timer, stopwatch, coin toss and roulette keep nothing. Apps come in story
order: 0 from a new game; 1, 3 and 4 with the Pokétch in Jubilife; 2, 12, 13 and 15 from the Pokétch Co.; the others
from scripts in their zones (the explainer's table). 23 and 24 come only by Mystery Gift (`guess`), which the engine
does not play. No app is ever taken away.

## The simulation

- The section's data is one struct in the saved state (`script::watch::Watch`), read from and written to the save with the
  rest. It is `ScriptState::watch`, in `src/script/watch.h`: the scripts change it (305-308), and the
  script layer sits below the simulation. The save keeps the section's bytes as they
  are (`formats::Save::watch`, block 0 + 0x1160); `script::watch::readSection` reads them, refusing bytes the game never
  writes, and `writeSection` writes the fields back over them, keeping the bytes it does not know.
- The pedometer counts in the field's step: each step that starts no trigger's script, while bit 1 is set
  (`confirmed`, harness check c below).
- What the player does on the Pokétch that the game saves (paging, the pedometer's reset, the alarm, the dot artist,
  the calendar, the marks, the colour) and what draws from the shared random numbers (coin toss, roulette, the
  friendship checker) reaches the simulation as a request through `Game`, as the menus' choices do, so a run replays.
  What keeps nothing (the calculator's sum, the counter, the timers) is the panel's own and never in the state.
- Paging goes to the next held app above (24 wraps to 0) or below (0 wraps to 24); with one app it stays. The DS's
  lower side button is next and the upper previous (`confirmed`, harness check a below).

## The panel

- In play (`apps::PoketchView`, `pt_play_window.cpp`): once 305 has given it, Watch shows the panel, then gives it
  focus, then hides it; the panel steps with each field frame, and while it has focus the presses are its own and
  the player stands. What the game keeps changes through `Game::changeWatch`; the coin toss, the friendship checker
  and the roulette draw through `Game::watchDraw`, from play's twister, which play saves.
- 305's change (`apps::PoketchFade`): on the DS, while 305 holds its script, the lower screen darkens by a brightness
  decrease, in 16ths by the frame from 305's: 0, 0, 0, 8, 8, 16 for seven frames, 12, 12, 8, 8, 4, 4, then none; the
  Pokétch's layers come on at frames 8 and 13 (`confirmed` by `tools/harness/poketch_given.py`). A panel given in
  play is hidden for the first five field steps, then shows whole and darkened by the same steps; one the game
  started with shows at once. The DS's old lower screen is not drawn, and the panel shows only when Watch has shown
  it.
- A panel at the picture's right side over the field, `kPoketchWidth` by `kPoketchHeight` DS pixels from
  `kPoketchTop` down, in the engine's own style; the app names from bank 457 at run time. The digital watch shows the
  hour and minute in seven-segment digits of our own.
- The calculator (1) adds, takes away, multiplies and divides whole numbers of up to ten digits, left to right, and
  shows E past that or on dividing by 0 until C; this is our own, not compared with the game's. The memo pad (2) is a
  40 by 32 dot drawing with a pen, an eraser and CLEAR: the mouse draws while its button is held over it; with focus,
  Up from the buttons puts the keys on the drawing, where the directions move the pen and Confirm draws. The analog
  watch (11) is a dial with twelve marks and its hour and minute hands.
- The friendship checker (5) lists the party; a press on a member shows its mood as marks, by seven bands of
  friendship (edges 1, 35, 70, 150, 200, 255; `likely`, `~/pt-explainer/out/poketch-apps-2.txt`). The counter (10)
  counts one a press, 9,999 back to 0, and starts at 0 when paged to. The coin toss (14) shows the game's last toss.
- The Day-Care checker (8) shows the Day Care's Pokémon with their levels, and EGG when one waits. The Pokémon history
  (9) shows its twelve records' species in two columns. The link searcher (13) looks for players by wireless, which
  the engine does not have, so it says no one is nearby. The calendar (16) shows the clock's month in weeks from
  Sunday, today outlined and the marked days filled; a press on a day asks the game to mark or unmark it
  (`PoketchAsk::markDay`), which keeps the marks and clears them first for another month. The roulette (18) turns an
  arrow: started, it speeds up by 0x150 a step to 0x3000 (of 0x10000 a turn); stopped, it asks the game for its one
  draw (`PoketchAsk::stopSpin`), holds at most 0x1A00 for the draw's low three bits in steps, then slows by 0x50 a
  step to rest (`likely`). It turns while it is the app shown, as on the DS.
- The dot artist (17) is 24 by 20 dots in four shades, kept in the section at two bits a dot, dot n = row x 24 + column
  in byte n / 4 from the lowest bits (`likely`, `~/pt-explainer/out/poketch-apps-3.txt`). A press asks the game to
  take a dot to its next shade (`PoketchAsk::dot`); held, the mouse changes each dot once as it comes onto it, and
  again only on a fresh press. Until the game keeps a picture it starts from one of its own (overlay 31), which the
  panel does not draw yet.
- The kitchen timer (20) sets each of its four digits with its own up and down button, each wrapping alone (so at
  most 99:59); GO starts and stops it, RESET clears what is left. It counts 60 steps a second, where the DS counts
  real time, and rings at 0; its sounds (start, ring) are not played yet.
- The move tester (15) steps a move's type and a target's two types (the second may be none) through the game's list
  of types, with arrows, and shows the result from its own chart: no effect if either type is immune, else normal
  moved by each type's step (a quarter to four times). The list and the chart are in overlay 43 (`likely`); the game
  gives them to the panel. The trainer counter (19) is the Poké Radar's chain counter: the chain now and the three
  best chains (species and length) from save section 25. The matchup checker (22) takes two party members and shows
  the Day Care's rule for them as 70, 50, 20 or 0 percent, which the game works out.

- The dowsing machine (6) draws the tiles round the player, x -7 to 7 and z -7 to 6. A touch on a tile (a click, or
  Confirm at the cursor) marks the hidden items not yet taken within reach of it, at most 8: 8, 24 or 48 pixels at 11
  a tile, by the item's size (`likely`, `~/pt-explainer/out/poketch-apps-2.txt`). The field gives the items. The
  berry searcher (7) draws the plots with a ripe berry and the player as points, scaled from the DS's lower screen,
  each point once and at most 64; the field gives the points (the plots' table is in overlay 48). Neither keeps
  anything.

- The color changer (21) shows the eight colour sets of `poketch.narc` member 0 as swatches, each its set's first
  row's colours 1-4, and frames the one kept; a press asks the game to keep that one (`Change::colour`, bits 3-5 of
  the section's first byte). The panel's face takes the kept set, as the DS's does: its face colour is the set's entry 4
  and its ink entry 1 (both seen on the DS), its two middle shades entries 15 and 8 (a `guess`); the case keeps the
  engine's colours ([poketch-art.md](../re/poketch-art.md), The colours).

- The marking map (12) draws the ROM's map (`poketch.narc` members 115 and 117, every entry in palette row 0) at a
  third of the DS's size in the kept colour set, with the six marks over it. The mouse picks up the mark within 3
  pixels of a click and carries it while held; with focus, Left and Right choose a mark, Confirm picks it up, the
  directions move it 6 DS pixels and Confirm drops it. A drop asks the game to keep the place (`Change::mark`); the
  DS writes the marks when the app closes. The player's block shows as a red square, at overlay 25's place for it
  (outdoors the player's, elsewhere the escape point's: `Game::overworldTile`), and each fixed marker shown by its
  variable as a grey one ([poketch-art.md](../re/poketch-art.md), The marking map's places). The roaming Pokémon's
  dots are drawn at their zones' places from `PoketchText::roamerZones`, which play does not fill yet: play makes no
  roamers (O148) and does not yet read a loaded save's records. The marks', markers' and dots' own sprites (members
  118-120) are drawn as squares of our own, and the player's square does not blink.

Random numbers: on the DS the coin toss draws once from the shared generator per toss (heads or tails from bit 0),
and the friendship checker draws a pair per member when it opens, one when a touched picture is let go and one when a
picture's hop ends, only to move its pictures (`likely`). The panel asks the game for those draws (`PoketchAsk::toss`,
`PoketchAsk::draws`), so a run replays; the game makes the opening pairs when it pages to the checker. Our pictures do
not hop, so the hop pairs are not drawn, and a run that leaves the checker shown draws less than the DS (an open
item once it is in play). The pedometer (3)
  shows the steps in five digits over RESET, which asks the game to set them to 0. The Pokémon list (4) shows each
  member's name (EGG for an egg), an HP bar coloured by what is left (half or less, a fifth or less: our own
  thresholds) and a mark for a held item. Each app's face, buttons and press are one entry of a table by app number
  (`poketch_parts::appPanel`). The field goes on while it is open, as on the DS.
- New actions: `watch` (P; back + west) shows it, gives it focus and hides it; `watchnext` and `watchback`
  (period and comma; back + right and left shoulder) page. The panel is not open in battles, menus or the controls screen.
- An app that is touched on the DS is worked by the mouse over its buttons, and by keys and the pad through focus:
  `watch` while it is shown gives it focus (directions move a cursor over its buttons, `confirm` presses, `cancel`
  gives focus back to the field, where the field takes no input while the panel has it); `watch` with focus hides it.
- Each app has a screen (state and input) and a view (drawing), in `src/apps/poketch_*`, with one handler per app in
  a table, never a chain on the app's number.

## Order of work

1. `script::watch::Watch` in the state and the save, the pedometer, paging by request; harness checks a and c below.
2. The panel with the digital watch (0), and its actions.
3. The Jubilife apps: calculator (1), pedometer (3), Pokémon list (4); then the others by the story's order.

Each step lands with its tests and the README count (apps working, of 23).

## Harness checks

Both run by `tools/harness/poketch_checks.py` (about 1 min), which gives the Pokétch by 305 and 307 in the test-bed
script and reads section 5 at RAM 0x0227F310:
- a. With apps 0, 1, 3 and 4 held, touching the lower side button five times shows 1, 3, 4, 0, 1 at +2, and the upper
  one 4, 3, 1, 0, 4: `confirmed`.
- c. With app 3 held, one step down onto Iron Island's lift trigger (zone 291, (11, 23)) counts 1 at +0x24 while its
  variable keeps it off and 0 while it runs its script; three plain steps count 3: `confirmed`.
