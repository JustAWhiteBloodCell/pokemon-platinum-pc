# The contest's stage and results

ROM `CPUE` rev 0. What the stage that command 257 runs does, as the harness confirms it; how the sim does it is
[design/contest.md](../design/contest.md). The explainer's readings (`contest-stage-design.txt`,
`contest-dance-acting.txt`, `contest-acting-dance-2.txt`, `contest-results-pct.txt`, 2026-12-13) said where to look.

## Findings

| # | Finding | Confidence |
|---|---|---|
| C1 | The contest's work keeps a 12-byte record per entrant k at +0x124 + 12k: the Visual condition value (s16, +0x128), the Visual dress-up value (s16, +0x12A), the Dance score (+0x12C), the Acting score (+0x12E) and the place, 0 for first (byte, +0x130). | `confirmed` (C3's run, all but Dance) |
| C2 | A Visual score is the condition thresholds reached at the rank (Normal: 10, 20, … 80), plus 0 for no dress-up, else 1 and the dress-up thresholds passed (Normal: 3, 5, 8). | `confirmed` for Normal rank, values 0/0, 15/6 and 19/6; `likely` for the other ranks |
| C3 | The results turn each round's scores s, with the round's weight w by mode (mode 0: Visual 6000, Acting 4000), into points (s × (w / best) + 50) / 100, then 100 × points / best points, then × (w × 192 + 5000) / 10000 / 100; the total is the sum. Places go by total, highest first. | `confirmed` for mode 0; `likely` for the other modes' weights |
| C4 | An Acting turn: each appeal is the effect's base points and what the effect adds, doubled after effect 11; the judge's voltage moves 10 up for the category's kind and down for the two after the next, and a judge at 50 stays full to the turn's end (+50 to the one who fills it), then 0; the share bonus is 30, 20, 10, 0 for 0-3 others on the judge; the next order is the lowest appeal first, effect 1's users first, and among equal keys the later performer earlier. | `confirmed` for effects 1, 5, 11, 13 and 17 in C4's run; `likely` for the other effects and the special judge's 80 |
| C5 | A computer's Acting choice: the rules (overlay 17 + 0x18AF0) for its position score its moves by condition and target, skill 3 adding the fourth points; a move shown last turn is skipped; four move draws and three judge draws break ties, and when the chosen move pleases no judge one more draw's low byte under 230 (Normal) takes 100 from the player's judge. Conditions 1 and 13 never hold in four turns. | `confirmed` for 12 choices at Normal rank, skill 3; `likely` for the other ranks, skills and conditions not met |
| C6 | A computer entrant's Visual condition comes from its record in contest_data member 0: the stats at +0x1A (cool, beauty, cute, smart, tough) and sheen at +0x1F, with no held item. | `confirmed` for two records in C3's run |
| C7 | A Dance round: the song (overlay 17 + 0x17F44, chosen by rank and category at + 0x17FEC) gives a slot of 18,000,000 / BPM in 1/10000 frame, the lead's step count (byte +5) and the four thresholds (bytes +8..+B); the kind (+ 0x17E84) gives 16 or 12 slots, so a round is (slot × slots + 5000) / 10000 frames and has twice as many beats. A step goes to the nearest beat (beat k at (k × slot / 2 + 5000) / 10000, the earlier on a tie); its distance against the thresholds gives grade and value (0,0), (0,1), (1,2), (1,3), else (2,4); a backup's step with no lead step a half-round earlier, or in another direction, is (2,4). Values give 2, 2, 1, 1, 0 points. | `confirmed` for 24 steps of a Normal cool contest; `likely` for kind 1 and the other songs |
| C8 | A computer lead's steps, from its own generator: slots drawn % (beats / 4), redrawn on 0 or a used one (at Ultra and Master % (beats / 2) of half slots, none next to another, and an odd slot keeps only when one more draw's low byte is ≥ 0x80); in ascending slot order each step's frame is (slot × slot length + 5000) / 10000 plus one draw % (j + 2) − (j / 2 + 1), with j the skill's reach (overlay 17 + 0x19940: 1-4) ×2 Normal, ×1 Great, ÷2 Ultra, ÷3 Master; a step early or W frames late lands W − 1 frames late (W a quarter slot, a sixth for kind 1); the first direction is a draw % 4, each middle one copies the last when a draw % 100 is under the rank's chance (+ 0x19944: 90, 40, 0, 0) else draws % 4, and the last always draws. | `confirmed` at Normal for four plans; `likely` above Normal |
| C9 | A computer backup answers each lead step from its own generator: planned = (beat × slot / 2 + 5000) / 10000 + draw % (j + 2) − (j / 2 + 1), at least 0, with j the skill's reach ×2 Normal and Great, ×1.5 Ultra, ×1 Master; then a draw % 100 under j + m is a mistake, and draws % 4 + 1 until the direction differs from the lead's; else the lead's direction. m: +3 when the lead's direction (1-4) is the skill's awkward one (1, 2, 4, 3 for skills 0-3), +8 for a change of direction, +2 for a change of beat parity, +5 for 8 beats or more since the last, scaled as j. It steps half a round after the plan, but never within a slot less 2 frames (13 at 120 BPM) of its last step. | `confirmed` for the first two passes of a Normal contest; the rest `likely` |
| C10 | A whole Dance: four turns, each lead once in the stage's order, each turn two passes; at a turn's start one field draw per computer (entrants 1-3) seeds its generator, which runs on through both passes; a lead, like a backup, steps no sooner than a slot less 2 frames after its last step. Every step judged, lead's and backups', adds its points to the dancer's score. | `confirmed` for a Normal cool contest: 96 steps and the four scores |
| C11 | 250's first field draw r gives the theme (work +0x122): at Master r % 12, else {2, 3, 4, 0, 1, 5, 6, 7, 8}[r % 3(rank + 1)]. Its second draw r' picks a judge: of contest_data member 1's 8-byte records with the contest's tag (u16 +4, bits 10-11), A those whose 2-bit field for the category (bits 2c) is 1 and B those where it is 2 or 3, the judges (work +0xD0, 8 bytes each) are A[0], B[r' % \|B\|], A[1]. The special judge's place (work +0x11E) is always 1, the drawn judge. The judges' identity is not built: the rules use only the special judge's place. | `confirmed` (C11-C13's run, every rank, the cool category) |
| C12 | A computer's dress-up: entrant row k's 12 bytes at +0x22 (contest_data member 0, copied whole to work +0x10 + 0x30k) give a design per theme, of member 2's 0x54-byte designs (up to 20 accessories of 4 bytes, the count at +0x50, a backdrop at +0x52); its dress-up value is the sum of the theme's points (member 3 + theme) over the design's accessories. | `confirmed` (C11-C13's run) |
| C13 | Acting's first order (work +0x172) is 0, 1, 2, 3 from 250, and after a Dance the entrants by Visual points + Dance score, highest first, the earlier on a tie. The Dance's leads go 3, 2, 1, 0, not by score. | `confirmed` for the order after the Dance (one contest, no tie); `likely` for the tie rule and the fixed leads |

### C1-C3: a real contest

- **Run**: `tools/harness/contest_stage.py` gives the house state's empty party a Turtwig, runs `250 0 0 0 0` (Normal,
  cool, mode 0) and 257, presses A and touches Acting's move panels until the script goes on, then reads the work's
  records and the results app's arrays (points at +0x3D6 and +0x3E6, Acting's percentages at +0x406, totals at
  +0x416). From a state saved as the results app starts, it pokes the Acting scores twice and runs the results again.
