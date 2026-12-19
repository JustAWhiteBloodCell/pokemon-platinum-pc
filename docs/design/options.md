# Options

The field menu's OPTIONS entry opens the options screen. What the game stores and draws is
[re/options.md](../re/options.md); this page says what the engine does of it.

## The word

`sim::options` reads and writes the save's options word (block 0 + 0x64): `fromWord` gives the six settings, a value
past its row's count read as the row's last; `toWord` packs them and keeps bit 15. `letterFrames` gives the wait
between letters for a text speed. Tested in `tests/options_test.cpp`.

`formats::Save::options` carries the word in the save. Play keeps it in `script::ScriptState::options`: a new game
starts at 0x0001, `startFromSave` takes the save's, `Game::saveBytes` and `Game::liveSave` write it back, and the
engine's own state saves and loads it.

## The screen

`src/apps/options_screen.*` steps and draws the screen as a 256 × 192 picture. Tested in
`tests/options_screen_test.cpp`.
- Up and Down move between the rows, Left and Right change the setting; both wrap.
- B, or A on CLOSE, leaves: at once with nothing changed, else after the question, which prints at the chosen text
  speed. YES keeps the changes; NO or B drops them.
- The help line is drawn in the frame the frame row shows.
- Sounds: 0x5DC for each move, change and answer and for leaving unchanged; YES adds 0x61B.
- Not the game's: item (Y, Q) asks for the engine's controls screen ([controls.md](controls.md)), outside the
  question, and changes nothing here. `FieldMenus::setControlsHint` puts a hint saying so at the right end of the
  title's bar; with no hint the picture is the game's.

`FieldMenus` opens it on OPTIONS, over the whole screen. When it closes with YES, `stepMenusInPlay` gives the new word
to `Game::setOptions`. `tests/field_menu_screens_test.cpp` (`optionsInPlay`) opens it in play, compares the picture, and
keeps and drops a frame change.

## What play uses

- **Frame**: the field's message box is drawn in the chosen frame (`PlayDrawing` reads the 20 frames' art).
- **Text speed**: the field's messages print letter by letter at the chosen speed, and A or B speeds them as in the
  game (`Game::step`; re/options.md, Text speed in the field). Tested in `tests/play_test.cpp` (`textSpeed`)
  against the harness's frames.
- **Battle style**: under SHIFT, play's battle screen asks whether to switch when a trainer sends in its next
  Pokémon (battle-view.md, Battle style); under SET it does not.
- **Button mode** does nothing on a PC (pc.md, R3): the controls are rebindable. The screen keeps it in the save.
- **Battle scene**: OFF shortens each move by its animation in play's battles, a status move's further (battle-view.md,
  Battle scene).
- **Sound**: MONO puts every voice at the centre (play-audio.md, Mono).

The README's Options row counts the six settings above as done, button mode among them, since doing nothing is its
intended behaviour on a PC.

## Checking

`tools/harness/options_picture.py` opens the screen in the game and compares the upper screen with the picture from
`options_screen_view --word W --keys K` for the same keys: 0 pixels differ in 11 runs (re/options.md).

## Not done

See O101: the settings play does not use, the pass's phase after a long load, the live sound and button changes on the screen itself, and the frame of
the field's box checked against the game only through the options screen's help line.
