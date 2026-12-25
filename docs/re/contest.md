# The contest's stage and results

ROM `CPUE` rev 0. What the stage that command 257 runs does, as the harness confirms it; the runs start from the house
state of script_commands.py unless a section names another start, and the tools run the interpreter (`jit=False`).

How the sim does it is [design/contest.md](../design/contest.md). The explainer's readings (`contest-stage-design.txt`,
`contest-dance-acting.txt`, `contest-acting-dance-2.txt`, `contest-results-pct.txt`, 2026-12-13) said where to look.
Code and tests point to the findings by number.

## Findings

| # | Subject | Section |
|---|---|---|
| C1 | The entrants' records in the contest's work | [C1-C3](#c1-c3-a-real-contest) |
| C2 | A Visual score | [C1-C3](#c1-c3-a-real-contest) |
| C3 | The results: points, totals, places | [C1-C3](#c1-c3-a-real-contest) |
| C4 | An Acting turn | [C4](#c4-actings-turns) |
| C5 | A computer's Acting choice | [C5](#c5-the-computers-choices) |
| C6 | A computer's Visual condition | [C6](#c6-the-computers-visual-condition) |
| C7 | A Dance round's tempo and judging | [C7](#c7-the-dances-tempo-and-judging) |
| C8 | A computer lead's steps | [C8](#c8-a-computer-leads-steps) |
| C9 | A computer backup's answers | [C9](#c9-a-computer-backups-answers) |
| C10 | A whole Dance | [C10](#c10-a-whole-dance) |
| C11 | The theme and the judges | [C11-C13](#c11-c13-the-theme-the-computers-dress-up-and-actings-order) |
| C12 | A computer's dress-up | [C11-C13](#c11-c13-the-theme-the-computers-dress-up-and-actings-order) |
| C13 | Acting's first order and the Dance's leads | [C11-C13](#c11-c13-the-theme-the-computers-dress-up-and-actings-order) |

### C1-C3: a real contest

**C1.** The contest's work keeps a 12-byte record per entrant k at +0x124 + 12k. `confirmed` (C3's run, all but
Dance):

| Field | Work offset (+ 12k) | Type |
|---|---|---|
| Visual condition value | +0x128 | s16 |
| Visual dress-up value | +0x12A | s16 |
| Dance score (not in C3's run) | +0x12C | |
| Acting score | +0x12E | |
| Place, 0 for first | +0x130 | byte |

**C2.** A Visual score. `confirmed` for Normal rank, values 0/0, 15/6 and 19/6; `likely` for the other ranks.

    Visual score = condition thresholds reached at the rank + dress-up part
    dress-up part = 0 for no dress-up, else 1 + dress-up thresholds passed

| Thresholds at Normal | Values |
|---|---|
| Condition | 10, 20, … 80 |
| Dress-up | 3, 5, 8 |

**C3.** The results turn each round's scores s into points, with the round's weight w by mode (mode 0: Visual 6000,
Acting 4000) and best the round's best score. `confirmed` for mode 0; `likely` for the other modes' weights.

    points = (s × (w / best) + 50) / 100
    percent = 100 × points / best points
    round's share = percent × ((w × 192 + 5000) / 10000) / 100
    total = the sum of the rounds' shares

Places go by total, highest first.

- **Run**: `tools/harness/contest_stage.py` gives the house state's empty party a Turtwig, runs `250 0 0 0 0` (Normal,
  cool, mode 0) and 257, presses A and touches Acting's move panels until the script goes on. Then it reads the work's
  records and the results app's arrays (points at +0x3D6 and +0x3E6, Acting's percentages at +0x406, totals at
  +0x416). From a state saved as the results app starts, it pokes the Acting scores twice and runs the results again.
- **Seen** (Acting's factor 4000 / 220 = 18):

| Entrant | Condition | Dress-up | Acting | Visual score | Visual points | Acting points | Acting % | Total | Place |
|---|---|---|---|---|---|---|---|---|---|
| 0 | 0 | 0 | 210 | 0 | 0 | 38 | 95 | 73 | 3 |
| 1 | 19 | 6 | 220 | 4 | 60 | 40 | 100 | 192 | 0 |
| 2 | 15 | 6 | 150 | 4 | 60 | 27 | 67 | 166 | 2 |
| 3 | 19 | 6 | 190 | 4 | 60 | 34 | 85 | 180 | 1 |

  A plain 100 × s / best would give 68 and 86. The pokes (k0 219; k1 230, F = 17) gave the points, percentages,
  totals and places the model predicts. F is Acting's factor w / best, 4000 / 230 with k1's poke (`factor` in
  contest_stage.py's `round_points`).
- **Not seen**: equal totals, so the tie draws are not checked; Dance; a round whose best score is 0.

### C4: Acting's turns

**C4.** An Acting turn. `confirmed` for effects 1, 5, 11, 13 and 17 in C4's run; `likely` for the other effects and
the special judge's 80: the bonus for filling the special judge's voltage, in place of 50 (`kSpecialFullBonus` in
src/sim/contest_acting.cpp).

| Part | Rule |
|---|---|
| Appeal | the effect's base points and what the effect adds; doubled after effect 11 |
| Voltage | the judge's voltage moves 10: up for the category's kind, down for the two after the next |
| Full judge | a judge at 50 stays full to the turn's end (+50 to the one who fills it), then 0 |
| Share bonus | 30, 20, 10, 0 for 0-3 others on the judge |
| Next order | the lowest appeal first; effect 1's users first; among equal keys the later performer earlier |

- **Run**: `tools/harness/contest_acting.py` saves a state as Acting starts in contest_stage.py's contest, then plays
  the four turns with A and touches. It reads each turn's records, voltages, order and totals as the next order is
  sorted (0x02243B0C).
- **Seen**: the choices, appeals, voltages and orders that `tests/contest_acting_test.cpp` replays; the sim gives
  the same four turns and the totals 190, 240, 160, 230. Two rules came from it:
  - effect 1's two users in turn 1 went in the reverse order (one key for all);
  - in turn 4 a cute move after judge 0 filled left it full.
- **Not seen**: the special judge's 80, effects other than 1, 5, 11, 13 and 17, and the computers' choices against
  the rules (their moves and draws are not yet logged).

### C5: the computers' choices

**C5.** A computer's Acting choice. `confirmed` for 12 choices at Normal rank, skill 3; `likely` for the other ranks,
skills and conditions not met.

| Part | Rule |
|---|---|
| Scores | the rules (overlay 17 + 0x18AF0) for its position score its moves by condition and target |
| Skill 3 | adds the fourth points |
| Repeat | a move shown last turn is skipped |
| Ties | four move draws and three judge draws break them |
| No judge pleased | when the chosen move pleases no judge, one more draw's low byte under 230 (Normal) takes 100 from the player's judge |
| Conditions 1 and 13 | never hold in four turns |

- **Run**: `tools/harness/contest_choice.py`, from contest_acting.py's state, reads the field generator's word as
  each of the 12 choices starts and returns, and the move records the choice fills (move, total, judge points).
- **Seen**: `tests/contest_choice_test.cpp` replays each with the ROM's rules: every open move's total, the move,
  the judge and the word after (7 or 8 draws) are the game's. The last turn's totals hold no condition-1 penalty
  (-1000 on effects 1, 2, 11 and 14), and one -1000 for the entrant that effect 11 doubled (condition 2). So
  conditions 1 and 13 compare the turns played (0-3) with 4. The explainer's reading of both conditions
  (contest-open-points: 0x022472F8 and 0x02247424) says the same.
- **Not seen**: ranks above Normal, skills other than 3, and the conditions on judges' voltage at 40.

### C6: the computers' Visual condition

**C6.** A computer entrant's Visual condition comes from its record in contest_data member 0, with no held item.
`confirmed` for two records in C3's run.

| Field | Offset in the record |
|---|---|
| Stats: cool, beauty, cute, smart, tough | +0x1A |
| Sheen | +0x1F |

- **Seen**: C3's run took record 0 as entrant 1 (moves 84, 98, 21, 85 as C5 shows them; skill 3) and record 2 as
  entrant 2. The condition values the game wrote:

| Record | Stats | Sheen | Condition at cool |
|---|---|---|---|
| 0 | 3, 1, 3, 1, 2 | 30 | 3 + (2 + 1 + 30) / 2 = 19 |
| 2 | 3, 2, 3, 1, 2 | 20 | 15 |

### C7: the Dance's tempo and judging

**C7.** A Dance round. `confirmed` for 24 steps of a Normal cool contest; `likely` for kind 1 and the other songs.

| Table or field | Where | Gives |
|---|---|---|
| Song | overlay 17 + 0x17F44, chosen by rank and category at + 0x17FEC | the slot, below |
| Lead's step count | song byte +5 | |
| Four thresholds | song bytes +8..+B | |
| Kind | + 0x17E84 | 16 or 12 slots |

    slot = 18,000,000 / BPM, in 1/10000 frame
    round frames = (slot × slots + 5000) / 10000
    beats = 2 × slots
    beat k's frame = (k × slot / 2 + 5000) / 10000

1. A step goes to the nearest beat, the earlier on a tie.
2. Its distance against the thresholds gives (grade, value) (0,0), (0,1), (1,2), (1,3), else (2,4). A distance equal
   to a threshold is within it (≤): among the 24 steps, distance 2 gave value 0 and distance 3 value 2 against
   thresholds 2, 2, 3, 3 (tests/contest_dance_seen.h; `judge` in src/sim/contest_dance.cpp).
3. A backup's step with no lead step a half-round earlier, or in another direction, is (2,4).

| Value | 0 | 1 | 2 | 3 | 4 |
|---|---|---|---|---|---|
| Points | 2 | 2 | 1 | 1 | 0 |

- **Run**: `tools/harness/contest_dance.py`, a Normal cool contest in mode 1, reads each round's slot, round length
  and lead step count, the thresholds the grader is passed, and every judged step as it is queued.
- **Seen**:
  - slot 150000, 240 frames, 3 lead steps; thresholds 2, 2, 3, 3, which are song 0's bytes +8..+B (its +4..+7 are
    2, 3, 4, 4);
  - `tests/contest_dance_test.cpp` judges the first two rounds' 24 steps (3 lead and 9 backup steps each) as the game
    did, and the round-1 scores 0, 5, 4, 5 follow from the points;
  - the step at frame 214 goes to beat 28 (210) rather than 29 (218): the tie goes to the earlier beat;
  - the backups' directions here equal the lead's, so the explainer's direction map (0x0224DD5C) is the identity for
    kind 0.
- **Not seen**: kind 1 (Ultra and Master cool and beauty). C10's run shows a wrong direction misses at grade 1 too.

### C8: a computer lead's steps

**C8.** A computer lead's steps, from its own generator, in this order. `confirmed` at Normal for four plans; `likely`
above Normal.

1. Slots: each drawn % (beats / 4), redrawn on 0 or a used one. At Ultra and Master: % (beats / 2) of half slots, none
   next to another, and an odd slot keeps only when one more draw's low byte is ≥ 0x80.
2. Frames, in ascending slot order, one draw each:

       frame = (slot × slot length + 5000) / 10000 + draw % (j + 2) − (j / 2 + 1)

   A step early or W frames late lands W − 1 frames late: W is a quarter slot, a sixth for kind 1.
3. Directions: the first is a draw % 4; each middle one copies the last when a draw % 100 is under the rank's chance,
   else draws % 4; the last always draws.

| Rank | j (the skill's reach: overlay 17 + 0x19940, 1-4) | Copy chance (+ 0x19944) |
|---|---|---|
| Normal | reach ×2 | 90 |
| Great | reach ×1 | 40 |
| Ultra | reach ÷2 | 0 |
| Master | reach ÷3 | 0 |

- **Run**: `tools/harness/contest_dance.py` reads each round's lead plan (0x0224E990: the dancer's generator before
  and after, its skill, the planned frames and directions).
- **Seen**: the four plans of a Normal cool contest, three of skill 3 and one of skill 0, are those
  `tests/contest_dance_test.cpp` plans from the same generator words, draw for draw (the word after matches). Two
  steps drawn early landed 3 frames after their slot, as the clamp predicts. The fourth round's lead is the player,
  and the planner ran on the player's record too (generator 0).
- **Reading**: the explainer's (contest-dance-lead-steps), which these runs fit.
- **Not seen**: Great, Ultra and Master, kind 1.

### C9: a computer backup's answers

**C9.** A computer backup answers each lead step from its own generator, in this order. `confirmed` for the first two
passes of a Normal contest, and for all eight passes of a Normal cool contest by C10's run
(its 96 steps hold the computers' answers in every pass); the rest `likely`: the adding commit
(b0c379a4) names ranks above Normal as not verified.

1. Plan, at least 0:

       planned = (beat × slot / 2 + 5000) / 10000 + draw % (j + 2) − (j / 2 + 1)

2. A draw % 100 under j + m is a mistake: draws % 4 + 1 until the direction differs from the lead's. Else the lead's
   direction.
3. It steps half a round after the plan, but never within a slot less 2 frames (13 at 120 BPM) of its last step.

| Rank | j (the skill's reach) |
|---|---|
| Normal | ×2 |
| Great | ×2 |
| Ultra | ×1.5 |
| Master | ×1 |

m is the sum of these terms, scaled as j:

| Term | When |
|---|---|
| +3 | the lead's direction (1-4) is the skill's awkward one: 1, 2, 4, 3 for skills 0-3 |
| +8 | a change of direction |
| +2 | a change of beat parity |
| +5 | 8 beats or more since the last |

- **Run**: `tools/harness/contest_dance.py` reads each backup's generator word before its first answer of a pass.
  `tests/contest_dance_test.cpp` plans the answers of entrants 1 and 2 to the first two passes' lead steps from those
  words, and they are the steps the game judged: frames and directions. Entrant 1's second answer in the first pass
  (planned 149, stepped at 152) shows the wait after a step.
- **Probe**: a longer run (not kept) logged every backup draw for eight passes; the rule gave all 54 answers, 11 of
  them mistakes, with the awkward direction read on the list's 1-4 numbering.
- **Structure**: each lead's turn has two passes of 240 frames (lead, then backups), and the field reseeds the
  computers only at the turn's start; the second pass's lead plan continues the lead's generator.
- **Not seen**: ranks above Normal and the link contest's Cute and Smart scaling (not built).

### C10: a whole Dance

**C10.** A whole Dance. `confirmed` for a Normal cool contest: 96 steps and the four scores.

| Part | Rule |
|---|---|
| Turns | four, each lead once in the stage's order; each turn two passes |
| Seeds | at a turn's start, one field draw per computer (entrants 1-3) seeds its generator, which runs on through both passes |
| Wait | a lead, like a backup, steps no sooner than a slot less 2 frames after its last step |
| Score | every step judged, lead's and backups', adds its points to the dancer's score |

- **Run**: `tools/harness/contest_dance.py` reads the field generator's word as each turn starts, every judged step
  (96, in 8 passes), and the scores (app +0xAF6) as the Dance's main last runs: 8, 32, 28, 20.
- **Seen**: `tests/contest_dance_test.cpp` plays the Dance from those four words and the player's presses (entrant 0,
  A held 8 frames in every 64): every step, frame, direction, grade, value and beat, and the four scores, are the
  game's. Two rules came from it:
  - a lead's third step planned at 90 stepped at 92, 14 frames after its second (the wait after a step holds for
    leads too);
  - backups in the wrong direction at grade 1 are misses.
- **Not seen**: the copy of the scores into the work's records (+0x12C, by the explainer's reading), a human lead
  pressing more than the song's step count, ranks above Normal.

### C11-C13: the theme, the computers' dress-up and Acting's order

**C11.** 250's first two field draws. `confirmed` (C11-C13's run, every rank, the cool category).

The first draw r gives the theme (work +0x122):

    theme = r % 12 at Master, else {2, 3, 4, 0, 1, 5, 6, 7, 8}[r % 3(rank + 1)]

The second draw r' picks a judge, from contest_data member 1's 8-byte records with the contest's tag (u16 +4,
bits 10-11):

| Set | Records whose 2-bit field for the category (bits 2c) is |
|---|---|
| A | 1 |
| B | 2 or 3 |

| Work | Holds |
|---|---|
| +0xD0, 8 bytes each | the judges A[0], B[r' % \|B\|], A[1] |
| +0x11E | the special judge's place: always 1, the drawn judge |

The judges' identity is not built: the rules use only the special judge's place.

**C12.** A computer's dress-up value is the sum of the theme's points (member 3 + theme) over its design's
accessories. `confirmed` (C11-C13's run).

| Data | Where | Holds |
|---|---|---|
| Entrant row k | contest_data member 0, 12 bytes at +0x22; copied whole to work +0x10 + 0x30k | a design per theme |
| Design | member 2, 0x54 bytes each | up to 20 accessories of 4 bytes |
| Accessory count | design +0x50 | |
| Backdrop | design +0x52 | |

**C13.** Acting's first order (work +0x172) and the Dance's leads.

| Rule | Confidence |
|---|---|
| From 250, the order is 0, 1, 2, 3 | |
| After a Dance, the entrants by Visual points + Dance score, highest first | `confirmed` for the order after the Dance (one contest, no tie) |
| After a Dance, on a tie, the earlier first | `likely` for the tie rule |
| The Dance's leads go 3, 2, 1, 0, not by score | `likely` for the fixed leads |

- **Run**: `tools/harness/contest_theme.py` runs `250 R 0 0 0` then 272 from the house state for each rank (and with
  the generator's word poked), logging 250's first draw and reading the work at 272: the theme, the entrant rows and
  each computer's dress-up record (the pointer at work +0xF8 + 4k), the judges and the special judge's place. Then
  from contest-dance.dst (C10's contest) it finds the work by its rows in memory, reads the dress-up values
  (+0x12A + 12k) and Acting's order (+0x172), plays the Dance and reads the order again.
- **Seen**:
  - the theme predicted in six set-ups (ranks 0-3, themes 1, 3, 5 and 11);
  - in each, the special judge's place 1 and the judges A[0], B[r' % |B|], A[1] for exactly one tag;
  - every computer's record holds its design's accessories (id, x, y) with one mask bit each and the design's
    backdrop;
  - the fourth (signed) byte is not always the design's: a value far below the one before is kept as that one, seen
    but not worked out (the stage does not use it);
  - the dress-up values 6, 6, 6 at theme 3;
  - the order 0, 1, 2, 3 as the Dance starts and 1, 2, 3, 0 after it, from Visual 0, 4, 4, 4 and Dance 8, 32, 28, 20.
- **Not seen**: categories other than cool for the judges, which tag value each rank uses, a tie in Visual + Dance,
  a mode-2 Acting run from that order, a Dance whose scores would reorder the leads.
