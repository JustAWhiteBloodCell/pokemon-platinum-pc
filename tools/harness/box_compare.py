"""The box app's compare mode (docs/re/boxes.md, Compare), from box_deposit.py's start with `171 4`. The context's
area byte (+ 0xC), its side (+ 0xA4) and each side's record's species (+ 0xAC + 0x30 × side + 4) are read from the
app's context (r0 at 0x021D0DA8). Checked, with 60 frames after each key:
a. the app opens on the compare panel (area 2), both records empty; Up reaches PARTY POKéMON (area 3);
b. A opens the party (area 1) and side 0's record takes member 0 (Turtwig) at once;
c. A, A (the menu's first entry, SET) turn the side to 1, and side 1's record takes member 0;
d. Right to member 1 (Chimchar): side 1's record follows the cursor; side 0 keeps Turtwig;
e. A, A again turn the side back to 0, and side 0's record takes Chimchar.
About 1 min. usage: run.sh box_compare.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import box_deposit as bd  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

CONTEXT_AT = 0x021D0DA8
AREA, SIDE, RECORDS, RECORD_SIZE, SPECIES = 0xC, 0xA4, 0xAC, 0x30, 4
PARTY_AREA, PANEL, PARTY_BUTTON = 1, 2, 3
COMPARE = 4
TURTWIG, CHIMCHAR = 387, 390


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    context: list[int] = []
    nds.hook("exec", CONTEXT_AT, lambda a, s: None if context else context.append(nds.register("r0")))
    failed = 0

    def check(name: str, ok: bool, got) -> None:
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    def seen() -> tuple[int, int, list[int]]:
        c = context[0]
        records = [nds.u32(c + RECORDS + RECORD_SIZE * i + SPECIES) & 0xFFFF for i in range(2)]
        return nds.u32(c + AREA) & 0xFF, nds.u32(c + SIDE) & 0xFF, records

    def press(keys: str) -> tuple[int, int, list[int]]:
        bd.keys(nds, ",".join(f"{k}:60" for k in keys.split()))
        return seen()

    bd.start(nds, [TURTWIG, CHIMCHAR], [COMPARE])
    opened = seen()
    up = press("up")
    check("a. opens on the panel", opened == (PANEL, 0, [0, 0]) and up[0] == PARTY_BUTTON, (opened, up))
    got = press("a")
    check("b. the party, side 0 follows", got == (PARTY_AREA, 0, [TURTWIG, 0]), got)
    got = press("a a")
    check("c. SET turns to side 1", got == (PARTY_AREA, 1, [TURTWIG, TURTWIG]), got)
    got = press("right")
    check("d. side 1 follows the cursor", got == (PARTY_AREA, 1, [TURTWIG, CHIMCHAR]), got)
    got = press("a a")
    check("e. SET turns to side 0", got == (PARTY_AREA, 0, [CHIMCHAR, CHIMCHAR]), got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
