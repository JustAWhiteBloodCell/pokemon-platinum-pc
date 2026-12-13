"""Command 0 (game-scripts.md, Flow), from the house state of script_commands.py: the test-bed script after 73
rewritten to n 0s and a cry, the frames from 73 to the cry counted. Checked for n of 0, 1 and 5: the cry comes in
the same frame as with none, and 0 sets nothing the cry shows.
usage: run.sh script_nop.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402


def ran(nds: Nds, n: int) -> tuple:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log = [0], []

    def on73(addr, size):
        log.append(("73", frame[0]))
        patch = words(40, 0x8000, 0x55) + words(0) * n + words(76, 0x8000, 0, 2)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, s: log.append(("cry", frame[0], nds.register("r0")))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(60):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if any(e[0] == "cry" for e in log):
            break
    for a in hooks:
        nds.hook("exec", a, None)
    start = next((e[1] for e in log if e[0] == "73"), None)
    cry = next((e for e in log if e[0] == "cry"), None)
    return (cry[1] - start, cry[2]) if cry and start is not None else (None, None)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    base = ran(nds, 0)
    failed = base[1] != 0x55
    print(f"{'ok' if not failed else 'FAILED'}: none: cry {base[1]} {base[0]} frames after 73", flush=True)
    for n in (1, 5):
        got = ran(nds, n)
        ok = got == base
        failed |= not ok
        print(f"{'ok' if ok else 'FAILED'}: {n} 0s: cry {got[1]} {got[0]} frames after 73", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
