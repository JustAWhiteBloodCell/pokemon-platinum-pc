# Controls, and the PC interface that replaces the lower screen

How the player's presses become the step's input ([pc.md](pc.md) R3), and an outline of the interface that takes the
lower screen's place (R2). The first part is built (`src/input/`, `pt_controls`, `pt_view`); the second is a design
only, for the `ui` module when it starts.

## Actions

The player does **actions**, not DS buttons. The game's: `up`, `down`, `left`, `right`, `confirm` (the DS's A),
`cancel` (B), `run` (B held while walking on the DS; a separate action here), `menu` (X), `item` (Y, the registered
item). The engine's: `faster`, `slower` (speed 1x to 10x, R1), `screens` (one screen or both), `mode` (Accurate or
Enhanced), `drain` (the HP bar's drain), `save` and `load` (the engine's state), `quit`, `fullscreen`. More come with the interface below (for example the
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
pressed while it is held is its own control, `pad:back+start`, and does not do the button's own action. Back alone
does nothing by default.

A control does one action at most, so no press means two things; an action may have any number of controls.

| Action | Keyboard | Gamepad |
|---|---|---|
| up, down, left, right | arrows, W A S D | the pad, the left stick |
| confirm | Z, Space, Return | south |
| cancel | X, Backspace | east |
| run | Left Shift | west |
| menu | Tab | start |
| item | Q | north |
| faster, slower | ], [ | right and left shoulder |
| screens | F2, V | back + left on the pad |
| mode | F3, M | back + right on the pad |
| drain | F4, H | back + north |
| save, load | F5, F9 | back + up, back + down on the pad |
| fullscreen | F11 | back + south |
| quit | Escape | back + start |

Checked with a gamepad alone: `pt_play --pad` holds a virtual gamepad's buttons (SDL announces it as any other), so its
input goes the way a real pad's does. With the defaults and a save on Route 201 it took the title and CONTINUE with
south, opened and closed the field menu with start and east, walked into a wild battle with the pad's left and right,
and quit with back + start; run with SDL's offscreen video. Not checked on a Steam Deck.

With `--pad`, `pt_play` writes its lines as they come (the title, CONTINUE or NEW GAME, the field, the credits' end,
each with its poll), so a script that reads them needs no `stdbuf`. Do not wrap the build of `tools/check.py` in
`stdbuf`: it preloads a library, and that build (with AddressSanitizer) then stops at once with "ASan runtime does not
come first in initial library list" on stderr, which looks like a run that hangs.

A laptop's F row often needs Fn, so screens, mode and drain also have a letter. On a Steam Deck (Steam sets
`SteamDeck=1`) the window starts filling the screen; elsewhere it opens at 1024 x 768, made smaller with the same
shape on a display whose usable part is smaller.

The mouse has no default bindings yet: it is for the interface below, which points at things.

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

`pt_controls list | bind ACTION CONTROL | unbind CONTROL | reset` changes it until the interface has a page for it
([O28](../open-items.md)). Binding a control takes it from the action that had it, and says so.

## The PC interface (design, not built)

The DS's lower screen is not shown (R2). What it carried becomes interface over the one picture, drawn by `ui` in the
engine's own style, at the window's resolution, never stretched DS pixels. Everything is reachable three ways:
keyboard, mouse and gamepad; touch-only things of the game get an action or a click. What each screen shows is read
from the game's state, never from the lower screen's picture.

- **Battle commands.** Fight, Bag, Pokémon and Run as a menu in a corner over the battle; moves as a list with type,
  PP and the game's effectiveness text where the game shows it. Directions move the choice, `confirm` and `cancel`
  as on the DS; the mouse clicks an entry; number keys pick a move directly.
- **The Pokétch.** A panel at the side, shown and hidden with its own action, its apps paged with two more; the
  apps that are touched (counter, memo, dowsing) get clicks and keys. The field goes on while it is open, as on the DS.
- **Party, bag, Pokédex, boxes, the trainer card.** Windows over the field, one at a time, keyboard first: lists move
  with directions, tabs (bag pockets, box pages) with left and right, sorting and moving by drag with
  the mouse. The game's rules for what can be done where stay the game's; the window only lays them out.
- **Text and choices.** Dialogue stays in the game's box on the main picture; yes/no and multiple choice prompts that
  the game puts on the lower screen move beside the box.
- **Engine.** Speed, render mode, screens and saves in a small overlay; a controls page that rebinds by pressing the
  new control, replacing `pt_controls`.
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
