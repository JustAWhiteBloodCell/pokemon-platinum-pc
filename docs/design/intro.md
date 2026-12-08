# Intro

The screens between NEW GAME and the bedroom, drawn from the player's ROM. The game's behaviour is in
[re/intro.md](../re/intro.md). Rowan's talk is `src/apps/intro_screen.*`; the naming screen, which the talk opens
for the player and the rival, is `src/apps/naming_screen.*`.

## In play

NEW GAME on the main menu runs Rowan's talk, with the naming screens inside it, and starts the new game with the
chosen look and names ([new-game.md](../re/new-game.md)). `--name` (with `--rival` and `--girl`) skips the talk, and a
new game without a window needs it. The frames the talk ran are added to the title's for the new game's frame
counters. CONTINUE takes the look from the save's gender unless `--look` is given.

## Rowan's talk

The talk is a list of steps in the game's order (re/intro.md, Talk): lines of bank 389, the info menu, the ball, the
choice of look, the YES/NO menus, the player's naming screen and the rival menu. A page prints a letter at a time, faster
while Confirm is held, and Confirm turns it once it is out; Cancel on a YES/NO is NO. Rowan's first coming in fades
the screen in from black before his line ([re/intro.md](../re/intro.md), Timing). Each later change of figure takes
its frames (re/intro.md, Figure changes): `IntroTalk::change` counts them while the old figure fades out and the new
one fades in, presses wait, and the next line begins so that its first letter falls on the game's frame. A Show step's
`before` and `after` hold the closing's and Rowan's longer waits. The ball, a touch in the game, takes Confirm ([controls.md](controls.md)). In the choice of look Left
and Right move between the boy and the girl. Our picture is the game's top screen: the background, the figures, the
field's message box with the names in its buffers, and the menus at the top left; the bottom screen is not shown.

Each frame the talk says what it asks to be heard ([re/intro.md](../re/intro.md), Sound): `IntroTalk::sounds` holds
0x5DC for a page's press, a cursor move, a menu's choice or a change of look, and the ball's 0x706 on its frame 23;
`musicStarts` is set 6 frames after line 0's last press (sequence `kTalkMusic`), `musicFades` 4 frames after line 30's
(`kMusicFade` frames, `AudioCue::fadeOut`), and `cry` is 427 on the ball's frame 127. `intro_test` checks them. Play
does not hear them yet: pt_play's talk has no audio, and no cry is played anywhere (O82).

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

- The talk: `tools/harness/intro_talk.py ROM ENGINE_DIR` checks the line order and the end, and compares the game's
  top screen with the pictures `tests/intro_test.cpp` writes (`PT_INTRO_PICTURES=DIR`) at four points: line 0, the
  info menu, the rival menu and the rival's YES/NO. 0 pixels differ at 5 bits a colour, but for the two sprites at the
  box's right end and line 0's next-page arrow. `intro_test` walks the whole talk with adventure info, NO, a cleared
  name and a given and a typed rival name.

- The timing: `tools/harness/intro_timing.py ROM` confirms the letters' timing, a held Confirm and the fade that
  `intro_test` steps (`kLetterFrames`, `kFadeDelay`, `kFadeStep`, `kFadeFrames`); the pictures of a page part
  printed and of the fade are not compared with the game.

- The figure changes: `tools/harness/intro_changes.py ROM` confirms the change from a menu's press and from a line's
  (YES to Rowan, line 30 to the closing). `intro_test` steps the same changes: the rival from line 27's press to line
  28's first letter (86 frames), and the rival's YES to line 30's (145). The fading pictures are not compared.
  With ENGINE_DIR it also compares the closing's four shrink pictures that `intro_test` writes; the test steps the
  closing's start (P + 207 from line 30's last press) and its darkening levels.
- The ball: `tools/harness/intro_ball.py ROM ENGINE_DIR` confirms the flashes, the Pokémon's path and tint, line 19's
  and line 20's first letters and the fade out, and compares six pictures `intro_test` writes (0 pixels differ).
  `intro_test` steps the same frames.

- The prompt box: `tools/harness/intro_naming.py ROM ENGINE_BOX` with `pt_play --message 422,0,0 --picture
  ENGINE_BOX` finds 0 pixels that differ from the game's top screen but for two small sprites at the box's right end,
  which the engine does not draw. `naming_screen_test` checks that the screen's bottom rows are that picture.
- The keys: the test reads them from the ROM and checks the capitals, small letters and digits; the harness checker
  finds each page's rows in the game's live grid.
- Not checked: the windowed flow from NEW GAME through the talk into the bedroom, and typing through SDL's text input,
  by hand or by a run; the choice of look, NO on a YES/NO and the control info branch against the game.

## Not done

Talk (O82): the box leaves at once as the first fade starts. A figure change counts from P + 5 after a line's
press, where the game takes 4 or 5 frames by the press's frame parity. The fading figure's colour mix is our guess
(re/intro.md, Figure changes). The letters' timing is line 0's for every line (re/intro.md, Timing).
The talk's sound is decided but not heard in play, and no cry is played (O82). The bottom screen's ball, the figures' animations, the faded figure in the choice of look and the chosen figure's
slide are not drawn; the ball's Pokémon is drawn on the top screen with its flashes, fall, hops, tint and fade out. The closing shrinks and darkens the boy as the game does; the girl's steps are
members 46-49 (a `guess`, re/intro.md, The closing), and the bedroom's fade in is not drawn. Control info's touch tests are skipped.

Naming screen: OK with no name stays on the screen: the game's given names are not picked (O82). Held keys do not
repeat. The two sprites beside the prompt, the player's or rival's picture and the game's tab art are not drawn.
