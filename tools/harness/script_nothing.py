"""Commands 505 and 335, which change nothing (script-commands/500-599.md, Commands 505 and 335), from the house
state of script_commands.py: as
the test-bed script's 73 starts, the test-bed script after 73 is rewritten to `40 0x8004 0x77`, `505 v` and a cry of 0x8004. Checked,
each from a fresh load, as the cry comes:
- with v 0, 0x1234 and 0x8004 (a variable) the cry's argument is 0x77, and nothing of the saved flags and variables
  (block 0 + 0x240, 0x16C bytes, and the variables before them) changes;
- the cry comes in 505's frame;
- `335` (no operands) the same: 0x77, nothing changed, in its frame.
About 1 min. usage: run.sh script_nothing.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVED = sc.BLOCK, 0x240 + 0x16C


def ran(nds: Nds, v: int | None, command: int = 505) -> tuple:
    """The cry's argument after `505 v`, whether the saved flags and variables are as before, and the frames from
    505 to the cry."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log, saved = [0], [], []

    def on73(addr, size):
        saved.append(nds.read(*SAVED))
        asked = words(command, v) if v is not None else words(command)
        patch = words(40, 0x8004, 0x77) + asked + words(76, 0x8004, 0, 2)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    def cried(addr, size):
        log.append(("cry", frame[0], nds.register("r0")))
        if len(saved) == 1:
            saved.append(nds.read(*SAVED))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, command): lambda a, n: log.append(("505", frame[0], 0)),
             sc.CRY: cried}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(40):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if len(saved) == 2:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    start = next((e[1] for e in log if e[0] == "505"), None)
    cry = next((e for e in log if e[0] == "cry"), None)
    if not cry or start is None:
        return None, None, None
    return cry[2], saved[0] == saved[1], cry[1] - start


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    got = [ran(nds, v) for v in (0, 0x1234, 0x8004)]
    ok = got == [(0x77, True, 0)] * 3
    print(f"{'ok  ' if ok else 'FAIL'} 505 0, 0x1234 and 0x8004: {got}", flush=True)
    other = ran(nds, None, 335)
    ok335 = other == (0x77, True, 0)
    print(f"{'ok  ' if ok335 else 'FAIL'} 335: {other}", flush=True)
    return 0 if ok and ok335 else 1


if __name__ == "__main__":
    sys.exit(main())
