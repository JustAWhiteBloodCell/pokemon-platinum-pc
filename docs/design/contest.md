# The contest

The stage that command 257 runs in the Contest Hall: dressing, the Visual, Dance and Acting rounds, and the results
([script-commands/200-299.md](../re/script-commands/200-299.md), The Contest Hall). Capability `contest-sim`.

Evidence: the explainer's `contest-stage-design.txt` (2026-12-13) says where to look; nothing in it has run yet, so
each rule below is `likely` until its harness record (`tools/harness/contest_*.py`) confirms it, and it moves to
`docs/re/contest.md` then. The set-up before the stage (250, the computer entrants, the reseeded generator) is
`confirmed` already.

## What is built

`src/sim/contest` holds the Visual round's values and score (`conditionValue`, `dressUpValue`, `visualScore`), the
results (`totals`, `places`), the rounds by mode (`hasRound`) and the draws' sequence (`Draws`, the ties so far);
`tests/contest_test.cpp` checks each against numbers worked from the rules and against `tools/harness/contest_stage.py`'s
contest ([re/contest.md](../re/contest.md), C1-C3). `src/sim/contest_acting` plays an Acting turn (appeals, the effects as one handler each, voltage, the share
bonus, the next order), with `tests/contest_acting_test.cpp`. `src/sim/contest_choice` picks a computer's move and
judge from the ROM's rules (overlay 17), with `tests/contest_choice_test.cpp`. `src/sim/contest_dance` reads the
songs and gives a round's tempo, judges a step (`judge`, `points`) and plans a computer lead's steps (`planLead`),
a computer backup's answers (`planBackup`), and plays a whole pass (`playPass`, seeded by `Draws::danceSeeds`), with
`tests/contest_dance_test.cpp`, which replays a real contest's whole Dance. `src/sim/contest_stage` plays a whole
stage (`playStage`): the mode's rounds from each entrant's condition, dress-up, moves and skill and the player's play,
then the totals and places, with `tests/contest_stage_test.cpp`. The Dance's lead order and Acting's first order are
given to it (`StageOrders`); after a Dance, Acting starts from the Visual + Dance order (`afterDance`, C13). The theme
comes from 250's first draw (`themeOf`, C11), and a computer's dress-up value from its design for the theme
(`readDesigns`, `dressUpValue`, C12). The stage can be played a step at a time (`Stage`), as a screen shows it;
`playStage` is those steps. 257 opens `Screen::ContestStage`; in `pt_play` the contest screen opens on it (The
screens), and without a screen play (`src/apps/play_contest.cpp`) plays it at once with a default play (O231), so the
Contest Hall's script runs through. Still to come: the dressing, and the game's own picture for the screen (O234).

## The screens

`src/apps/contest_screen` is the stage as the player plays it: Visual's scores, then for each Dance pass a ready
part, the pass (its frames counted from the tempo; Up, Down, Left and Right are steps 1-4 on their frame) and its
judged steps, then for each Acting turn the move (Up, Down, Confirm; a move it may not show again is refused) and the
judge (Left, Right, Confirm; Cancel back to the move) and the turn's scores, then the totals; Confirm goes on between
parts. In a pass a computer leads, the computers' steps are worked out as it starts, from a copy of the stage, and
shown as their frames come, as they answer the lead and not the player. When it closes, the presses and choices go
back to play as a `PlayerPlay`, and play plays the same stage from them (`Game::closeContestStage`), so its places
are the screen's. `FieldMenus` opens, steps and draws it (`src/apps/field_menu_contest.cpp`);
`tests/field_menu_contest_test.cpp` plays a contest through with the keys.

`src/apps/contest_view` draws a first picture of our own, not the game's (O234): the menu window, each entrant's row
with a bar or the pass's steps as arrows (green for the best values, yellow, red for a miss), the moves by their
names (bank 648) with the cursor, and the judges' voltages. `pt_menu --stage FRAME,KEYS` draws it at a frame.

## What the script gives and takes

