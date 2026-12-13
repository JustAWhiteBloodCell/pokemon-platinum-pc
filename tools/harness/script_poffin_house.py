"""Command 472 (script-commands/400-499.md, Command 472), from the house state of script_commands.py, as
script_party_dex.py runs a case: the script after the test-bed script's 73 is rewritten to `472 0x4050`, a cry and
2. As 73 starts, the bag's Berries pocket (block 0 + 0x630 + 0x5BC) may get a Pecha Berry, and the Poffin case (save
section 16 + 0, block 0 + 0x52E8: 100 slots of 8 bytes) is written. Checked, each from a fresh load:
- the case as a new game has it: each slot's first byte 0x1E, the rest 0;
- no berries: 1;
- a berry and the case as found: 0;
- a berry and 99 used slots (first byte 1) with one empty: 0; 98 used with two empty: 0;
- a berry and no empty slot: 2, whether the slots hold 1s, zeros or a first byte 0x1F;
- in the same frame.
The explainer named the routine. About 1 min. usage: run.sh script_poffin_house.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_party_dex as pd  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

BLOCK0 = 0x0227E1B0
BERRIES = BLOCK0 + 0x630 + 0x5BC
CASE, SLOTS, SLOT = BLOCK0 + 0x52E8, 100, 8
EMPTY = bytes([0x1E]) + bytes(SLOT - 1)
USED = bytes([1] * SLOT)
OUT = 0x4050


def ran(nds: Nds, berry: bool, case: bytes | None = None) -> dict:
    got = {}

    def at73(n: Nds) -> None:
        got["case"] = n.read(CASE, SLOTS * SLOT)
        if berry:
            n.write(BERRIES, struct.pack("<HH", 151, 3))
        if case is not None:
            n.write(CASE, case)

    log = pd.ran(nds, words(472, OUT, 76, 25, 0, 2), 472, at73=at73, frames=20)
    start = next((e[1] for e in log if e[0] == 472), None)
    cry = next((e[1] for e in log if e[0] == "cry"), None)
    got["value"] = nds.u16(sc.BLOCK + 2 * (OUT - 0x4000))
    got["frames"] = cry - start if None not in (cry, start) else None
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, got, want):
        nonlocal failed
        ok = got == want
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    g = ran(nds, False)
    check("the case as found is all empty", g["case"] == EMPTY * SLOTS, True)
    check("no berries", (g["value"], g["frames"]), (1, 0))
    check("a berry, the case as found", ran(nds, True)["value"], 0)
    check("a berry, 99 used and 1 empty", ran(nds, True, USED * 99 + EMPTY)["value"], 0)
    check("a berry, 98 used and 2 empty", ran(nds, True, USED * 98 + EMPTY * 2)["value"], 0)
    for name, slot in (("1s", USED), ("zeros", bytes(SLOT)), ("first byte 0x1F", bytes([0x1F]) + bytes(SLOT - 1))):
        g = ran(nds, True, slot * SLOTS)
        check(f"a berry, 100 slots of {name}", (g["value"], g["frames"]), (2, 0))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
