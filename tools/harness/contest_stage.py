"""The contest's stage and results (design/contest.md, re/contest.md), from the house state of script_commands.py: as
the test-bed script's 73 starts, the script after it is rewritten to a gift (150) of Turtwig at level 5, `250 0 0 0 0`
(a Normal cool contest, mode 0: Visual and Acting, the party's first member), `272` (whose helper, 0x02094828, gets the
contest's work), `257` and a cry. A is pressed for 8 frames in every 64; from frame 9000 the four move panels of the
touch screen are touched in turn, as Acting's menu needs (last turn's move may not be chosen). The dressing ends by
its timer. A state is saved as the results app starts (0x0224F762), and the run goes on to the cry. Checked:
- each entrant's Visual points (results + 0x3D6 + 2k), from the records' condition and dress-up values (work +0x128
  and +0x12A + 12k) by the Visual score's thresholds at Normal rank;
- each round's points, percentages (+0x406) and the totals (+0x416) against the model below, and the places (work
  +0x130 + 12k) by the totals;
- from the saved state, the Acting scores (work +0x12E + 12k) poked as 0x02251A1C starts, twice: k0 219, and k1 230.
The model: a round of weight w (mode 0: Visual 6000, Acting 4000) gives a score s the points (s × (w / best) + 50) / 100,
then 100 × points / best points, then that × (w × 192 + 5000) / 10000 / 100, summed.
About 5 min. usage: run.sh contest_stage.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

TURTWIG, LEVEL = 387, 5
SETTINGS_HELPER, RESULTS_MAIN, RESULTS_PLACES = 0x02094828, 0x0224F762, 0x02251A1C
RECORDS, RECORD, CONDITION, DRESS_UP, ACTING, PLACE = 0x124, 12, 4, 6, 10, 12
VISUAL_POINTS, ACTING_POINTS, ACTING_PERCENT, TOTALS = 0x3D6, 0x3E6, 0x406, 0x416
WEIGHTS = {"visual": 6000, "acting": 4000}
CONDITION_STEPS, DRESS_UP_STEPS = range(10, 90, 10), (3, 5, 8)
TOUCH_FROM, PANELS = 9000, [(60, 50), (190, 50), (60, 140), (190, 140)]
SAVED = ROOT / ".harness" / "states" / "contest-results.dst"
OUT = 0x40E0
ENTRANTS = 4


def visual_score(condition: int, dress_up: int) -> int:
    reached = sum(condition >= s for s in CONDITION_STEPS)
    return reached if dress_up == 0 else reached + 1 + sum(dress_up > s for s in DRESS_UP_STEPS)


def round_points(scores: list[int], weight: int) -> tuple[list[int], list[int], list[int]]:
    factor = weight // max(scores)
    points = [(s * factor + 50) // 100 for s in scores]
    percent = [100 * p // max(points) for p in points]
    share = (weight * 192 + 5000) // 10000
    return points, percent, [p * share // 100 for p in percent]


def places(totals: list[int]) -> list[int]:
    order = sorted(range(ENTRANTS), key=lambda k: -totals[k])
    return [order.index(k) for k in range(ENTRANTS)]


def contest(nds: Nds) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    patch = words(150, TURTWIG, LEVEL, 0, 0x800C, 250, 0, 0, 0, 0, 272, OUT, OUT + 1, OUT + 2, OUT + 3, 257)
    patch += words(76, 0x8004, 0, 2)
    got, frame = {}, [0]

    def on73(a, n):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    def on_places(a, n):
        got.setdefault("results", nds.register("r0"))

    hooks = {sc.handler(nds, 73): on73, SETTINGS_HELPER: lambda a, n: got.setdefault("work", nds.register("r0")),
             RESULTS_MAIN: lambda a, n: got.setdefault("main", frame[0]), RESULTS_PLACES: on_places,
             sc.CRY: lambda a, n: got.setdefault("cry", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    for f in range(40000):
        frame[0] = f
        nds.hold("a") if f % 64 < 8 else nds.hold()
        if f > TOUCH_FROM:
            nds.touch(*PANELS[(f // 64) % 4]) if 32 <= f % 64 < 36 else nds.touch(None)
        nds.run(1)
        if "main" in got and "saved" not in got:
            nds.save(str(SAVED))
            got["saved"] = f
        if "cry" in got:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return got


def acting_results(nds: Nds, work: int, poke: dict[int, int]) -> tuple[list[int], dict]:
    """From the saved state, the Acting scores poked as the results start; the scores and what the results wrote."""
    nds.load(str(SAVED))
    got = {}

    def on_places(a, n):
        if "results" not in got:
            for k, v in poke.items():
                nds.w16(work + RECORDS + RECORD * k + ACTING, v)
            got["results"] = nds.register("r0")

    nds.hook("exec", RESULTS_PLACES, on_places)
    for _ in range(120):
        nds.run(1)
    nds.hook("exec", RESULTS_PLACES, None)
    r = got["results"]
    scores = [nds.u16(work + RECORDS + RECORD * k + ACTING) for k in range(ENTRANTS)]
    return scores, {"points": [nds.u16(r + ACTING_POINTS + 2 * k) for k in range(ENTRANTS)],
                    "percent": [nds.u16(r + ACTING_PERCENT + 2 * k) for k in range(ENTRANTS)],
                    "totals": [nds.u16(r + TOTALS + 2 * k) for k in range(ENTRANTS)],
                    "places": [nds.u8(work + RECORDS + RECORD * k + PLACE) for k in range(ENTRANTS)]}


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    failed = False

    def check(ok: bool, what: str) -> None:
        nonlocal failed
        failed |= not ok
        print("ok  " if ok else "FAIL", what)

    got = contest(nds)
    check("cry" in got and "results" in got, f"the contest ran to its results and back to the script: {got}")
    if failed:
        return 1
    work, r = got["work"], got["results"]
    record = [work + RECORDS + RECORD * k for k in range(ENTRANTS)]
    visual = [visual_score(nds.u16(a + CONDITION), nds.u16(a + DRESS_UP)) for a in record]
    print("records (condition, dress-up, Acting):",
          [(nds.u16(a + CONDITION), nds.u16(a + DRESS_UP), nds.u16(a + ACTING)) for a in record])
    vp, _, vs = round_points(visual, WEIGHTS["visual"])
    check(vp == [nds.u16(r + VISUAL_POINTS + 2 * k) for k in range(ENTRANTS)], f"Visual scores {visual}: points {vp}")
    acting = [nds.u16(a + ACTING) for a in record]
    ap, apc, acs = round_points(acting, WEIGHTS["acting"])
    totals = [vs[k] + acs[k] for k in range(ENTRANTS)]
    check(ap == [nds.u16(r + ACTING_POINTS + 2 * k) for k in range(ENTRANTS)], f"Acting {acting}: points {ap}")
    check(apc == [nds.u16(r + ACTING_PERCENT + 2 * k) for k in range(ENTRANTS)], f"Acting percentages {apc}")
    check(totals == [nds.u16(r + TOTALS + 2 * k) for k in range(ENTRANTS)], f"totals {totals}")
    check(places(totals) == [nds.u8(a + PLACE) for a in record], f"places {places(totals)}")
    for poke in ({0: 219}, {1: 230}):
        scores, wrote = acting_results(nds, work, poke)
        p, pc, s = round_points(scores, WEIGHTS["acting"])
        t = [vs[k] + s[k] for k in range(ENTRANTS)]
        check(wrote == {"points": p, "percent": pc, "totals": t, "places": places(t)},
              f"Acting poked {poke}: points {p}, percentages {pc}, totals {t}; the game {wrote}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
