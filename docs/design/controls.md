# Controls, and the PC interface that replaces the lower screen

How the player's presses become the step's input ([pc.md](pc.md) R3), and an outline of the interface that takes the
lower screen's place (R2). The first part is built (`src/input/`, `pt_controls`, `pt_view`); the second is a design
only, for the `ui` module when it starts.

## Actions

The player does **actions**, not DS buttons. The game's: `up`, `down`, `left`, `right`, `confirm` (the DS's A),
`cancel` (B), `run` (B held while walking on the DS; a separate action here, and `cancel` held runs too), `menu` (X), `item` (Y, the registered
item), `l`, `r`, `select` and `start` (the DS's buttons of those names; the field reads none of them, and screens
take them as they come). The engine's: `faster`, `slower` (speed 1x to 10x, R1), `screens` (one screen or both), `mode` (Accurate or
Enhanced), `drain` (the HP bar's drain), `save` and `load` (the engine's state), `quit`, `fullscreen`, `controls`
(the controls screen, below). More come with the interface below (for example the
Pokétch panel); a new action lands with its default controls, its name in the file and a test.

`input::Controls` is fed what the platform saw and read once a step:

- `held()`: the actions held now. Movement and `run` are read this way; `input::fieldInput` makes the field step's
  `sim::FieldInput` from them (up is -z; opposite directions cancel; which of two axes wins is the field's rule).
- `takePressed()`: the actions pressed since the last read, held or not now, so a press shorter than a step is seen
  once. Menus and the engine's actions are read this way.
- When the window loses focus every control is let go (`releaseAll`), since releases while it is away are never seen.

Input is not simulation: only `sim::FieldInput` (and later the battle's and menus' inputs) enter the step, so a
recorded input sequence replays the same with any bindings.

## Controls and bindings

A control is a key, a mouse button, a gamepad button or a gamepad axis in one direction. Keys are named by SDL's
name for the key's place on a US layout (`SDL_GetScancodeName`), so bindings follow the place, not the letter a
layout prints on it. Gamepad buttons are named by place (`south` is A on an Xbox pad, cross on a PlayStation one).
An axis counts as pressed past 0.5; triggers likewise. Every connected gamepad counts as one ([O27](../open-items.md)).
A gamepad has no F keys, so `back` (select, View on an Xbox pad, the Steam Deck's ⧉ button) is a modifier: a button
pressed while it is held is its own control, `pad:back+start`, and does not do the button's own action. Back alone,
`pad:back`, is pressed as it is let go, if no chord was made while it was held, and is never held: by default it
opens the controls screen, and back + start quits without opening it.

A control does one action at most, so no press means two things; an action may have any number of controls.

| Action | Keyboard | Gamepad |
|---|---|---|
| up, down, left, right | arrows, W A S D | the pad, the left stick |
| confirm | Z, Space, Return | south |
| cancel | X, Backspace | east |
| run | Left Shift | east held (cancel held runs, as the DS's B held does) |
| menu | Tab | west |
| item | Q | north |
| l, r | E, R | left and right shoulder |
| select | Right Shift | left stick pressed |
| start | C | start |
| faster, slower | ], [ | right and left trigger |

The pad follows the explainer's reading of what the game reads (`likely`, `~/pt-explainer/out/steam-deck-controls.txt`):
the game opens the field menu with X, not Start, and running is B held, so the menu is on west, start and the
shoulders are the DS's own Start, L and R, and the speed controls move to the triggers.
| screens | F2, V | back + left on the pad |
| mode | F3, M | back + right on the pad |
| drain | F4, H | back + north |
| save, load | F5, F9 | back + up, back + down on the pad |
| fullscreen | F11 | back + south |
| rewind: the [time machine](time-machine.md) | F6 | back + right stick pressed |
| quit | Escape | back + start |
| controls | F1 | back alone |
| move1 to move4 | 1 to 4 | none |
| watch, watchnext, watchback | P, period, comma | back + west, back + right and left shoulder |

Checked with a gamepad alone: `pt_play --pad` holds a virtual gamepad's buttons (SDL announces it as any other), so its
input goes the way a real pad's does. With the defaults and a save on Route 201 it took the title and CONTINUE with
south, opened and closed the field menu with start (the menu's pad button then) and east, walked into a wild battle with the pad's left and right,
and quit with back + start; run with SDL's offscreen video. Not checked on a Steam Deck.

With `--pad`, `pt_play` writes its lines as they come (the title, CONTINUE or NEW GAME, the field, the credits' end,
each with its poll), so a script that reads them needs no `stdbuf`. Do not wrap the build of `tools/check.py` in
`stdbuf`: it preloads a library, and that build (with AddressSanitizer) then stops at once with "ASan runtime does not
come first in initial library list" on stderr, which looks like a run that hangs.

A laptop's F row often needs Fn, so screens, mode and drain also have a letter. On a Steam Deck (Steam sets
`SteamDeck=1`) the window starts filling the screen; elsewhere it opens at 1024 x 768, made smaller with the same
shape on a display whose usable part is smaller.

The mouse's one default binding is its right button to `cancel`, which backs out of the screens it works; the left
button is the interface's pointer below, which points at things.

## The bindings file

`controls.txt` in the player's configuration folder (`user::configDirectory`, D16): one line an action,
`action = control, control`, `#` starts a comment, and controls are written `key:Z`, `key:Left Shift`, `mouse:left`,
`pad:south`, `axis:leftx-`. Controls are separated by a comma and a space, so `key:,` can be bound.

- No file: the defaults. An action the file names has the controls it lists, none if none (`drain =`). An action it
  does not name, as in a file written before the action existed, has its defaults, less any the file binds to
  another action.
- A file that does not parse is refused whole, with its line number. `pt_view` then plays with the defaults and says
  why, so a broken file never locks the player out; `pt_controls` refuses to change it until `pt_controls reset`.
- It is written beside its place and renamed into it, so a write cut short leaves the old file.

`pt_controls list | bind ACTION CONTROL | unbind CONTROL | reset` changes it too. Binding a control takes it from
the action that had it, and says so.

## The controls screen

`controls` (F1; `back` alone on a pad) is to open it from anywhere in `pt_play`: the title, the field, a battle, a menu.
While it is open it has every press and the game waits; `quit` (back + start, Escape) still quits.
`apps::ControlsScreen` steps it and `apps::ControlsView` draws it and saves; `pt_play`'s title, intro and field loops
each have one. On the Options screen, item asks for it too, and a hint at the title bar's right end says so
([options.md](options.md)). It is drawn in the engine's own colours with the ROM's font, at twice the DS's density over
the whole picture: not the game's, so it is the same in every scene. The font is known to have letters, digits and space
only, so key names with other characters are written as words ("Right bracket") and the D-pad as "D pad".

- **Left:** a pad in the Xbox layout, which a Steam Deck shares (A, B, X, Y; L1, R1, L2, R2; View and Menu; the
  sticks and the D-pad), the chosen action's buttons lit; below it, every control of that action in words ("A",
  "D pad up", "View with Menu", "Left stick up", "Right bracket"), what the last press did, and the keys of the page.
- **Right:** a row an action, with its first key and its first pad control, then Reset to defaults and Done.

Up and down choose a row. `confirm` on an action waits for a control: the next one pressed, on any device, is
bound to it (`input::Controls::takeLastPressed`), taken from the action that had it, and the line says so ("Down: Q,
taken from Item"). While waiting, the screen's own control stops waiting with nothing changed, and quit's quits.
`item` clears the row's action. `confirm` on Reset puts back the defaults; Done, `cancel` and `controls` close it.
A change that would leave up, down, confirm, cancel or controls with no key, or with no pad control, is refused with
a line saying which, so the screen can always be worked and left with the keyboard or the pad alone.

Each change goes to the input at once and to `controls.txt` (`input::storeBindings`), so `pt_controls` and the file
stay the source; with no configuration folder it is kept until the game ends and the line says it was not saved. A
file that did not parse (the game then plays with the defaults) is written anew by the first change.

`back` alone is pressed as it is let go, if no chord was made while it was held: back + start quits and does not
open the screen.

Checked with `pt_play --pad` (SDL's offscreen video, a fresh configuration folder): on the title, back opened it,
D-pad down and south chose Down, west bound it (taken from Run) and `controls.txt` held `pad:west` under down; in the
field (`--zone 3`) back opened it and east closed it, and on the Options screen north (item) opened it over the menu;
in a wild battle on Route 201 (a save with a party, walked into the grass) back opened it at poll 2002, a rebind was
saved, east closed it at 2121, and the battle then took the presses; back + start quit. Not checked on a Steam Deck
or a real gamepad ([O28](../open-items.md)).

`controls_screen_test` steps it: moving, binding the next control and the line saying where it was taken from, the
screen's own control and quit's while waiting, the refusals, clearing, reset and closing, the words, and the pad's
buttons lit for the chosen action.

## The PC interface (in part built)

The DS's lower screen is not shown (R2). What it carried becomes interface over the one picture, drawn by `ui` in the
engine's own style, at the window's resolution, never stretched DS pixels. Everything is reachable three ways:
keyboard, mouse and gamepad; touch-only things of the game get an action or a click. What each screen shows is read
from the game's state, never from the lower screen's picture.

The README's Controls row counts the seven parts below, each done when it works as its paragraph says, with the
keyboard, the mouse and the pad. All 7 are done: the engine's controls screen, names, the touches the game asks
for, battle commands, the party, bag, Pokédex, boxes and trainer card, text and choices (below), and the Pokétch:
its panel in play and its 23 apps, each with a test (`poketch_screen_test`, `watch_test`, `play_saves_test`),
paging and the pedometer checked on the DS ([poketch.md](poketch.md), Harness checks); its face takes the color changer's
colours, and the marking map shows the player (O91 has what is left). None is yet checked with a real mouse in a window.

- **Battle commands.** Fight, Bag, Pokémon and Run as a menu in a corner over the battle; moves as a list with type,
  PP and the game's effectiveness text where the game shows it. Directions move the choice, `confirm` and `cancel`
  as on the DS; the mouse clicks an entry; number keys pick a move directly.

  How (built): the window gives each step a **pointer** beside the actions (`input::Pointer`): where the mouse is
  over the picture, as a fraction of the letterboxed picture's width and height (none outside it or in another
  window), whether it moved, whether its left button went down in the step and whether it is held. With both screens shown (pc.md, the
  dual-screen setting) the pointer is not taken. A screen that takes the mouse turns the fraction into
  its own picture's pixels and hit-tests the entries it draws, by the same named rectangles its view draws them at.
  The pointer is not an action and is not rebound; the left button keeps its bindings too, so a click over nothing
  does what `confirm` would only if the player bound it. Four actions, `move1` to `move4`, bound by default to the
  keys 1 to 4 and to no pad control, pick a move. In the battle menus, a click on a command or a move puts the cursor
  there and confirms it, as moving there and pressing `confirm` would; a number key on the commands or the moves picks
  that move as Fight then the move would, and does nothing where the move is empty or has no PP (a move the double
  battle does not play opens the moves and stops there, as `confirm` on it would). The Great Marsh's commands take
  no move key. Moving the mouse over an entry moves the cursor there; a mouse that stays still leaves the cursor to
  the keys. The entries are hit by the rectangles the view draws them in (`battle_parts::EntryGrid`). The simulation sees only the choice the menu makes, as with
  keys, so a battle played by mouse and one played by keys to the same choices give the same state. Single and double
  battles both take it; the target grid takes clicks too. Checked by `battle_screen_test` (`pointing`, and the double
  battle's in `doubles`) on synthetic data; not checked with a real mouse in a window.
- **The Pokétch.** A panel at the side, shown and hidden with its own action, its apps paged with two more; the
  apps that are touched (counter, memo, dowsing) get clicks and keys. The field goes on while it is open, as on the DS.
- **Party, bag, Pokédex, boxes, the trainer card.** Windows over the field, one at a time, keyboard first: lists move
  with directions, tabs (bag pockets, box pages) with left and right. The game's rules for what can be done where
  stay the game's; the window only lays them out.

  How (built): `FieldMenus` takes the step's pointer and gives it to the open screen, which turns it into the presses
  a touch there stands for, by the places it draws things at (`apps::pointing`: spots, a menu window's rows, a click
  that goes on past a message); the simulation sees only the presses. Moving over an entry moves the cursor, a click
  also presses Confirm, and the right mouse button is `cancel` by default. Each screen's own page says what its
  clicks do: the trainer card (trainer-card.md), the Pokédex (pokedex-screen.md), the bag (pocket-screen.md), the
  party (field-menus.md). The boxes (171's screen): `boxSpotAt` finds the member, slot, button, menu row, YES or NO
  under the pointer, or the chooser's left quarter, middle or right quarter, and `BoxScreen::pointed` moves the
  cursor there and presses Confirm on a click (Left and Right on the chooser's ends); tested in `box_screen_test`
  (`points`). Not built: moving Pokémon by drag; a held mark or item moves by clicks as by keys. Each is tested on
  synthetic input, and in play by `field_menu_test` (`teachByMouse`); not yet with a real mouse in a window.
- **Text and choices.** Dialogue stays in the game's box on the main picture; yes/no and multiple choice prompts that
  the game puts on the lower screen move beside the box.

  Surveyed: the field puts none of its prompts on the lower screen. `tools/harness/lower_screen_prompts.py`
  (`confirmed`) runs a script's message, 62's YES/NO and a choice menu of 64, 66 and 67 from the house state: every
  window the game adds goes through its window adder (0x0201A7E8) on layer 3, the main engine's, and POWCNT1's bit 15
  stays 1, the main engine on the upper screen (GBATEK). The explainer's reading (`likely`): all the field's message,
  sign, YES/NO, choice and list windows (the PC's menus and the tutors' lists among them) are on layer 3; the only
  field window on the lower screen is the Underground radar's message box, which asks nothing. Screens of their own
  (the Wi-Fi Club, the globe, trades, battle videos) are not the field's prompts and are not counted here.

  How (built): the prompts are drawn beside the box as the game draws them on the upper screen
  ([field-menus.md](field-menus.md), Script menus), and the mouse works on them there (`apps::ScriptPointer`,
  src/apps/pointing_script.h). A script's cursor moves only on a direction pressed, so the pointer gives the field's
  step what the keys would: moving over a row of the YES/NO or of a menu (72's columns and 68's list included) aims
  the cursor there, and the step presses a direction toward it every other step; a click also presses A once the
  cursor is there. While a message is open with no menu, a click presses A. A direction from the keys drops the aim.
  A click on the Pokétch's panel is the panel's alone. Tested in `pointing_test` (`scriptPrompts`) on synthetic
  script states, and in play in `time_machine_replay_test`: the save script's NO, by the mouse alone.
- **Engine.** Speed, render mode, screens and saves in a small overlay; the controls screen (above) rebinds by
  pressing the new control.
- **Names.** Built: the naming screen ([intro.md](intro.md)) takes letters, digits and space typed on the keyboard,
  in the system's layout, beside the game's grid, which directions, `confirm`, `cancel`, `menu` (OK) and `item` (next
  page) still work. While it is open, the keys that type are not bound to actions; arrows, Return, Backspace and Tab are.
- **Touches the game asks for.** Built: Rowan's Poké Ball in the intro ([intro.md](intro.md)) takes `confirm`, which
  goes on as the touch on the ball does.
  The phrase screen's mode buttons (command 782, [field-menus.md](field-menus.md)) take `menu`, which switches
  between GROUP MODE and ABC MODE as touching the other button does; ABC MODE's letters take no key yet (O162).
  The autograph screen (command 299, [field-menus.md](field-menus.md)) is drawn by a pen the pad moves 2 pixels a
  frame; `confirm` held touches where it is and `menu` touches DONE.
- **Mouse in the field.** Not for walking (the game is grid-based and the DS has no pointer there); only for the
  panels and windows.

Open before building: which game states correspond to each lower-screen screen (an RE question per screen, in
`docs/re/`), how the game's menus are driven so the windows can drive them the same way (likely by the same inputs
the DS buttons give, so the simulation does not change), and how text is laid out at the engine's resolution.
