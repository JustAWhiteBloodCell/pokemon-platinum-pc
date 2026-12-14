"""The computers' Acting choices (design/contest.md, Acting; re/contest.md, C5), from contest_acting.py's saved state:
A is pressed for 8 frames in every 64 and the four move panels touched in turn. As the choice (0x02246F9C: r0 the app,
r1 four 12-byte move records, r2 the entrant) starts and returns (its caller's next instruction), the field
generator's word (0x021BFB14) is read, and the records' move ids, totals and judge points; the move and judge shown
come from each turn's records as the order is sorted (contest_acting.py). Checked against what
tests/contest_choice_test.cpp replays: for each of the 12 choices, the word before and after, and the move and judge.
The test also holds the totals, the round and the moves read here.
About 3 min. usage: run.sh contest_choice.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import contest_acting as ca  # noqa: E402
import contest_stage as cs  # noqa: E402
from nds import Nds  # noqa: E402

CHOICE, FIELD_RNG, ENTRANT_REG = 0x02246F9C, 0x021BFB14, "r2"
# (turn, entrant, word before, word after, (move, judge) shown)
EXPECTED = [
    (0, 1, 0x0954397A, 0x3E1A64C2, (98, 0)),
    (0, 2, 0x3E1A64C2, 0x4081B10A, (97, 1)),
    (0, 3, 0x4081B10A, 0x9D6D3E52, (209, 0)),
    (1, 1, 0xFABCADA6, 0x37BFB26E, (84, 1)),
    (1, 2, 0x37BFB26E, 0x8EF58836, (98, 0)),
    (1, 3, 0x8EF58836, 0xF7C74EFE, (268, 2)),
    (2, 1, 0x2228848F, 0x2B005D77, (98, 0)),
    (2, 2, 0x2B005D77, 0x2D0D6B5F, (97, 0)),
    (2, 3, 0x2D0D6B5F, 0x69214E47, (209, 1)),
    (3, 1, 0x1A191B2B, 0xFEF903A0, (85, 0)),
    (3, 2, 0xFEF903A0, 0x06EF7CE9, (98, 0)),
    (3, 3, 0x06EF7CE9, 0x26AEC711, (422, 1)),
]


def choices(nds: Nds) -> tuple[list, list]:
    nds.load(str(ca.SAVED))
    calls, shown, process, back = [], [], [None], [None]

    def on_return(a, n):
        if calls and len(calls[-1]) == 3:
            calls[-1].append(nds.u32(FIELD_RNG))

    def on_choice(a, n):
        if back[0] is None:
            back[0] = nds.register("r14") & ~1
            nds.hook("exec", back[0], on_return)
        app = nds.register("r0")
        calls.append([nds.u8(app + ca.RECORDS - 0x30), nds.register(ENTRANT_REG), nds.u32(FIELD_RNG)])

    def on_sort(a, n):
        app = nds.u32(process[0] + ca.APP_AT)
        shown.append([(nds.u16(app + ca.RECORDS + ca.RECORD * k), nds.u8(app + ca.RECORDS + ca.RECORD * k + 3))
                      for k in range(ca.ENTRANTS)])

    nds.hook("exec", ca.ACTING_MAIN, lambda a, n: process.__setitem__(0, nds.register("r0")))
    nds.hook("exec", CHOICE, on_choice)
    nds.hook("exec", ca.ORDER_SORT, on_sort)
    for f in range(24000):
        nds.hold("a") if f % 64 < 8 else nds.hold()
        nds.touch(*cs.PANELS[(f // 64) % 4]) if 32 <= f % 64 < 36 else nds.touch(None)
        nds.run(1)
        if len(shown) >= ca.TURNS:
            break
    for a in (ca.ACTING_MAIN, CHOICE, ca.ORDER_SORT, back[0]):
        if a is not None:
            nds.hook("exec", a, None)
    return calls, shown


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    failed = False

    def check(ok: bool, what: str) -> None:
        nonlocal failed
        failed |= not ok
        print("ok  " if ok else "FAIL", what)

    ca.saved(nds)
    calls, shown = choices(nds)
    check(len(calls) == len(EXPECTED), f"{len(calls)} choices")
    for (turn, k, before, after), (t, ek, eb, ea, pick) in zip(calls, EXPECTED):
        got = (turn, k, before, after, shown[turn][k] if turn < len(shown) else None)
        check(got == (t, ek, eb, ea, pick), f"turn {turn + 1} entrant {k}: {before:#010x} to {after:#010x}, shown {got[4]}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
