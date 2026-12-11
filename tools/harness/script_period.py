"""Command 438, the time of day into a variable (script-commands/400-499.md, Command 438), from the house state of
script_commands.py: as the test-bed script's 73 starts, the hour (save section 0 + 0x24; section 0 lies at the save, block 0 -
0x14, + 0x14 + the word at save + 0x2002C) is set and the test-bed script after 73 rewritten to `438 0x8004` and a cry of
0x8004, so the cry's argument is the period. Checked, each from a fresh load:
- hours 0-23 give 4 for 0-3, 0 for 4-9, 1 for 10-16, 2 for 17-19 and 3 for 20-23;
- the cry comes in 438's frame.
About 3 min. usage: run.sh script_period.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE = 0x0227E1B0 - 0x14


def period(nds: Nds, hour: int) -> tuple:
    """438's answer at `hour`, and the frames from 438 to the cry."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log = [0], []
    section = SAVE + 0x14 + nds.u32(SAVE + 0x2002C)

    def on73(addr, size):
        nds.w32(section + 0x24, hour)
        patch = words(40, 0x8004, 0x77) + words(438, 0x8004) + words(76, 0x8004, 0, 2)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 438): lambda a, n: log.append(("438", frame[0], 0)),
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
    start = next((e[1] for e in log if e[0] == "438"), None)
    cry = next((e for e in log if e[0] == "cry"), None)
    return (cry[2], cry[1] - start) if cry and start is not None else (None, None)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    want = [4] * 4 + [0] * 6 + [1] * 7 + [2] * 3 + [3] * 4
    got = [period(nds, h) for h in range(24)]
    ok = [g[0] for g in got] == want and all(g[1] == 0 for g in got)
    print(f"{'ok  ' if ok else 'FAIL'} hours 0-23: {got}", flush=True)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
