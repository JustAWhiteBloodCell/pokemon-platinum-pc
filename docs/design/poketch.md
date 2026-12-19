# The Pokétch

The Pokétch on the PC (pc.md R2, controls.md, The PC interface): what the game keeps, what the simulation does with it,
and the panel that shows it on the one picture. In part built: `sim::watch` (apps, paging, the pedometer;
`watch_test`) and the panel's screen and picture with the faces of apps 0-4 and 11 (`apps::stepPoketch`,
`apps::poketchPicture`; `poketch_screen_test`), not yet reachable in play: the state, the save and play's step do not hold them yet. The Controls row counts the Pokétch as one of its
seven parts; it is done when the panel and the 23 apps a game without gifts can hold (0-22) work with the keyboard, the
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

- The section's data is one struct in the saved state (`sim::Watch`), read from and written to the save with the
  rest (closes O91). `ScriptState::watch` and `watchApps` move into it.
- The pedometer counts in the field's step: each step that starts no trigger's script, while bit 1 is set
  (`likely`; harness check below).
- What the player does on the Pokétch that the game saves (paging, the pedometer's reset, the alarm, the dot artist,
  the calendar, the marks, the colour) and what draws from the shared random numbers (coin toss, roulette, the
  friendship checker) reaches the simulation as a request through `Game`, as the menus' choices do, so a run replays.
  What keeps nothing (the calculator's sum, the counter, the timers) is the panel's own and never in the state.
- Paging goes to the next held app above (24 wraps to 0) or below (0 wraps to 24); with one app it stays.

## The panel

- A panel at the picture's right side over the field, `kPoketchWidth` by `kPoketchHeight` DS pixels from
  `kPoketchTop` down, in the engine's own style; the app names from bank 457 at run time. The digital watch shows the
  hour and minute in seven-segment digits of our own.
- The calculator (1) adds, takes away, multiplies and divides whole numbers of up to ten digits, left to right, and
  shows E past that or on dividing by 0 until C; this is our own, not compared with the game's. The memo pad (2) is a
  40 by 32 dot drawing with a pen, an eraser and CLEAR: the mouse draws while its button is held over it; with focus,
  Up from the buttons puts the keys on the drawing, where the directions move the pen and Confirm draws. The analog
  watch (11) is a dial with twelve marks and its hour and minute hands. The pedometer (3)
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

1. `sim::Watch` in the state and the save, the pedometer, paging by request; harness checks a and c below.
2. The panel with the digital watch (0), and its actions.
3. The Jubilife apps: calculator (1), pedometer (3), Pokémon list (4); then the others by the story's order.

Each step lands with its tests and the README count (apps working, of 23).

## Harness checks to run

- a. With apps 0, 1, 3 and 4 held, each side button logs +2 going 0, 1, 3, 4, 0 one way and back the other; which
  button is next is a `guess` until then.
- c. With app 3 held, a step that starts a coordinate trigger leaves +0x24 as it was.