- **Seen**: records (condition, dress-up, Acting) of (0, 0, 210), (19, 6, 220), (15, 6, 150) and (19, 6, 190); Visual
  scores 0, 4, 4, 4 give the points 0, 60, 60, 60; Acting's points 38, 40, 27, 34 (4000 / 220 = 18) and percentages
  95, 100, 67, 85; totals 73, 192, 166, 180; places 3, 0, 2, 1. A plain 100 × s / best would give 68 and 86. The
  pokes (k0 219; k1 230, F = 17) gave the points, percentages, totals and places the model predicts.
- **Not seen**: equal totals, so the tie draws are not checked; Dance; a round whose best score is 0.

### C4: Acting's turns

- **Run**: `tools/harness/contest_acting.py` saves a state as Acting starts in contest_stage.py's contest, then plays
  the four turns with A and touches, reading each turn's records, voltages, order and totals as the next order is
  sorted (0x02243B0C).
- **Seen**: the choices, appeals, voltages and orders that `tests/contest_acting_test.cpp` replays; the sim gives
  the same four turns and the totals 190, 240, 160, 230. Two rules came from it: effect 1's two users in turn 1 went
  in the reverse order (one key for all), and in turn 4 a cute move after judge 0 filled left it full.
- **Not seen**: the special judge's 80, effects other than 1, 5, 11, 13 and 17, and the computers' choices against
  the rules (their moves and draws are not yet logged).

### C5: the computers' choices

- **Run**: `tools/harness/contest_choice.py`, from contest_acting.py's state, reads the field generator's word as
  each of the 12 choices starts and returns, and the move records the choice fills (move, total, judge points).
- **Seen**: `tests/contest_choice_test.cpp` replays each with the ROM's rules: every open move's total, the move,
  the judge and the word after (7 or 8 draws) are the game's. The last turn's totals hold no condition-1 penalty
  (-1000 on effects 1, 2, 11 and 14), and one -1000 for the entrant that effect 11 doubled (condition 2); so
  conditions 1 and 13 compare the turns played (0-3) with 4. The explainer's reading of both conditions
  (contest-open-points: 0x022472F8 and 0x02247424) says the same.
- **Not seen**: ranks above Normal, skills other than 3, and the conditions on judges' voltage at 40.

### C6: the computers' Visual condition

