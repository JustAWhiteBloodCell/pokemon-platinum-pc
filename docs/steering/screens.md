# Screens and views

For `src/apps/`, `src/render/` and `src/assets/`: what the player sees and presses. [code.md](code.md) applies too.

## Split

- **A screen** (`*_screen.cpp`) is a state machine: it takes the step's input and its state, and returns the next
  state and what it asks the game to do. It does not draw.
- **A view** (`*_view.cpp`, or the drawing half of a module) draws from a screen's state and the assets. It changes no
  state.
- **Play** (`play.cpp`) hands control between field, menus, screens and battles. A screen is added to play through
  one entry, not by threading its fields through play.
- **A program** (`pt_*.cpp`) parses options and calls the modules. No game logic in a program.

## Numbers

- Positions, sizes, colours, frame counts and palette slots are named constants at the top of the view, grouped by
  what they place: `kListTop`, `kCursorBlinkFrames`.
- The game's layer, palette and file numbers are named once, next to the asset loader that uses them.

## Matching the game

- A screen's picture is checked against the game's at chosen frames with a script in `tools/harness/`, and the
  pixel difference is stated (`0 px` is the goal). The doc says which frames were compared.
- Timings (fades, blinks, text speed) are frame counts from the harness, named, and tested.
- A screen that is drawn but not yet reachable in play says so in its doc and the README row.

## Handing over

- A screen's results reach play through a struct with named fields, never a tuple.
- Menus that act per entry use a table of entries with handlers, not a chain of index checks.
