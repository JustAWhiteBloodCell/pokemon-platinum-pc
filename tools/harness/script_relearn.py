"""Commands 543, 545 and 547, Pastoria's move relearner (script-commands/500-599.md, Commands 543, 545 and 547), from
the house state of script_commands.py: the test-bed script after 73 rewritten to a gift (150) of a Turtwig at level
L, then `543 0x8000 0` and a cry of 0x8000, or `545 0`, `547 0x8000` and the cry with B and then A pressed in turn
every 20 frames from frame 120 (Cancel, then YES to stop). Checked: 543 gives 0 at level 5 (Tackle and Withdraw, all
its moves to then, known) and 1 at level 22 (Tackle and Withdraw no longer among its four); 545 at level 22 opens
the screen and waits, and backed out of, 547 gives 0xFF. The gift takes frames of its own, so these are not timed.
usage: run.sh script_relearn.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

GIVE, TURTWIG = 150, 387
FIRST_B = 120
NOT_LEARNT = 0xFF


def ran(nds: Nds, level: int, tail: bytes, presses: bool) -> tuple:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log = [0], []

    def on73(addr, size):
        log.append(("73", frame[0]))
        patch = words(GIVE, TURTWIG, level, 0, 0x800C) + tail + words(76, 0x8000, 0, 2)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, s: log.append(("cry", frame[0], nds.register("r0")))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(1500 if presses else 60):
        frame[0] = f
        if f == 4:
            nds.hold()
        if presses and f >= FIRST_B and f % 40 in (0, 20):
            nds.hold("b" if f % 40 == 0 else "a")
        elif presses and f >= FIRST_B and f % 20 == 4:
            nds.hold()
        nds.run(1)
        if any(e[0] == "cry" for e in log):
            break
    for a in hooks:
        nds.hook("exec", a, None)
    start = next((e[1] for e in log if e[0] == "73"), None)
    cry = next((e for e in log if e[0] == "cry"), None)
    return (cry[2], cry[1] - start) if cry and start is not None else (None, None)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    cases = [("543 at 5", 5, words(543, 0x8000, 0), False, lambda v, d: v == 0),
             ("543 at 22", 22, words(543, 0x8000, 0), False, lambda v, d: v == 1),
             ("545 at 22, backed out", 22, words(545, 0, 547, 0x8000), True,
              lambda v, d: v == NOT_LEARNT and d is not None and d > FIRST_B)]
    failed = False
    for name, level, tail, presses, want in cases:
        value, frames = ran(nds, level, tail, presses)
        ok = value is not None and want(value, frames)
        failed |= not ok
        print(f"{'ok' if ok else 'FAILED'}: {name}: 0x8000 {value}, {frames} frames after 73", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
