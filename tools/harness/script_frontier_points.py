"""The Battle Frontier hub's commands (script-commands/600-699.md, Commands 663-666; 800-899.md, Command 809), from
the house state of script_commands.py, each written after the test-bed script's 73 and read back by 76's cries:
- the battle points (save section 23 + 0x954) are set first; 666 N V gives 1 when they are at least N; 665 N takes
  N, stopping at 0, and adds N to game record 0x45; 664 N adds N, stopping at 9,999, and adds N to record 0x44; 663 V
  reads them. The record's add is seen as the call of the record routine (0x0202CF70) with its id and amount;
- 809's four variables, with the byte at save section 27 + 0xBA7 set to 0-7.
The explainer read the commands (2026-12-19). About 2 min.
usage: run.sh script_frontier_points.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE = 0x0227E1B0 - 0x14
POINTS = (23, 0x954)
LINK_KIND = (27, 0xBA7)
RECORD_ADD = 0x0202CF70
V = (0x8004, 0x8005, 0x8006, 0x8007)
# 809's four variables by the byte: the place's x and y, the facing and the movement kind (the explainer's table).
PLACES = {0: (47, 21, 0, 14), 1: (47, 21, 0, 14), 2: (72, 36, 0, 14), 3: (72, 36, 0, 14), 4: (37, 61, 1, 15),
          5: (25, 36, 0, 14), 6: (59, 61, 1, 15), 7: (47, 21, 0, 14)}


def at(nds: Nds, place: tuple) -> int:
    section, offset = place
    return SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * section) + offset


def ran(nds: Nds, patch: bytes, points=None, kind=None) -> tuple[list, list, int]:
    """The cries' first arguments, the record routine's (id, amount) calls, and the points after."""
    adds = []

    def before(n):
        if points is not None:
            n.w16(at(n, POINTS), points)
        if kind is not None:
            n.write(at(n, LINK_KIND), bytes([kind]))
        n.hook("exec", RECORD_ADD, lambda a, s: adds.append((n.register("r1"), n.register("r2"))))

    log = sc.patched(nds, patch + words(2), before=before)
    nds.hook("exec", RECORD_ADD, None)
    return [e[1] for e in log if e[0] == "cry"], adds, nds.u16(at(nds, POINTS))


def cries(*vs: int) -> bytes:
    return b"".join(words(76, v, 0) for v in vs)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}")
        failed += not ok

    nds.load(str(sc.HOUSE))
    print("section 23 at block +", hex(nds.u32(SAVE + 0x2002C + 16 * 23)), "section 27 at block +",
          hex(nds.u32(SAVE + 0x2002C + 16 * 27)))
    got = ran(nds, words(666, 5, V[0], 666, 6, V[1], 665, 2, 663, V[2], 666, 4, V[3]) + cries(*V), points=5)
    check("5 points: 666 5 and 6, 665 2, 663, 666 4", got == ([1, 0, 3, 0], [(0x45, 2)], 3), got)
    got = ran(nds, words(40, V[0], 2, 665, V[0], 663, V[1]) + cries(V[1]), points=5)
    check("665 reads a variable's value", got == ([3], [(0x45, 2)], 3), got)
    got = ran(nds, words(665, 9, 663, V[0]) + cries(V[0]), points=5)
    check("665 stops at 0", got == ([0], [(0x45, 9)], 0), got)
    got = ran(nds, words(664, 7, 663, V[0]) + cries(V[0]), points=9995)
    check("664 adds and stops at 9,999", got == ([9999], [(0x44, 7)], 9999), got)
    for kind, place in PLACES.items():
        got = ran(nds, words(809, *V) + cries(*V), kind=kind)[0]
        check(f"809 with byte {kind}", got == list(place), got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
