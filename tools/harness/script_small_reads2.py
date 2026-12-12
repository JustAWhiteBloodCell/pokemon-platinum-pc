"""Commands 736, 632 and 788, three reads (script-commands/700-799.md, Commands 736 and 788; 600-699.md, Command
632), from the house state of script_commands.py as script_small_reads.py runs its reads: the script after 73 is
rewritten to the command and a cry of its variable plus 1. Checked, each from a fresh load:
- 736 V: 8 gives 0, 9 and 0x3FFF give 1;
- 632 with Turtwig given at level 5 (150) and at level 23: slot 0 gives 5 and 23; slot 0 with no party: the error
  routine;
- 788: script slot 0x17's u16 (0x0203F098's answer for 0x17, written as 788 asks for it): 0x1234 and 4, after a
  frame (788 returns 1);
- slot 0x17 is the battle result 236 reads: 2 (lost) written there gives 236's 0, 1 (won) its 1.
About 2 min. usage: run.sh script_small_reads2.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_party_dex as pd  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SLOT = 0x0203F098
RESULT_SLOT = 0x17
NOT_LOST = 236


def answer(nds, patch, command, at_command=None):
    log = pd.ran(nds, patch + pd.to_cry(0x8004), command, at_command=at_command, frames=30)
    cries = [e for e in log if e[0] == "cry"]
    start = next((e[1] for e in log if e[0] == command), None)
    errors = [e for e in log if e[0] == "error"]
    return (cries[0][2] - 1 if cries else None, cries[0][1] - start if cries and start is not None else None,
            bool(errors))


def slot_written(value):
    """Hooks 0x0203F098 for slot 0x17 while 788 runs, and writes `value` where its answer points."""
    def at(nds):
        def on_slot(addr, size):
            if nds.register("r1") == RESULT_SLOT:
                back = nds.register("r14") & ~1

                def on_back(a, n):
                    nds.write(nds.register("r0"), value.to_bytes(2, "little"))
                    nds.hook("exec", back, None)
                nds.hook("exec", back, on_back)
                nds.hook("exec", SLOT, None)
        nds.hook("exec", SLOT, on_slot)
    return at


def slot_address(nds) -> int:
    """Where 0x0203F098 points for slot 0x17, as 788 asks for it."""
    seen = []

    def at(n):
        def on_slot(addr, size):
            if n.register("r1") == RESULT_SLOT:
                back = n.register("r14") & ~1

                def on_back(a, k):
                    seen.append(n.register("r0"))
                    n.hook("exec", back, None)
                n.hook("exec", back, on_back)
                n.hook("exec", SLOT, None)
        n.hook("exec", SLOT, on_slot)
    pd.ran(nds, words(788, 0x8004) + pd.to_cry(0x8004), 788, at_command=at, frames=30)
    return seen[0]


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, got, want):
        nonlocal failed
        failed += got != want
        print(f"{'ok  ' if got == want else 'FAIL'} {name}: {got}", flush=True)

    for v, want in ((8, 0), (9, 1), (0x3FFF, 1)):
        check(f"736 {v:#x}", answer(nds, words(736, v, 0x8004), 736), (want, 0, False))
    for level in (5, 23):
        check(f"632, Turtwig at {level}", answer(nds, words(150, 387, level, 0, 0x800C, 632, 0x8004, 0), 632),
              (level, 0, False))
    check("632, no party", answer(nds, words(632, 0x8004, 0), 632)[2], True)
    for v in (0x1234, 4):
        check(f"788, slot 0x17 at {v:#x}", answer(nds, words(788, 0x8004), 788, at_command=slot_written(v)), (v, 1, False))
    where = slot_address(nds)
    for v, want in ((2, 0), (1, 1)):
        log = pd.ran(nds, words(NOT_LOST, 0x8004) + pd.to_cry(0x8004), NOT_LOST,
                     at73=lambda n, v=v: n.write(where, v.to_bytes(2, "little")), frames=30)
        cries = [e[2] - 1 for e in log if e[0] == "cry"]
        check(f"236 with slot 0x17 at {v}", cries[:1], [want])
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