- **Seen**: C3's run took record 0 as entrant 1 (moves 84, 98, 21, 85 as C5 shows them; skill 3) and record 2 as
  entrant 2. Record 0's stats 3, 1, 3, 1, 2 and sheen 30 give 3 + (2 + 1 + 30) / 2 = 19 at cool, record 2's
  3, 2, 3, 1, 2 and 20 give 15: the condition values the game wrote.

### C7: the Dance's tempo and judging

- **Run**: `tools/harness/contest_dance.py`, a Normal cool contest in mode 1, reads each round's slot, round length
  and lead step count, the thresholds the grader is passed, and every judged step as it is queued.
- **Seen**: slot 150000, 240 frames, 3 lead steps; thresholds 2, 2, 3, 3, which are song 0's bytes +8..+B (its
  +4..+7 are 2, 3, 4, 4). `tests/contest_dance_test.cpp` judges the first two rounds' 24 steps (3 lead and 9 backup
  steps each) as the game did, and the round-1 scores 0, 5, 4, 5 follow from the points. The step at frame 214 goes
  to beat 28 (210) rather than 29 (218): the tie goes to the earlier beat. The backups' directions here equal the
  lead's, so the explainer's direction map (0x0224DD5C) is the identity for kind 0.
- **Not seen**: kind 1 (Ultra and Master cool and beauty). C10's run shows a wrong direction misses at grade 1 too.

### C8: a computer lead's steps

- **Run**: `tools/harness/contest_dance.py` reads each round's lead plan (0x0224E990: the dancer's generator before
  and after, its skill, the planned frames and directions).
- **Seen**: the four plans of a Normal cool contest, three of skill 3 and one of skill 0, are those
  `tests/contest_dance_test.cpp` plans from the same generator words, draw for draw (the word after matches). Two
  steps drawn early landed 3 frames after their slot, as the clamp predicts. The fourth round's lead is the player,
  and the planner ran on the player's record too (generator 0).
- **Reading**: the explainer's (contest-dance-lead-steps), which these runs fit.
- **Not seen**: Great, Ultra and Master, kind 1.

### C9: a computer backup's answers

- **Run**: `tools/harness/contest_dance.py` reads each backup's generator word before its first answer of a pass;
  `tests/contest_dance_test.cpp` plans the answers of entrants 1 and 2 to the first two passes' lead steps from those
  words, and they are the steps the game judged: frames and directions. Entrant 1's second answer in the first pass
  (planned 149, stepped at 152) shows the wait after a step.
- **Probe**: a longer run (not kept) logged every backup draw for eight passes; the rule gave all 54 answers, 11 of
  them mistakes, with the awkward direction read on the list's 1-4 numbering.
- **Structure**: each lead's turn has two passes of 240 frames (lead, then backups), and the field reseeds the
  computers only at the turn's start; the second pass's lead plan continues the lead's generator.
- **Not seen**: ranks above Normal and the link contest's Cute and Smart scaling (not built).

### C10: a whole Dance

- **Run**: `tools/harness/contest_dance.py` reads the field generator's word as each turn starts, every judged step
  (96, in 8 passes), and the scores (app +0xAF6) as the Dance's main last runs: 8, 32, 28, 20.
- **Seen**: `tests/contest_dance_test.cpp` plays the Dance from those four words and the player's presses (entrant 0,
  A held 8 frames in every 64): every step, frame, direction, grade, value and beat, and the four scores, are the
  game's. Two rules came from it: a lead's third step planned at 90 stepped at 92, 14 frames after its second (the
  wait after a step holds for leads too); and backups in the wrong direction at grade 1 are misses.
- **Not seen**: the copy of the scores into the work's records (+0x12C, by the explainer's reading), a human lead
  pressing more than the song's step count, ranks above Normal.

### C11-C13: the theme, the computers' dress-up and Acting's order

- **Run**: `tools/harness/contest_theme.py` runs `250 R 0 0 0` then 272 from the house state for each rank (and with
  the generator's word poked), logging 250's first draw and reading the work at 272: the theme, the entrant rows and
  each computer's dress-up record (the pointer at work +0xF8 + 4k), the judges and the special judge's place. Then from contest-dance.dst (C10's contest) it
  finds the work by its rows in memory, reads the dress-up values (+0x12A + 12k) and Acting's order (+0x172), plays
  the Dance and reads the order again.
- **Seen**: the theme predicted in six set-ups (ranks 0-3, themes 1, 3, 5 and 11), and in each the special judge's
  place 1 and the judges A[0], B[r' % |B|], A[1] for exactly one tag; every computer's record holds its
  design's accessories (id, x, y) with one mask bit each and the design's backdrop; the fourth (signed) byte is
  not always the design's (a value far below the one before is kept as that one, seen but not worked out: the stage
  does not use it); the dress-up values 6, 6, 6 at theme 3; the order 0, 1, 2, 3 as the Dance
  starts and 1, 2, 3, 0 after it, from Visual 0, 4, 4, 4 and Dance 8, 32, 28, 20.
- **Not seen**: categories other than cool for the judges, which tag value each rank uses, a tie in Visual + Dance,
  a mode-2 Acting run from that order, a Dance whose scores would reorder the
  leads.