250 sets up `script::ScriptState::Contest`: rank, category, mode, the party slot, the three computer entrants' rows
and the field generator's word as 250 found it. 257 runs the stage and waits for it (a new wait, until the stage is
over). 250 also keeps its first two draws, from which the theme (C11) and the third judge come.
The stage writes each entrant's place into `Contest::places`; the reads after it (260-277) take those, and 251
puts the generator back. So nothing the stage draws outlives the contest, except through the places and what 251
records from them (O228).

## Flow

By mode (the work's +0x121):

| Mode | Rounds |
|---|---|
| 0 | dressing, Visual, Acting, results |
| 1 | dressing, Visual, Dance, results |
| 2 | dressing, Visual, Dance, Acting, results |
| 3 (practice) | dressing, Visual |
| 5 (practice) | Dance |
| 7 (practice) | Acting |

Modes 4, 6 and 8 are link or fixed-entrant modes; play refuses them at 250. Practice has no results app: its one round
is scored by itself. Each round is a screen of its own over the stage; play's field is left and comes back as for
other screens.

### Practice

The desk's practice (script file 212 from 0x8C5) stays in zone 117 and runs 257 with mode 3, 5 or 7. The round has the
real contest's rules and draws, with the practice records' computers (250 picks them), and no results: no weights and
no tie draws. Acting starts with the player last, order 3, 2, 1, 0. The player's place is how many of the three
computers scored more in the round, so 0-3 and a tie to the player; the computers' places are not written, and 263
reads the player's. `confirmed` for Acting by `tools/harness/contest_practice.py` (2026-12-24): the order bytes (work
+0x172) were 3, 2, 1, 0 from the stage's first frame, no results screen ran, and with Acting scores 220, 220, 230 and
200 263 gave 1. The explainer's reading (`likely`, not run): Visual practice counts both of its parts together; mode 5
empties the four dress-up records first; 251 records nothing in modes 3-8. `sim::contest::Stage` plays practice this
way (`isPractice`); play does not empty the dress-up records.

## State

`sim::contest::Stage`, kept in play's state while the stage runs:

- the entrants: the player's Pokémon and the three computers' (level 10, the record's moves and contest stats);
- each entrant's results record: Visual condition, Visual dress-up, Dance score, Acting score, place;
- the round in play and its own state (below);
- the field generator's word and the Dance's computer dancers' own generators (below).

Everything the stage reads is in this state and the round's inputs, so the same state and inputs give the same
results.

## Random numbers

The game's stage draws from the field generator once a frame, in every round's main loop (the dressing's does not),
and drops the value; the rounds draw more at their own sites. The ties at the results take four field draws, one for
each entrant.

So the results depend on the reseeded word from 250 and on how many frames each round took, cosmetic particles and
messages included, which the player's timing moves. Reproducing that needs the stage's every frame as the game draws
it. The sim does not: it keeps the rules and draws only at the points that decide something (the computers' choices,
their dance steps, the ties), from the field generator as 250 left it, in the game's order within each round. The
results are deterministic for the same state and inputs and follow the game's rules, but they are not the game's
results for the same presses (an open item). 251 puts the generator back, so the gap stays inside the contest.

All of the stage's field draws go through one named sequence, `sim::contest::Draws`: one function for each kind
of draw (a Dance round's seeds, an Acting choice's tie-breaks, the results' ties), called in the game's order. The
rounds ask it and never step the generator themselves, so a frame-exact sequence (the game's per-frame and cosmetic
draws between them) could replace it later without changing the rounds. The gap is O229.

The Dance's computer dancers each have the contest's own generator (state × 0x6C078965 + 1, the high 16 bits),
seeded by one field draw each at the start of each Dance round.

## Rounds

### Dressing

The player puts accessories from the save's accessory store on the Pokémon, on a theme (the stage set 250 drew,
0-11). Up to 20 accessories; only which are worn counts, not where. The computers' dress-up comes from contest_data
member 2 by stage set. The dressing scores nothing and draws nothing that decides (its four Twister calls only place
an accessory that has no position), so the time spent dressing changes no result.

### Visual

For each entrant:

- condition = (main + (n1 + n2 + sheen) / 2) × m / 100, with main the category's contest stat, n1 and n2 the two
  neighbouring categories' (category ± 1, mod 5), sheen the sixth; m is 110 with item 260 + category held, 105 with
  260 + a neighbour's, else 100;
- dress-up = the sum of the theme's points (contest_data member 3 + theme, a byte per accessory) over the worn
  accessories;
- score = the thresholds of the rank's row the condition reaches (8: Normal 10-80 by 10, Great 90-230 by 20, Ultra
  170-380 by 30, Master 320-600 by 40), plus 0 for no dress-up, else 1 + the thresholds the dress-up passes (3:
  Normal 3, 5, 8; Great 5, 10, 15; Ultra 7, 15, 23; Master 10, 20, 30).

### Dance

Four rounds, each entrant leading once. The song comes from the rank and category (no draw), and its tempo gives the
step slot. A computer lead draws its steps' slots, timing and directions from its own generator; a computer backup
draws, for each of the lead's steps, a time and a mistake roll. Every step is judged by its distance in frames from the nearest
half-slot against the dancer's four thresholds, the same for the player and the computers, giving a grade 0-4; a miss
or a backup's wrong direction is grade 4. Grades 0-4 give 2, 2, 1, 1 and 0 points, summed over every judged step,
lead's and backups', into the entrant's Dance score.

### Acting

The entrants choose a move and a judge each turn; last turn's move may not be chosen again (one effect keeps a move
open). For each performer in turn order:

