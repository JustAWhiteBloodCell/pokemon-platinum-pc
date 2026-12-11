"""Commands 608 and 778, add to the trainer score (script-commands/600-699.md, Commands 608 and 778), from the test-bed script
(script_commands.patched). The game-record block is encrypted, so the score is read where the routine that adds
(ADD, r1 the event) has read it: at READ_BACK, the return from its read of record 1, r0 the score. Checked, each from a
fresh load:
- 608 (23), (0), (26), (23): the score read is 0, 30, 31 and 531, so events 23, 0 and 26 give 30, 1 and 500;
- 608 (23), (0), (0) with the first read made 99,999,980: the next reads are 99,999,999 twice, the cap;
- 778 (0x2A), (0x26), (0x29): ADD gets the same events, and the scores read are 0, 1000 and 1007, so events 0x2A,
  0x26 and 0x29 give 1000, 7 and 7, as for 608; 778 (0x2A) with the first read made 99,999,980 is capped the same;
- 778 (0x2A) then a cry (76): 76 starts in 778's frame.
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
    got = reads(n, sc.words(778, 0x2A, 778, 0x26, 778, 0x29, 2))
    check("778: events 0x2A, 0x26, 0x29 give 1000, 7, 7", got == ([0x2A, 0x26, 0x29], [0, 1000, 1007]), got)
    got = reads(n, sc.words(778, 0x2A, 778, 0x26, 2), first=CAP - 19)
    check("778: capped at 99,999,999", got == ([0x2A, 0x26], [CAP - 19, CAP]), got)
    frames = {}
    n.hook("exec", sc.handler(n, 778), lambda a, s: frames.setdefault(778, n.frame))
    n.hook("exec", sc.handler(n, 76), lambda a, s: frames.setdefault("cry", n.frame))
    sc.patched(n, sc.words(778, 0x2A, 76, 1, 0, 2))
    n.hook("exec", sc.handler(n, 778), None)
    n.hook("exec", sc.handler(n, 76), None)
    check("778: the next command starts in its frame", 778 in frames and frames.get("cry") == frames[778], frames)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
