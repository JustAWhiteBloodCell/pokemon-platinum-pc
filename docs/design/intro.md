# Intro

The screens between NEW GAME and the bedroom, drawn from the player's ROM. The game's behaviour is in
[re/intro.md](../re/intro.md). The engine has the naming screen: `src/apps/naming_screen.*`. Rowan's talk and the
choice of look are not drawn yet (O82).

## In play

NEW GAME on the main menu runs the naming screen for the player, then for the rival, and starts the new game with
those names ([new-game.md](../re/new-game.md)); the look is the boy's unless `--girl` is given. `--name` (with
`--rival`) skips both screens, and a new game without a window needs it. The frames the screens ran are added to the
title's for the new game's frame counters.

## Our screen

The game puts the keyboard on the touch screen and the prompt on the top screen. The engine shows one screen
([pc.md](pc.md) R2, R3): the lower screen's content becomes our own window, and the top screen's prompt is the game's.

| Part | Where | What |
|---|---|---|
| Name | A window 12 x 2 tiles at (72, 0) | The letters, 12 pixels a slot, and a line under each empty slot |
| Keyboard | A window 28 x 12 tiles at (8, 32) | The button row, then the page's five rows: cells 16 x 16 from the window's (8, 8) |
| Prompt | The field's message box, rows 144-191 | Bank 422's entry, as the game draws it |

The windows are the YES/NO menu's frame and colours ([field-menus.md](field-menus.md)). The tabs show their page's first
key, the current one underlined; BACK and OK are written in the font's capitals. The cursor is a box around its key,
or around the whole item on the button row.

Controls ([controls.md](controls.md)): directions move, Confirm types or uses a button, Cancel deletes, Menu puts the
cursor on OK (the DS's START), Item shows the next page (SELECT). Letters, digits and space typed on the PC's keyboard
go in as the keys with those codes would ([text.md](../re/text.md)), wherever the cursor is; signs come from the grid.
While the screen is open, keys that type a character (and Space) are not bound to actions. The rules are the game's (re/intro.md, Cursor and
keys), and the test (`tests/naming_screen_test.cpp`) steps the sequences the harness recorded.

## Checked

- The prompt box: `tools/harness/intro_naming.py ROM ENGINE_BOX` with `pt_play --message 422,0,0 --picture
  ENGINE_BOX` finds 0 pixels that differ from the game's top screen but for two small sprites at the box's right end,
  which the engine does not draw. `naming_screen_test` checks that the screen's bottom rows are that picture.
- The keys: the test reads them from the ROM and checks the capitals, small letters and digits; the harness checker
  finds each page's rows in the game's live grid.
- Not checked: the windowed flow from NEW GAME through both screens into the bedroom, and typing through SDL's text
  input, by hand or by a run.

## Not done

OK with no name stays on the screen: the game's given names are not picked (O82). Held keys do not repeat. The two sprites beside the prompt, the player's or rival's picture and
the game's tab art are not drawn.
