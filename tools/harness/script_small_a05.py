"""Commands 534 and 766 (script-commands/500-599.md, Command 534; 700-799.md, Command 766), from the house state of
script_commands.py, as script_small_a04.py runs a case. Checked, each from a fresh load:
- `534 0x8004` gives saved variable 0x403A: 7 and 0x1234;
- `766 I 0x8004` gives item I's count in the bag: three Old Amber (103) give 3 for 103 and 0 for 105;
- each in its own frame.
The explainer named the routines. About 1 min. usage: run.sh script_small_a05.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_small_a04 as a04  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

VARIABLE_403A = sc.BLOCK + 2 * 0x3A


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, got, want):
        nonlocal failed
        ok = got == want
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    for v in (7, 0x1234):
        patch = words(40, 0x403A, v) + words(534, 0x8004)
        g = a04.ran(nds, 534, patch)
        check(f"534, 0x403A {v:#x}", (g["value"], g["frames"]), (v, 0))
    for item, want in ((a04.OLD_AMBER, 3), (a04.SKULL_FOSSIL, 0)):
        g = a04.ran(nds, 766, words(766, item, 0x8004), [(a04.OLD_AMBER, 3)])
        check(f"766 {item}", (g["value"], g["frames"]), (want, 0))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
