# The battle engine

How `src/sim/battle/` is built. What the game does is in [battle.md](../re/battle.md). This page says how the code is
laid out to play it.

## One engine

A battle has 2 or 4 battlers. Even battlers are the player's and odd ones are the foe's. The battler opposite `b` is
`b ^ 1`. A single battle is the 2-battler case of the double one: one state, one turn, one set of effect handlers.

The two formats differ only where the game differs, and the turn reads the battler count there:

- **A pass** draws once for each standing battler whose opposite stands. With two battlers it is the single battle's
  pair.
- **The AI's choice.** Wild, trainer singles (with the switch-out test) and trainer doubles draw differently. A
  multi battle (`BattleState::multi`) is a double one where the AI also chooses for battler 2, with each AI battler's
  own trainer flags, and only battler 0 gains experience or waits for a member.
- **The player's other actions.** Run, ball, switch and item exist in a single battle only.
- **A faint.** It ends a single battle, with its measured draws. In a double battle the turn goes on, with
  experience and a replacement.
- **What is measured.** A single battle plays a plain hit on a target its type cannot touch, a faint from any move,
  and the last move used (for the switch-out test); a double battle refuses these until a record shows them, as
  one does for the switch-out test against two trainers.

## Modules

These live under `src/sim/battle/`. Each module depends only on the ones before it:

| Module | Holds |
|---|---|
| `constants.h` | Named effect ids (`Effect`), stages, status and condition bits, abilities and types the engine reads, odds and denominators, move targets |
| `ai_constants.h` | The trainer AI's flags and scores (included by `constants.h`) |
| `move_ids.h` | The moves the engine knows by number (included by `constants.h`) |
| `state` | `Battler`, `BattleState`, `Choice`, `TurnInput`, `Turn`, `Action`; save and load |
| `data` | `Data` and `readData`: move records, the type table, species, trainers, rates |
| `play_on` | What a turn does in play where a rule is not measured (Playing on, below) |
| `damage` | Stat stages, type effectiveness, accuracy, the critical-hit draw, the damage formula |
| `party` | Wild, given and trainer Pokémon; experience and level-ups; prize, loss money, catch value and shakes |
| `effects` | The before-move hooks, `act`, and one handler for each family of move effects, in a table keyed by `Effect` |
| `ai` | The damage estimate, the move scores (one unit per flag), the choices, the switch-out test, the next member |
| `turn` | `step`: the single battle's other actions, the choices, the order, each battler's `act`, the end of the turn; `replace`, `aimed` |

A module may use one listed above it, never one below. `sim/wild` and the apps use `turn`, `party`, `data` and
`state` through `sim/battle.h`.

## Move effects

`effects` maps each `Effect` to a family, and each family to a handler and the target fields it plays:

