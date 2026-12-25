# The time machine

Going back in play, to get out of a bug that stops the game, and keeping what was left behind so that the bug can be
played again and fixed. The user asked for it on 2026-12-24. Status: its three steps are built (below).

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

A moment is taken only where the state, with the few values below, brings play back: standing or
walking in the field, a script's wait, or
the first choice of a battle's turn (`BattlePlay::atChoice`). A state from the middle of a battle opens the battle's
screen at the choice, with no way in, no opening and no line (`BattlePlay::resume`; F9 does the same). Some screens
over the field keep their place outside the state (the bag, the party, a shop). While one is open, a ring that is due
takes its moment as soon as it closes. The inputs, below, cover the time between.

Beside its state a moment holds what the screens remember between openings (`PlayMemory`, 73 bytes): the field menu's
entry chosen last, where the bag's lists stood, a battle's cursors and what its trainer has said, and whether the
Pokétch's panel is shown, its button and its roulette. Going back puts them back. The rest of the panel, such as a memo
or a sum, starts afresh: it changes nothing of the game. No moment is taken while the panel has the keys.

## The input record

Beside the moments, play records what each step was given since the oldest moment in any ring: the actions held and
newly pressed, the pointer, letters typed, and play's speed and the HP drain's mode (F4) and time, which say how many
steps a battle's bar takes. That drain runs on
a clock that goes with the steps, not on the host's, so the same steps end it alike. Equal steps in a row are one entry
with a count, about 90 bytes, so two hours take 40 MB at the very most, with the mouse never still. A moment names its
place in the record. So any moment and the record after it play again, step by step, to the bug, also inside a screen
where no moment is taken.

Sometimes a state is put in place of play's own: F9 loads one, and play goes back by itself, or leaves a battle, after
an error. The record holds each such state with its step (the last 200), and the replay loads it there.

A step that reads something from outside the state and the record is a bug of the time machine: the replay finds it,
as each moment on the way must equal the one kept.

## Incidents

An incident is a folder under the player's data folder (`user::dataDirectory`), `incidents/DATE-TIME-ZONE/`, written
beside its place and renamed into it:

| File | What |
|---|---|
| `incident.txt` | why it was made, the engine's commit, the ROM's SHA-256, the rules' hash, the last notices and script errors, and each moment's step, place, what the screens remember and SHA-256 |
| `states/STEP.state` | the moments from the one gone back to up to now, and now itself, with their versions in them |
| `states/HASH.replaced` | the states put in place of play's own on the way, named by their SHA-256 |
| `inputs.bin` | the input record over the same stretch |
| `start.sav` | the battery save bytes of the first moment (`Game::saveBytes`), where it can be made |

- **When:** each time the player goes back; when play falls back by itself (`goBack`, a battle left, a script
  dropped); and with `item` on the screen, without going back. Those that play makes by itself hold the last five
  minutes, and their names end in `-auto`. They are written on a thread beside play. The same error is kept once in
  five minutes, and any two are 10 seconds apart, so an error at every step does not fill the folder.
- **After a crash:** once a minute the last five minutes, with moments 30 seconds apart, are written to
  `incidents/running/`, beside play. Between, each step's input goes to a file there before the step runs. A start
  that finds these left over makes them an incident, whose inputs go on from its last moment to the step play stopped
  in, and opens the time machine at that moment. Confirm goes on from it, cancel starts as usual.
  - After a state was replaced (F9, a way out of an error) the inputs are only written again from the next moment on.
  - Whatever ends the program without its own end counts: a crash, a kill, the power.
  - `incidents/running/lock` is held by the program that runs (`flock`). A second one beside it writes no such record.
    Windows has no such lock here yet, so there is none after a crash ([open-items.md](../open-items.md) O10).
  - `--pad`, `--steps`, `--incident` and runs without a window make none and offer none.
- **Room:** 512 MiB, and at most 20 that play made by itself. Over either, the oldest of those go first, but never the
  newest. One the player made, by `item` or by going back, is never deleted by us, so these can pass 512 MiB.
- **Private.** An incident holds a state of the player's game. It stays on their machine: never in this repository,
  never sent anywhere by the engine.
- **A player's report** is one such folder, which the player sends if they choose to: `incidents/DATE-TIME-ZONE/` in the
  data folder ([release.md](release.md)). Its name and `pt_play`'s line on going back say which.
- **What the sender gives away:** their whole battery save (`start.sav`, and `played.sav` if `--incident` wrote one),
  with their name, trainer ID, boxes and mail; the same from the states, with their autograph and the sound they
  recorded for Chatter, if any; the letters they typed; the time; and error lines, which can name a file on their disk.
- **What it holds of the ROM:** its SHA-256 and no file of it. The states name maps, scripts, messages, species and
  moves by number; what a running script had asked for, such as people's steps, is in them as numbers too.
- **Hostile input.** Files are checked in full before use (lengths, hashes, versions), with tests for cut and changed
  ones.

## Finding the fix

- `pt_play --incident DIR` opens an incident at its first moment, in the window, with its inputs playing. Any press of
  the game's, a click or a letter takes over from there; the keys for the window, the speed and F6 do not. SAVE then
  writes `played.sav` into the incident's folder, unless `--save` names a file: never the player's own.
- `pt_play --replay DIR` plays it with no window as fast as it goes, compares each kept moment, and prints the step and
  byte of the first that differs, the notices, and where it ended. It exits 1 when one differs.
- `--from STEP`, with either, starts at the last whole moment not after that step.
- Both refuse an incident made with another ROM, and say when the rules have changed.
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
| `src/apps/time_machine_memory.*` | `PlayMemory`: what the screens remember, as bytes |
| `src/apps/incident_keeper.*` | `IncidentKeeper`: writes play's own incidents on a thread beside it; the room they have |
| `src/apps/incident_running.*` | `RunningRecord`: the record for a crash, and reading what one left |
| `src/apps/incident_replay.*` | `Replay`: an incident's inputs step by step, and the moments compared |
| `src/apps/pt_play_incident.cpp` | `--incident` and `--replay` |
| `src/apps/pt_play_steps.*` | `PlaySteps`: one step of play, with no window, clock or drawing |
| `pt_play_window.cpp` | runs the steps, gives it each step's input and the presses, and draws the moment |

F5 and F9 stay as they are, but for a state from the middle of a battle (above).

## Built in this order

1. The rings, the input record, the screen, and an incident for each time the player goes back. Done when a player
   can leave a script that hangs, and the incident holds what was left behind.
2. `--incident` and `--replay`. `tests/time_machine_replay_test.cpp` records a walk with a wild battle, the
   field menu, the mouse, a state loaded and play's own ways out of an error; a trainer's battle; a double battle; and
   the mart. It finds each moment equal from the first moment and from later ones, and that a replay goes wrong when
   the moments do not hold what the screens remember. Not in it: the Pokétch's panel.
3. Incidents that play makes by itself, and the one after a crash. `incident_running_test` kills a program in the
   middle and finds every step it began, and cuts the input file at each byte. `time_machine_play_test` makes both
   kinds with the ROM and goes on from the one after a stop. Not tested: a crash of `pt_play` itself in a window.
