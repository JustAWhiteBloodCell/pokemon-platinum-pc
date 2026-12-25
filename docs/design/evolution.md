# Evolution after a battle

The engine's side of [evolution.md](../re/evolution.md): members that gained a level in a battle evolve after it.

## The rule

`src/sim/evolution.*`, with its state in `src/sim/evolution_state.h`:

- `sim::wild::choose` and `chooseDouble` mark each member that gained a level in `State::levelled`; a loss clears it.
- `evolution::due` says whether a member evolves. There is one handler for each method, in a table by the method's
  number.
- `evolution::begin` takes the marked members, the lowest place first, until one evolves, and puts it in
  `State::evolving`. `stop` drops it.
- `beginWithItem` is the same start for an item used from the bag (`Game::useEvolutionItem`, from the party screen:
  [field-menus.md](field-menus.md#medicine)). The item is taken before the scene, and the scene takes no B for it
  (`stoppable`). A level from an item is marked in `levelled` (`Game::useLevelItem`) and begun as after a battle once its
  lines are over (`Game::endLevelItem`).
- `change` writes the new species. `offer` gives its next move, learnt or to be asked about, and `answer` takes the
  slot. `finish` uses up the held item and adds the copy (evolution.md, The copy).
- `State::evolved` keeps each change, because the battery save's entry is found by the species it had
  (`firstSpecies`, `isCopy`).

All of it is in the saved state. Nothing draws from a generator.

## In play

`src/apps/evolution_game.cpp` joins it to `apps::Game`. When a battle ends, `afterTurn` begins the first evolution
with each member's beauty (from the saved entry or the trade), the zone and the hour. While `evolving` is set,
`Game::step` holds the field and `saveBytes` refuses. With
`PlayOptions::evolutionScene` a screen plays them; without it `evolveAtOnce` makes them as the battle ends, with no B,
and gives up a move there is no room for. The scene calls `stopEvolution`, `evolve`, `evolutionMove`,
`answerEvolutionMove` and `endEvolution`; the last begins the next member's. `evolvedEntry` writes the change into the
saved entry (evolution.md, The saved entry).

## The scene

- `apps::EvolutionScreen` (`src/apps/evolution_screen.*`) is the scene's course. It knows no game: it asks for each
  change (`EvolutionAsk`) and is told the moves (`offered`). `evolutionShotAt` gives the picture's values on a frame:
  the sizes, the white and the bars.
- `apps::evolutionPicture` (`src/apps/evolution_view.*`) draws it: the backdrop, the two front sprites, the bars, the
  message box in the player's frame, YES/NO and the list of moves.
- `apps::EvolutionPlay` (`src/apps/evolution_play.*`) runs it in play. An error ends the evolution, so that the field
  never waits for ever.

The times are evolution.md's, counted from the press that turns the first page. What is drawn differently is O261.

## Checks

- `evolution_test`: every method's rule, the order, the change, the moves, the copy, the state's bytes, and on the
  ROM's data 34 of the harness's cases.
- `evolution_play_test`: the scene's course, and on the ROM a battle won in play, the scene stopped with B and played
  to its end, and the battery save read back, with the copy's entry.
- The pictures were compared by eye with the harness's at 21 frames, not pixel by pixel.
- In `pt_play`'s window: a synthetic save's Pokémon won a wild battle, and the scene took the window up to the new
  form. The field's return after it, and the scene's music, are checked only by the tests.
