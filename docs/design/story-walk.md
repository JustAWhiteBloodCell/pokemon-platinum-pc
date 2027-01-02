# The story walk

`pt_walk_story` plays the story from a new game by a list of goals, without a window, to show how far it can be played
through. `src/apps/story_walk*`, `src/apps/story_goals*`, the list in `tools/story/goals.txt`.

    pt_walk_story ROM --seed N [--until STRETCH] [--keep DIR] [--from FILE --goal K] [--training 1]

## What counts

- **One seed a run.** `--seed` is the field generator's state at the new game. Nothing writes the generator after that,
  and each report names its seed. The same seed gives the same run.
- **Several seeds.** One seed proves that seed. A stretch is reported as "N of 5 seeds"; a stop on any of them is a
  fault, reported with its seed and step.
- **No help.** The walk changes the game only by steps, A, choices in battles, answers to screens and items in the bag.
  No foe is made weak, and no repel, item or flag is given.
- **Played and clean.** A stretch is played when its goals are met. It is clean when nothing in it was passed over by a
  simpler way: a battle rule not measured (battle-engine.md, Playing on), a script dropped, a screen closed at once.
  The report lists each with its zone. Clean says only what the engine reports of itself. It does not cover a fault the
  engine does not know of, the drawn screens and their keys (battles and screens are answered through `Game`'s calls),
  or how anything looks: no picture is compared with the game's.
- **Not the game's draws.** The engine's generator goes in step with the game's only for the short stretch below. A run
  shows that ours goes on, not that it does what the game does with the same keys.
- **The clock.** A walk begins on 1 January 2026 at 12:00:00, and the clock goes on with the frames. The hour picks the
  wild Pokémon, and the date some zones' weather.

## Result

2027-01-01, seeds 1 to 5, from a new game to the Hall of Fame, where the walk ends and the credits begin: 63 of the 124
places. It was played in thirteen parts, because a walk goes on from what is won, not from a new game each time. A
battle lost is tried again, up to 15 times a goal, with two levels of training between; how often each seed lost is
below.

- Stretches 1 to 18, to Veilstone City's badge: from a new game, on 1314141e with its list (put into main as 70df98bb).
  Seeds 2 to 5 played it in one run. **Seed 1 stopped once** and went on after a repair of the walk.
- Stretches 19 to 21: each seed from its own game save at the end of stretch 18, so on a newer engine, on cc852754 (put
  into main as 330975db, on newer battle rules). All five played it in one run.
- Stretch 22: each seed from its own game save at the end of stretch 21, on 5596062d. That engine has the marts' message
  fixed (fc075056), which kept trainers from seeing the player after a mart, and newer battle rules (23ab898e). Seeds 1,
  3 and 5 played it in one run. **Seeds 2 and 4 stopped once**, at one place, and went on after a repair of the list, on
  71f04091, which has the same program.
- Stretch 23: each seed from its own game save at the end of stretch 22, on c5e3fadb. Seeds 1, 4 and 5 played it in one
  run. **Seeds 2 and 3 stopped once**, at one place in the gym, and went on from their game save before it on 5a51e385
  (put into main as 3f96075a). There the walk's search and its choice of a move are changed, and the engine's sight is
  mended (74ee12e0).
- Stretch 24: each seed from its own state at the end of stretch 23, on 6298288e. All five played it in one run. That
  engine has newer battle rules, and a warp into a building takes the player off the Bicycle (8d51be98); a trial of seed
  1 without that rode out of a Pokémon Center and could not enter Route 210's tall grass.
- Stretches 25 and 26: each seed from its own game save at the end of stretch 24, on 1f02fe30 with the list of 43abc4c3.
  All five played stretch 25 in one run, and seeds 2 and 5 stretch 26. **Seeds 1, 3 and 4 stopped once**, at one place
  in Mt. Coronet, and went on from their game save before it, in Eterna City, on 4bb61002 with the walk and the list of
  4cb13134.
- Stretch 27: each seed from its own game save at the end of stretch 26, on 6c25e79b with the list of cceec4c7. All five
  played it in one run.
- Stretch 28: each seed from its own game save at the end of stretch 27, on 6d60ad01 with the list of 6cd9076d. All five
  played it in one run. That engine has the four rules that stretches 25 and 27 passed over.
- Stretch 29: each seed from its own game save at the end of stretch 28, on a9bd9113. Seeds 2 to 5 played it in one run.
  **Seed 1 stopped once**, after a lost battle, and went on from its game save before the climb, in Hearthome City, on
  cc7c61eb: the walk had tried to train past level 100.
- Stretch 30: each seed from its own save at the end of stretch 29, on 956bed7d. Seeds 2 to 5 played it in one run.
  That walk uses its strongest move against a trainer's Pokémon whatever its level (Battles, below); the stretches
  before keep their results. **Seed 1 stopped once**, after a battle lost to Giratina, as its list had no way back to
  him. It played the stretch again from the same save on ffe8a994, which has the way back, and where the holes that
  were filled stay filled for it (cedacc68).
- Stretch 31: each seed from its own game save at the end of stretch 30, on ffe8a994, seed 1 in one run with stretch 30.
  All five played it in one run.
- Stretches 32 and 33: each seed from its own game save at the end of stretch 31, on a4ff5ffa (put into main as
  3e3eee3f, on newer rules for held items). Seeds 3 and 4 played them in one run. **Seeds 1 and 2 stopped once**, at
  one tile in Victory Road, where a trainer may come to stand, and went on from their game save before the cave with
  the list of c5dcc563. **Seed 5 stopped three times.** Its Pokémon for Surf cannot learn Waterfall, so a list of its
  own sent it back to Route 213 to catch one that can, in two tries; a new game now catches only such a one. Then it
  lost to the Champion until the mart's price stopped the walk. It went on from its game save before the Elite Four on
  34c31321 (in main 052a1426), which has two changes of the walk for it (Battles, below).

**All five from a new game on one program, with no repair: 0 of 5.** 2027-01-01, on 267819c8 with its list. Each seed
met the first 64 goals, to the end of Team Galactic's visit at Valor Lakefront, and entered 39 places; each stopped at
the next goal, on the way to Hearthome City. Seeds 1, 3 and 5 stopped in Pastoria City's mart: they had read a
signboard, and play took the closed board for one on the screen, so the clerk's message stayed after the mart. Seeds 2
and 4 came weak to Route 213's east side and knew no way to their nurse, who is behind the hotel. The second is the
list's fault; the first is play's, mended in dbaa8987. Play passed over three rules, one each on seeds 2, 3 and 4: a
faint from Bide in a double battle, Skull Bash called by Metronome, and Beat Up in a double battle. Tried again from
the saves before their stops, all five went on to the Hall of Fame after more repairs of the list: the way back to
Cyrus after a loss to him, the way out of Sendoff Spring after one there, two rocks in Victory Road, and `onward` where
no way leads back to a nurse.

**All five again, with no repair: 2 of 5.** 2027-01-02, on f8de4306 with its list (in main 32e74d92, on newer battle
rules). Seeds 4 and 5 played the whole story in one run, from the new game to the Hall of Fame, through 62 places: seed
4 lost 26 of its 2224 battles and seed 5 27 of 3235. Seeds 1 and 2 stopped at Spear Pillar, at goal 115 of 141: the two
at the top let no one by who has only one Pokémon able to battle, and the rest of the party had fainted. Seed 3 stopped
at goal 91: after a loss at Lake Verity it did not find its way back from the grass to the nurse in Jubilife City.
Nothing in the engine stopped a seed. Play passed over five rules: the three above, Assist in a single battle (seeds 1
and 5), and a move of effect 117 at a hidden Pokémon (seed 5). Tried again from the saves before their stops, seeds 1,
2 and 3 went on to the Hall of Fame after repairs: Revives from Snowpoint City's mart for Spear Pillar, `onward` from
Victory Road's first lower floor on, and a count of how often the walk leaves a zone by one door or edge.

**A third time, with no repair: 2 of 5.** 2027-01-02, on 8172ba98 with its list. Seeds 4 and 5 again played the whole
story in one run, through 62 places, and play passed over nothing: both are clean. Seed 4 lost 27 of its 2169 battles
and seed 5 23 of 2332. Seeds 1 and 2 stopped at goal 121 of 141, after a loss at Sendoff Spring: the list named a nurse
whom no way leads to from the grass where the walk trains, a fault of the last repair. Seed 3 stopped at goal 91 again,
after a loss at Lake Verity: its search took the message of a Pokémon at its last HP from poison for a scene at every
tile, and saw no way past it. So two stops are the list's fault and one the walk's, none the engine's. Of battle rules
play passed over one, Assist with a fallen party member (seed 1). Tried again from the saves before their stops, all
three went on to the Hall of Fame, seed 2 after one more repair of the list: it heals in Jubilife City on its way back
from Sandgem Town. From the state kept before seed 3's stop, the program of the run stops at the same tile again, and
the one whose search sees past the poison goes on.

The parts, each seed's own:

| Stretches | Reached | Places entered | Played | Clean |
|---|---|---|---|---|
| 1 to 7 | the first badge, then the double battle back in Jubilife City | 12 of 124 | 5 of 5 seeds | 5 of 5 seeds |
| 8 | Route 204, the Ravaged Path, Floaroma Town | 15 of 124 | 5 of 5 seeds | 5 of 5 seeds |
| 9 | Floaroma Meadow, the Valley Windworks, Route 205 | 18 of 124 | 5 of 5 seeds | 5 of 5 seeds |
| 10 | Eterna Forest, Eterna City | 20 of 124 | 5 of 5 seeds | 5 of 5 seeds |
| 11 | Route 211's west end, Eterna City's gym | 21 of 124 | 5 of 5 seeds | 5 of 5 seeds |
| 12 | Team Galactic's building, the Bicycle | 23 of 124 | 5 of 5 seeds | 5 of 5 seeds |
| 13 | Route 206 with its Cycling Road, Route 207 | 25 of 124 | 5 of 5 seeds | 5 of 5 seeds |
| 14 | Mt. Coronet, Route 208, Hearthome City | 28 of 124 | 5 of 5 seeds | 5 of 5 seeds |
| 15 | Hearthome City's Contest Hall and gym | 29 of 124 | 5 of 5 seeds | 5 of 5 seeds |
| 16 | Route 209, Solaceon Town | 31 of 124 | 5 of 5 seeds | 5 of 5 seeds |
| 17 | Routes 210 and 215, Veilstone City | 34 of 124 | 5 of 5 seeds, one after a repair | 4 of 5 seeds |
| 18 | Veilstone City's gym | 34 of 124 | 5 of 5 seeds | 5 of 5 seeds |
| 19 | the double battle at Veilstone City's storehouse | 34 of 124 | 5 of 5 seeds | 5 of 5 seeds |
| 20 | Route 214, Valor Lakefront, Route 213, Pastoria City | 39 of 124 | 5 of 5 seeds | 4 of 5 seeds |
| 21 | Pastoria City's gym | 39 of 124 | 5 of 5 seeds | 5 of 5 seeds |
| 22 | Route 212, Route 210's north part, Celestic Town and its ruins | 41 of 124 | 5 of 5 seeds, two after a repair | 4 of 5 seeds |
| 23 | Route 218, Canalave City and its gym | 43 of 124 | 5 of 5 seeds, two after a repair | 2 of 5 seeds |
| 24 | Iron Island, Canalave Library, Lake Valor and its cavern | 47 of 124 | 5 of 5 seeds | 5 of 5 seeds |
| 25 | Lake Verity with Team Galactic, by Veilstone City, Hearthome City and Oreburgh City | 47 of 124 | 5 of 5 seeds | 1 of 5 seeds |
| 26 | Mt. Coronet's north side, Routes 216 and 217, Acuity Lakefront, Snowpoint City | 51 of 124 | 5 of 5 seeds, three after a repair | 5 of 5 seeds |
| 27 | Snowpoint City's gym, Lake Acuity | 52 of 124 | 5 of 5 seeds | 0 of 5 seeds |
| 28 | back over Mt. Coronet, Team Galactic's headquarters in Veilstone City | 53 of 124 | 5 of 5 seeds | 5 of 5 seeds |
| 29 | up Mt. Coronet, Spear Pillar, into the Distortion World | 55 of 124 | 5 of 5 seeds, one after a repair | 5 of 5 seeds |
| 30 | through the Distortion World to Sendoff Spring | 56 of 124 | 5 of 5 seeds, one after a repair | 5 of 5 seeds |
| 31 | the professor in Sandgem Town, Route 222, Sunyshore City with its lighthouse and gym | 60 of 124 | 5 of 5 seeds | 5 of 5 seeds |
| 32 | Waterfall, Route 223, Victory Road | 62 of 124 | 5 of 5 seeds, three after a repair | 5 of 5 seeds |
| 33 | the Pokémon League: the rival, the Elite Four, the Champion, the Hall of Fame | 63 of 124 | 5 of 5 seeds, one after a repair | 5 of 5 seeds |

To Veilstone City's badge:

| Seed | Goals | Battles | Double | Lost | Trips to the nurse | Wild Pokémon met (the gate's average) | Time |
|---|---|---|---|---|---|---|---|
| 1, to its stop | 55 of 57 | 2430 | 19 | 35 | 79 | 2358 (2339.8) | 1361 s |
| 1, gone on from goal 54 | 57 of 57 | 991 | 5 | 19 | 51 | 933 (927.6) | 39 s more |
| 2 | 57 of 57 | 887 | 5 | 16 | 42 | 835 (811.6) | 603 s |
| 3 | 57 of 57 | 193 | 3 | 4 | 19 | 155 (151.9) | 310 s |
| 4 | 57 of 57 | 560 | 5 | 12 | 34 | 512 (512.2) | 445 s |
| 5 | 57 of 57 | 234 | 3 | 5 | 22 | 190 (183.8) | 342 s |

On to Pastoria City's badge, counted from the new game; the time is this part's:

| Seed | Goals | Battles | Double | Lost | Trips to the nurse | Wild Pokémon met (the gate's average) | Time |
|---|---|---|---|---|---|---|---|
| 1 | 62 of 62 | 1484 | 6 | 25 | 63 | 1412 (1413.4) | 136 s |
| 2 | 62 of 62 | 1239 | 6 | 20 | 52 | 1177 (1163.1) | 118 s |
| 3 | 62 of 62 | 238 | 4 | 5 | 23 | 192 (185.3) | 80 s |
| 4 | 62 of 62 | 566 | 6 | 12 | 36 | 513 (514.4) | 44 s |
| 5 | 62 of 62 | 905 | 4 | 17 | 43 | 842 (798.0) | 204 s |

On to Celestic Town, counted from the new game; the last three columns are this part's:

| Seed | Goals | Battles | Double | Trips to the nurse | Wild Pokémon met (the gate's average) | Lost here | Leader's level at the end | Time |
|---|---|---|---|---|---|---|---|---|
| 1 | 77 of 77 | 1529 | 8 | 69 | 1439 (1436.6) | 0 | 74 | 248 s |
| 2 | 77 of 77 | 1282 | 8 | 59 | 1202 (1187.1) | 0 | 69 | 258 s to its stop, 84 s after |
| 3 | 77 of 77 | 374 | 9 | 34 | 304 (304.4) | 2 | 52 | 405 s |
| 4 | 77 of 77 | 714 | 8 | 44 | 639 (648.7) | 2, and 3 taken back | 60 | 340 s to its stop, 142 s after |
| 5 | 77 of 77 | 953 | 7 | 50 | 868 (830.9) | 1 | 67 | 238 s |

On to Canalave City's badge, counted from the new game; the last three columns are this part's:

| Seed | Goals | Battles | Double | Trips to the nurse | Wild Pokémon met (the gate's average) | Lost here | Leader's level at the end | Time |
|---|---|---|---|---|---|---|---|---|
| 1 | 82 of 82 | 2044 | 8 | 95 | 1934 (1917.7) | 8 | 91 | 225 s |
| 2 | 82 of 82 | 1306 | 9 | 62 | 1213 (1196.1) | 0, and 1 taken back | 71 | 80 s to its stop, 14 s after |
| 3 | 82 of 82 | 416 | 10 | 40 | 333 (335.4) | 1 | 57 | 61 s to its stop, 32 s after |
| 4 | 82 of 82 | 1463 | 9 | 83 | 1361 (1362.0) | 14 | 89 | 317 s |
| 5 | 82 of 82 | 1726 | 8 | 88 | 1616 (1535.3) | 12 | 92 | 300 s |

On to Lake Valor's cavern, counted from the new game; no battle was lost here:

| Seed | Goals | Battles | Double | Trips to the nurse | Wild Pokémon met (the gate's average) | Leader's level at the end | Time |
|---|---|---|---|---|---|---|---|
| 1 | 88 of 88 | 2064 | 8 | 97 | 1951 (1940.2) | 91 | 112 s |
| 2 | 88 of 88 | 1333 | 9 | 64 | 1238 (1215.4) | 72 | 117 s |
| 3 | 88 of 88 | 441 | 10 | 42 | 354 (355.9) | 58 | 122 s |
| 4 | 88 of 88 | 1488 | 9 | 85 | 1384 (1381.6) | 89 | 114 s |
| 5 | 88 of 88 | 1749 | 8 | 90 | 1638 (1556.3) | 92 | 93 s |

On to Snowpoint City, counted from the new game:

| Seed | Goals | Battles | Double | Lost at Lake Verity, on Route 216 | Trips to the nurse | Wild Pokémon met (the gate's average) | Leader's level at the end |
|---|---|---|---|---|---|---|---|
| 1 | 96 of 96 | 2117 | 10 | 0, 0 | 99 | 1986 (1971.3) | 93 |
| 2 | 95 of 95 | 1515 | 11 | 0, 1 | 67 | 1398 (1369.1) | 76 |
| 3 | 96 of 96 | 1482 | 13 | 3, 1 | 63 | 1372 (1362.5) | 68 |
| 4 | 96 of 96 | 1548 | 11 | 0, 0 | 87 | 1423 (1412.7) | 91 |
| 5 | 95 of 95 | 1796 | 10 | 0, 0 | 91 | 1668 (1589.0) | 94 |

The repaired list has one goal more.

On to Lake Acuity, counted from the new game:

| Seed | Goals | Battles | Double | Trips to the nurse | Wild Pokémon met (the gate's average) | Leader's level at the end | Time |
|---|---|---|---|---|---|---|---|
| 1 | 100 of 100 | 2344 | 10 | 108 | 2210 (2189.2) | 97 | 242 s |
| 2 | 100 of 100 | 2044 | 11 | 89 | 1919 (1912.3) | 90 | 704 s |
| 3 | 100 of 100 | 1732 | 13 | 75 | 1617 (1594.1) | 77 | 345 s |
| 4 | 100 of 100 | 1632 | 11 | 92 | 1505 (1486.3) | 93 | 101 s |
| 5 | 100 of 100 | 1869 | 10 | 95 | 1740 (1660.8) | 95 | 38 s |

**Seeds 1's, 3's and 4's stop.** Weak on Routes 216 and 217, they went back to the nurse in Eterna City. Mt. Coronet's
boulders stood in their places again, and the list named the pushes only for the way north. Now the walk pushes the
boulders that the list names each time it crosses, both ways, and the lodge on Route 216 is its nurse there.

**Seeds 2's and 4's stop.** The last trainer on Route 210's way west turns about. While he looked away the walk slipped
past him, and as long as he is unbeaten his tiles shut the way for its search. Its way to talk to him then led along the
narrow plank to a dead end (open item O334). The list now names the last steps up to him. Both seeds went on from their
game saves of the goal before. The save took back what they had played of that goal: for seed 4, three lost battles.

**Lost in stretch 22.** Seed 3 lost once on Route 212 and once in Route 210's double battle, seed 4 twice and seed 5
once on Route 210. All five won the battle with Cyrus in the ruins at their first try; a trial of seed 4 before them
lost it twice and won the third.

**Seeds 2's and 3's stop.** On the gym's second floor a trainer who stands on the ground floor, 20 tiles below, saw the
player step onto a slider. The game does not allow that, and the engine does not since 74ee12e0. The battle kept the
slider from starting. A step off it and back on starts it, but the walk's search did not wait for a lift's ride and
took that tile for one it knew, so it found no way: the stop was the walk's. Both faults are mended, and both seeds
then played the gym by the same list as the others.

**Lost in stretch 23.** Seed 1 lost 7 battles to the gym's leader and 1 to a trainer there; seed 4 lost 6 to the leader,
4 to the gym's trainers and 4 to the rival in the city; seed 5 lost 11 to the leader and 1 to a trainer. These three
played the gym with the old choice of a move, seeds 2 and 3 with the new one (Battles, below). A trial of seed 3 with
the old choice lost 14 battles in a row to the leader and gave up; with the new one it lost 1 and won.

**Seed 1's stop.** On Route 215 its leader, at level 60, lost one double battle 15 times, with training between. The
foes send in Drifblim, a Ghost that flies. Of the leader's moves only Leaf Storm touches it, and its 5 PP had gone to
weak foes. So the walk's choice of a move was changed (Battles, below) in 14684675. Seed 1 went on from its game save of
the goal before, on that program, whose engine has newer battle rules too (915db8df), and won the battle at its first
try. Its second row counts from the new game to the end, without the battles after goal 54 that the save took back.
Seeds 2 to 5 were played with the old choice up to there; from stretch 19 on all five have the new one.

**Passed over: two rules on seed 1, one on seed 5.** On seed 1, in that double battle, a stage lowered on a battler with
Hyper Cutter; play has the game's own rule since 1c816254. On Route 214, Speed Boost on the turn its holder switched in,
which play has since 4b51f44d. The lost tries of Route 215 met four more: two moves at a foe whose type they cannot
touch, Metronome calling a move with no handler, and Struggle in a double battle. On seed 5, on Route 210: a switch onto
Stealth Rock or Toxic Spikes, in a battle it won; play has the rule since ade55045. The part of seed 4 that was taken
back met one more: both of the player's battlers down with a member left.

**Passed over in stretch 23, on seeds 1, 4 and 5.** On Route 218, moves used at a Pokémon behind a substitute, of
effects 69, 147, 204 and 257; play has them since 7faf9af8. The part of seed 2 that was taken back met one of them too.
In one lost battle with the gym's leader, seed 5 met one more: the trainer's switch or item in the turn in which the
player switches.

**Passed over in stretch 25, on seeds 1, 2, 4 and 5.** In the two double battles at Lake Verity, on 1f02fe30: a trainer
with AI flag 7 and only status moves (seeds 1, 2 and 4), and the trainer AI's guess of an ability with a move of effect
265 (seed 5). Play has both since d3e58340: the four seeds played those battles again on 6d60ad01 from their game saves
before them, won, and nothing was passed over.

**Passed over in stretch 27, on all five.** In the battles with Snowpoint City's gym leader: a trainer with AI flag 1
and a typed status move at a target four times weak to its type. In one that seed 3 lost, also recoil that knocks out
both. Neither is in that engine; play has them since 4bf52bfe and 8bec5a16. All five played the stretch again on
6d60ad01 from their game saves before the gym: nothing was passed over, and each lost as often as before.

**Lost and trained before each gym.** After a loss the walk trains two levels. Lost in each stretch that ends in a gym's
badge, and the leader's level at the badge:

| Seed | Oreburgh | Eterna | Hearthome | Veilstone | Pastoria | Canalave | Snowpoint | Sunyshore |
|---|---|---|---|---|---|---|---|---|
| 1 | 0, 17 | 1, 28 | 14, 60 | 0, 61 | 5, 72 | 8, 91 | 2, 97 | 3, 100 |
| 2 | 0, 17 | 0, 28 | 11, 55 | 0, 58 | 4, 67 | 0, 71 | 7, 90 | 0, 94 |
| 3 | 0, 17 | 1, 28 | 0, 32 | 0, 37 | 1, 42 | 1, 57 | 4, 76 | 0, 85 |
| 4 | 0, 17 | 2, 30 | 8, 49 | 0, 51 | 0, 52 | 14, 89 | 1, 93 | 0, 96 |
| 5 | 0, 17 | 3, 32 | 0, 34 | 0, 39 | 12, 64 | 12, 92 | 0, 94 | 0, 99 |

At Pastoria one of seed 2's, two of seed 5's and seed 3's only loss are the rival's battle at the gym's door. That is
the walk's plain play, not the engine's difficulty: up to the League it buys no medicine, uses none in a battle, and
fights with one Pokémon far above the rest of its party.

**Lost in stretch 28.** One battle: seed 3's first try at the boss of Team Galactic's headquarters.

**Lost in stretch 29.** The battle beside Barry at Spear Pillar, once each: seed 3, and seed 1 in the part that was
taken back. No way leads from there to a nurse but all the way down, so the climb is one goal, and a lost battle begins
it again in Hearthome City.

**Lost in stretches 30 and 31.** Seed 1 lost to Giratina three times, at levels 99 and 100, each time all the way from
Hearthome City, and got past him at the fourth. The other four lost nothing. Giratina need not be won: the story goes on
after the player runs, and the walk runs when it is weak.

**Lost in stretch 33.** Seed 1 none. Seed 2 one, in the League's first room. Seeds 3 and 4 one each, to the Champion.
Seed 5 seven before its repair, six of them to the Champion, and none after it. Each loss begins the League again from
its hall. For the League the walk buys up to 30 Hyper Potions before the rival and before each try, and uses them
between the rooms and in the battles: seed 3, in a trial without them, lost in the third room.

**What the list tells the walk.** It finds its way through a zone itself. The list adds what a player reads off the
town map or a sign: that a town has a Pokémon Center, which route joins two towns, that the Cycling Road's guards let
no one through on foot, and that the guards' house at its south end joins the road's two parts. For Route 213 it adds
that the hotel's front building joins its two parts, that a house leads from it to Pastoria City, and where its grass
is. For Route 210 it adds the way round by Route 212, and names the steps past the plank and up to the last trainer.
For Route 218 it names where to Surf from, and for Canalave City's gym the order of the lifts. It names the long way
from Canalave City back east, by Eterna City, Hearthome City, Solaceon Town and Veilstone City: Route 207's slope takes
the Bicycle at full speed, which the walk does not do. Route 212 was not tried again after one trial that did not get
through; it was on the Bicycle, before 8d51be98. For Mt. Coronet it names each push of a boulder. Over the ice of
Snowpoint City's gym it names the presses that were measured in the game ([ice and
snow](../re/ice-and-snow.md#gym-walk)), since the search does not count which snowballs are broken. In Team Galactic's
headquarters it names the stairs, the pads and where the key lies: some floors have parts that no way on that floor
joins, and the search knows a floor as one place. For the climb of Mt. Coronet it names the cliffs, the pool to Surf
over, the doors and two boulders. Through the Distortion World it names every step, as `pt_walk_distortion` finds them:
the walls, lifts and boulders there are no ways the search knows. It names Sendoff Spring's lake and cliff, the visit
to the professor that opens the road to Sunyshore City, and, for the gym there, the buttons that turn its walkways. In
Victory Road it names the way in stages, as one search does not see the whole floor, with seven pushes, two rocks to
break, two cliffs, a lake and a waterfall.

**What these runs lack against the game.** A wild battle beside a companion, as in Eterna Forest, was a single battle in
stretch 10; the game has two wild Pokémon there and the companion beside the player. The engine has it since d6fb6d08.
Beside the five, not one of them, seed 3 played the Forest again on that engine from its game save there: three
wild pairs, all won, nothing passed over. It aimed at both foes and never ran; `story_walk_test` has a weak party run
from such a pair.

Pictures of the new places, one spot each, from kept states, were looked at: Hearthome City's gym, Routes 209, 210, 213,
214 and 215, Solaceon Town, Veilstone City and its gym, Valor Lakefront, Pastoria City and its gym, the menu of a battle
with two wild Pokémon beside the companion, Pastoria City's mart, Route 212, Route 210's north part, and Celestic Town
with its ruins, Route 218, Canalave City with its Pokémon Center and gym, Iron Island's shore, Canalave Library's third
floor, Lake Valor with its cavern, Lake Verity, Routes 216 and 217, Acuity Lakefront, Snowpoint City and its gym, Lake
Acuity, six spots in Team Galactic's headquarters, Mt. Coronet's first hall with the way up open, Spear Pillar, and the
Distortion World, Sendoff Spring, Spring Path, Sunyshore City, its lighthouse and two rooms of its gym, the League's
hall, its two entrances and the Hall of Fame. Nothing was missing or out of place. They were not compared with the
game's.

Places are those of [the story's order](../re/story-order.md), 124 in all. One counts when every seed's walk entered one
of its zones and met every goal of the list up to there; the report prints their ids. It does not mean that all of the
place was seen: the list goes only where the story leads. Passed by so far: Poketch Co., Jubilife TV, the Global
Terminal, the Mining Museum, the Flower Shop, the Old Chateau, Wayward Cave, Amity Square, the Poffin House, the Foreign
Building, the Day Care, Solaceon Ruins, the Cafe, the Veilstone Store, the Game Corner, Ruin Maniac Cave, the
Restaurant, Footstep House, the Great Marsh, Fuego Ironworks, and the caves of Iron Island behind its shore.

## The match with the game

The same keys in the game and in the engine, from the new game's first control in the player's room, compared as each
step of the walk ends. `tools/harness/field_match.py` plays the way to the first battle in the game and writes the keys
and what they did (24,256 frames, about 4 min); `tests/field_match_test.cpp` gives the engine the same keys:

    tools/harness/run.sh tools/harness/field_match.py ROM OUT
    PT_ROM=ROM PT_FIELD_MATCH=OUT field_match_test

- **One seed.** The engine's field generator starts so that it is the game's at first control. Nothing writes it after.
  The names are the game's too: the length of a page decides which press turns it. So are the frames it reads the keys
  on, every second one, which a long load moves by one (re/options.md, Held keys are seen every second frame).
- **Compared:** the zone and tile, all flags and variables, the money, the party's size and the generator.
- **Cut out:** the frames the game takes to load a map at a warp, about 50, dark, in which the engine has nothing to
  do. In all six the generator draws only at the load's two ends, as the people are placed and at their first update,
  and nobody moves between. So the cut hides time and nothing else. Steps that end in a load or a warp's fade are left
  out of the comparison.

2027-01-02, one state of the generator:

| Compared | The same to | Then |
|---|---|---|
| Generator, place, flags, variables, money, party | frame 19,863, near the end of Route 201's long scene | Our scene ends about 90 frames sooner: at three places ours takes an A press that the game does not take yet, each worth a round of the walk's 36-frame taps (O289). The 27 pages turned before the first of them turn on the game's frame |

To there it is a match, the people's draws on both sides of a border too. No wild Pokémon is met and no battle is fought
before the end. Found by it and corrected: a message's last wait, B at a page's end (re/talking.md, The message's keys),
the frame a page turns on and the first letter after it (re/options.md, The press that turns the page),
a wandering person's first wait, the walked steps' variable, the step out of a door and the step over a border
(re/field-movement.md).

`pt_play --new-game --state FILE --picture OUT.ppm` draws a state that `--keep` left.

`--keep` leaves three files a goal, and `stopped.*` where the walk stops:

- `.state`: the whole game, but a later engine with another state format cannot read it;
- `.sav`: the game's own battery save, whose format stays, so `--save FILE.sav --goal K` goes on from it on any engine,
  as CONTINUE does;
- `.run`: text, with what a game save does not hold: the generators' states, the step counter, the report's counts and
  the ways known. A run that goes on takes them, so its seed's draws go on too and do not begin again.

Lost from a game save are the people's places, which are the zone's own again. So the draws of people who walk come at
other frames, and the run plays on differently from the one that did not stop.

A state kept after that needs the same `--save` with its `--from`.

## Ways

A second game, the scout, takes a copy of the state and tries each direction from each tile it can stand on, by play's
own rules. The walk then follows the way found and searches again when a battle or a scene moved the player. The scout's
states are thrown away. It draws from a generator of its own, put back before each step it tries, never from the real
game's to come. So a way is picked by the ground alone, and the walk meets what its seed gives.

The search tries the places nearest the aim first: by the steps to a place and the tiles from there to go. The aim is
the tile asked for, or for a zone the tiles an earlier search of the run saw a step lead over from; with none known it
goes outward from the player. A step that bumps ends there, and while the zone's steps have done no more than walk a
tile, none is tried toward a place found before. The place it began on is tried, as it may be a warp's tile. A run that
goes on from a kept state knows no such tiles at first, so it may pick another way of the same length.

The report counts the steps on tiles that meet wild Pokémon, the battles they began, and how many the engine's encounter
gate gives on average for the same steps. The two should be about equal.

A step that starts a script ends a way. If no way leads to the goal, the walk goes into the nearest script, as a player
walks into a scene, and searches again: first one it has entered least often from its tile, then the nearest. The
nearest alone went to and fro at Eterna Forest's entrance, where the companion joins and leaves. Before a script, and
before a way round through other zones, it clears a rock or a tree away, if a member knows Rock Smash or Cut. A wild
battle on the way to the rock is no try. Before a way round it also goes past a trainer who looks across the way. Each
zone it sees behind an edge or a warp is remembered, so that it finds its way back from where a lost battle wakes it. A
zone may have two parts that only a house or a cave joins, and the search knows it as one place. So on its way to a
zone the walk leaves each zone at most 3 times by one door or edge, and then looks for another way out.

A push moves the boulder and not the player, so the search does not find it: the list names each one.

On the Bicycle the walk goes from tile to tile without letting the pad go. Cycling Road pulls a rider who does.

## Battles

The move with the highest power × accuracy × same-type bonus × type chart × the user's attack, from the first able
member. Against a wild foe 20 or more levels below, it is the move with the most PP left among those it does not
resist, then among those that do something: always the strongest left seed 1's leader with no PP for the one move that
could touch a Ghost. Against a trainer's, as six may come in a row, it is the one that needs the fewest turns, by the
species' base defence and the foe's HP bar, then the one with the most PP left: seed 3 lost to Cyrus at level 83 with
Cut, and to the Champion with no Earthquake left for the one Pokémon that nothing else touches. The last 5 PP of the
only move that touches a Ghost are kept for one: seed 5 lost to the same Pokémon with no Leaf Storm left. It uses what
a player sees: the foe's level, HP bar, types and that it floats, not its stats, and no turn is tried on a copy first.
If no move does anything to a foe, it aims at the other one, or a member that can comes in. Each choice against a
trainer and in a double battle is in the log. Under a third of the party's HP a wild battle is run from, also one with
two wild Pokémon beside a companion, and the walk goes to the nurse; where a run is barred, as under Mean Look, it
fights on. In the Distortion World, at Sendoff Spring and in the League's rooms it goes on, as no way leads to a nurse;
so it does where the list says `onward`. After a loss it trains two levels, to 100 at most, in the grass named last and
heals. Both times it walks back to the zone it was in and plays the goal again. A new move takes the place of the
weakest if it is better; moves the way needs (Cut, Rock Smash and so on) are kept.

`--training 1` tries before each goal whether a battle lost on its way could be made good. It puts the player where that
loss would wake them, by the game's own rule, and goes to that grass, to the nurse, and back to the zone or to the
goal's first one. Then the game and the ways known are put back. What it cannot reach is reported, and the run ends at
1. A loss later in a goal may still leave from another place.

## The goal list

`stretch` begins a stretch; they are counted from 1. `goal` begins a goal, with the conditions that end it: `flag N`,
`var ID LEAST`, `beat TRAINER`, `badge BIT`, `zone N`, `party COUNT`. Without one, the end of its orders ends it.

| Order | Does |
|---|---|
| `to ZONE` | goes there |
| `at X Z [WAY]` | goes to the tile, then a step `u`, `d`, `l` or `r` |
| `go WAY STEPS [WAY STEPS ...]` | that many steps each way, with A before a person or a boulder and no search: for the Distortion World's walls, lifts and boulders |
| `again ORDER` | the order, but only once a battle of this goal was lost: the way back to where the goal began |
| `first ORDER` | the order, but only once, and not after a battle of this goal is lost: the way out of a place the loss takes the player from |
| `press`, `talk PERSON`, `wait FRAMES` | A; to a person and A; stands |
| `heal`, `train LEVEL` | to the nurse; in the grass until the leader has the level |
| `nurse ZONE X Z WAY`, `grass ZONE X Z WAY` | where these are from now on |
| `onward` | no trip to the nurse for the rest of this goal, or until a battle is lost: no way leads back to one |
| `untrained` | no training after a lost battle from now on: no way leads back to the grass |
| `teach ITEM MEMBER SLOT` | a TM or HM from the bag |
| `buy ITEM COUNT` | the next mart sells the walk the item, until the bag has so many or the money ends; `at` and `press` go to the clerk |
| `medicine ITEM`, `mend` | from now on the walk uses this item on its leader when it has under half of its HP in a trainer's battle; uses it on its leader now, until it is whole or none is left |
| `revive ITEM` | uses it on each member that has fainted, while the bag has one |
| `catch BALL SPECIES...` | in the grass until the party has one of the species; the ball is thrown at the first met |
| `ride` | gets on the Bicycle |
| `gate ZONE` | from now on gets on the Bicycle before it enters this zone |
| `way FROM TO [X Z WAY]` | a way between two zones, as the town map shows it, known from now on; with a tile, by that tile and the step past it |
| `push FROM TO X Z WAY` | on the way from one zone to the next, a boulder to push with Strength from this tile; the pushes are made in the list's order each time the walk crosses, as the boulders are back by then |

Numbers only, no text of the game.

## Limits

Battles and screens are answered through `Game`'s calls, not through the drawn screens and their keys, so a fault of a
screen does not show here. A choice box takes its first answer, SHIFT's question a no, and a Pokémon that hatches gets
no nickname. A shop the list names no purchase for is closed with nothing bought, which the report lists; no Potion is
bought or used.

The way through a puzzle is in the list, not found by the walk: in Veilstone City's gym each bag to push, from which
tile and which way. The walk waits while a bag slides.
