# Simulation

For `src/sim/` and `src/script/`: the code that decides what happens. [code.md](code.md) applies too.

## State

- Everything the simulation reads lives in one serializable state object, RNG states included. No mutable globals,
  statics or singletons.
- A state is saved whole, versioned and checksummed. A new field lands with its save, its load, a version bump and a
  test.

## Determinism

- Fixed steps at the DS's frame rate. Same state plus same inputs gives the same next state.
- No wall clock (the game's clock is an input), no unseeded randomness, no iteration over unordered containers.
- Speed changes how many steps run per displayed frame, never a step's size. 10x must hold with drawing on
  ([R1](../design/pc.md)).
- The simulation never depends on rendering, audio, platform or input code. Accurate and Enhanced, and the screen
  layout, are render settings and give the same state.

## Random draws

- Draws happen in the game's order, one call per draw, at the step that makes them. The order is part of the
  behaviour: moving a draw is a bug even when the distribution is the same.
- Each draw's use has a name: `kCriticalOdds`, `kDamageRollMin`.
- A draw the game makes and throws away is still made, with a comment naming the doc section.

## Shape

- **A table of handlers per kind of id**: move effects, script commands, field behaviours. Each handler gets a
  context with what it may touch and reports what it did. See [battle-engine.md](../design/battle-engine.md) for the
  battle's version and [script-runner.md](../design/script-runner.md) for scripts.
- **Hooks at fixed points** for things that stack (abilities, items, lasting conditions), run in the game's order.
- **One engine per system.** Variants are parameters: a single battle is the 2-battler case of the double one.
- Behaviour the engine does not yet copy is refused with an error that names it, never guessed.

## Tests

- Every behaviour change has a test with the RNG pinned and the clock fixed.
- A refactor replays every harness record unchanged. See [tests.md](tests.md).
