# Berry patches

Save section 10's 128 patches: what is in each, how they grow with the clock, and the script commands that plant,
mulch, water and pick them ([script-commands/300-399.md](../re/script-commands/300-399.md), Commands 381-385 and 386; Commands 387, 388 and 389). Capability `berries`.

Evidence: the explainer's `berry-patches.txt` (2026-12-12) says where to look; each claim below becomes `confirmed`
when its harness record runs (`tools/harness/berry_*.py`). Confirmed so far by `tools/harness/berry_growth.py`:
section 10 lies at block 0 + 0x20C4; a patch of berry 1 (H 3, D 15, Y 1 in nuts_data.narc, ROM file 401) moves to
stage 2 with T less the minute past it, dries 15 an hour with the leftover minutes kept, holds stage 5 for 4 T, and
yields Y times its yield points after the hours dry from moisture 0 cost 2; a clock set back grows nothing and is
stored. `tools/re/check_berries.py` passes on all 64 members of nuts_data.narc (12 bytes; H not 0, D at most 100, Y
not 0). `src/formats/berries` reads both, and `src/sim/berries` holds the rules; `tests/berries_test.cpp` replays
the harness run and tests the mulch, regrowth and death rules (those are the explainer's reading, `likely`).

## State

Play keeps an `apps::Garden` (`play_berries.cpp`) as part of its state:

- `formats::berries::Patches patches`: the 128 records of 14 bytes as fields (berry index 1-64, stage 0-5, minutes
  left, leftover minutes, regrow count, berries ready, moisture, yield points, mulch 0-4, active);
- which records it could not read (a field past its range). Those go back to the save as the save had them.

Still to come with the state clock (below): the clock minute the patches were last grown to.

Play reads the records from the save (`formats::Save::patchRecords`, block 0 + 0x20C4) and writes them back. A new
game takes its patches from the table the game uses, overlay 57 + 0x220 (`formats::berries::startingGarden`): 118
pairs of a berry's item and a count, each patch ripe, as `tools/harness/berry_garden.py` checks against a new game.
The game fills patches 118-127 from memory past that table's end, which no person names; play leaves them empty.

A patch is a person of look 100 (`sim::berries::kPatchLook`) with script 2800. Its event parameter is the patch: in
the ROM's zone events the 118 such people have parameters 0-117, each once (read with `tools/re`'s event parser).

## Growth

`sim::berries::grow(Garden&, const BerryData&, std::uint64_t nowMinute)` is a pure function: whole minutes
since `lastMinute` (none if the clock went back), then the game's update per active patch (stage lengths from H and
the mulch, drying by D, yield from Y and the yield points, ripe hold, regrowth and its limit, death past the
lifespan). There is no randomness. `BerryData` is H, D and Y for each of the 64 berries, from
`itemtool/itemdata/nuts_data.narc` (archive 68).

Growth reads the state clock (below), so the same state and inputs give the same patches. Play grows the garden
each frame the field runs, as the game does in its periodic time check.

## The state clock

One clock for everything the game's RTC drives: day and night, the weekday and date commands (564, 566, 803, ...)
and the berry patches. As [D7](../architecture.md) decides, the clock is an input to the simulation and never the host
clock read inside it:

- the simulation state holds the start time (date and time of day, to the second) and the frames counted since;
- the clock now is the start time plus the counted frames at the DS's frame rate, rounded down to whole seconds;
- at start-up the platform side may seed the start time from the host clock: that is the input; a test or a harness
  record gives a fixed one;
- at run time only the counted frames move it.

The game reads it in two layers (the explainer's `clock.txt`, `likely`; to be confirmed by harness records):

- the live clock (the RTC), as above;
- the world's time, stored in save section 0 + 0x10 and read by the field and most commands (438, 616, the periods
  of the day from the table at 0x020E5418). The clock update brings it to the live clock on each map load or warp,
  and on each field frame with no script running. That update runs the daily events (once, with the days passed),
  then the minute events with the whole minutes passed (the berry patches among them), and drops the seconds. A
  clock that went back runs nothing.

### When the player changes the clock

