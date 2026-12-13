"""Commands 497, 501, 629 and 765 (script-commands/400-499.md, Command 497; 500-599.md, Command 501; 600-699.md,
Command 629; 700-799.md, Command 765), from the house state of script_commands.py, as script_party_dex.py runs a
case: the script after the test-bed script's 73 is rewritten to the case, then `38 0x8004 1` and a cry of 0x8004
(the cry's species less 1 is the value). As 73 starts, the bag's Items pocket (block 0 + 0x630) gets the case's
slots and saved variable 0x4040 its value. The routine that puts a string in a message buffer (PUT) is watched.
Checked, each from a fresh load:
- `497 0x8004` sums the counts of the fossils held (items 99-105): Old Amber (103) and Skull Fossil (105) give 2,
  three Old Amber 3, none 0;
- `501 0x8004 0x8005 N` gives the N-th held fossil in the table's order (103, 101, 102, 99, 100, 104, 105) and its
  index: with 103 and 105, N 2 gives 105 and 6, N 1 gives 103 and 0, N 3 gives 0 and 0;
- `629 0x8004` gives 1 for 0x4040 10 and 11, and 0 for 9;
- `765 1 W` puts entry W of message bank 624 in buffer 1 for W 0, 1 and 17, and nothing for 18 (the bank has 18);
- 629 and 765 in their own frame. 497 and 501 reach the cry one emulated frame later except where 501 stops at the
  first slot (N 1): read as the bag walk's time, not a yield (`likely`).
The explainer named the routines and the table. About 1 min. usage: run.sh script_small_a04.py ROM
"""
import pathlib
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import check_text as ct  # noqa: E402
import script_commands as sc  # noqa: E402
import script_party_dex as pd  # noqa: E402
import script_party_misc as pm  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

ITEMS_POCKET, ITEM_SLOTS = 0x0227E1B0 + 0x630, 165
VARIABLE_4040 = sc.BLOCK + 2 * 0x40
OLD_AMBER, SKULL_FOSSIL = 103, 105
WORDS_765, WORDS_765_COUNT = 624, 18


def ran(nds: Nds, command: int, patch: bytes, slots=(), v4040=0, var=0x8004) -> dict:
    got = {}

    def at73(n: Nds) -> None:
        pocket = bytearray(4 * ITEM_SLOTS)
        for i, (item, count) in enumerate(slots):
            struct.pack_into("<HH", pocket, 4 * i, item, count)
        n.write(ITEMS_POCKET, bytes(pocket))
        n.write(VARIABLE_4040, struct.pack("<H", v4040))

    def put(a, n):
        s = nds.register("r2")
        k = nds.u16(s + 2)
        got.setdefault("put", (nds.register("r1"), list(struct.unpack(f"<{k}H", nds.read(s + 8, 2 * k)))))

    nds.hook("exec", pm.PUT, put)
    log = pd.ran(nds, patch + pd.to_cry(var), command, at73=at73, frames=30)
    nds.hook("exec", pm.PUT, None)
    cries = [e for e in log if e[0] == "cry"]
    start = next((e[1] for e in log if e[0] == command), None)
    got["value"] = cries[0][2] - 1 if cries else None
    got["frames"] = cries[0][1] - start if cries and start is not None else None
    return got


def main() -> int:
    rom = Rom(pathlib.Path(sys.argv[1]).read_bytes())
    ids = {p: i for i, p in rom.names.items()}
    narc = Narc(rom.file(ids["msgdata/pl_msg.narc"]))

    def entry(bank, n):
        e = ct.read_bank(narc.member(bank))[1][n]
        return e[:e.index(0xFFFF)] if 0xFFFF in e else e

    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, got, want):
        nonlocal failed
        ok = got == want
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    both = [(OLD_AMBER, 1), (SKULL_FOSSIL, 1)]
    for name, slots, want in (("103 and 105", both, 2), ("three 103", [(OLD_AMBER, 3)], 3), ("none", [], 0)):
        g = ran(nds, 497, words(497, 0x8004), slots)
        check(f"497, {name}", g["value"], want)
    for n, item, index in ((2, SKULL_FOSSIL, 6), (1, OLD_AMBER, 0), (3, 0, 0)):
        g = ran(nds, 501, words(501, 0x8004, 0x8005, n), both)
        h = ran(nds, 501, words(501, 0x8004, 0x8005, n), both, var=0x8005)
        check(f"501 N {n}: item, index", (g["value"], h["value"]), (item, index))
    for v, want in ((10, 1), (11, 1), (9, 0)):
        g = ran(nds, 629, words(629, 0x8004), v4040=v)
        check(f"629, 0x4040 {v}", (g["value"], g["frames"]), (want, 0))
    for w in (0, 1, 17, 18):
        g = ran(nds, 765, words(765) + bytes([1]) + words(w))
        want = entry(WORDS_765, w) if w < WORDS_765_COUNT else []
        check(f"765 1 {w}: bank {WORDS_765} entry {w}", (g.get("put"), g["frames"]), ((1, want), 0))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
