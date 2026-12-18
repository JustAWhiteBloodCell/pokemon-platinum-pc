# The PC's boxes

What the game does is in [boxes](../re/boxes.md); this page is how our code does it. Made: the boxes in the saved
state, their rules, command 171 and writing them back to the save. Not made: the box screen, so play closes 171's
screen in the frame it opens and nothing moves.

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

`deposit`, `withdraw`, `move` and `release` (`src/sim/boxes.cpp`) take the party and the boxes and return the
refusal, if any, as the app's message number; refused, nothing changes. What they need of the data comes in `Data`,
from the caller: whether an item is Mail, a Pokémon as a box keeps it (PP at their most, Shaymin's Land Forme, full
HP, no status), and a save's entry opened as a Pokémon. `boxes_test` checks each rule on synthetic parties.

The release's move search is the `guess` of the RE page: refused when the Pokémon knows one of the three moves and
no other in the party or the boxes does. The +0xA2 refusal is not made.

## Command 171

171 keeps its mode in `ScriptState::screenWords[0]` and opens `Screen::Boxes`; nothing is written back
(`script_test`). Play does not serve that screen yet and clears it at once.

## Saving

`Game::saveBytes` writes each slot: a `Saved` one as the save's entry; a `Battler` from its saved entry (the party's,
the Day Care's or a box's, the same personality, trainer id and species), else from its catch or its trade, with the
battle values cleared. `Game::savedEntry` also looks in the save's boxes, so a Pokémon withdrawn in play is written
into the party from its box entry.

## Not made

- The box screen, and the Game actions it would call with the `Data` above.
- Game record 11 when something moved (a `guess` of when it counts).
- Moving items (mode 3), comparing (mode 4), box names and wallpapers.