- **damage**: plain damage with its after-hit chances (flinch, paralysis, burn, poison, freeze, confusion, stat drop,
  hold), and what the hit does to its user (drain, recoil of a quarter or a third, Close Combat's drops);
- **multi-hit** (2-5 strikes, or Double Hit's 2), **fixed** (level, 20 HP), **status** (sleep, paralysis, confusion), **stat** (one or two stages, with Captivate's gender test at each foe);
- **Bide**, **Lucky Chant**, **Lock-On**, **Teleport**, **Foresight**, **Mean Look**, **Haze**, **Future Sight**, **Imprison** and **Magnet Rise**; Gyro Ball is a damaging move whose power a hook works out.

Jump Kick's crash is part of the damage family's miss; Pursuit at a switch is `pursue`, which `turn` calls before the
newcomer comes in.

An effect with no handler, or a target field its family does not play, is refused with an error that names it
(`played`, which a menu reads too). A handler gets a context: the state, the user,
its choice, the move, the targets in speed order, and the turn to report into. It calls the shared steps (aim,
accuracy, critical, random factor, damage, pass) in the game's order. Handlers do not stack: one effect runs one
handler.

## The AI's flags

`ai` scores a trainer's moves one flag at a time, lowest first, as the game does. Each flag is one unit in a table
keyed by its bit (`scoreBasic` for flag 0, `scoreAttack` for 1, `scoreExpert` for 2, and so on). A unit gets the
scoring context (the battlers, the moves and their damage estimates, the scores) and draws its own chance steps. A set
flag with no unit is refused. What the AI may score at all is checked once before the flags run (`measured`).

## Hooks

Abilities, held items and lasting conditions act at fixed points of a move. They are listed in the game's order, so
the draws stay in that order:

| Point | Runs |
|---|---|
| before move | freeze, flinch, sleep, confusion, paralysis |
| accuracy | Lock-On turns a miss into a hit |
| damage | Lucky Chant masks a critical hit; the spread factor |
| after hit | Bide's store; drain, recoil and Close Combat on the user; a Fire hit thaws |
| end of turn | poison and burn, a hold, then Lucky Chant and Lock-On counting down; Future Sight lands after the first closing sort; Magnet Rise counts down |

Each hook is one function, called at its point by `act`, a handler or `turn`: `beforeMove`, `aimHits`,
`criticalHit`, `strike`, `afterHit` (a table keyed by effect) and `fainted`, `secondary`, `endOfTurn`. A new ability or item adds to the
hook it needs.

## Playing on

A rule that is not measured is an error: the tests, the recorded battles and `pt_story` need it so. In play that would
leave the player in a battle that cannot go on, so `pt_play` sets `PlayOptions::playOn`, which calls `playOnIn` on the
battle's data once, before the first step. The policy is in one place, `play_on.h`, and these are the engine's own
rules, not the game's:

- **A move** that is refused is tried again by the plain data: no move effect (a damaging move only does damage, a
  status move does nothing) and no held item. Then with no ability either. Then it only spends its PP.
- **The turn's end** goes the same way. What lasts by an effect the plain data lacks ends with it; poison and burns go
  on, and a battler at 0 HP faints.
- **A faint** at the turn's end from weather, a hold, a curse or Leech Seed takes the HP that is left and ends the
  battler's turn as poison does.
- **The trainer's AI** ignores a flag it cannot work out for that move, stays in when its switch-out test is refused,
  and takes its first slot that is not barred. With the player's run, switch, ball or item it makes a move.
- **The player** always has a choice: with every slot barred, any slot is Struggle, in a double battle too. When both of
  the player's battlers are down in one, the second member comes in after the first.
- **At the start**, a lead whose ability is not played in a scripted wild battle has no effect there.

Data that is corrupt is still an error, and so is what the game does not allow (a run or a ball in a trainer battle, a
barred move while another is free). The policy reads the state, the data and the choices only, so the same ones give
the same turn. `PlayOn::note` is told of each rule passed over; `pt_play` prints each one once to stderr.

`battle_play_on_test` plays the 26 trainer battles of the story's required path to their end with two parties.

## Constants

Ids are `enum class` (`Effect`, `Ability`, `Type`, `MoveId`, `Target`, `MoveKind`, `aiFlag::Bit`) and constants are
`kPascalCase` ([code.md](../steering/code.md)). Move records and battlers keep the ROM's raw numbers; such a field
compares with a named id directly (`m.effect == Effect::Drain`), and `raw(id)` gives an id's number where a field is
set. Tables the engine reads from the game's code are named by their offset in the overlay or the ARM9 code.

No bare numbers in the engine. Effect ids, stages, bits, odds (the critical hit's 1 in 16, the random factor's
85-100, a chance's mod 100), AI flags and scores all have names in `constants.h` and `ai_constants.h`. A game address belongs in
battle.md, never in code: a comment names the battle.md section instead.

## Save

The state is saved and loaded whole, versioned and checksummed. A new field lands with its save, its load and a
test.

## Tests

Each module has its test, `tests/battle_<module>_test.cpp`, on synthetic data from `tests/battle_fixture.h`; the
records replay in `battle_turn_test` (single battles) and `battle_doubles_test` (double battles).
A single-battle record begins with the line `format battle_turns 2` (`battle_turns.py`, `FORMAT`), and every
battler, member and turn line has its set number of words; `battle_turn_test` refuses a file that breaks either,
by name and line, rather than misread it. Double-battle and Great Marsh records begin with `format battle_doubles
1` and `format battle_marsh 1` (`battle_doubles.py` and `battle_marsh.py`, `FORMAT`), battles' openings with `format
battle_openings 1` (`battle_openings.py`, replayed with `PT_BATTLE_OPENINGS`), and each replay reads only
its own kind (`tests/record_format.h`), so a singles replay cannot misread a doubles file. A change to a line's
fields raises the number, and old records are recorded again.
The singles cases are in one table for each theme: `battle_cases_moves.py`, `battle_cases_abilities.py`,
`battle_cases_ai.py` and `battle_cases_turns.py`; what the tables share is in `battle_case.py`.

## Proof

`build/turns_all.txt` (single battles) and `build/dall10.txt` (double battles) are records from `battle_turns.py`
and `battle_doubles.py`. Every turn replays the same before and after each step of the refactor
(`PT_BATTLE_TURNS`, `PT_BATTLE_DOUBLES`). `tools/harness/battle_replay.py` replays every singles record at once and
fails on zero files.
