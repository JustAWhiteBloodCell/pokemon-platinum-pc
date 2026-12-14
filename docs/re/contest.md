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
