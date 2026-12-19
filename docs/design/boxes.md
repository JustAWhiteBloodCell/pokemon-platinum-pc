# The PC's boxes

What the game does is in [boxes](../re/boxes.md); this page is how our code does it. Made: the boxes in the saved
state, their rules, command 171, writing them back to the save, and the box screen in play for depositing,
withdrawing, moving Pokémon, moving items and comparing, on a picture of our own. Not made: the game's picture.

## State

`sim::boxes::Boxes` (`src/sim/boxes.h`) is part of `wild::State`, saved with it: the current box and 540 slots. A
slot is one of:

| Slot | Holds |
|---|---|
| empty | nothing |
| `Saved{slot}` | the save's entry from that slot, untouched since play started: its bytes stay the save's |
| a `Battler` | a Pokémon put there in play: a catch with a full party, or a deposit |

Play starts with each filled slot of the save as `Saved` of its own slot, so the 540 entries are not read until a
rule needs one. Loading the state refuses a slot of another kind and a save's slot held twice or past the last.

## The rules

`deposit`, `withdraw`, `move`, `release` and `place` (`src/sim/boxes.cpp`) take the party and the boxes and return the
refusal, if any, as the app's message number; refused, nothing changes. What they need of the data comes in `Data`,
from the caller: whether an item is Mail, a Pokémon as a box keeps it (PP at their most, Shaymin's Land Forme, full
HP, no status), and a save's entry opened as a Pokémon. `boxes_test` checks each rule on synthetic parties.

`place` is move mode's: the Pokémon at one place (a party member or a slot) put at another, swapping with what is
there; a member past the party's last is its end. A member leaving for a box is refused with Mail or as the last able
member (unless an able one comes back in its place); a Pokémon joining a full party is refused. These are the
deposit's and withdrawal's rules, a `guess` for move mode (re, Move).

`moveItem` and `stowHand` (`src/sim/boxes_items.cpp`) are move items': TAKE, GIVE, SWITCH and BAG on a Pokémon of
the party or a box and the item in hand, with the RE page's refusals (Mail, an egg, the Griseous Orb on another
species than Giratina, a full pocket). `Data` adds `stow`, one item into the Bag, and `formed`, the form again after
the item changed. A save's entry given or taken from is opened and kept as a `Battler`.

The release's move search is the `guess` of the RE page: refused when the Pokémon knows one of the three moves and
no other in the party or the boxes does. The +0xA2 refusal is not made.

## Command 171

171 keeps its mode in `ScriptState::screenWords[0]` and opens `Screen::Boxes`; nothing is written back
(`script_test`). Play serves modes 0 and 1 (Play, below).

## Saving

`Game::saveBytes` writes each slot: a `Saved` one as the save's entry; a `Battler` from its saved entry (the party's,
the Day Care's or a box's, the same personality, trainer id and species), else from its catch or its trade, with the
battle values cleared. `Game::savedEntry` also looks in the save's boxes, so a Pokémon withdrawn in play is written
into the party from its box entry.

## The screen

`apps::BoxScreen` (`box_screen.h`) is the state machine, with the keys `tools/harness/box_deposit.py` presses in the
game. It takes a `BoxesShown` (each slot's and member's species, form and egg) and the mode, and changes no Pokémon:

- Deposit's cursor is in the party's two columns, Withdraw's in the box's six; L and R change the box shown.
- A on a Pokémon opens the menu (STORE or WITHDRAW, RELEASE, CANCEL) with message 0 (its species name left out); B
  closes it.
- STORE opens the box chooser on the box shown, Left and Right change it, A asks for the deposit.
- WITHDRAW asks at once; RELEASE asks YES/NO (message 2) first.
- A request waits for `answer(refusal, shown)`: a refusal shows its message (the `Refusal`'s number; the release's
  move search shows none: its message was not read), and the shown boxes become the ones given.
- B outside a menu asks "Continue Box operations?" (message 12, read from the bank); NO ends the screen.
- Move's cursor starts in the box; Down from the last row reaches PARTY POKéMON (under the left half) or CLOSE, and
  from the party's last row EXIT. PARTY POKéMON shows the party, EXIT the box, CLOSE asks message 12.
- Move's menu is MOVE, RELEASE, CANCEL; MOVE holds the Pokémon. Holding, A opens PLACE (an empty place) or SHIFT (a
  full one) and CANCEL; either asks for a place, from the held to the cursor's place, and the hold ends with the
  answer. B while holding puts it back (a `guess`).
