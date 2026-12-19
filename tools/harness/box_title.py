"""The box app's title and its menu's JUMP (docs/re/boxes.md, The title), from box_deposit.py's start with `171 4`
(compare opens on the title). Read: the box shown (the app's context + 0x40; r0 at 0x021D0DA8) and block 1's current
box (0x0228B0DC). Checked, with 60 frames after each key:
a. the app opens on box 0, the current box 0;
b. R on the title shows box 1 and makes it the current box;
c. A, A (the menu's first entry, JUMP), then Right twice and A in the chooser: box 3 shown and current;
d. JUMP again, Left four times from box 3 wraps to box 17, B: the box stays 3;
e. L on the title from box 3 shows box 2, the current box 2.
About 1 min. usage: run.sh box_title.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import box_deposit as bd  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

CONTEXT_AT, SHOWN, CURRENT = 0x021D0DA8, 0x40, 0x0228B0DC
COMPARE, TURTWIG = 4, 387


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    context: list[int] = []
    nds.hook("exec", CONTEXT_AT, lambda a, s: None if context else context.append(nds.register("r0")))
    failed = 0

    def check(name: str, ok: bool, got) -> None:
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    def seen() -> tuple[int, int]:
        return nds.u32(context[0] + SHOWN) & 0xFF, nds.u32(CURRENT)

    def press(keys: str) -> tuple[int, int]:
        bd.keys(nds, ",".join(f"{k}:60" for k in keys.split()))
        return seen()

    bd.start(nds, [TURTWIG], [COMPARE])
    got = seen()
    check("a. opens on box 0", got == (0, 0), got)
    got = press("r")
    check("b. R shows box 1, current", got == (1, 1), got)
    got = press("a a right right a")
    check("c. JUMP to box 3", got == (3, 3), got)
    got = press("a a left left left left b")
    check("d. B in the chooser keeps box 3", got == (3, 3), got)
    got = press("l")
    check("e. L shows box 2, current", got == (2, 2), got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
