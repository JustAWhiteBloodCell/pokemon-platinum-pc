"""Command 360, which sets a door up (script-commands/300-399.md, Commands 360-364), from the house state of
script_commands.py: as
the test-bed script's 73 starts, the test-bed script after 73 is rewritten to `190 411 0 105 876 1` (a warp to Twinleaf Town, below the
house's door), `400 50` (so the screen is shown), the case's 360 and a cry. The door routine (overlay 5,
0x021D41C8) and the error routine (0x02022974) are hooked. Checked, each from a fresh load:
- `360 3 27 9 11 77` (block (3, 27), tile (9, 11): the door at (105, 875), the operands a Twinleaf script uses) and
  the same with 78: the door routine runs in 360's frame and the cry comes one frame later;
- `360 3 27 0x8004 11 77` with 0x8004 at 9: the same, the tile read from the variable;
- `360 3 27 20 20 77`: no door near (116, 884): the error routine runs instead, and the cry comes in 360's frame.
About 2 min. usage: run.sh script_prop.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

ANIMATE, ERROR, ZONE = 0x021D41C8, 0x02022974, 0x0227F430
LEAD = words(40, 0x8004, 9, 190, 411, 0, 105, 876, 1, 400, 50)


def run(nds: Nds, patch: bytes) -> list:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    log, frame = [], [0]
    hooks = {sc.handler(nds, 73): lambda a, n: nds.write(nds.u32(nds.register("r0") + 8) + 2, LEAD + patch),
             sc.handler(nds, 360): lambda a, n: log.append(("360", frame[0], nds.u16(ZONE))),
             sc.CRY: lambda a, n: log.append(("cry", frame[0])),
             ANIMATE: lambda a, n: log.append(("animate", frame[0])),
             ERROR: lambda a, n: log.append(("error", frame[0]))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(260):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if any(e[0] == "cry" for e in log):
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return log


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    cry = words(76, 25, 0, 2)
    for name, patch, found in (("the door", words(360, 3, 27, 9, 11) + bytes([77]), True),
                               ("the door, 78", words(360, 3, 27, 9, 11) + bytes([78]), True),
                               ("the door by a variable", words(360, 3, 27, 0x8004, 11) + bytes([77]), True),
                               ("no door", words(360, 3, 27, 20, 20) + bytes([77]), False)):
        log = run(nds, patch + cry)
        kinds = [e[0] for e in log]
        at = {e[0]: e[1] for e in log}
        ok = (len(log) == 3 and log[0][2] == 411 and kinds[1] == ("animate" if found else "error")
              and at[kinds[1]] == at["360"] and at["cry"] - at["360"] == (1 if found else 0))
        check(name, ok, log)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
