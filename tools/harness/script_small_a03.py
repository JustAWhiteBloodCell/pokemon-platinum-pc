"""Commands 715, 489, 613, 614 and 519 (script-commands/700-799.md, Command 715; 400-499.md, Command 489; 600-699.md,
Commands 613 and 614; 500-599.md, Command 519), from the house state of script_commands.py, as script_party_dex.py
runs a case: the script after the test-bed script's 73 is rewritten to the case, then `38 0x8004 1`, a cry of 0x8004
and 2 (the cry's species less 1 is the value). Checked, each from a fresh load:
- `715 0x8004 S`: with Shinx, Shinx and Turtwig given (150), S 403 gives 2, 387 gives 1 and 1 gives 0; S 0 gives 1
  (two members share a species), and 0 once slot 1 is made an egg (B + 0x13 bit 6), as does S 403 then give 1;
- `489 0x8004` gives 1 with the 482 species 1-493 caught and seen but 151, 249-251, 385, 386 and 489-493, and 0 with
  one of them less; all 493 less one counted species give 0;
- `613` sets flag 0x97C and `614` clears it;
- `519 0x8004`, with no link, gives 0 and goes on one frame later;
- the others in their own frame.
The explainer named the routines. About 1 min. usage: run.sh script_small_a03.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_dex_rating as dr  # noqa: E402
import script_party_dex as pd  # noqa: E402
import script_ribbons as sr  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SHINX, TURTWIG = 403, 387
FLAG_97C = 0x97C


def value(nds: Nds, command: int, patch: bytes, at73=None, at_command=None) -> tuple:
    log = pd.ran(nds, patch + pd.to_cry(0x8004), command, at73=at73, at_command=at_command, frames=30)
    cries = [e for e in log if e[0] == "cry"]
    start = next((e[1] for e in log if e[0] == command), None)
    return (cries[0][2] - 1 if cries else None), (cries[0][1] - start if cries and start is not None else None)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, got, want):
        nonlocal failed
        ok = got == want
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    gifts = b"".join(words(150, s, 5, 0, 0x800D) for s in (SHINX, SHINX, TURTWIG))
    egg = lambda n: sr.setbytes(n, 1, [("B", 0x13, 0x40)])  # noqa: E731
    for s, make_egg, want in ((SHINX, False, 2), (TURTWIG, False, 1), (1, False, 0), (0, False, 1), (0, True, 0),
                              (SHINX, True, 1)):
        got = value(nds, 715, gifts + words(715, 0x8004, s), at_command=egg if make_egg else None)
        check(f"715 {s}{', slot 1 an egg' if make_egg else ''}", got, (want, 0))
    counted = [s for s in range(1, dr.SPECIES + 1) if s not in dr.UNCOUNTED]
    for name, caught, want in (("482 counted", counted, 1), ("481 counted", counted[1:], 0),
                               ("493 less one counted", [s for s in range(2, dr.SPECIES + 1)], 0)):
        def dex(n, caught=caught):
            n.write(dr.CAUGHT, dr.bits(caught))
            n.write(dr.SEEN, dr.bits(caught))
        check(f"489, {name}", value(nds, 489, words(489, 0x8004), at73=dex), (want, 0))
    at, bit = sc.flag(FLAG_97C)
    for command, before, want in ((613, False, True), (614, True, False)):
        def setup(n, before=before):
            n.write(at, bytes([(n.u8(at) & ~bit) | (bit if before else 0)]))

        pd.ran(nds, words(command) + pd.to_cry(0x8004), command, at73=setup, frames=30)
        check(f"{command}: flag 0x97C", bool(nds.u8(at) & bit), want)
    check("519 with no link", value(nds, 519, words(519, 0x8004)), (0, 1))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
