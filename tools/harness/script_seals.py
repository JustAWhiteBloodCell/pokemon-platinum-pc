"""Command 148 (script-commands/100-199.md, Command 148), from the house state of script_commands.py: as the test-bed script's 73
starts, save section 21's count of seal 5 (+ 0x120 + 4) is set to C, seal 5 may be placed on capsules (the 12 records
of 0x18 bytes from + 0, 8 places of 3 bytes each, the first byte the seal id), and the script after 73 is rewritten to
the case's 148s and a cry. At the cry the count is read. Checked, each from a fresh load:
- C 97, five `148 5 1`: 99; C 97, `148 5 3`: 97 (refused whole, not cut to 99);
- C 96 with two of seal 5 placed on capsules 0 and 3, five `148 5 1`: 97 (the placed ones count toward 99);
- C 3, `148 5 -5`: 3 (refused below 0); `148 5 -2`: 1; `148 5 -3`: 0;
- C 0, `148 0x8004 2` with 0x8004 at 5: 2 (S and N may be variables);
- the cry comes in the 148s' frame.
The explainer named the routine and the capsules. About 1 min. usage: run.sh script_seals.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import shop_goods_buy as shop  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

COMMAND, SEAL, SECTION = 148, 5, 21
COUNTS, CAPSULE, PLACE = 0x120, 0x18, 3


def ran(nds: Nds, count: int, gives: list[tuple[int, int]], placed=(), before=b"") -> tuple:
    """The count of SEAL at the cry, the capsules' bytes as found, and the frames from the first 148 to the cry."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame = {}, [0]

    def on73(addr, size):
        base = shop.section(nds, SECTION)
        got["capsules"] = nds.read(base, COUNTS)
        nds.write(base + COUNTS + SEAL - 1, bytes([count]))
        for capsule, place in placed:
            nds.write(base + capsule * CAPSULE + place * PLACE, bytes([SEAL]))
        patch = before + b"".join(words(COMMAND, s, n & 0xFFFF) for s, n in gives) + words(76, 0x77, 0, 2)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    def cried(addr, size):
        if "count" not in got:
            got["count"] = nds.read(shop.section(nds, SECTION) + COUNTS + SEAL - 1, 1)[0]
            got["cry"] = frame[0]

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, COMMAND): lambda a, n: got.setdefault("at", frame[0]),
             sc.CRY: cried}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(40):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if "count" in got:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    if "count" not in got or "at" not in got:
        return None
    return got["count"], got["cry"] - got["at"], any(got["capsules"][i] == SEAL for i in range(0, COUNTS, PLACE))


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    cases = [("97, five of 1", 97, [(SEAL, 1)] * 5, (), b"", 99),
             ("97, 3", 97, [(SEAL, 3)], (), b"", 97),
             ("96 and two placed, five of 1", 96, [(SEAL, 1)] * 5, ((0, 0), (3, 2)), b"", 97),
             ("3, -5", 3, [(SEAL, -5)], (), b"", 3),
             ("3, -2", 3, [(SEAL, -2)], (), b"", 1),
             ("3, -3", 3, [(SEAL, -3)], (), b"", 0),
             ("0, 2 through a variable", 0, [(0x8004, 2)], (), words(40, 0x8004, SEAL), 2)]
    for name, count, gives, placed, before, want in cases:
        got = ran(nds, count, gives, placed, before)
        ok = got is not None and got[:2] == (want, 0) and not got[2]
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
