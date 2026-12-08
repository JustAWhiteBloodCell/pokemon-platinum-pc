# The battle engine

How `src/sim/battle/` is built. What the game does is in [battle.md](../re/battle.md). This page says how the code is
laid out to play it.

## One engine

A battle has 2 or 4 battlers. Even battlers are the player's and odd ones are the foe's. The battler opposite `b` is
`b ^ 1`. A single battle is the 2-battler case of the double one: one state, one turn, one set of effect handlers.

The two formats differ only where the game differs, and the turn reads the battler count there:

- **A pass** draws once for each standing battler whose opposite stands. With two battlers it is the single battle's
  pair.
- **The AI's choice.** Wild, trainer singles (with the switch-out test) and trainer doubles draw differently.
- **The player's other actions.** Run, ball, switch and item exist in a single battle only.
- **A faint.** It ends a single battle, with its measured draws. In a double battle the turn goes on, with
  experience and a replacement.

## Modules

These live under `src/sim/battle/`. Each module depends only on the ones before it:

| Module | Holds |
|---|---|
| `constants.h` | Named effect ids (`Effect`), stages, status and condition bits, abilities and types the engine reads, odds and denominators, AI flags and scores, move targets |
| `state` | `Battler`, `State`, `Turn`, `Action`, inputs; save and load |
| `data` | `Data` and `readData`: move records, the type table, species, trainers, rates |
| `damage` | Stat stages, type effectiveness, accuracy, the critical-hit draw, the damage formula |
| `party` | Wild, given and trainer Pokémon; experience and level-ups; prize, loss money, catch value and shakes |
| `effects` | One handler for each family of move effects, in a table keyed by `Effect` |
| `ai` | The damage estimate, the move scores (one unit per flag), the choices, the switch-out test, the next member |
| `turn` | `step`: choices, order, the before-move checks, the handlers, the hooks, the end of the turn |

A module may use one listed above it, never one below. `sim/wild` and the apps use `turn`, `party`, `data` and
`state`; until they are moved to the modules' own headers, `sim/battle.h` and `sim/battle_doubles.h` include them.
The double battle's turn is in `doubles` until it becomes the one turn.

## Move effects

`effects` maps each `Effect` to a handler:

- **damage**: plain damage with its after-hit chances (flinch, paralysis, burn, poison, freeze, confusion, stat drop,
  hold), drain and recoil;
- **multi-hit**, **fixed** (level, 20 HP), **status** (sleep, paralysis, confusion), **stat** (one or two stages);
- **Bide**, **Lucky Chant**, **Lock-On** and **Teleport**.

An effect with no handler is refused with an error that names it. A handler gets a context: the state, the user,
its choice, the move, the targets in speed order, and the turn to report into. It calls the shared steps (aim,
accuracy, critical, random factor, damage, pass) in the game's order. Handlers do not stack: one effect runs one
handler.

## Hooks

Abilities, held items and lasting conditions act at fixed points of a move. They are listed in the game's order, so
the draws stay in that order:

| Point | Runs |
|---|---|
| before move | freeze, flinch, sleep, confusion, paralysis |
| accuracy | Lock-On turns a miss into a hit |
| damage | Lucky Chant masks a critical hit; the spread factor |
| after hit | Bide's store; a Fire hit thaws |
| end of turn | poison and burn, a hold, then Lucky Chant and Lock-On counting down |

Each hook is one function, called at its point by `turn` or by the shared steps. A new ability or item adds to the
hook it needs.

## Constants

No bare numbers in the engine. Effect ids, stages, bits, odds (the critical hit's 1 in 16, the random factor's
85-100, a chance's mod 100), AI flags and scores all have names in `constants.h`. A game address belongs in
battle.md, never in code: a comment names the battle.md section instead.

## Save

The state is saved and loaded whole, versioned and checksummed. A new field lands with its save, its load and a
test.

## Proof

`build/turns_all.txt` (single battles) and `build/dall10.txt` (double battles) are records from `battle_turns.py`
and `battle_doubles.py`. Every turn replays the same before and after each step of the refactor
(`PT_BATTLE_TURNS`, `PT_BATTLE_DOUBLES`).
