# Randomness

ROM `CPUE` rev 0, DeSmuME `b549f71b`, JIT unless said, clock fixed at 2026-01-01 12:00:00 unless said. States from
`tools/harness/make_states.py` ([harness.md](../harness.md)). Scratch scripts of each run are described in words here;
`nds.py` carries what came of them (`RNG_LCG`, `RNG_MT`, `pin_rng`, `lcg_next`, `lcg_draws`, `rng_seed`).

## Findings

| # | Finding | Confidence |
|---|---|---|
| G1 | The game's main generator is a 32-bit word at **0x021BFB14** in main RAM, advanced per draw by `x' = x * 0x41C64E6D + 0x6073 (mod 2^32)`. | `confirmed` |
| G2 | A Mersenne twister table of 624 words follows it, at **0x021BFB18**, seeded with the same value as G1. A new game's save draws from it. | `confirmed` (structure, seeding, the new game's draws) |
| G3 | Both are seeded when a game starts, from the clock and a frame count: `seed = ((month*day + minute + second) << 24) + (hour << 16) + (year - 2000) + frames`. | `confirmed` for the parts varied; `likely` for wraps |
| G4 | A step into grass draws from G1: a first-steps gate (5 %, the first five steps only), two rate checks (30 % and the record's rate) and a slot draw, as value / 656. | `confirmed`; the rule, slot weights and a 400-battle run in [encounters.md](encounters.md) |
| G5 | A battle draws from its own LCG at 0x022C1DE0 (same formula), not from G1; the AI's move choice depends on it. | `confirmed` in two battles; seeding unknown; [battle.md](battle.md) |
| G6 | A trade's demo reseeds the twister with its own next output, after drawing from a fixed seed for its picture. | `confirmed`; [trade.md](trade.md), The twister |

### G1: the main generator

- **Found**: from a state on the first route with grass, all of main RAM before and after one step (40 frames, holding right) was
  compared; of the 272 words that changed, one, 0x021BFB14, went from its old value to the new one by exactly five
  applications of the formula (searched up to 5,000). No other word did.
- **Proved by writing it**: in more than 150 runs from two states, a chosen value was written to 0x021BFB14 just before a
  step (`pin_rng`), the step taken, and the word read 16 frames after the tile changed. Every time it held the
  written value advanced by the formula 3 to 72 times (`lcg_draws`): the game reads this word as its state and
  writes back the next. A path step takes 3 or 4 draws, a grass step 4 or 5, a step that starts a battle 17 or 72.
- **Outcome follows the written value**: from the grass state after one step into the grass, values `B9D179E0` and
  `E5446DD4` give a wild battle on the next step, every time they are written; `2265B1F5`, `91B7584A`, `D8F16ADF`,
  `CD613E30` never do. Repeated twice each, same results.
- **Pin right before the step**: waiting 60 frames after the load and then writing the same values changes one of
  the six outcomes (`B9D179E0` no longer gives a battle). The draws between pin and roll depend on what else runs
  (people walking nearby draw too). `pin_rng` is meant for the frame before the input under test.

### G2: the Mersenne twister

In the engine, `sim::Twister`. Play keeps one in its state, seeded as the field's generator, for the Day Care's egg
(script-commands/400-499.md, The Day Care); a trade demo's reseed (G6) and a new game's draws do not reach it (O118).

- **Found**: a scan of main RAM for consecutive words that satisfy the twister's seeding recurrence
  (`w[i] = 1812433253 * (w[i-1] ^ (w[i-1] >> 30)) + i`) finds exactly one run, 623 links long, starting at
  0x021BFB18, at frames 95, 200, 1,000 and 2,000 of a boot; its first word is the boot seed (below).
- **Reseeded with G1's seed**: after a new game starts, the first word is `34B121D8`, which is exactly the first word
  of a twister seeded with the new game's seed `2B0C0990` and twisted once (computed offline from the standard
  algorithm). Same seed for both generators.
- **A new game draws from it**: standard MT19937 (`sim::Twister`). After NEW GAME's reseed, its 1st and 2nd outputs
  go to block 0 0x7F24 and 0x7F28. After the introduction's reseed, the 1st goes to 0x5660 and the 2nd is the trainer
  id. `confirmed`: both blocks of two harness new games match the engine's byte for byte ([new-game.md](new-game.md)).
- **A trade reseeds it** (G6): the demo keeps the twister's next output, seeds it with 0x035947D1 for its light
  streaks, and at its end seeds it with the kept output ([trade.md](trade.md), The twister). `confirmed` from two
  twister states, the game's and one written before the demo.
- **The engine keeps no twister in play**: `sim::Twister` only makes a new game's draws. So the trade's reseed is
  not modelled; what would see it are the twister's later users in play, below, none of them built. The first of
  them built brings the twister into the simulation state (its seed and draws since), seeded where play starts,
  and the trade's reseed with it.
- **Who else draws from it** (`likely`, the explainer's reading, out/trade-mt.txt): neither battles nor wild
  encounters. In ARM9: two draws for a 64-bit id in a 0x154-byte record (0x0202D7B0), one draw kept in a save field
  (0x02048DAA), a draw mod 3 (0x0206D9C0), and a pick from a list (0x0206E892, 0x0206EED4); in overlay 5, the
  field's, 61 draws, most from sprite callbacks (`guess`: weather and effect particles, the picture only); 1 to 7
  draws in each of 14 other overlays, not traced. None of these is traced in the harness. The explainer places
  the index at 0x02100834 (not yet read in the harness).
- Where its index lives is not found. `pin_rng` leaves it alone; a run whose outcome turns out to depend on it will
  need the table written too.

### G3: the seed

Traced 0x021BFB14 every frame from boot through the title into a new game (inputs: wait 2,000 frames, A, wait 400,
A, then A every 26 frames), and marked every change that is not an advance by the formula:

| Clock | Extra wait at the title | Boot (frame 92) | Opening skipped (frame 2,004) | New game (frame) |
|---|---|---|---|---|
| 2026-01-01 12:00:00 | 0 | `010C001A` | `010C001A` | `2B0C0990` (2,567) |
| 2026-01-01 12:00:00 | 100 | `010C001A` | `010C001A` | `2D0C09F4` (2,667) |
| 2026-01-01 12:00:00 | 101 | `010C001A` | `010C001A` | `2D0C09F6` (2,669) |
| 2031-03-07 07:05:09 | 0 | `2307001F` | `2307001F` | `4D070995` (2,567) |

- Top byte: month × day + minute + second at that moment (1 + 0 + 0; 1 + 0 + 42 at frame 2,567, 42.9 s; 21 + 5 + 9;
  21 + 5 + 51). Next byte: the hour. Low half: year − 2000 plus a frame count, 0 at boot and, at the new game, the
  frame of the reseed minus 145 (2,422, 2,522, 2,524): a count the game starts about 145 frames after power-on.
- One more frame of waiting moved the reseed by two frames and the count by two: the reseed happens on every other
  frame there.
- At frame 93 the word is set to 0 and the opening movie draws from 0, the same on every clock; pressing A to skip
  the opening sets the boot seed again; starting a new game sets the new seed into both generators.
- **What the sum does when a part overflows** (minute + second + month × day past 255, frames past 65,535 into the
  hour byte) is not observed: `likely` it is a plain 32-bit sum, as `rng_seed` computes.
- Continuing a saved game is not traced; it likely seeds the same way.

## Tests

- **Pinned runs** (every behaviour comparison): fixed clock, and `pin_rng(value)` on the frame before the input under
  test. The written value fully decides the draws from then on, given the same state.
- **Distribution runs** (the `rng` capability): from one save state, N runs each with a different pinned value, one
  step each; record the outcome. Compare the engine's counts with the harness's by a chi-squared test at p > 0.01, N
  stated in the test. First run: [encounters.md](encounters.md).