- Unlike the game, a Pokémon held stays where it was until it is placed; SHIFT swaps the two and holds neither.
- Move items has move's cursor and buttons. A on a Pokémon shows message 25 (an item in hand or held) or 28 and the
  item menu: with an item in hand SWITCH (it holds one) or GIVE, then BAG; with none, TAKE and BAG when it holds one;
  then CANCEL. An egg shows message 34 and no menu. TAKE, GIVE and SWITCH ask at once; BAG asks YES/NO (message 26)
  first, and message 27 says it is done. With an item in hand, B and CLOSE ask message 26 to put it away before
  "Continue Box operations?" can be asked.
- The item in hand is `BoxesShown::hand`; play keeps it (`Game::boxHand_`) while the screen is open, as the game
  keeps it in the app's context, not the save. The screen cannot close with one, and `closeBoxes` refuses it.
- Compare opens on the box's title (L, R, Left and Right change the box). A there opens its menu, JUMP and CANCEL
  (WALLPAPER and NAME are not made), with message 7; JUMP opens the chooser on the box shown, with message 8, where
  Left, Right, L and R change the box, A shows it and B keeps the old one. Whenever the box shown changes (the
  title, JUMP, the grid's L and R) the screen asks `Show`, and play makes it the current box (`sim::boxes::show`):
  `confirmed` for the title and JUMP by `tools/harness/box_title.py`, `likely` for the grid's L and R. Up from it reaches PARTY POKéMON and Down from the buttons returns. It has two sides, left and right; the
  cursor's Pokémon fills the side `side()` names as the cursor moves. The menu is SET ON LEFT (or RIGHT, by the side),
  STORE in the party or WITHDRAW in the box, and CANCEL; SET turns the side, and the new side takes the cursor's
  Pokémon. The game shows the sides on the touch screen, its page turned by touch only; here Menu (the DS's X) shows
  the panel, turns it to the moves and hides it again (docs/design/pc.md: every touch-only action gets a key). The
  conditions' graph between the pages is not made.

`box_screen_test` checks it on a synthetic party and box.

## The picture

`boxPicture` (`box_view.h`) is a stand-in, not the game's: one menu window over the screen, in the game's font, with
bank 18's labels ("BOX n", the menu's words, Yes and No) and bank 19's messages. The party is its names in two
columns; the box is six by five cells, a filled square for a Pokémon and an outline for an empty slot, the cursor's
cell framed and its name below (in move mode, right of the title). While compare's panel is shown, a window over the
grid shows both sides: the stats page's labels (bank 18's 35-42) and each side's name, nature (bank 202), level and
stats, or the moves page's header (43) and each side's moves; an egg's side shows message 44. The menu and the box
chooser are a window at the bottom right, the message a window left of it, YES/NO where the field's YES/NO menu
stands. It is not compared with the game's.

## Play

`Game::boxesShown` gives the screen the party and the boxes, a `Saved` slot by its save entry.
`Game::boxAsk` runs the request through `sim::boxes`' rules with `Game::boxData`:

- `mail`: the item's pocket is the mail pocket.
- `box`: each move's PP to its most (the move's, and a fifth more for each PP Up in the saved entry), Shaymin to
  form 0, HP full and no status.
- `open`: the save's entry as a battler, its level from its experience and its stats from that, HP full.
- `stow` (for move items' requests): the item into the Bag when its pocket has room.
- `formed`: Giratina's form by its item, 808's ByItem rule (Origin with the Griseous Orb).

`Game::closeBoxes` closes the screen, and the script goes on.

The field menus serve `Screen::Boxes` for all five modes (`FieldMenus::openBoxes`): they hand each request to
`Game::boxAsk` and the boxes after it back to the screen, and call `closeBoxes` when NO ends it; play closes the other
modes at once (`serveAtOnce`). `play_test` (`boxesServed`) deposits a member, is refused the last one, closes, saves,
and withdraws it again from that save; then, in mode 2, moves a member into box 1 by the harness's keys; then, in
mode 3, takes a member's Potion and puts it in the Bag, and the save has it there; then, in mode 4, compare's left
side shows Turtwig's level, stats and moves. `Game::boxesShown` opens each save entry of the boxes for compare's
values.

## Not made

- The game's picture (graphic/box.narc, the Pokémon icons), sounds and the app's timings.
- SUMMARY, ITEM and MARK in the menu; the box title's arrows.
- Compare: the conditions' graph and the game's panel.
- Move items: GIVE from the Bag (the game opens the Bag there) and INFO; Arceus' form by its plate. The item menu's
  CANCEL uses the pick menu's label.
- Move mode's buttons are framed boxes without their pictures' words; a held Pokémon is a square at the top right.
- Game record 11 when something moved (a `guess` of when it counts).
- WALLPAPER and NAME in the title's menu, and the title's menu in the other modes: the box names and wallpapers are
  read and written by the save (`formats::Save::boxNames`, `wallpapers`) but not kept in the state yet.
