# Randomness

The game's two generators (an LCG and a Mersenne twister), their seed, and how runs pin them. ROM `CPUE` rev 0,
DeSmuME `b549f71b`, JIT unless said, clock fixed at 2026-01-01 12:00:00 unless said. States from
`tools/harness/make_states.py` ([harness.md](../harness.md)).

Scratch scripts of each run are described in words here; `nds.py` carries what came of them (`RNG_LCG`, `RNG_MT`,
`pin_rng`, `lcg_next`, `lcg_draws`, `rng_seed`).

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

One draw:

    x' = x * 0x41C64E6D + 0x6073 (mod 2^32)

The game reads the word at 0x021BFB14 as its state and writes back the next. `confirmed`:

| Fact | Run | What it showed |
|---|---|---|
| The place | From a state on the first route with grass, all of main RAM compared before and after one step (40 frames, holding right) | Of the 272 words that changed, only 0x021BFB14 went from its old value to the new one by exactly five applications of the formula (searched up to 5,000) |
| The game reads it and writes back the next | More than 150 runs from two states: a chosen value written to 0x021BFB14 just before a step (`pin_rng`), the step taken, the word read 16 frames after the tile changed | Every time, the written value advanced by the formula 3 to 72 times (`lcg_draws`) |
| The outcome follows the written value | From the grass state after one step into the grass, values written before the next step; each repeated twice | Same results each time (table below) |

Draws per step, from those runs:

| Step | Draws |
|---|---|
| A path step | 3 or 4 |
| A grass step | 4 or 5 |
| A step that starts a battle | 17 or 72 |

Value written, and whether the next step gives a wild battle:

| Value | Written (the first runs) | Written 60 frames after the load |
|---|---|---|
| `B9D179E0` | battle, every time | no battle |
| `E5446DD4` | battle, every time | as in the first runs |
| `2265B1F5`, `91B7584A`, `D8F16ADF`, `CD613E30` | never a battle | as in the first runs |

The 60-frame wait changes one of the six outcomes: the draws between pin and roll depend on what else runs (people
walking nearby draw too). `pin_rng` is meant for the frame before the input under test.

### G2: the Mersenne twister

Standard MT19937; in the engine, `sim::Twister`. The seeding recurrence:

    w[i] = 1812433253 * (w[i-1] ^ (w[i-1] >> 30)) + i

| Fact | Evidence | Confidence |
|---|---|---|
| The table is at 0x021BFB18 | A scan of main RAM for consecutive words that satisfy the seeding recurrence finds exactly one run, 623 links long, starting at 0x021BFB18, at frames 95, 200, 1,000 and 2,000 of a boot; its first word is the boot seed ([G3](#g3-the-seed)) | `confirmed` |
| It gets the same seed as G1 | After a new game starts, the first word is `34B121D8`: exactly the first word of a twister seeded with the new game's seed `2B0C0990` and twisted once (computed offline from the standard algorithm) | `confirmed` |
| A new game draws from it (table below) | Both blocks of two harness new games match the engine's byte for byte ([new-game.md](new-game.md)) | `confirmed` |
| A trade reseeds it (steps below; G6) | Two twister states, the game's and one written before the demo ([trade.md](trade.md), The twister) | `confirmed` |

A new game's draws:

| After the reseed of | Output | Goes to |
|---|---|---|
| NEW GAME | 1st | block 0 0x7F24 |
| NEW GAME | 2nd | block 0 0x7F28 |
| the introduction | 1st | 0x5660 |
| the introduction | 2nd | the trainer id |

A trade's demo:

1. Keeps the twister's next output.
2. Seeds the twister with 0x035947D1 for its light streaks.
3. At its end, seeds the twister with the kept output.

**Play's twister**: `Game::twister_`, seeded as the field's generator and saved whole. The Day Care's egg
(script-commands/400-499.md, The Day Care), the Pokétch and 565's filler draw from it. A new game's draws and a trade
demo's reseed (G6) do not reach it (O118); the trade's reseed is not modelled yet.

**Who else draws from it** (`likely`, the explainer's reading, out/trade-mt.txt): neither battles nor wild
encounters. None of these is traced in the harness.

| Where | Draws | What |
|---|---|---|
| ARM9 0x0202D7B0 | 2 | a 64-bit id in a 0x154-byte record |
| ARM9 0x02048DAA | 1 | kept in a save field |
| ARM9 0x0206D9C0 | 1 | mod 3 |
| ARM9 0x0206E892, 0x0206EED4 | not given | a pick from a list |
| Overlay 5, the field's | 61 | most from sprite callbacks (`guess`: weather and effect particles, the picture only) |
| 14 other overlays | 1 to 7 in each | not traced |

**Its index**: where it lives is not found. The explainer places it at 0x02100834 (not yet read in the harness).
`pin_rng` leaves the twister alone; a run whose outcome turns out to depend on it will need the table written too.

### G3: the seed

Run: 0x021BFB14 traced every frame from boot through the title into a new game, marking every change that is not an
advance by the formula. Inputs:

1. Wait 2,000 frames.
2. A.
3. Wait 400.
4. A, then A every 26 frames.

| Clock | Extra wait at the title | Boot (frame 92) | Opening skipped (frame 2,004) | New game (frame) |
|---|---|---|---|---|
| 2026-01-01 12:00:00 | 0 | `010C001A` | `010C001A` | `2B0C0990` (2,567) |
| 2026-01-01 12:00:00 | 100 | `010C001A` | `010C001A` | `2D0C09F4` (2,667) |
| 2026-01-01 12:00:00 | 101 | `010C001A` | `010C001A` | `2D0C09F6` (2,669) |
| 2031-03-07 07:05:09 | 0 | `2307001F` | `2307001F` | `4D070995` (2,567) |

The parts of the seed, read from the table:

| Part | Value | Seen |
|---|---|---|
| Top byte | month × day + minute + second at that moment | 1 + 0 + 0; 1 + 0 + 42 at frame 2,567, 42.9 s; 21 + 5 + 9; 21 + 5 + 51 |
| Next byte | the hour | |
| Low half | year − 2000 plus a frame count | |
| Frame count | 0 at boot; at the new game, the frame of the reseed minus 145 | 2,422, 2,522, 2,524: a count the game starts about 145 frames after power-on |

When the word is set:

1. Boot (frame 92): the boot seed.
2. Frame 93: 0. The opening movie draws from 0, the same on every clock.
3. A to skip the opening: the boot seed again.
4. Starting a new game: the new seed, into both generators.

- One more frame of waiting at the title moved the reseed by two frames and the count by two: the reseed happens on
  every other frame there.
- **What the sum does when a part overflows** (minute + second + month × day past 255, frames past 65,535 into the
  hour byte) is not observed: `likely` it is a plain 32-bit sum, as `rng_seed` computes.
- Continuing a saved game is not traced; it likely seeds the same way.

## Tests

| Kind | How |
|---|---|
| Pinned runs (every behaviour comparison) | Fixed clock, and `pin_rng(value)` on the frame before the input under test. The written value fully decides the draws from then on, given the same state. |
| Distribution runs (the `rng` capability) | From one save state, N runs each with a different pinned value, one step each; record the outcome. Compare the engine's counts with the harness's by a chi-squared test at p > 0.01, N stated in the test. First run: [encounters.md](encounters.md). |

## Open

- The twister's index in the harness, and who draws from it (O24).
- Play's twister does not count a new game's draws or a trade's reseed (O118).
- How G5's battle LCG is seeded.
- G3's sum when a part overflows; continuing a saved game.
