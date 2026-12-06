# Wild encounters

ROM `CPUE` rev 0, DeSmuME `b549f71b`, JIT, clock 2026-01-01 12:00:00. State `grass-jit.dst` from
`tools/harness/make_states.py`: the first route with grass (zone 342 is a `guess`), tile (115, 854), facing the grass, a level-5 Pokémon in the party.
How the generator is pinned: [rng.md](rng.md). The encounter records themselves: [encounter-tables.md](encounter-tables.md).

## First distribution run: one step, first grass

**Run.** 1,000 trials, each: load the state; walk one tile right into the grass (unpinned, the same every trial);
write a value to the generator (`pin_rng`, values from Python's `random.Random(2)`, 32 bits each, the first 1,000);
hold right until the tile changes; release; 16 frames; count draws (`lcg_draws`). A trial with more than 5 draws runs
300 more frames and counts as a battle if the screen has changed to one (tile reads (0, 0), as in every battle
seen). Four processes of 250 trials, under five minutes in all.

| Draws in the step | Trials | Battle |
|---|---|---|
| 4 | 471 | no |
| 5 | 507 | no |
| 6 | 16 | no |
| 7 | 3 | no |
| 13, 38, 51 | 1 each | yes |

**Result.** 3 wild battles in 1,000 steps: 0.3 % (95 % Clopper-Pearson interval 0.06 % to 0.87 %). An earlier run of
94 trials of the same kind gave 2. On the **first** step into the grass, 60 pinned trials gave none. `confirmed` for
this state and this step (the counts are what the harness does); what they mean in general is below.

**What it says about the rule.** The zone's encounter record is likely record 140, with grass rate 30
([encounter-tables.md](encounter-tables.md), zone 342 there is still a `guess` for this route). A reading of the
rate as "30 % per step" is ruled out here (0.3 %, interval far below). Unpinned, a walk back and forth along the same
grass met a wild Pokémon on its 9th step, so steps further in, or after more steps, may roll differently: a step count
or a first-steps rule is a `guess`. Not yet tried: steps beyond the second, other tiles of the patch, the effect of
the lead Pokémon, and which draw decides.

**Not recorded yet.** Species, level and slot of the battles: the wild Pokémon's place in RAM is not found. The run
that measures slot weights needs it (or the marker method in [encounter-tables.md](encounter-tables.md#to-confirm)).

## Next

1. Find which draw of the step decides: for the battle seeds, try the draw values against `rate`-based tests.
2. Run steps 3 to 10 the same way, to see whether the chance grows with steps in the grass.
3. Find the battle's wild species and level in RAM, then count slots over enough battles (a few hundred), pinning
   seeds already known to start a battle.
