"""Command 108, keeping a person across zone changes (script-commands/100-199.md, Command 108), from the test-bed script, on her
(local id 0). KEPT is bit 0x400 of the first word of her person record. Checked, each from a fresh load:
- 108 (0, 1): the bit is set, and nothing else in the word changes;
- 108 (0, 1), then 108 (0, 0): the word is as before;
- 40 (0x8004, 0), then 108 (0x8004, 1): the id is a value, so the bit is set.
About 30 s. usage: run.sh script_keep.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402

KEEP = 108
KEPT = 0x400


def keep(who: int, kept: int) -> bytes:
    return sc.words(KEEP, who) + bytes([kept])


def main() -> int:
    n = Nds(sys.argv[1], jit=False)
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    def run(patch: bytes) -> tuple[int, int]:
        before = []
        sc.patched(n, patch + sc.words(2), before=lambda m: before.append(m.u32(sc.HER_RECORD)))
        return before[0], n.u32(sc.HER_RECORD)

    was, now = run(keep(0, 1))
    check("108 0 1 sets the bit", now == was | KEPT and not was & KEPT, (hex(was), hex(now)))
    was, now = run(keep(0, 1) + keep(0, 0))
    check("108 0 0 clears it", now == was, (hex(was), hex(now)))
    was, now = run(sc.words(40, 0x8004, 0) + keep(0x8004, 1))
    check("the id is a value", now == was | KEPT, (hex(was), hex(now)))
    n.close()
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
