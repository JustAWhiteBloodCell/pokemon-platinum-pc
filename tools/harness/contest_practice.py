#!/usr/bin/env python3
"""Acting practice (design/contest.md, Practice), from the house state of script_commands.py: as the test-bed script's
73 starts, the script after it is rewritten to a gift (150) of Turtwig at level 5, `250 0 0 7 0` (Normal, cool,
mode 7: Acting alone, the party's first member), `272` (whose helper, 0x02094828, gets the contest's work), `257`,
`263 0x8004` and a cry of 0x8004, so the cry's argument is 263's answer. A is pressed for 8 frames in every 64 and the
four move panels of the touch screen are touched in turn, as Acting's menu needs. Logged: every value the order bytes
(work +0x172, four) take. Checked:
- the stage runs and the script goes on to the cry, with no results screen (0x0224F762 never runs);
- the first order the bytes take is 3, 2, 1, 0: the player (record 0) shows last;
- 263 gives how many of the three computers' Acting scores (work +0x12E + 12k) are higher than the player's.
About 3 min. usage: run.sh contest_practice.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from contest_stage import (ACTING, ENTRANTS, LEVEL, OUT, PANELS, RECORD, RECORDS, RESULTS_MAIN,  # noqa: E402
                           SETTINGS_HELPER, TURTWIG)
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

ORDER, PRACTICE_ACTING, FRAMES = 0x172, 7, 30000


def practice(nds: Nds) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    patch = words(150, TURTWIG, LEVEL, 0, 0x800C, 250, 0, 0, PRACTICE_ACTING, 0, 272, OUT, OUT + 1, OUT + 2, OUT + 3)
    patch += words(257, 263, 0x8004, 76, 0x8004, 0, 2)
    got, frame, orders = {}, [0], []

    def on73(a, n):
        if "patched" not in got:
            got["patched"] = frame[0]
            nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    hooks = {sc.handler(nds, 73): on73, SETTINGS_HELPER: lambda a, n: got.setdefault("work", nds.register("r0")),
             RESULTS_MAIN: lambda a, n: got.setdefault("results", frame[0]),
             sc.handler(nds, 257): lambda a, n: got.setdefault("stage", frame[0]),
             sc.CRY: lambda a, n: got.setdefault("cry", (frame[0], nds.register("r0")))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    for f in range(FRAMES):
        frame[0] = f
        nds.hold("a") if f % 64 < 8 else nds.hold()
        if "stage" in got:
            nds.touch(*PANELS[(f // 64) % 4]) if 32 <= f % 64 < 36 else nds.touch(None)
        nds.run(1)
        if "work" in got and "stage" in got:
            order = tuple(nds.read(got["work"] + ORDER, ENTRANTS))
            if not orders or orders[-1][1] != order:
                orders.append((f, order))
        if "cry" in got:
            got["acting"] = [nds.u16(got["work"] + RECORDS + RECORD * k + ACTING) for k in range(ENTRANTS)]
            break
    nds.touch(None)
    nds.hold()
    for a in hooks:
        nds.hook("exec", a, None)
    got["orders"] = orders
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    failed = False

    def check(ok: bool, what: str) -> None:
        nonlocal failed
        failed |= not ok
        print("ok  " if ok else "FAIL", what, flush=True)

    got = practice(nds)
    print("orders (frame, bytes):", got["orders"][:8])
    check("cry" in got and "results" not in got, f"the stage ran to the cry with no results screen: "
          f"{ {k: v for k, v in got.items() if k in ('stage', 'cry', 'results')} }")
    if failed:
        return 1
    firsts = [o for _, o in got["orders"] if o != (0, 0, 0, 0)]
    check(bool(firsts) and firsts[0] == (3, 2, 1, 0), f"the first order is {firsts[:1]}")
    acting, place = got["acting"], got["cry"][1]
    higher = sum(acting[k] > acting[0] for k in range(1, ENTRANTS))
    check(place == higher, f"Acting scores {acting}: 263 gave {place}, {higher} computers scored more")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
