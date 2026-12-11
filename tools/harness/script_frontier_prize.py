"""Command 480 (script-commands/400-499.md, Command 480), from the house state of script_commands.py: as the test-bed script's
73 starts, the u16 at save section 23 + 0 (N) and the u16 at + 0x95C (bits W) are written, and the script after 73 is
rewritten to `40 0x8004 0x77`, `480 0x8004` and a cry of 0x8004, so the cry's argument is 480's answer. Checked, each
from a fresh load, against the explainer's reading of the decision (bits a 13, b 0, c 1, d 14, e 2, f 3 of W):
- N below 20, or a, b and c all set, gives 0;
- a clear gives 4 with d and 1 without;
- else N below 50 gives 0; b clear gives 5 with e and 2 without;
- else N below 100 gives 0; c set gives 0; else 6 with f and 3 without;
- the cry comes in 480's frame, so the script goes on at once.
About 2 min. usage: run.sh script_frontier_prize.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE = 0x0227E1B0 - 0x14
SECTION = 23
COUNT, BITS = 0, 0x95C
COMMAND = 480
A, B, C, D, E, F = 13, 0, 1, 14, 2, 3


def asked(nds: Nds, count: int, bits: int) -> tuple:
    """480's answer with N and W written, and the frames from 480 to the cry."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log = [0], []
    section = SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * SECTION)

    def on73(addr, size):
        nds.w16(section + COUNT, count)
        nds.w16(section + BITS, bits)
        patch = words(40, 0x8004, 0x77) + words(COMMAND, 0x8004) + words(76, 0x8004, 0, 2)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, COMMAND): lambda a, n: log.append(("480", frame[0], 0)),
             sc.CRY: lambda a, n: log.append(("cry", frame[0], nds.register("r0")))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(40):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if any(e[0] == "cry" for e in log):
            break
    for a in hooks:
        nds.hook("exec", a, None)
    start = next((e[1] for e in log if e[0] == "480"), None)
    cry = next((e for e in log if e[0] == "cry"), None)
    return (cry[2], cry[1] - start) if cry and start is not None else (None, None)


def bits(*ns: int) -> int:
    return sum(1 << n for n in ns)


CASES = [  # N, W, the answer
    (19, 0, 0), (20, 0, 1), (20, bits(D), 4), (20, bits(A, B, C), 0),
    (49, bits(A), 0), (50, bits(A), 2), (50, bits(A, E), 5), (0xFFFF, bits(A, E), 5),
    (99, bits(A, B), 0), (100, bits(A, B), 3), (100, bits(A, B, F), 6), (100, bits(A, B, C, F), 0),
    (100, bits(A, B, D, E), 3), (200, bits(B, C), 1),
]


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}")
        failed += not ok

    for count, w, want in CASES:
        got = asked(nds, count, w)
        check(f"N {count} W {w:#06x}: {want}", got == (want, 0), got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
