"""Commands 358 and 359 (script-commands/300-399.md, Commands 358 and 359), run as script_moveflags.py runs 352 and
353: as the
test-bed script's 73 starts, chosen flags are set, and the script after 73 is rewritten to the case's command,
0x800C plus 1 and its cry (0x800C at 0x1233 first). Checked, each from a fresh load:
- `358 0x800C` reads flag 0x964 into 0x800C (1 or 0) and changes no flag;
- 359 sets 0x964 and no flag beside it;
- each goes on in its own frame, the cry in the command's frame.
About 15 s. usage: run.sh script_flag964.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_moveflags as mf  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

FLAG = 0x964
mf.WATCHED = (FLAG - 1, FLAG, FLAG + 1)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, got, want):
        nonlocal failed
        ok = got == want
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    check("358, set", mf.ran(nds, 358, words(358, 0x800C), flags=(FLAG,)), (1, 0, [FLAG], False))
    check("358, clear", mf.ran(nds, 358, words(358, 0x800C)), (0, 0, [], False))
    check("359", mf.ran(nds, 359, words(359)), (0x1233, 0, [FLAG], False))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
