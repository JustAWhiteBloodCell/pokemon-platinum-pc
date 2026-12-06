# Randomness

Nothing here is observed yet. Everything below is a `guess` from public community knowledge of these games, written
down to say where to look first. Each becomes `confirmed` only by the harness, by writing the state and seeing the
predicted outcome.

## What to find

| # | Guess | How to confirm |
|---|---|---|
| G1 | A 32-bit linear congruential generator drives most game randomness (encounters, battle rolls, the values of a wild Pokémon). | Trace main RAM across a frame where an encounter is rolled; find a word that advances by one multiply-add each draw. Write a chosen value, predict the next encounter. |
| G2 | A second generator of another kind (a Mersenne twister) is used for a few things, not encounters. | Watch writes during boot for a 624-word table. |
| G3 | The seed is made at boot from the clock (date and time) and a frame or tick count since power-on. | With the clock fixed, boots that wait a different number of frames before pressing start give different seeds; same wait, same seed. |
| G4 | Grass encounters: a roll decides whether one happens on a step, a second picks a slot of the area's table, slots have fixed weights. | Pin the generator, step into grass, record species and slot over many seeds; rates come from the counts. |

## Tests

- **Pinned runs** (every behaviour comparison): fixed clock, and the generator state written before the step under test.
- **Distribution runs** (the `rng` capability): from one save state standing in grass, N runs each with a different
  generator state, one step each; record encounter yes or no, species, level and slot. Compare the engine's counts with
  the harness's by a chi-squared test at p > 0.01, N stated in the test. The harness runs about 18 times real time, so
  a few thousand trials of a few frames each take seconds.
