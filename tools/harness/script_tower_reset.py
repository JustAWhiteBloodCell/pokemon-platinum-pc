"""Command 477 case 2, the Battle Tower's reset after its rest save (script-commands/400-499.md, Command 477), from
the house state of script_commands.py: the test-bed script runs `477 2 0 0`, then `40 0x4050 0x55`. Predicted (the
explainer named 0x020C3EE4, and the Tower's rest path in zones 330 and 331 runs it after 476's save): the routine
runs, the CPU goes to the reset vector (address 0) and stays there, as DeSmuME's boot without the firmware cannot go
on, and the command after it (40) never runs: its handler is not reached.
The control, 477 1 2 0x4050, goes on to 40. About 1 min. usage: run.sh script_tower_reset.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_tower_work as tw  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

RESET, OUT, SET, PARTY = 0x020C3EE4, 0x4050, 40, 1


def ran(nds: Nds, case: int) -> tuple[bool, bool, int]:
    """Whether the reset routine ran, whether 40 ran after 477 `case`, and the CPU's address after 60 frames."""
    got, calls, after = {}, [], []
    patch = words(tw.TOWER, case, *((2, OUT) if case == PARTY else (0, 0))) + words(SET, OUT, 0x55) + words(2)

    def on73(addr, size):
        if got:
            return
        got["at"] = True
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    at, set_at = sc.handler(nds, 73), sc.handler(nds, SET)
    nds.hook("exec", at, on73)
    nds.hook("exec", RESET, lambda a, s: calls.append(nds.frame))
    nds.hook("exec", set_at, lambda a, s: after.append(nds.frame) if got else None)
    nds.hold("a")
    for f in range(60):
        if f == 4:
            nds.hold()
        nds.run(1)
    pc = nds.register("pc")
    for hooked in (at, RESET, set_at):
        nds.hook("exec", hooked, None)
    return bool(calls), bool(after), pc


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    control = ran(nds, PARTY)
    reset = ran(nds, 2)
    checks = (("477 1: 40 runs after it (the hook sees it)", control[1] and not control[0]),
              ("477 2: the reset routine ran", reset[0]), ("477 2: the CPU at the reset vector", reset[2] == 0),
              ("477 2: the command after it did not run", not reset[1]))
    failed = 0
    for name, ok in checks:
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
