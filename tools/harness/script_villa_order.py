"""Command 783, whether a villa item can be ordered (script-commands/700-799.md, Command 783), from the house state of
script_commands.py: as the test-bed script's 73 starts, game records are set (as script_records.py does) and saved
variables written, and the script after 73 is rewritten to `783 K 0x8004` and a cry of 0x8004 plus 1. Checked, each
from a fresh load:
- K 13: records 0x1D and 0x3C-0x3F at 1 give 1; any one of them at 0 gives 0;
- K 14: variable 0x4051 at 2 gives 1, and each of 0x404F-0x4053 at 2 alone does; all five at 1 give 0;
- K 15, 16, 17, 18 and 20: record 0x49 at 9 and 10, 0x39 at 49 and 50, 4 at 49 and 50, 0x0B at 29 and 30, and 0 at
  299,999 and 300,000 give 0 and 1;
- K 19 and K 21 give 1 with every record at 0;
- each answer comes in 783's frame.
About 3 min. usage: run.sh script_villa_order.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import card_picture as cp  # noqa: E402
import script_commands as sc  # noqa: E402
import script_party_dex as pd  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

ORDER = 783
TESTED = (0x1D, 0x3C, 0x3D, 0x3E, 0x3F, 0x49, 0x39, 4, 0x0B, 0)
PRINTS = (0x404F, 0x4050, 0x4051, 0x4052, 0x4053)


def answer(nds: Nds, k: int, records: dict, variables: dict) -> tuple:
    def at73(n):
        for rid in TESTED:
            cp.set_record(n, rid, records.get(rid, 0))
        for v in PRINTS:
            n.write(sc.variable(v), variables.get(v, 0).to_bytes(2, "little"))
    log = pd.ran(nds, words(ORDER, k, 0x8004) + pd.to_cry(0x8004), ORDER, at73=at73, frames=30)
    cries = [e for e in log if e[0] == "cry"]
    start = next((e[1] for e in log if e[0] == ORDER), None)
    return (cries[0][2] - 1 if cries else None, cries[0][1] - start if cries and start is not None else None)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, got, want):
        nonlocal failed
        failed += got != (want, 0)
        print(f"{'ok  ' if got == (want, 0) else 'FAIL'} {name}: {got}", flush=True)

    five = {r: 1 for r in (0x1D, 0x3C, 0x3D, 0x3E, 0x3F)}
    check("13, all five at 1", answer(nds, 13, five, {}), 1)
    check("13, 0x3E at 0", answer(nds, 13, {**five, 0x3E: 0}, {}), 0)
    check("13, 0x1D at 0", answer(nds, 13, {**five, 0x1D: 0}, {}), 0)
    for v in PRINTS:
        check(f"14, {v:#x} at 2", answer(nds, 14, {}, {v: 2}), 1)
    check("14, all at 1", answer(nds, 14, {}, {v: 1 for v in PRINTS}), 0)
    for k, rid, least in ((15, 0x49, 10), (16, 0x39, 50), (17, 4, 50), (18, 0x0B, 30), (20, 0, 300000)):
        check(f"{k}, record {rid:#x} at {least - 1}", answer(nds, k, {rid: least - 1}, {}), 0)
        check(f"{k}, record {rid:#x} at {least}", answer(nds, k, {rid: least}, {}), 1)
    for k in (19, 21):
        check(f"{k}, no records", answer(nds, k, {}, {}), 1)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