1. the appeal starts at its contest effect's base points (0, 10, 20 or 30; the table at ARM9 0x020F568C, by move
   data byte 0x0C), plus what the effect's own rule adds;
2. a "next turn" effect from the turn before doubles it;
3. the judge's voltage moves by +10 when the move's kind is the contest's category, -10 for the two opposite kinds,
   else 0, kept within 0-50 (two effects stop rises or falls); reaching 50 adds 50, or 80 at the special judge.

After the four: the effects that act at the turn's end, then +30, 20, 10 or 0 for 0, 1, 2 or 3 others on the same
judge; a voltage at 50 goes back to 0. The next turn's order is by this turn's appeal, lowest first, unless an effect
sets it (first, last, or effect 14's shuffle, four field draws); on a tie the later goes first.

A computer chooses by a table of 165 rules (ARM9 0x02253C30) matched by turn and by conditions on its moves, points
and the judges' voltage; each rule adds points to moves and judges, then four field draws per move and three per
judge break ties, and one more in some cases. The judges' pool (contest_data member 1) is only where 250 draws the
third judge from (C11); in the rules only the special judge's place matters.

## Results

Each round the mode has, with weight w by mode in hundredths of a percent (0: Visual 6000, Acting 4000; 1: Visual
7000, Dance 3000; 2: 3333 each; practice 10000), turns each score s into points (s × (w / best) + 50) / 100, all in
whole numbers; then each entrant's points into a whole percentage of the best points; then that percentage into its
share of (w × 192 + 5000) / 10000 (115 and 77, 134 and 58, or 64 each), over 100. The total is the sum of the shares.
The entrants are sorted by total, highest first; equal totals go by the larger of the tie draws. Place p goes to the
entrant's record. `docs/re/contest.md` has what the harness confirms.

## Checking the rules

The rules are confirmed apart from the draws: a harness run sets the inputs (the Pokémon's contest stats and held
item, the accessories worn, the dance presses, the moves chosen) and pokes the draws' results where they decide, then
compares each round's score, the totals and the places with the sim's for the same values. The prize by rank and
category is already confirmed (`tools/harness/script_contest_results.py`).

## Data

- contest_data.narc (archive 90): member 0 the computer entrants (read), member 1 the judges, member 2 the computers'
  stage data by stage set, members 3-14 the themes' accessory points.
- The moves' contest effect and kind (move data bytes 0x0C and 0x0D) and the effect table (ARM9 0x020F568C).
- The save's accessory store.

## Order of work

1. This page; `docs/re/contest.md` with what the harness confirms.
2. sim: Visual and the results, with unit tests and a harness record of a real contest's records and places.
3. sim: Dance, then Acting, each with its frame structure and draws, and a harness record.
4. script: 257 runs the stage and writes the places; the reads after it then play.
5. screens: dressing, then each round and the results.
