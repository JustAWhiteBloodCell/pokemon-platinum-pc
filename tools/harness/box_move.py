"""The box app's move mode (docs/re/boxes.md, Move), from box_deposit.py's start with `171 2`: the app opens on box 1
slot 0. Five Downs reach PARTY POKéMON (Right CLOSE, Left back); A opens the party; A on member 0 and A on MOVE take
it up; three Downs reach EXIT and A goes back to the box's slot 0; A opens the menu with PLACE first, A places it. The
context's area byte (+ 0xC: 0 the grid, 1 the party, 3 PARTY POKéMON, 4 CLOSE) and hold byte (+ 0x13: 2 holding) are
read from the app's context (r0 at 0x021D0DA8). Checked:
a. the buttons are reached as above;
b. taking member 0 up removes it from the party at once (the party's count goes 2 to 1) and the hold byte is 2;
c. placing it puts it in box 1 slot 0 and the hold byte goes back to 1.
About 1 min. usage: run.sh box_move.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import box_deposit as bd  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

CONTEXT_AT = 0x021D0DA8
AREA, HOLD = 0xC, 0x13
GRID, PARTY, PARTY_BUTTON, CLOSE_BUTTON = 0, 1, 3, 4
HOLDING, EMPTY_HANDED = 2, 1
MOVE = 2


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    context: list[int] = []
    nds.hook("exec", CONTEXT_AT, lambda a, s: None if context else context.append(nds.register("r0")))
    failed = 0

    def check(name: str, ok: bool, got) -> None:
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    def byte(offset: int) -> int:
        return nds.u32(context[0] + offset) & 0xFF

    bd.start(nds, [387, 390], [MOVE])
    first = bd.state(nds)[0][0]
    bd.keys(nds, "down:30,down:30,down:30,down:30,down:30")
    areas = [byte(AREA)]
    bd.keys(nds, "right:30")
    areas.append(byte(AREA))
    bd.keys(nds, "left:30")
    check("a. buttons", areas == [PARTY_BUTTON, CLOSE_BUTTON] and byte(AREA) == PARTY_BUTTON, areas)
    bd.keys(nds, "a:60,a:40,a:40")
    party, _ = bd.state(nds)
    check("b. taken up", byte(AREA) == PARTY and len(party) == 1 and byte(HOLD) == HOLDING, (len(party), byte(HOLD)))
    bd.keys(nds, "down:30,down:30,down:30,a:60,a:40,a:60")
    party, box = bd.state(nds)
    check("c. placed", byte(AREA) == GRID and box == first and byte(HOLD) == EMPTY_HANDED, (hex(box), byte(HOLD)))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
