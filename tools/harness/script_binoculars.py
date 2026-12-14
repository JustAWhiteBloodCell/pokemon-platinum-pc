"""Command 518, Pastoria's binoculars over the Great Marsh (script-commands/500-599.md, Command 518), from the house
state of script_commands.py: the test-bed script after 73 rewritten to `518` and a cry of 0x8000 (set to 0x55 first).
Checked: with no key pressed and with B every 20 frames from frame 120 the script goes on 1168 frames after 73; with A
every 20 frames, 620; 0x8000 is as it was each time.
usage: run.sh script_binoculars.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

KEPT = 0x55
FIRST_PRESS = 120
CASES = ((None, 1168), ("b", 1168), ("a", 620))


def ran(nds: Nds, key: str | None) -> tuple:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log = [0], []

    def on73(addr, size):
        log.append(("73", frame[0]))
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(40, 0x8000, KEPT, 518, 76, 0x8000, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, s: log.append(("cry", frame[0], nds.register("r0")))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(1500):
        frame[0] = f
        if f == 4:
            nds.hold()
        if key and f >= FIRST_PRESS and f % 20 == 0:
            nds.hold(key)
        elif key and f >= FIRST_PRESS and f % 20 == 4:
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
    failed = False
    for key, want in CASES:
        value, frames = ran(nds, key)
        ok = value == KEPT and frames == want
        failed |= not ok
        print(f"{'ok' if ok else 'FAILED'}: {key or 'no key'}: 0x8000 {value}, {frames} frames after 73", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
