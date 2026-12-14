"""The contest's Acting round (design/contest.md, Acting; re/contest.md, C4), from contest_stage.py's start: a state is
saved as Acting's app first runs (0x0223B444; its work is the process's word at +0x1C), then from it A is pressed for
8 frames in every 64 and the four move panels touched in turn. As each turn's order is sorted (0x02243B0C), the
turn's records are read (app + 0x260 + 0x2C x entrant: move, effect +2, judge +3, voltage bonus +8, appeal +0x18), the
judges' voltages (+0x252), the order just played (+0x231) and the totals (+0x242). Checked against what
tests/contest_acting_test.cpp replays: the four turns' choices and appeals, the voltages, the next orders and the
totals; and the base points of the effects shown, from the effect table (ARM9 0x020F568C + 26 x effect + 4).
About 3 min (5 the first time). usage: run.sh contest_acting.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import contest_stage as cs  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

ACTING_MAIN, ORDER_SORT, APP_AT = 0x0223B444, 0x02243B0C, 0x1C
RECORDS, RECORD, ORDER, VOLTAGE, TOTALS = 0x260, 0x2C, 0x231, 0x252, 0x242
EFFECTS, EFFECT_RECORD, BASE_AT = 0x020F568C, 26, 4
SAVED = ROOT / ".harness" / "states" / "contest-acting.dst"
TURNS, ENTRANTS, JUDGES = 4, 4, 3
# What the game gave, by turn: each entrant's (move, effect, judge, appeal), the voltages, the order played.
EXPECTED = [
    ([(33, 5, 2, 60), (98, 1, 0, 40), (97, 1, 1, 50), (209, 5, 0, 50)], [20, 10, 0], [0, 1, 2, 3]),
    ([(110, 13, 0, 40), (84, 5, 1, 60), (98, 1, 0, 40), (268, 11, 2, 30)], [20, 20, 0], [2, 1, 3, 0]),
    ([(33, 5, 2, 60), (98, 1, 0, 40), (97, 1, 0, 40), (209, 5, 1, 90)], [40, 30, 0], [2, 3, 0, 1]),
    ([(110, 13, 0, 30), (85, 17, 0, 100), (98, 1, 0, 30), (422, 5, 1, 60)], [0, 20, 0], [1, 2, 0, 3]),
]
TOTALS_SEEN = [190, 240, 160, 230]
BASE_POINTS = {1: 20, 5: 30, 11: 0, 13: 20, 17: 20}


def saved(nds: Nds) -> None:
    if SAVED.exists():
        return
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    patch = words(150, cs.TURTWIG, cs.LEVEL, 0, 0x800C, 250, 0, 0, 0, 0, 257, 76, 0x8004, 0, 2)
    got = {}

    def on73(a, n):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    hooks = {sc.handler(nds, 73): on73, ACTING_MAIN: lambda a, n: got.setdefault("app", 1)}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    for f in range(cs.TOUCH_FROM):
        nds.hold("a") if f % 64 < 8 else nds.hold()
        nds.run(1)
        if "app" in got:
            nds.save(str(SAVED))
            break
    for a in hooks:
        nds.hook("exec", a, None)


def turns(nds: Nds) -> list[dict]:
    nds.load(str(SAVED))
    process, log = [None], []

    def on_sort(a, n):
        app = nds.u32(process[0] + APP_AT)
        rec = [app + RECORDS + RECORD * k for k in range(ENTRANTS)]
        log.append({"shown": [(nds.u16(r), nds.u8(r + 2), nds.u8(r + 3), nds.u16(r + 0x18)) for r in rec],
                    "voltage": list(nds.read(app + VOLTAGE, JUDGES)), "order": list(nds.read(app + ORDER, ENTRANTS)),
                    "totals": [nds.u16(app + TOTALS + 2 * k) for k in range(ENTRANTS)]})

    nds.hook("exec", ACTING_MAIN, lambda a, n: process.__setitem__(0, nds.register("r0")))
    nds.hook("exec", ORDER_SORT, on_sort)
    for f in range(24000):
        nds.hold("a") if f % 64 < 8 else nds.hold()
        nds.touch(*cs.PANELS[(f // 64) % 4]) if 32 <= f % 64 < 36 else nds.touch(None)
        nds.run(1)
        if len(log) >= TURNS:
            break
    nds.hook("exec", ACTING_MAIN, None)
    nds.hook("exec", ORDER_SORT, None)
    return log


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    failed = False

    def check(ok: bool, what: str) -> None:
        nonlocal failed
        failed |= not ok
        print("ok  " if ok else "FAIL", what)

    saved(nds)
    log = turns(nds)
    check(len(log) == TURNS, f"{len(log)} turns sorted")
    for i, (turn, (shown, voltage, order)) in enumerate(zip(log, EXPECTED)):
        check(turn["shown"] == shown, f"turn {i + 1}: shown {turn['shown']}")
        check(turn["voltage"] == voltage and turn["order"] == order,
              f"turn {i + 1}: voltages {turn['voltage']}, order {turn['order']}")
    if log:
        check(log[-1]["totals"] == TOTALS_SEEN, f"totals {log[-1]['totals']}")
    base = {e: nds.u8(EFFECTS + EFFECT_RECORD * e + BASE_AT) for e in BASE_POINTS}
    check(base == BASE_POINTS, f"base points {base}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
