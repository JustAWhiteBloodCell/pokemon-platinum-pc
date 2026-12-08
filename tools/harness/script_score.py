"""Command 608, add to the trainer score (game-scripts.md, Command 608), from the test-bed script
(script_commands.patched). The game-record block is encrypted, so the score is read where the routine that adds
(ADD, r1 the event) has read it: at READ_BACK, the return from its read of record 1, r0 the score. Checked, each from a
fresh load:
- 608 (23), (0), (26), (23): the score read is 0, 30, 31 and 531, so events 23, 0 and 26 give 30, 1 and 500;
- 608 (23), (0), (0) with the first read made 99,999,980: the next reads are 99,999,999 twice, the cap.
About 30 s. usage: run.sh script_score.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402

ADD, READ_BACK = 0x0202CFEC, 0x0202D002
CAP = 99_999_999


def reads(n: Nds, patch: bytes, first=None) -> tuple[list[int], list[int]]:
    """The events ADD was given and the scores it read; `first` replaces the first score read."""
    events, scores = [], []

    def back(addr, size):
        if first is not None and not scores:
            n.set_register("r0", first)
        scores.append(n.register("r0"))

    n.hook("exec", ADD, lambda a, s: events.append(n.register("r1")))
    n.hook("exec", READ_BACK, back)
    sc.patched(n, patch)
    n.hook("exec", ADD, None)
    n.hook("exec", READ_BACK, None)
    return events, scores


def main() -> int:
    n = Nds(sys.argv[1], jit=False)
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    got = reads(n, sc.words(608, 23, 608, 0, 608, 26, 608, 23, 2))
    check("events 23, 0, 26 give 30, 1, 500", got == ([23, 0, 26, 23], [0, 30, 31, 531]), got)
    got = reads(n, sc.words(608, 23, 608, 0, 608, 0, 2), first=CAP - 19)
    check("capped at 99,999,999", got == ([23, 0, 0], [CAP - 19, CAP, CAP]), got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