On a DS, the save keeps the console's RTC offset and id (section 0 + 0x00), and Continue with either changed
(the owner set the DS clock, or another DS) costs a day: a 1,440-minute penalty, and the stored date set to now
(`clock.txt`, `likely`). The engine has no DS settings to change, so it keeps the save's offset and id as they are
and never applies the penalty: no host clock, time zone or move to another machine can trip it. What a host clock
change does instead is what any clock change does to the game:

- a clock later than the world's time (the host moved forward, a time zone to the east, days away): the update runs
  the days and minutes passed, as the DS does after a long time off;
- a clock earlier than the world's time (the host moved back, a time zone to the west): the update runs nothing and
  stores the earlier time, as the game does for a clock set back (`confirmed` for the patches by
  `tools/harness/berry_growth.py`); the world's time then moves on from there.

The penalty is not built, so its effect is not checked; if it is ever wanted (for a save moved from a real DS), a
harness record of Continue with a changed offset comes first.

So the engine keeps the world's time in the state too, and one update function (`sim::clock`) moves it to the live
clock and runs the day and minute events in the game's order.

### What is built

`tools/harness/berry_clock.py` confirms the tick (7 cases): it counts whole minutes from the last reading and stores
the new reading whole, so the odd seconds are lost; under a minute passes nothing; across midnight the real minutes
pass; a day forward clears flags 0xAA0-0xB5F (not 0xB60); a clock set back stores the earlier reading and day and
passes nothing. `sim::clock::tick` is that rule; `tests/clock_test.cpp` checks it and the date arithmetic.

Play keeps the record (save section 0 + 0x10: running, the last reading, the day count) and the RTC as the reading it
began with plus the frames counted since (a frame is 560,190 cycles of the 33,513,982 Hz clock). Both are in play's
saved state. Each field frame with no script running ticks it: a new day runs the daily routine (below), whole minutes
grow the garden. 803 reads the last reading, and play's hour (`Game::hour`, which 438 and the wild encounters read) is
the last reading's. A save whose clock does not run starts at play's start reading, as a new game. `pt_play` takes
the start from the host's local time in a window, or from `--clock`; its scripted runs (`--picture`, `--keys`,
`--pad`, `--steps`, `--bench`) start at 2026-01-01 12:00:00 so that they repeat.
`tools/harness/berry_active.py` confirms the patch scan: a patch becomes active on the first field frame on a new
tile in its zone, never on a warp alone; play marks the zone's patch people (the game's box around the player is a
`guess` play does not model).

### A new day

`confirmed` by `tools/harness/day_change.py` (14 cases: the clock 1, 3 and 9 days on, block 0 compared from the start
of the routine at 0x02055AC0 to its end with the field's generator pinned). It runs once for the N days that passed,
and in this order draws from the field's generator. Nothing else of block 0 changed in that state:

- flags 0xAA0-0xB5F clear; variable 0x403B falls by N, to 0 at least;
- each of the six group records' second numbers (saves.md, Group records) becomes itself x 0x6C078965 + 1, N times.
  Record 1's is today's number: it goes to 0x7F24 and 0x7F28 (the swarm's word, script-commands/200-299.md, Command
  227), and x 0x5D588B65 + 1 to 0x7238, the Battle Tower's day seed (script-commands/400-499.md, Command 477, case
  57). Variable 0x403C gets the high half of it x 0x41C64E6D + 0x3039; 0x403D is not written, as with command 592;
- 0x4041 becomes a draw mod 98 + 2;
- by the number of flags set among the 20 at 0x997 (0-7, 8-11, 12 on): a draw mod 100 up to 25, 75 or 90 puts a second
  draw mod 4, 12 or 15 in 0x404E, and a greater one 0xFF there. Then 0x405A is a draw mod 5. Flags 0x9AB and 0x9AC
  clear. With the player in zones 457 or 464 this step, its draws too, does not happen;
- two draws mod 4 each pick a flag to clear: 0x30E of zone 291, 0x30F of 292, 0x310 and 0x311 of 293, but not while the
  player is in that zone. Two draws mod 6 each clear one of 0x314, 0x315, 0x3B5, 0x3B6, 0x3B7, 0x3B8; in zone 256 these
  two are not drawn. That they bring people or things back is a `guess`.

