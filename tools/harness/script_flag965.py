"""Commands 355, 356 and 357 (script-commands/300-399.md, Commands 355, 356 and 357), run as script_moveflags.py runs
352 and 353: as the test-bed script's 73 starts, chosen flags are set, and the script after 73 is rewritten to the
case's command, 0x800C plus 1 and its cry (0x800C at 0x1233 first). Checked, each from a fresh load:
- `355 0x800C` reads flag 0x965 into 0x800C (1 or 0) and changes no flag;
- 356 sets 0x965 and no flag beside it;
- 357 clears 0x965 and no flag beside it;
- each goes on in its own frame, the cry in the command's frame.
About 20 s. usage: run.sh script_flag965.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_moveflags as mf  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

FLAG = 0x965
mf.WATCHED = (FLAG - 1, FLAG, FLAG + 1)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, got, want):
        nonlocal failed
        ok = got == want
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    check("355, set", mf.ran(nds, 355, words(355, 0x800C), flags=(FLAG,)), (1, 0, [FLAG], False))
    check("355, clear", mf.ran(nds, 355, words(355, 0x800C)), (0, 0, [], False))
    check("356", mf.ran(nds, 356, words(356)), (0x1233, 0, [FLAG], False))
    check("357", mf.ran(nds, 357, words(357), flags=(FLAG - 1, FLAG, FLAG + 1)), (0x1233, 0, [FLAG - 1, FLAG + 1], False))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
