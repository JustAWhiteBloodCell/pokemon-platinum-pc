"""Command 479 (script-commands/400-499.md, Command 479), from the house state of script_commands.py: section 23's
record 0 (+ 0), the Tower points record's flags (+ 0x954 + 8) and section 12's store (+ 0x810, 200 bytes) are written
as 73 starts, then `479 0x8004` and a cry of 0x8004. Predicted from the explainer's reading (tower-field-cmds.txt):
below 20 wins 0; the first gift not given of 20, 50 and 100 wins (flags 0xD, 0 and 1) gives 1, 2 or 3 and sets its
flag when the store has a 0 byte, else 4 and sets its "no room" flag (0xE, 2 and 3); all given, 0. About 1 min.
usage: run.sh script_tower_gift.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_party_dex as pd  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE = 0x0227E1B0 - 0x14
D, E = 1 << 0xD, 1 << 0xE
# (wins, flags before, store full, answer, flags after)
CASES = [(19, 0, False, 0, 0), (20, 0, False, 1, D), (20, 0, True, 4, E), (60, D, False, 2, D | 1),
         (60, D | 1, False, 0, D | 1), (100, D | 1, False, 3, D | 3), (100, D | 3, False, 0, D | 3),
         (100, D, True, 4, D | 4), (49, D, False, 0, D)]


def section(nds: Nds, n: int) -> int:
    return SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * n)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    for wins, flags, full, answer, after in CASES:
        def at73(n: Nds) -> None:
            n.w16(section(n, 23), wins)
            n.w16(section(n, 23) + 0x954 + 8, flags)
            n.write(section(n, 12) + 0x810, bytes([1 if full else 0] * 200))

        log = pd.ran(nds, words(479, 0x8004, 76, 0x8004, 0, 2), 479, at73=at73, frames=20)
        cries = [e[2] for e in log if e[0] == "cry"]
        got = (cries[:1], nds.u16(section(nds, 23) + 0x954 + 8))
        ok = got == ([answer], after)
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {wins} wins, flags {flags:#x}, store {'full' if full else 'free'}: "
              f"{cries[:1]}, flags {got[1]:#x}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