`sim::daily::pass` is that rule, `tests/daily_test.cpp` replays the harness's cases, and play runs it in the clock's
tick. `ScriptState::dayNumber` holds today's number from the first new day in play, and until then the save's words
stand.

Not built yet:
- the daily routine's parts that state could not show (the explainer's `game-clock.txt`, `likely`): the Underground's
  spheres and its seed at 0x3CF4, the 8 counters, Pokérus days, section 30 and the TV counters;
- the per-minute timers (section 25 + 0x10, section 12 + 0x98, the TV record) and Shaymin's form;
- the tick on map load, and its skip while a script holds the field (`guess`: play skips it while any script runs);
- the time zone or clock changing while play runs: the host's time is read once, at start.

## Commands

The patch is the talked-to person's parameter 0. Whoever keeps the save gives its record in `Input::berryTree`
(berry, stage, mulch, moisture, berries ready). 381-385 read it, as the script's own changes not yet made leave it
(`commands_berries.cpp`). 386 (mulch), 387 (plant) and 389 (pick) are requests in `ScriptState` (`mulchLaid`,
`berriesPlanted`, `berriesPicked`) for play to apply at the step's end, the pick first, then the mulch, then the
planting. The script makes the rest itself: 387's game record 4, and 389's berries (a bag change) and score event 0.
388 turns the watering can on and off (Watering, below). Play gives `Input::berryTree` for the person talked to and
makes the requests at the step's end (`apps::takeTreeChanges`).

## Watering

`confirmed` by `tools/harness/berry_watering.py`, in zone 120 with four dry patches in a row and the player below them,
facing up. Times are frames from command 388 0. The explainer named the routine (`berry-growth.txt`).

- The player takes form 0x10, the watering can, at 2. The patch in front has moisture 100 at 5.
- Right or Left held: the player steps along the row, in 36 frames, with the can still toward the patches. The facing
  changes as the step starts, the tile 30 frames later, and the patch now in front is watered 35 frames after the start.
  With the key still held the next step follows at once, and a press during the first 5 frames counts too.
- It ends when Down is held, when the way is blocked (seen at both ends of the row), or 180 frames after the last
  watering or step with no key. Up, A and B do nothing. The player faces the patches again.
- The script goes on 2 frames after the end: at 187 with no key. `script_tree_pose.py` has 185 in a house, where there is
  no patch; why is not known.
- A step moves the player 1/16 of a tile every other frame, from its first frame to its 30th.
- Above the row, facing down, Up ends it instead: `likely`, the explainer; not run.
- The can is look 180 (member 157 of mmodel.narc), seven pictures, all from behind. A step shows the first four, 8 frames
  each; standing shows the last three, 8, 8 and 10 frames, from the start again after each step.

Built: `sim::berries::waterFrame` moves `script::Watering` and the player on, `Game::waterStep` runs it in place of the
field's step and waters the patch, and `PlayDrawing::showWatering` shows the can. Not measured: what the game does when
the player waters from a patch's side (ours waters nothing), and what the girl looks like (O152). Ours turns the player
back as the can starts to go away, up to 2 frames before the game does; it cannot be seen. Compared by eye with the
game's pictures of a step, 2026-12-25: the can, the step and the soil agree.

## Sprites

`PlayDrawing::showGarden` gives the drawing the patches; `sim::berries::plantLook` and `soilOf` say what each shows
(looks.md, Look 100): the plant, swaying, and the soil under it.

A patch object (movement type 100) draws nothing at stages 0-1, the sprout (graphics id 0x1000) at 2, and its
berry's three pictures at 3-5 from the overlay table the game reads (row = berry index - 1).

## Order of work

1. formats: section 10's records read and written; nuts_data's H, D, Y; checkers on every member.
2. sim/berries: Garden, grow, plant, mulch, water, pick, with unit tests of each rule.
3. script: 376-389 on `Input::berryTree` and the requests (done); the ROM pass gives a patch.
4. play: the garden in the state and the save, the requests (done); growth by the state's clock, the watering can (done).
5. field: the patch sprites by stage (done).
