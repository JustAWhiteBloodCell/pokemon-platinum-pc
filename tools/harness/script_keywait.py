"""Command 48, a wait for A or B (game-scripts.md, Command 48), from the house state of script_commands.py: as the
test-bed script's 73 starts, the test-bed script after 73 is rewritten to `48` (or `49`, for comparison) and a cry, and a key is held
from frame 30 for 4 frames. Checked, each from a fresh load:
- with no key, 48 holds the script for 200 frames;
- A and B end it, the cry coming as many frames after the press as 49's does after A; B ends 49 too, as soon;
- X, up, select and start do not end it within 200 frames.
About 2 min. usage: run.sh script_keywait.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

PRESS = 30


def waited(nds: Nds, command: int, key: str | None) -> tuple:
    """The frame the command ran and the frame the cry came (None: not within 200 frames), with `key` held from
    frame PRESS for 4 frames."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log = [0], []

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(command) + words(76, 25, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, command): lambda a, n: log.append(("wait", frame[0])),
             sc.CRY: lambda a, n: log.append(("cry", frame[0]))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(PRESS + 200):
        frame[0] = f
        if f == 4:
            nds.hold()
        if key and f == PRESS:
            nds.hold(key)
        if key and f == PRESS + 4:
            nds.hold()
        nds.run(1)
        if any(k == "cry" for k, _ in log):
            break
    for a in hooks:
        nds.hook("exec", a, None)
    start = next((f for k, f in log if k == "wait"), None)
    cry = next((f for k, f in log if k == "cry"), None)
    return start, cry


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    got = waited(nds, 48, None)
    check("48 holds with no key", got[0] is not None and got[0] < PRESS and got[1] is None, got)
    a, b, ref = waited(nds, 48, "a"), waited(nds, 48, "b"), waited(nds, 49, "a")
    check("A and B end 48 as A ends 49", a[1] is not None and a[1] == b[1] == ref[1], (a, b, ref))
    got = waited(nds, 49, "b")
    check("B ends 49 as soon", got == ref, got)
    got = [waited(nds, 48, k)[1] for k in ("x", "up", "select", "start")]
    check("X, up, select, start do not end 48", got == [None] * 4, got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
