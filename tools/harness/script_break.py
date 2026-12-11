"""Command 670 (script-commands/600-699.md, Command 670), from the house state of script_commands.py: as the test-bed script's 73
starts, the test-bed script after 73 is rewritten to `40 0x8005 0xBEEF`, `670 K 0x8005`, a copy of 0x8005 to 0x800C
plus 1 and its cry, and 2. Variable 0x8005 is at RAM 0x022A6572 in this state (found by its 0xBEEF as 670 starts) and is
read after each frame. Checked, each from a fresh load, for K 0, 1 and 2:
- the cry, the command after 670, comes one frame after it, and shows 0x8005 at 0;
- 0x8005 is 0 after 670's frame (K 0) or the next (K 1 and 2), and turns 1 at the frame 92 after 670, and stays 1.
K 3 calls the error routine in 670's frame, and 0x8005 keeps 0xBEEF.
About 30 s. usage: run.sh script_break.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

VARIABLE = 0x022A6572
ERROR = 0x02022974


def ran(nds: Nds, kind: int) -> tuple[int, list, list]:
    """670's frame, the cries and errors by frame, and each change of 0x8005 by frame."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log, at = [0], [], [None]
    patch = words(40, 0x8005, 0xBEEF) + words(670, kind, 0x8005) + words(41, 0x800C, 0x8005) + \
        words(38, 0x800C, 1) + words(76, 0x800C, 0) + words(2)

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    def on670(addr, size):
        at[0] = frame[0]

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 670): on670,
             sc.CRY: lambda a, n: log.append(("cry", frame[0], nds.register("r0") - 1)),
             ERROR: lambda a, n: log.append(("error", frame[0]))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    changes, last = [], None
    for f in range(120):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if at[0] is not None and nds.u16(VARIABLE) != last:
            last = nds.u16(VARIABLE)
            changes.append((f - at[0], last))
    for a in hooks:
        nds.hook("exec", a, None)
    return at[0], [(k, f - at[0], *r) for k, f, *r in log], changes


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    for kind in (0, 1, 2):
        at, log, changes = ran(nds, kind)
        want = [(0, 0), (92, 1)] if kind == 0 else [(0, 0xBEEF), (1, 0), (92, 1)]
        ok = at is not None and log == [("cry", 1, 0)] and changes == want
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} 670 {kind}: {log} {changes}", flush=True)
    _, log, changes = ran(nds, 3)
    ok = log == [("error", 0), ("cry", 1, 0xBEEF)] and changes == [(0, 0xBEEF)]
    failed += not ok
    print(f"{'ok  ' if ok else 'FAIL'} 670 3: {log} {changes}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
