"""Command 50, a wait for A, B or a direction (game-scripts.md, Command 50), run as script_keywait.py runs 48: as the
test-bed script's 73 starts, the script after 73 is rewritten to `50` and a cry, and a key is held from frame 30 for 4
frames. Checked, each from a fresh load:
- with no key, 50 holds the script for 200 frames;
- A, B, up, down, left and right end it, the cry coming as many frames after the press as 48's does after A;
- X, Y, L, R, select and start do not end it within 200 frames.
About 3 min. usage: run.sh script_keywait_any.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from nds import ROOT, Nds  # noqa: E402
from script_keywait import PRESS, waited  # noqa: E402

WAIT_ANY, WAIT_KEY = 50, 48


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    got = waited(nds, WAIT_ANY, None)
    check("50 holds with no key", got[0] is not None and got[0] < PRESS and got[1] is None, got)
    ref = waited(nds, WAIT_KEY, "a")
    got = {k: waited(nds, WAIT_ANY, k) for k in ("a", "b", "up", "down", "left", "right")}
    check("A, B and each direction end 50 as A ends 48", all(g == ref for g in got.values()), (got, ref))
    got = [waited(nds, WAIT_ANY, k)[1] for k in ("x", "y", "l", "r", "select", "start")]
    check("X, Y, L, R, select, start do not end 50", got == [None] * 6, got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
