# The time machine

Going back in play, to get out of a bug that stops the game, and keeping what was left behind so that the bug can be
played again and fixed. The user asked for it on 2026-12-24. Status: step 1 is built (below): the moments, the input
record, the screen, and an incident for each time the player goes back.

It stands on what play has: `Game::save()` and `Game::load()` carry the whole simulation state, and the same state
with the same inputs gives the same next state ([sim.md](../steering/sim.md)).

## What the player gets

- **Always on.** Play keeps moments of the past two hours by itself. There is nothing to turn on before a bug.
- **Going back.** F6, or `back` with the right stick pressed on a pad (action `rewind`, [controls.md](controls.md)),
  opens the time machine from anywhere in play, a battle, a menu or a hung script included. The game waits. Left and
  right step through the moments, L and R ten at once; the picture is the moment itself, drawn from its state by a
  second `Game`, with how long ago it was and the place's name. Confirm goes back to it. Cancel returns to now, with
  nothing changed.
- **After going back** every screen beside the game is made afresh, as at the start of play (`Ended::WentBack`), so
  nothing of the time left behind stays in one.
- **Nothing is lost.** Going back first writes what is left behind to an incident (below). The incident can be opened
  from the same screen (down: an older one, up: a newer one, then play's own moments), so going back can itself be
  undone, also after a restart. If it cannot be written, as on a full disk, the screen says so, and a second confirm
  goes back without it.
- **The battery save is not touched.** A game saved in the game's own menu stays as it is on the disk until the player
  saves again; the screen says so when a save lies between the moment and now.

## The moments kept

Time is counted in steps of play, not on the wall clock, so 10x play keeps the same spacing in the game's time.

Each spacing has a ring buffer of its own, with a fixed number of places. A ring takes a moment when its own spacing
has passed, over its oldest one, and knows nothing of the other rings: nothing moves from one to the next.

| Ring | One moment every | Places | Reaches back |
|---|---|---|---|
| 1 | 1 second | 30 | 30 seconds |
| 2 | 5 seconds | 60 | 5 minutes |
| 3 | 30 seconds | 60 | 30 minutes |
| 4 | 2 minutes | 60 | 2 hours |

That is 210 places. When several rings are due at the same step, the state is made once and they share it. The screen
shows the moments of all rings as one list by step, each step once. Two limits hold besides:

- **Memory:** 64 MiB in all. A state in the field is 18 to 20 KB (`pt_play --bench` in zones 3, 33 and 201,
  2026-12-24), so the 210 places hold about 4 MB. Were they to pass the limit, each ring would keep fewer. In a wild
  battle a state is 22 KB and took 0.7 ms with sanitizers on (`time_machine_play_test`, one fighter each side).
- **Time:** R1 must hold with the time machine on ([pc.md](pc.md)): `tools/bench.py` steps with it on and prints the
  states' size and time. Its `--no-moments` leaves them out; the two are not compared yet. One state took 0.1 to 0.6
  ms on average and 8.8 ms at worst, on a machine at load 25; it is taken once a second.

A moment is taken only where the state alone brings play back: standing or walking in the field, a script's wait, or
the first choice of a battle's turn (`BattlePlay::atChoice`). A state from the middle of a battle opens the battle's
screen at the choice, with no line of its start (`BattlePlay::resume`; F9 does the same). Some screens
over the field keep their place outside the state (the bag, the party, a shop). While one is open, a ring that is due
takes its moment as soon as it closes. The inputs, below, cover the time between.

## The input record

Beside the moments, play records what each step was given since the oldest moment in any ring: the actions held and
newly pressed, the pointer, letters typed, and play's speed, which times the battle's fast HP drain. That drain runs on
a clock that goes with the steps, not on the host's, so the same steps end it alike. Equal steps in a row are one entry
with a count, about 90 bytes, so two hours take 40 MB at the very most, with the mouse never still. A moment names its
place in the record. So any moment and the record after it play again, step by step, to the bug, also inside a screen
where no moment is taken.

Not in the record yet: a state loaded with F9, and the times play goes back by itself after an error. The incident's
notes name them; step 2 must have them in the record, as the replay cannot pass them.

A step that reads something from outside the state and the record is a bug of the time machine: the replay finds it,
as each moment on the way must equal the one kept.

## Incidents

An incident is a folder under the player's data folder (`user::dataDirectory`), `incidents/DATE-TIME-ZONE/`, written
beside its place and renamed into it:

| File | What |
|---|---|
| `incident.txt` | why it was made, the engine's commit, the ROM's SHA-256, the rules' hash, the last notices and script errors, and each moment's step, place and SHA-256 |
| `states/STEP.state` | the moments from the one gone back to up to now, and now itself, with their versions in them |
| `inputs.bin` | the input record over the same stretch |
| `start.sav` | the battery save bytes of the first moment (`Game::saveBytes`), where it can be made |

- **When:** each time the player goes back; when play falls back by itself (`goBack`, a battle left, a script
  dropped); and with `item` on the screen, without going back. Those that play makes by itself hold the last five
  minutes.
- **After a crash:** once a minute the moments and the record are written to `incidents/running/`, off the step's
  thread. A start that finds that folder left over turns it into an incident and offers its last moment.
- **Room:** 512 MiB. Over it, the oldest that play made by itself go first. One the player made is never deleted by
  us.
- **Private.** An incident holds a state of the player's game. It stays on their machine: never in this repository,
  never sent anywhere by the engine.
- **Hostile input.** Files are checked in full before use (lengths, hashes, versions), with tests for cut and changed
  ones.

## Finding the fix

- `pt_play --incident DIR` opens an incident at its first moment, in the window, with its inputs playing; any key
  takes over from there. `--at STEP` starts at another moment.
- `pt_play --replay DIR` plays it with no window as fast as it goes, compares each kept moment, and prints the first
  step that differs, the notices, and where it ended.
- **On the commit that made it** the replay shows the bug again. **On the fix** the states before the bug must still
  be equal, and the replay goes on past it.
- **When a state's version has changed** since, the states do not load. Then the replay starts from `start.sav`, and
  says that it is not exact: the battery save holds no battle, no script in the middle and no RNG state.
- A bug that is understood gets a test with a synthetic state. The incident itself is never a fixture.

## Where the code goes

| Part | What |
|---|---|
| `src/apps/time_machine.*` | the rings, their limits, the input record; bytes in and out, no window, no clock |
| `src/apps/incident.*` | writing, reading and checking an incident's folder |
| `src/apps/time_machine_screen.*` | the screen: the list, the line of text, the keys |
| `src/apps/time_machine_play.*` | `TimePlay`: takes the moments, records the inputs, works the screen, makes incidents |
| `src/apps/pt_play_steps.*` | `PlaySteps`: one step of play, with no window, clock or drawing |
| `pt_play_window.cpp` | runs the steps, gives it each step's input and the presses, and draws the moment |

F5 and F9 stay as they are, but for a state from the middle of a battle (above).

## Built in this order

1. The rings, the input record, the screen, and an incident for each time the player goes back. Done when a player
   can leave a script that hangs, and the incident holds what was left behind.
2. `--incident` and `--replay`, with a test that records a walk, a talk and a battle, replays them and finds each
   moment equal.
3. Incidents that play makes by itself, and the one after a crash.
