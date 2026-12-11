"""Command 348, give a badge (script-commands/300-399.md, Command 348), from the test-bed script (script_commands.patched): the
script after 73 is rewritten to the 348s below and an end, and the badge byte (block 0 +0x82) read before and after.
Checked, each from a fresh load:
- 348 (0) gives 0x01, 348 (3) 0x08, 348 (0) then 348 (7) 0x81;
- 348 (0x8004) with 0x8004 set to 5 by a 40 first gives 0x20;
- 348 (8) and 348 (15) leave the byte at 0.
About 30 s. usage: run.sh script_badge.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402

BADGES = 0x0227E1B0 + 0x82
CASES = ((sc.words(348, 0, 2), 0x01), (sc.words(348, 3, 2), 0x08), (sc.words(348, 0, 348, 7, 2), 0x81),
         (sc.words(40, 0x8004, 5, 348, 0x8004, 2), 0x20), (sc.words(348, 8, 2), 0), (sc.words(348, 15, 2), 0))


def main() -> int:
    n = Nds(sys.argv[1], jit=False)
    failed = 0
    for patch, want in CASES:
        before = []
        sc.patched(n, patch, before=lambda m: before.append(m.u8(BADGES)))
        got = n.u8(BADGES)
        ok = before == [0] and got == want
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {patch.hex()}: {before} -> {got:#04x}, want {want:#04x}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
